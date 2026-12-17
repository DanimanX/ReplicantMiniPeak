// ReplicantMiniPeak - C FFI wrapper over peak-core (Rust DSP)
// Copyright (c) 2026 Daniel Rojas Grasset (DanimanX) - MIT License

#![allow(clippy::missing_safety_doc)]

use std::cell::UnsafeCell;
use std::ffi::{CStr, c_char};
use std::path::PathBuf;
use std::sync::atomic::{AtomicBool, AtomicI32, AtomicU32, AtomicUsize, Ordering};
use std::sync::Arc;

use peak_core::params::{from_norm, to_norm, format as format_param, ModDest, ModSlot, ModSource, Unit, MOD_SLOTS};
use peak_core::{Bank, Engine, Event, FirmwareImage, Patch, PresetBank, P};

const MAX_BLOCK: usize = 1024;
const RING_CAP: usize = 512; // must be power of two
const SCOPE_LEN: usize = 256;

/// Lock-free single-producer single-consumer event ring buffer.
struct EventRing {
    head: AtomicUsize,
    tail: AtomicUsize,
    buf: [UnsafeCell<Event>; RING_CAP],
}

unsafe impl Sync for EventRing {}

impl EventRing {
    fn new() -> Self {
        Self {
            head: AtomicUsize::new(0),
            tail: AtomicUsize::new(0),
            buf: std::array::from_fn(|_| UnsafeCell::new(Event::AllNotesOff)),
        }
    }

    #[inline]
    fn push(&self, ev: Event) -> bool {
        let h = self.head.load(Ordering::Relaxed);
        let next = (h + 1) & (RING_CAP - 1);
        if next == self.tail.load(Ordering::Acquire) {
            return false;
        }
        unsafe {
            *self.buf[h].get() = ev;
        }
        self.head.store(next, Ordering::Release);
        true
    }

    #[inline]
    fn pop(&self) -> Option<Event> {
        let t = self.tail.load(Ordering::Relaxed);
        if t == self.head.load(Ordering::Acquire) {
            return None;
        }
        let ev = unsafe { *self.buf[t].get() };
        self.tail.store((t + 1) & (RING_CAP - 1), Ordering::Release);
        Some(ev)
    }
}

pub struct RmpSynth {
    engine: Engine,
    patch: Patch,
    presets: PresetBank,
    current_preset: usize,
    firmware: Option<FirmwareImage>,
    bank: Option<Arc<Bank>>,

    // Handheld performance guardrails
    eco_mode: AtomicBool,
    max_poly: AtomicU32,

    // Lock-free atomic shadow of the 92 parameter values (f32 bits)
    param_shadow: [AtomicU32; P::COUNT],

    // Lock-free event rings (UI thread, MIDI thread, audio-thread arp)
    ui_ring: EventRing,
    midi_ring: EventRing,
    arp_ring: EventRing,

    // Pending MIDI program change (-1 if none)
    pending_pc: AtomicI32,

    // Sustain pedal state (UI and MIDI threads only)
    sustain_midi: AtomicBool,

    // Lock-free metering & oscilloscope snapshot
    peak_bits: AtomicU32,
    voices_active: AtomicU32,
    scope: [AtomicU32; SCOPE_LEN],
    scope_pos: AtomicUsize,

    // Pre-allocated scratch buffers (never allocated during render)
    scratch_l: [f32; MAX_BLOCK],
    scratch_r: [f32; MAX_BLOCK],
    ev_scratch: [Event; 256],

    // Unlock flag mirrored atomically
    unlocked: AtomicBool,
}

fn write_cstr(dst: *mut c_char, len: usize, s: &str) {
    if dst.is_null() || len == 0 {
        return;
    }
    let bytes = s.as_bytes();
    let n = bytes.len().min(len - 1);
    unsafe {
        std::ptr::copy_nonoverlapping(bytes.as_ptr(), dst as *mut u8, n);
        *dst.add(n) = 0;
    }
}

unsafe fn read_cstr<'a>(src: *const c_char) -> Option<&'a str> {
    if src.is_null() {
        return None;
    }
    CStr::from_ptr(src).to_str().ok()
}

fn sync_shadow_from_patch(s: &RmpSynth) {
    for p in P::ALL {
        let v = s.patch.get(p);
        s.param_shadow[p.index()].store(v.to_bits(), Ordering::Release);
    }
}

fn apply_handheld_limits(patch: &mut Patch, eco: bool, max_poly: u32) {
    if eco {
        patch.set(P::Oversample, 1.0); // 1 = 1X ECO
    }
    let cur_poly = patch.get(P::Polyphony);
    let cap = (max_poly.clamp(1, 16)) as f32;
    if cur_poly > cap {
        patch.set(P::Polyphony, cap);
    }
}

