/*
 * ReplicantMiniPeak - Linux raw MIDI thread (/dev/snd/midiC*D*)
 * No libasound dependency; hot-plugs every second.
 * Copyright (c) 2026 Daniel Rojas Grasset (DanimanX) - MIT License
 */
#ifndef RMP_MIDI_LINUX_H
#define RMP_MIDI_LINUX_H

#include "peak_ffi.h"

#define RMP_MIDI_MAX_PORTS 8

typedef struct {
    char name[48];
    char path[32];
    int  in_ok;
} rmp_midi_port_info;

int  midi_linux_start(RmpSynth* synth, volatile int* channel_filter);
void midi_linux_stop(void);
int  midi_linux_ports(rmp_midi_port_info* out, int max);

#endif /* RMP_MIDI_LINUX_H */
