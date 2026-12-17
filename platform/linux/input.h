/*
 * ReplicantX0X - Linux/SDL2 front-end
 * input.h : maps keyboard / game controller / raw joystick to the handheld
 * button set (Anbernic / Powkiddy / Miyoo layout, Nintendo-style labels).
 *
 * Copyright (c) 2026 Daniel Rojas Grasset (DanimanX) - MIT License
 */
#ifndef RX_INPUT_H
#define RX_INPUT_H

#include <SDL.h>

enum {
    BTN_UP = 0, BTN_DOWN, BTN_LEFT, BTN_RIGHT,
    BTN_A, BTN_B, BTN_X, BTN_Y,
    BTN_L1, BTN_R1, BTN_L2, BTN_R2,
    BTN_SELECT, BTN_START, BTN_MENU,
    BTN_VOLUP, BTN_VOLDOWN, BTN_MUTE,
    BTN_COUNT
};

typedef struct {
    int held[BTN_COUNT];
    int pressed[BTN_COUNT];   /* edge (incl. auto-repeat for d-pad / L2 / R2) this frame */
    int released[BTN_COUNT];
    int quit;
} input_state;

void input_init(int confirm_south);
void input_set_confirm_south(int south);
void input_shutdown(void);

/* Pump SDL events and update state. */
void input_update(input_state* st);

/* Inject a virtual button (scripted demo / tests). */
void input_inject(int btn, int down);

#endif