fn apply_firmware_linked(s: &mut RmpSynth, linked: peak_core::LinkedFirmware) {
    s.engine.set_bank(linked.bank.clone());
    s.bank = Some(linked.bank);
    s.firmware = Some(linked.image);
    s.unlocked.store(true, Ordering::Release);
}

#[inline]
fn soft_limit_s16(x: f32) -> i16 {
    if !x.is_finite() {
        return 0;
    }
    let c = x.clamp(-1.0, 1.0);
    (c * 32767.0) as i16
}

fn render_chunk(s: &mut RmpSynth, frames: usize) {
    // 1. Sync lock-free parameter shadow into working patch
    for p in P::ALL {
        let idx = p.index();
        let bits = s.param_shadow[idx].load(Ordering::Relaxed);
        let v = f32::from_bits(bits);
        if (s.patch.get(p) - v).abs() > 0.0 || v.is_nan() {
            s.patch.set(p, v);
        }
    }

    // 2. Drain both SPSC event rings into stack/scratch array (no alloc)
    let mut ev_n = 0usize;
    while ev_n < s.ev_scratch.len() {
        if let Some(ev) = s.midi_ring.pop() {
            s.ev_scratch[ev_n] = ev;
            ev_n += 1;
        } else {
            break;
        }
    }
    while ev_n < s.ev_scratch.len() {
        if let Some(ev) = s.ui_ring.pop() {
            s.ev_scratch[ev_n] = ev;
            ev_n += 1;
        } else {
            break;
        }
    }
    while ev_n < s.ev_scratch.len() {
        if let Some(ev) = s.arp_ring.pop() {
            s.ev_scratch[ev_n] = ev;
            ev_n += 1;
        } else {
            break;
        }
    }

    // 3. Process DSP
    s.engine.process(
        &s.patch,
        &s.ev_scratch[..ev_n],
        &mut s.scratch_l[..frames],
        &mut s.scratch_r[..frames],
    );

    // 4. Update peak, voices, and mono oscilloscope ring (every 2nd sample for wide view)
    s.peak_bits
        .store(s.engine.peak().to_bits(), Ordering::Relaxed);
    s.voices_active
        .store(s.engine.active_voices() as u32, Ordering::Relaxed);

    let mut pos = s.scope_pos.load(Ordering::Relaxed);
    let mut i = 0usize;
    while i < frames {
        let mono = 0.5 * (s.scratch_l[i] + s.scratch_r[i]);
        let clean = if mono.is_finite() { mono } else { 0.0 };
        s.scope[pos & (SCOPE_LEN - 1)].store(clean.to_bits(), Ordering::Relaxed);
        pos = pos.wrapping_add(1);
        i += 2;
    }
    s.scope_pos.store(pos, Ordering::Release);
}

#[no_mangle]
pub unsafe extern "C" fn rmp_create(
    sample_rate: f32,
    preset_dir: *const c_char,
    eco_default: i32,
) -> *mut RmpSynth {
    let sr = if sample_rate.is_finite() && sample_rate >= 8000.0 {
        sample_rate
    } else {
        48000.0
    };
    let dir = read_cstr(preset_dir)
        .filter(|s| !s.is_empty())
        .map(PathBuf::from);
    let presets = PresetBank::with_dir(dir);
    let eco = eco_default != 0;
    let max_poly = if eco { 6u32 } else { 8u32 };

    let mut patch = presets
        .get(0)
        .map(|e| e.patch.clone())
        .unwrap_or_default();
    apply_handheld_limits(&mut patch, eco, max_poly);

    let synth = Box::new(RmpSynth {
        engine: Engine::new(sr),
        patch,
        presets,
        current_preset: 0,
        firmware: None,
        bank: None,
        eco_mode: AtomicBool::new(eco),
        max_poly: AtomicU32::new(max_poly),
        param_shadow: std::array::from_fn(|_| AtomicU32::new(0)),
        ui_ring: EventRing::new(),
        midi_ring: EventRing::new(),
        arp_ring: EventRing::new(),
        pending_pc: AtomicI32::new(-1),
        sustain_midi: AtomicBool::new(false),
        peak_bits: AtomicU32::new(0),
        voices_active: AtomicU32::new(0),
        scope: std::array::from_fn(|_| AtomicU32::new(0)),
        scope_pos: AtomicUsize::new(0),
        scratch_l: [0.0; MAX_BLOCK],
        scratch_r: [0.0; MAX_BLOCK],
        ev_scratch: [Event::AllNotesOff; 256],
        unlocked: AtomicBool::new(false),
    });
    sync_shadow_from_patch(&synth);
    Box::into_raw(synth)
}

