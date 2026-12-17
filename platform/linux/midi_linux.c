/*
 * ReplicantMiniPeak - Linux raw MIDI thread (/dev/snd/midiC*D*)
 * Copyright (c) 2026 Daniel Rojas Grasset (DanimanX) - MIT License
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "midi_linux.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    uint8_t status;
    uint8_t data[2];
    int     pos;
    int     expected;
    int     in_sysex;
} midi_parser;

static void parser_init(midi_parser* p)
{
    memset(p, 0, sizeof(*p));
}

static int msg_len_for(uint8_t st)
{
    switch (st & 0xF0) {
        case 0x80: case 0x90: case 0xA0: case 0xB0: case 0xE0: return 2;
        case 0xC0: case 0xD0: return 1;
        default: break;
    }
    switch (st) {
        case 0xF1: case 0xF3: return 1;
        case 0xF2: return 2;
        default: return 0;
    }
}

static int parser_feed(midi_parser* p, uint8_t b, uint8_t out[3])
{
    if (b >= 0xF8) {
        /* system realtime: ignore here, do not disturb running status */
        return 0;
    }
    if (b == 0xF0) {
        p->in_sysex = 1;
        p->status = 0;
        p->pos = 0;
        return 0;
    }
    if (b == 0xF7) {
        p->in_sysex = 0;
        return 0;
    }
    if (p->in_sysex) {
        if (b & 0x80)
            p->in_sysex = 0;
        else
            return 0;
    }
    if (b & 0x80) {
        p->status = (b < 0xF0) ? b : 0;
        p->expected = msg_len_for(b);
        p->pos = 0;
        return 0;
    }
    if (!p->status || p->expected == 0)
        return 0;
    p->data[p->pos++] = b;
    if (p->pos >= p->expected) {
        out[0] = p->status;
        out[1] = p->data[0];
        out[2] = (p->expected >= 2) ? p->data[1] : 0;
        p->pos = 0;
        return 1;
    }
    return 0;
}

typedef struct {
    int  used;
    int  fd;
    char path[32];
    char name[48];
    midi_parser parser;
} port_t;

static RmpSynth*       g_synth;
static volatile int*   g_chan;
static pthread_t       g_thr;
static volatile int    g_run;
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static port_t          g_ports[RMP_MIDI_MAX_PORTS];