#[no_mangle]
pub unsafe extern "C" fn rmp_destroy(s: *mut RmpSynth) {
    if !s.is_null() {
        drop(Box::from_raw(s));
    }
}

#[no_mangle]
pub unsafe extern "C" fn rmp_reset(s: *mut RmpSynth) {
    if let Some(s) = s.as_mut() {
        s.engine.reset();
        s.peak_bits.store(0, Ordering::Relaxed);
        s.voices_active.store(0, Ordering::Relaxed);
    }
}

#[no_mangle]
pub unsafe extern "C" fn rmp_set_sample_rate(s: *mut RmpSynth, sample_rate: f32) {
    if let Some(s) = s.as_mut() {
        if sample_rate.is_finite() && sample_rate >= 8000.0 {
            s.engine.set_sample_rate(sample_rate);
        }
    }
}

#[no_mangle]
pub unsafe extern "C" fn rmp_set_handheld_limits(s: *mut RmpSynth, eco_mode: i32, max_poly: i32) {
    if let Some(s) = s.as_mut() {
        let eco = eco_mode != 0;
        let mp = max_poly.clamp(1, 16) as u32;
        s.eco_mode.store(eco, Ordering::Relaxed);
        s.max_poly.store(mp, Ordering::Relaxed);
        if eco {
            rmp_param_set(s, P::Oversample.index() as i32, 1.0);
        } else {
            rmp_param_set(s, P::Oversample.index() as i32, 0.0);
        }
        let cur = rmp_param_get(s, P::Polyphony.index() as i32);
        if cur > mp as f32 {
            rmp_param_set(s, P::Polyphony.index() as i32, mp as f32);
        }
    }
}

#[no_mangle]
pub unsafe extern "C" fn rmp_get_eco_mode(s: *const RmpSynth) -> i32 {
    s.as_ref()
        .map(|s| i32::from(s.eco_mode.load(Ordering::Relaxed)))
        .unwrap_or(1)
}

#[no_mangle]
pub unsafe extern "C" fn rmp_get_max_poly(s: *const RmpSynth) -> i32 {
    s.as_ref()
        .map(|s| s.max_poly.load(Ordering::Relaxed) as i32)
        .unwrap_or(6)
}

#[no_mangle]
pub unsafe extern "C" fn rmp_load_firmware_file(
    s: *mut RmpSynth,
    path: *const c_char,
    err: *mut c_char,
    err_len: usize,
) -> i32 {
    let Some(s) = s.as_mut() else {
        write_cstr(err, err_len, "null synth");
        return 0;
    };
    let Some(p) = read_cstr(path) else {
        write_cstr(err, err_len, "invalid path");
        return 0;
    };
    match std::fs::read(p) {
        Ok(bytes) => match peak_core::link_firmware(&bytes, Some(p.to_string())) {
            Ok(linked) => {
                apply_firmware_linked(s, linked);
                write_cstr(err, err_len, "");
                1
            }
            Err(e) => {
                write_cstr(err, err_len, &format!("{e}"));
                0
            }
        },
        Err(e) => {
            write_cstr(err, err_len, &format!("{e}"));
            0
        }
    }
}

#[no_mangle]
pub unsafe extern "C" fn rmp_load_firmware_bytes(
    s: *mut RmpSynth,
    data: *const u8,
    len: usize,
    label: *const c_char,
    err: *mut c_char,
    err_len: usize,
) -> i32 {
    let Some(s) = s.as_mut() else {
        write_cstr(err, err_len, "null synth");
        return 0;
    };
    if data.is_null() || len == 0 {
        write_cstr(err, err_len, "empty firmware");
        return 0;
    }
    let slice = std::slice::from_raw_parts(data, len);
    let lbl = read_cstr(label).map(str::to_string);
    match peak_core::link_firmware(slice, lbl) {
        Ok(linked) => {
            apply_firmware_linked(s, linked);
            write_cstr(err, err_len, "");
            1
        }
        Err(e) => {
            write_cstr(err, err_len, &format!("{e}"));
            0
        }
    }
}

#[no_mangle]
pub unsafe extern "C" fn rmp_is_unlocked(s: *const RmpSynth) -> i32 {
    s.as_ref()
        .map(|s| i32::from(s.unlocked.load(Ordering::Acquire)))
        .unwrap_or(0)
}

#[no_mangle]
pub unsafe extern "C" fn rmp_is_firmware_verified(s: *const RmpSynth) -> i32 {
    s.as_ref()
        .and_then(|s| s.firmware.as_ref())
        .map(|fw| i32::from(fw.known.is_some()))
        .unwrap_or(0)
}

#[no_mangle]
pub unsafe extern "C" fn rmp_firmware_label(s: *const RmpSynth, out: *mut c_char, out_len: usize) {
    if let Some(fw) = s.as_ref().and_then(|s| s.firmware.as_ref()) {
        let ascii = fw.version_label().replace('·', "-");
        write_cstr(out, out_len, &ascii);
    } else {
        write_cstr(out, out_len, "LOCKED");
    }
}

#[no_mangle]
pub unsafe extern "C" fn rmp_firmware_sha_short(
    s: *const RmpSynth,
    out: *mut c_char,
    out_len: usize,
) {
    if let Some(fw) = s.as_ref().and_then(|s| s.firmware.as_ref()) {
        write_cstr(out, out_len, &fw.sha_short());
    } else {
        write_cstr(out, out_len, "------------");
    }
}

#[no_mangle]
pub unsafe extern "C" fn rmp_render_f32(
    s: *mut RmpSynth,
    interleaved_lr: *mut f32,
    frames: usize,
) {
    if interleaved_lr.is_null() || frames == 0 {
        return;
    }
    let out = std::slice::from_raw_parts_mut(interleaved_lr, frames * 2);
    let Some(s) = s.as_mut() else {
        out.fill(0.0);
        return;
    };
    let mut done = 0usize;
    while done < frames {
        let n = (frames - done).min(MAX_BLOCK);
        render_chunk(s, n);
        for i in 0..n {
            let l = s.scratch_l[i];
            let r = s.scratch_r[i];
            out[(done + i) * 2] = if l.is_finite() { l.clamp(-1.0, 1.0) } else { 0.0 };
            out[(done + i) * 2 + 1] = if r.is_finite() { r.clamp(-1.0, 1.0) } else { 0.0 };
        }
        done += n;
    }
}

#[no_mangle]
pub unsafe extern "C" fn rmp_render_s16(
    s: *mut RmpSynth,
    interleaved_lr: *mut i16,
    frames: usize,
) {
    if interleaved_lr.is_null() || frames == 0 {
        return;
    }
    let out = std::slice::from_raw_parts_mut(interleaved_lr, frames * 2);
    let Some(s) = s.as_mut() else {
        out.fill(0);
        return;
    };
    let mut done = 0usize;
    while done < frames {
        let n = (frames - done).min(MAX_BLOCK);
        render_chunk(s, n);
        for i in 0..n {
            out[(done + i) * 2] = soft_limit_s16(s.scratch_l[i]);
            out[(done + i) * 2 + 1] = soft_limit_s16(s.scratch_r[i]);
        }
        done += n;
    }
}

#[inline]
fn push_ev(s: *mut RmpSynth, ev: Event, from_midi: i32) {
    unsafe {
        if let Some(s) = s.as_ref() {
            match from_midi {
                1 => { s.midi_ring.push(ev); }
                2 => { s.arp_ring.push(ev); }
                _ => { s.ui_ring.push(ev); }
            }
        }
    }
}

#[no_mangle]
pub unsafe extern "C" fn rmp_note_on(s: *mut RmpSynth, note: u8, velocity: f32, from_midi: i32) {
    if velocity <= 0.0 {
        push_ev(s, Event::NoteOff { note }, from_midi);
    } else {
        push_ev(
            s,
            Event::NoteOn {
                note: note & 0x7F,
                velocity: velocity.clamp(0.0, 1.0),
            },
            from_midi,
        );
    }
}

#[no_mangle]
pub unsafe extern "C" fn rmp_note_off(s: *mut RmpSynth, note: u8, from_midi: i32) {
    push_ev(s, Event::NoteOff { note: note & 0x7F }, from_midi);
}

#[no_mangle]
pub unsafe extern "C" fn rmp_all_notes_off(s: *mut RmpSynth, from_midi: i32) {
    push_ev(s, Event::AllNotesOff, from_midi);
}

#[no_mangle]
pub unsafe extern "C" fn rmp_pitch_bend(s: *mut RmpSynth, normalized: f32, from_midi: i32) {
    push_ev(
        s,
        Event::PitchBend {
            normalized: normalized.clamp(-1.0, 1.0),
        },
        from_midi,
    );
}