static double now_sec(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static void card_name(int card, int dev, char* out, size_t n)
{
    char p[64], buf[64];
    FILE* f;
    snprintf(p, sizeof(p), "/proc/asound/card%d/id", card);
    f = fopen(p, "r");
    if (f && fgets(buf, sizeof(buf), f)) {
        buf[strcspn(buf, "\r\n")] = 0;
        if (dev > 0)
            snprintf(out, n, "%s:%d", buf, dev);
        else
            snprintf(out, n, "%s", buf);
    } else {
        snprintf(out, n, "MIDI %d:%d", card, dev);
    }
    if (f) fclose(f);
}

static void close_port(port_t* p)
{
    if (p->used) {
        fprintf(stderr, "midi: disconnected %s (%s)\n", p->name, p->path);
        close(p->fd);
    }
    p->used = 0;
}

static void rescan(void)
{
    DIR* d = opendir("/dev/snd");
    struct dirent* de;
    int i;
    if (!d) return;
    while ((de = readdir(d)) != NULL) {
        int card, dev, found = 0, slot = -1, fd;
        char path[32];
        if (sscanf(de->d_name, "midiC%dD%d", &card, &dev) != 2)
            continue;
        snprintf(path, sizeof(path), "/dev/snd/%s", de->d_name);
        for (i = 0; i < RMP_MIDI_MAX_PORTS; ++i) {
            if (g_ports[i].used && !strcmp(g_ports[i].path, path)) found = 1;
            if (!g_ports[i].used && slot < 0) slot = i;
        }
        if (found || slot < 0) continue;
        fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        pthread_mutex_lock(&g_lock);
        g_ports[slot].used = 1;
        g_ports[slot].fd = fd;
        snprintf(g_ports[slot].path, sizeof(g_ports[slot].path), "%s", path);
        card_name(card, dev, g_ports[slot].name, sizeof(g_ports[slot].name));
        parser_init(&g_ports[slot].parser);
        pthread_mutex_unlock(&g_lock);
        fprintf(stderr, "midi: connected %s (%s)\n", g_ports[slot].name, path);
    }
    closedir(d);

    for (i = 0; i < RMP_MIDI_MAX_PORTS; ++i) {
        if (g_ports[i].used && access(g_ports[i].path, F_OK) != 0) {
            pthread_mutex_lock(&g_lock);
            close_port(&g_ports[i]);
            pthread_mutex_unlock(&g_lock);
        }
    }
}

static void* midi_thread(void* arg)
{
    double last_scan = 0.0;
    (void)arg;
    while (g_run) {
        struct pollfd pfd[RMP_MIDI_MAX_PORTS];
        int map[RMP_MIDI_MAX_PORTS];
        int n = 0, i;
        double t = now_sec();
        if (t - last_scan > 1.0) {
            rescan();
            last_scan = t;
        }
        for (i = 0; i < RMP_MIDI_MAX_PORTS; ++i) {
            if (g_ports[i].used) {
                pfd[n].fd = g_ports[i].fd;
                pfd[n].events = POLLIN;
                pfd[n].revents = 0;
                map[n++] = i;
            }
        }
        if (n == 0) {
            struct timespec ts = { 0, 20000000L };
            nanosleep(&ts, NULL);
            continue;
        }
        if (poll(pfd, (nfds_t)n, 5) <= 0)
            continue;
        for (i = 0; i < n; ++i) {
            port_t* p = &g_ports[map[i]];
            if (pfd[i].revents & (POLLERR | POLLHUP | POLLNVAL)) {
                pthread_mutex_lock(&g_lock);
                close_port(p);
                pthread_mutex_unlock(&g_lock);
                continue;
            }
            if (pfd[i].revents & POLLIN) {
                uint8_t buf[256], msg[3];
                ssize_t r = read(p->fd, buf, sizeof(buf));
                ssize_t k;
                if (r < 0 && (errno == ENODEV || errno == EIO)) {
                    pthread_mutex_lock(&g_lock);
                    close_port(p);
                    pthread_mutex_unlock(&g_lock);
                    continue;
                }
                for (k = 0; k < r; ++k) {
                    if (parser_feed(&p->parser, buf[k], msg)) {
                        int ch_filter = g_chan ? *g_chan : 0;
                        int ch = (msg[0] & 0x0F) + 1;
                        if (ch_filter == 0 || ch_filter == ch)
                            rmp_push_midi_msg(g_synth, msg[0], msg[1], msg[2], 1);
                    }
                }
            }
        }
    }
    return NULL;
}

int midi_linux_start(RmpSynth* synth, volatile int* channel_filter)
{
    g_synth = synth;
    g_chan = channel_filter;
    memset(g_ports, 0, sizeof(g_ports));
    g_run = 1;
    if (pthread_create(&g_thr, NULL, midi_thread, NULL) != 0) {
        g_run = 0;
        return 0;
    }
    return 1;
}

void midi_linux_stop(void)
{
    int i;
    if (!g_run) return;
    g_run = 0;
    pthread_join(g_thr, NULL);
    for (i = 0; i < RMP_MIDI_MAX_PORTS; ++i)
        close_port(&g_ports[i]);
}

int midi_linux_ports(rmp_midi_port_info* out, int max)
{
    int i, n = 0;
    pthread_mutex_lock(&g_lock);
    for (i = 0; i < RMP_MIDI_MAX_PORTS && n < max; ++i) {
        if (g_ports[i].used) {
            snprintf(out[n].name, sizeof(out[n].name), "%s", g_ports[i].name);
            snprintf(out[n].path, sizeof(out[n].path), "%s", g_ports[i].path);
            out[n].in_ok = 1;
            n++;
        }
    }
    pthread_mutex_unlock(&g_lock);
    return n;
}