#[no_mangle]
pub unsafe extern "C" fn rmp_mod_wheel(s: *mut RmpSynth, value: f32, from_midi: i32) {
    push_ev(
        s,
        Event::ModWheel {
            value: value.clamp(0.0, 1.0),
        },
        from_midi,
    );
}

#[no_mangle]
pub unsafe extern "C" fn rmp_aftertouch(s: *mut RmpSynth, value: f32, from_midi: i32) {
    push_ev(
        s,
        Event::Aftertouch {
            value: value.clamp(0.0, 1.0),
        },
        from_midi,
    );
}

#[no_mangle]
pub unsafe extern "C" fn rmp_push_midi_msg(
    s: *mut RmpSynth,
    status: u8,
    d1: u8,
    d2: u8,
    from_midi: i32,
) -> i32 {
    let kind = status & 0xF0;
    match kind {
        0x80 => {
            rmp_note_off(s, d1, from_midi);
            1
        }
        0x90 => {
            rmp_note_on(s, d1, (d2 as f32) / 127.0, from_midi);
            1
        }
        0xB0 => {
            let norm = (d2 as f32) / 127.0;
            match d1 {
                1 => rmp_mod_wheel(s, norm, from_midi),
                5 => rmp_param_set_norm(s, P::Glide.index() as i32, norm),
                7 => rmp_param_set_norm(s, P::Volume.index() as i32, norm),
                64 => {
                    if let Some(sr) = s.as_ref() {
                        sr.sustain_midi.store(d2 >= 64, Ordering::Relaxed);
                    }
                    if d2 < 64 {
                        rmp_all_notes_off(s, from_midi);
                    }
                }
                71 => rmp_param_set_norm(s, P::Reso.index() as i32, norm),
                72 => rmp_param_set_norm(s, P::AmpRelease.index() as i32, norm),
                73 => rmp_param_set_norm(s, P::AmpAttack.index() as i32, norm),
                74 => rmp_param_set_norm(s, P::Cutoff.index() as i32, norm),
                91 => rmp_param_set_norm(s, P::ReverbMix.index() as i32, norm),
                93 => rmp_param_set_norm(s, P::Chorus.index() as i32, norm),
                120 | 123 => rmp_all_notes_off(s, from_midi),
                _ => return 0,
            }
            1
        }
        0xC0 => {
            if let Some(sr) = s.as_ref() {
                sr.pending_pc.store(d1 as i32, Ordering::Release);
            }
            1
        }
        0xD0 => {
            rmp_aftertouch(s, (d1 as f32) / 127.0, from_midi);
            1
        }
        0xE0 => {
            let val14 = ((d2 as i32) << 7) | (d1 as i32);
            let norm = (val14 - 8192) as f32 / 8192.0;
            rmp_pitch_bend(s, norm, from_midi);
            1
        }
        _ => 0,
    }
}

#[no_mangle]
pub unsafe extern "C" fn rmp_pop_program_change(s: *mut RmpSynth) -> i32 {
    s.as_ref()
        .map(|s| s.pending_pc.swap(-1, Ordering::AcqRel))
        .unwrap_or(-1)
}

#[no_mangle]
pub unsafe extern "C" fn rmp_active_voices(s: *const RmpSynth) -> u32 {
    s.as_ref()
        .map(|s| s.voices_active.load(Ordering::Relaxed))
        .unwrap_or(0)
}

#[no_mangle]
pub unsafe extern "C" fn rmp_peak_level(s: *const RmpSynth) -> f32 {
    s.as_ref()
        .map(|s| f32::from_bits(s.peak_bits.load(Ordering::Relaxed)))
        .unwrap_or(0.0)
}

#[no_mangle]
pub unsafe extern "C" fn rmp_get_scope(s: *const RmpSynth, out: *mut f32, len: usize) {
    if out.is_null() || len == 0 {
        return;
    }
    let dst = std::slice::from_raw_parts_mut(out, len);
    let Some(s) = s.as_ref() else {
        dst.fill(0.0);
        return;
    };
    let head = s.scope_pos.load(Ordering::Acquire);
    let n = len.min(SCOPE_LEN);
    let start = head.wrapping_sub(n);
    for i in 0..n {
        dst[i] = f32::from_bits(s.scope[(start + i) & (SCOPE_LEN - 1)].load(Ordering::Relaxed));
    }
    if n < len {
        dst[n..].fill(0.0);
    }
}

#[no_mangle]
pub unsafe extern "C" fn rmp_eval_wave(
    s: *const RmpSynth,
    table_idx: i32,
    shape_amt: f32,
    out: *mut f32,
    len: usize,
) {
    if out.is_null() || len == 0 {
        return;
    }
    let dst = std::slice::from_raw_parts_mut(out, len);
    let idx = table_idx.max(0) as usize;
    let shape = shape_amt.clamp(-1.0, 1.0);

    // Classic NCO shapes (0..=3) can be previewed cleanly even before unlock
    if idx <= 3 {
        for (i, slot) in dst.iter_mut().enumerate() {
            let p = i as f32 / len as f32;
            *slot = match idx {
                0 => {
                    let s0 = (p * std::f32::consts::TAU).sin();
                    let fold = 1.0 + shape.abs() * 2.2;
                    (s0 * fold).sin()
                }
                1 => {
                    let t = if p < 0.5 { 4.0 * p - 1.0 } else { 3.0 - 4.0 * p };
                    (t * (1.0 + shape * 0.5)).clamp(-1.0, 1.0)
                }
                2 => 2.0 * p - 1.0,
                3 => {
                    let duty = (0.5 + 0.44 * shape).clamp(0.06, 0.94);
                    if p < duty { 1.0 } else { -1.0 }
                }
                _ => 0.0,
            };
        }
        return;
    }

    if let Some(bank) = s.as_ref().and_then(|s| s.bank.as_ref()) {
        for (i, slot) in dst.iter_mut().enumerate() {
            let p = i as f32 / len as f32;
            *slot = bank.sample_shape(idx, shape, 2, p).clamp(-1.0, 1.0);
        }
    } else {
        // Fallback placeholder when locked
        for (i, slot) in dst.iter_mut().enumerate() {
            let p = i as f32 / len as f32;
            *slot = (p * std::f32::consts::TAU).sin() * 0.6
                + (p * std::f32::consts::TAU * 3.0).sin() * 0.25 * shape;
        }
    }
}

#[no_mangle]
pub extern "C" fn rmp_param_count() -> i32 {
    P::COUNT as i32
}

#[no_mangle]
pub unsafe extern "C" fn rmp_param_get(s: *const RmpSynth, idx: i32) -> f32 {
    let Some(s) = s.as_ref() else { return 0.0 };
    if idx < 0 || (idx as usize) >= P::COUNT {
        return 0.0;
    }
    f32::from_bits(s.param_shadow[idx as usize].load(Ordering::Acquire))
}

#[no_mangle]
pub unsafe extern "C" fn rmp_param_set(s: *mut RmpSynth, idx: i32, value: f32) {
    let Some(s) = s.as_ref() else { return };
    let Some(p) = usize::try_from(idx).ok().and_then(P::from_index) else {
        return;
    };
    let spec = p.spec();
    let v = if value.is_finite() {
        value.clamp(spec.min, spec.max)
    } else {
        spec.default
    };
    s.param_shadow[p.index()].store(v.to_bits(), Ordering::Release);
    if p == P::Oversample {
        s.eco_mode.store(v.round() as u8 != 0, Ordering::Relaxed);
    }
}

#[no_mangle]
pub unsafe extern "C" fn rmp_param_get_norm(s: *const RmpSynth, idx: i32) -> f32 {
    let Some(p) = usize::try_from(idx).ok().and_then(P::from_index) else {
        return 0.0;
    };
    let v = rmp_param_get(s, idx);
    to_norm(p.spec(), v).clamp(0.0, 1.0)
}

#[no_mangle]
pub unsafe extern "C" fn rmp_param_set_norm(s: *mut RmpSynth, idx: i32, norm: f32) {
    let Some(p) = usize::try_from(idx).ok().and_then(P::from_index) else {
        return;
    };
    let v = from_norm(p.spec(), norm.clamp(0.0, 1.0));
    rmp_param_set(s, idx, v);
}

#[no_mangle]
pub unsafe extern "C" fn rmp_param_step(s: *mut RmpSynth, idx: i32, delta: i32, fine: i32) {
    if delta == 0 {
        return;
    }
    let Some(p) = usize::try_from(idx).ok().and_then(P::from_index) else {
        return;
    };
    let spec = p.spec();
    match spec.unit {
        Unit::Choice(_) | Unit::Index | Unit::Semitones => {
            let cur = rmp_param_get(s, idx).round();
            let step = if fine != 0 { 1.0 } else { delta.signum() as f32 * delta.abs() as f32 };
            rmp_param_set(s, idx, cur + step);
        }
        _ => {
            let cur_n = rmp_param_get_norm(s, idx);
            let inc = if fine != 0 { 0.005 } else { 0.03 };
            rmp_param_set_norm(s, idx, cur_n + (delta as f32) * inc);
        }
    }
}

#[no_mangle]
pub unsafe extern "C" fn rmp_param_reset(s: *mut RmpSynth, idx: i32) {
    if let Some(p) = usize::try_from(idx).ok().and_then(P::from_index) {
        rmp_param_set(s, idx, p.spec().default);
    }
}

#[no_mangle]
pub unsafe extern "C" fn rmp_param_label(idx: i32, out: *mut c_char, out_len: usize) {
    if let Some(p) = usize::try_from(idx).ok().and_then(P::from_index) {
        write_cstr(out, out_len, p.spec().label);
    } else {
        write_cstr(out, out_len, "");
    }
}

#[no_mangle]
pub unsafe extern "C" fn rmp_param_format(
    s: *const RmpSynth,
    idx: i32,
    out: *mut c_char,
    out_len: usize,
) {
    if let Some(p) = usize::try_from(idx).ok().and_then(P::from_index) {
        let v = rmp_param_get(s, idx);
        write_cstr(out, out_len, &format_param(p.spec(), v));
    } else {
        write_cstr(out, out_len, "");
    }
}

#[no_mangle]
pub extern "C" fn rmp_param_choice_count(idx: i32) -> i32 {
    usize::try_from(idx)
        .ok()
        .and_then(P::from_index)
        .map(|p| match p.spec().unit {
            Unit::Choice(list) => list.len() as i32,
            _ => 0,
        })
        .unwrap_or(0)
}

#[no_mangle]
pub extern "C" fn rmp_param_is_bipolar(idx: i32) -> i32 {
    usize::try_from(idx)
        .ok()
        .and_then(P::from_index)
        .map(|p| i32::from(p.spec().min < 0.0 && p.spec().max > 0.0))
        .unwrap_or(0)
}

#[no_mangle]
pub extern "C" fn rmp_mod_source_count() -> i32 {
    ModSource::ALL.len() as i32
}

#[no_mangle]
pub extern "C" fn rmp_mod_dest_count() -> i32 {
    ModDest::ALL.len() as i32
}

#[no_mangle]
pub unsafe extern "C" fn rmp_mod_source_label(idx: i32, out: *mut c_char, out_len: usize) {
    if let Some(src) = usize::try_from(idx)
        .ok()
        .and_then(|i| ModSource::ALL.get(i))
    {
        write_cstr(out, out_len, src.label());
    } else {
        write_cstr(out, out_len, "DIRECT");
    }
}

#[no_mangle]
pub unsafe extern "C" fn rmp_mod_dest_label(idx: i32, out: *mut c_char, out_len: usize) {
    if let Some(dst) = usize::try_from(idx).ok().and_then(|i| ModDest::ALL.get(i)) {
        write_cstr(out, out_len, dst.label());
    } else {
        write_cstr(out, out_len, "CUTOFF");
    }
}

#[no_mangle]
pub unsafe extern "C" fn rmp_mod_get(
    s: *const RmpSynth,
    slot: i32,
    src1: *mut i32,
    src2: *mut i32,
    depth: *mut f32,
    dest: *mut i32,
) {
    let Some(s) = s.as_ref() else { return };
    if slot < 0 || (slot as usize) >= MOD_SLOTS {
        return;
    }
    let m = s.patch.mod_matrix[slot as usize];
    let i1 = ModSource::ALL.iter().position(|&x| x == m.src1).unwrap_or(0) as i32;
    let i2 = ModSource::ALL.iter().position(|&x| x == m.src2).unwrap_or(0) as i32;
    let id = ModDest::ALL.iter().position(|&x| x == m.dest).unwrap_or(0) as i32;
    if !src1.is_null() { *src1 = i1; }
    if !src2.is_null() { *src2 = i2; }
    if !depth.is_null() { *depth = m.depth; }
    if !dest.is_null() { *dest = id; }
}

#[no_mangle]
pub unsafe extern "C" fn rmp_mod_set(
    s: *mut RmpSynth,
    slot: i32,
    src1: i32,
    src2: i32,
    depth: f32,
    dest: i32,
) {
    let Some(s) = s.as_mut() else { return };
    if slot < 0 || (slot as usize) >= MOD_SLOTS {
        return;
    }
    let s1 = ModSource::ALL[(src1.rem_euclid(ModSource::ALL.len() as i32)) as usize];
    let s2 = ModSource::ALL[(src2.rem_euclid(ModSource::ALL.len() as i32)) as usize];
    let dd = ModDest::ALL[(dest.rem_euclid(ModDest::ALL.len() as i32)) as usize];
    let dp = if depth.is_finite() { depth.clamp(-1.0, 1.0) } else { 0.0 };
    s.patch.set_mod_slot(slot as usize, ModSlot::new(s1, s2, dp, dd));
}

#[no_mangle]
pub unsafe extern "C" fn rmp_preset_count(s: *const RmpSynth) -> i32 {
    s.as_ref().map(|s| s.presets.len() as i32).unwrap_or(0)
}

#[no_mangle]
pub unsafe extern "C" fn rmp_preset_current(s: *const RmpSynth) -> i32 {
    s.as_ref().map(|s| s.current_preset as i32).unwrap_or(0)
}

#[no_mangle]
pub unsafe extern "C" fn rmp_preset_name(
    s: *const RmpSynth,
    idx: i32,
    out: *mut c_char,
    out_len: usize,
) {
    if let Some(e) = s
        .as_ref()
        .and_then(|s| usize::try_from(idx).ok().and_then(|i| s.presets.get(i)))
    {
        write_cstr(out, out_len, &e.name);
    } else {
        write_cstr(out, out_len, "");
    }
}

#[no_mangle]
pub unsafe extern "C" fn rmp_preset_is_factory(s: *const RmpSynth, idx: i32) -> i32 {
    s.as_ref()
        .and_then(|s| usize::try_from(idx).ok().and_then(|i| s.presets.get(i)))
        .map(|e| i32::from(e.factory))
        .unwrap_or(0)
}

#[no_mangle]
pub unsafe extern "C" fn rmp_preset_load(s: *mut RmpSynth, idx: i32) -> i32 {
    let Some(s) = s.as_mut() else { return 0 };
    let Ok(i) = usize::try_from(idx) else { return 0 };
    let Some(entry) = s.presets.get(i) else { return 0 };
    let mut patch = entry.patch.clone();
    patch.name = entry.name.clone();
    apply_handheld_limits(
        &mut patch,
        s.eco_mode.load(Ordering::Relaxed),
        s.max_poly.load(Ordering::Relaxed),
    );
    s.patch = patch;
    s.current_preset = i;
    sync_shadow_from_patch(s);
    1
}

#[no_mangle]
pub unsafe extern "C" fn rmp_preset_store(s: *mut RmpSynth, name: *const c_char) -> i32 {
    let Some(s) = s.as_mut() else { return -1 };
    let Some(nm) = read_cstr(name).filter(|x| !x.trim().is_empty()) else {
        return -1;
    };
    // Capture latest atomic shadow values into patch before saving
    for p in P::ALL {
        let v = f32::from_bits(s.param_shadow[p.index()].load(Ordering::Acquire));
        s.patch.set(p, v);
    }
    s.patch.name = nm.trim().to_string();
    match s.presets.store(&s.patch.name, &s.patch) {
        Ok(idx) => {
            s.current_preset = idx;
            idx as i32
        }
        Err(_) => -1,
    }
}

#[no_mangle]
pub unsafe extern "C" fn rmp_preset_import_syx_file(
    s: *mut RmpSynth,
    path: *const c_char,
    err: *mut c_char,
    err_len: usize,
) -> i32 {
    let Some(s) = s.as_mut() else { return -1 };
    let Some(p) = read_cstr(path) else {
        write_cstr(err, err_len, "invalid path");
        return -1;
    };
    match std::fs::read(p) {
        Ok(bytes) => match s.presets.import_syx(&bytes) {
            Ok(idx) => {
                write_cstr(err, err_len, "");
                idx as i32
            }
            Err(e) => {
                write_cstr(err, err_len, &e);
                -1
            }
        },
        Err(e) => {
            write_cstr(err, err_len, &format!("{e}"));
            -1
        }
    }
}

#[no_mangle]
pub unsafe extern "C" fn rmp_preset_reload(s: *mut RmpSynth) {
    if let Some(s) = s.as_mut() {
        s.presets.reload();
        if s.current_preset >= s.presets.len() {
            s.current_preset = 0;
        }
    }
}

#[no_mangle]
pub unsafe extern "C" fn rmp_patch_name(s: *const RmpSynth, out: *mut c_char, out_len: usize) {
    if let Some(s) = s.as_ref() {
        write_cstr(out, out_len, &s.patch.name);
    } else {
        write_cstr(out, out_len, "");
    }
}

#[no_mangle]
pub unsafe extern "C" fn rmp_patch_set_name(s: *mut RmpSynth, name: *const c_char) {
    if let (Some(s), Some(nm)) = (s.as_mut(), read_cstr(name)) {
        s.patch.name = nm.trim().chars().take(24).collect();
    }
}
