/*
 * ReplicantX0X - Linux/SDL2 front-end
 * Copyright (c) 2026 Daniel Rojas Grasset (DanimanX) - MIT License
 */
#include "input.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define REPEAT_DELAY 280
#define REPEAT_RATE  65

static int kb[BTN_COUNT], pad[BTN_COUNT], joy[BTN_COUNT], inj[BTN_COUNT];
static int prev[BTN_COUNT];
static Uint32 repeat_at[BTN_COUNT];
static int confirm_is_south = 0;
static SDL_GameController* ctrl;
static SDL_Joystick* rawjoy;

/* raw joystick fallback (button index -> BTN_*) ; override with RX_JOY_MAP="a=1,b=0,..." */
static int joy_map[32];

static void default_joy_map(void)
{
    const char* env = getenv("RX_JOY_MAP");
    int i;
    static const struct { const char* n; int b; } names[] = {
        { "up", BTN_UP }, { "down", BTN_DOWN }, { "left", BTN_LEFT }, { "right", BTN_RIGHT },
        { "a", BTN_A }, { "b", BTN_B }, { "x", BTN_X }, { "y", BTN_Y },
        { "l1", BTN_L1 }, { "r1", BTN_R1 }, { "l2", BTN_L2 }, { "r2", BTN_R2 },
        { "select", BTN_SELECT }, { "start", BTN_START }, { "menu", BTN_MENU }
    };
    for (i = 0; i < 32; ++i)
        joy_map[i] = -1;
    /* layout used by most RK3566 / H700 "retrogame_joypad" kernels */
    joy_map[0] = BTN_A; joy_map[1] = BTN_B; joy_map[2] = BTN_Y; joy_map[3] = BTN_X;
    joy_map[4] = BTN_L1; joy_map[5] = BTN_R1; joy_map[6] = BTN_L2; joy_map[7] = BTN_R2;
    joy_map[8] = BTN_SELECT; joy_map[9] = BTN_START; joy_map[10] = BTN_MENU;
    joy_map[13] = BTN_UP; joy_map[14] = BTN_DOWN; joy_map[15] = BTN_LEFT; joy_map[16] = BTN_RIGHT;

    if (env) {
        char buf[512], *tok, *save = NULL;
        strncpy(buf, env, sizeof(buf) - 1);
        buf[sizeof(buf) - 1] = 0;
        for (tok = strtok_r(buf, ",", &save); tok; tok = strtok_r(NULL, ",", &save)) {
            char* eq = strchr(tok, '=');
            int k;
            if (!eq) continue;
            *eq = 0;
            for (k = 0; k < (int)(sizeof(names) / sizeof(names[0])); ++k) {
                if (!strcmp(tok, names[k].n)) {
                    const int idx = atoi(eq + 1);
                    int j;
                    for (j = 0; j < 32; ++j)
                        if (joy_map[j] == names[k].b) joy_map[j] = -1;
                    if (idx >= 0 && idx < 32) joy_map[idx] = names[k].b;
                }
            }
        }
    }
}

void input_init(int confirm_south)
{
    confirm_is_south = confirm_south;
    default_joy_map();
    memset(kb, 0, sizeof(kb));
    memset(pad, 0, sizeof(pad));
    memset(joy, 0, sizeof(joy));
    memset(inj, 0, sizeof(inj));
    memset(prev, 0, sizeof(prev));
    SDL_GameControllerEventState(SDL_ENABLE);
    SDL_JoystickEventState(SDL_ENABLE);
}

void input_set_confirm_south(int south) { confirm_is_south = south; }

void input_shutdown(void)
{
    if (ctrl) SDL_GameControllerClose(ctrl);
    if (rawjoy) SDL_JoystickClose(rawjoy);
    ctrl = NULL;
    rawjoy = NULL;
}

void input_inject(int btn, int down)
{
    if (btn >= 0 && btn < BTN_COUNT)
        inj[btn] = down;
}

static int key_to_btn(SDL_Keycode k)
{
    switch (k) {
    case SDLK_UP: return BTN_UP;
    case SDLK_DOWN: return BTN_DOWN;
    case SDLK_LEFT: return BTN_LEFT;
    case SDLK_RIGHT: return BTN_RIGHT;
    case SDLK_x: return BTN_A;
    case SDLK_z: return BTN_B;
    case SDLK_s: return BTN_X;
    case SDLK_a: return BTN_Y;
    case SDLK_q: return BTN_L1;
    case SDLK_w: return BTN_R1;
    case SDLK_1: return BTN_L2;
    case SDLK_2: return BTN_R2;
    case SDLK_BACKSPACE: case SDLK_RSHIFT: return BTN_SELECT;
    case SDLK_RETURN: case SDLK_SPACE: return BTN_START;
    case SDLK_ESCAPE: return BTN_MENU;
    case SDLK_VOLUMEUP: return BTN_VOLUP;
    case SDLK_VOLUMEDOWN: return BTN_VOLDOWN;
    case SDLK_MUTE: case SDLK_AUDIOMUTE: return BTN_MUTE;
    default: return -1;
    }
}

static int ctrl_to_btn(int b)
{
    /* SDL uses Xbox positions; handheld labels are Nintendo positions */
    switch (b) {
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return BTN_UP;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return BTN_DOWN;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return BTN_LEFT;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return BTN_RIGHT;
    case SDL_CONTROLLER_BUTTON_B: return confirm_is_south ? BTN_B : BTN_A;   /* east  */
    case SDL_CONTROLLER_BUTTON_A: return confirm_is_south ? BTN_A : BTN_B;   /* south */
    case SDL_CONTROLLER_BUTTON_Y: return confirm_is_south ? BTN_Y : BTN_X;   /* north */
    case SDL_CONTROLLER_BUTTON_X: return confirm_is_south ? BTN_X : BTN_Y;   /* west  */
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return BTN_L1;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return BTN_R1;
    case SDL_CONTROLLER_BUTTON_BACK: return BTN_SELECT;
    case SDL_CONTROLLER_BUTTON_START: return BTN_START;
    case SDL_CONTROLLER_BUTTON_GUIDE: return BTN_MENU;
    default: return -1;
    }
}

static void open_device(int index)
{
    if (SDL_IsGameController(index)) {
        if (!ctrl) {
            ctrl = SDL_GameControllerOpen(index);
            if (ctrl)
                fprintf(stderr, "input: controller '%s'\n", SDL_GameControllerName(ctrl));
        }
    } else if (!rawjoy) {
        rawjoy = SDL_JoystickOpen(index);
        if (rawjoy)
            fprintf(stderr, "input: raw joystick '%s' (%d buttons)\n",
                    SDL_JoystickName(rawjoy), SDL_JoystickNumButtons(rawjoy));
    }
}

void input_update(input_state* st)
{
    SDL_Event ev;
    Uint32 now;
    int i;

    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
        case SDL_QUIT:
            st->quit = 1;
            break;
        case SDL_KEYDOWN:
        case SDL_KEYUP:
            if (!ev.key.repeat) {
                const int b = key_to_btn(ev.key.keysym.sym);
                if (b >= 0) kb[b] = ev.type == SDL_KEYDOWN;
            }
            break;
        case SDL_CONTROLLERDEVICEADDED:
        case SDL_JOYDEVICEADDED:
            open_device(ev.cdevice.which);
            break;
        case SDL_CONTROLLERDEVICEREMOVED:
            if (ctrl && ev.cdevice.which == SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(ctrl))) {
                SDL_GameControllerClose(ctrl);
                ctrl = NULL;
                memset(pad, 0, sizeof(pad));
            }
            break;
        case SDL_JOYDEVICEREMOVED:
            if (rawjoy && ev.jdevice.which == SDL_JoystickInstanceID(rawjoy)) {
                SDL_JoystickClose(rawjoy);
                rawjoy = NULL;
                memset(joy, 0, sizeof(joy));
            }
            break;
        case SDL_CONTROLLERBUTTONDOWN:
        case SDL_CONTROLLERBUTTONUP: {
            const int b = ctrl_to_btn(ev.cbutton.button);
            if (b >= 0) pad[b] = ev.type == SDL_CONTROLLERBUTTONDOWN;
            break;
        }
        case SDL_CONTROLLERAXISMOTION:
            if (ev.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT)
                pad[BTN_L2] = ev.caxis.value > 12000;
            else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT)
                pad[BTN_R2] = ev.caxis.value > 12000;
            else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX) {
                pad[BTN_LEFT] = ev.caxis.value < -20000;
                pad[BTN_RIGHT] = ev.caxis.value > 20000;
            } else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY) {
                pad[BTN_UP] = ev.caxis.value < -20000;
                pad[BTN_DOWN] = ev.caxis.value > 20000;
            }
            break;
        case SDL_JOYBUTTONDOWN:
        case SDL_JOYBUTTONUP:
            if (rawjoy && ev.jbutton.which == SDL_JoystickInstanceID(rawjoy) && ev.jbutton.button < 32) {
                const int b = joy_map[ev.jbutton.button];
                if (b >= 0) joy[b] = ev.type == SDL_JOYBUTTONDOWN;
            }
            break;
        case SDL_JOYHATMOTION:
            if (rawjoy && ev.jhat.which == SDL_JoystickInstanceID(rawjoy)) {
                joy[BTN_UP] = (ev.jhat.value & SDL_HAT_UP) != 0;
                joy[BTN_DOWN] = (ev.jhat.value & SDL_HAT_DOWN) != 0;
                joy[BTN_LEFT] = (ev.jhat.value & SDL_HAT_LEFT) != 0;
                joy[BTN_RIGHT] = (ev.jhat.value & SDL_HAT_RIGHT) != 0;
            }
            break;
        default:
            break;
        }
    }

    now = SDL_GetTicks();
    for (i = 0; i < BTN_COUNT; ++i) {
        const int h = kb[i] || pad[i] || joy[i] || inj[i];
        const int repeatable = (i <= BTN_RIGHT) || i == BTN_VOLUP || i == BTN_VOLDOWN;
        st->held[i] = h;
        st->pressed[i] = 0;
        st->released[i] = 0;
        if (h && !prev[i]) {
            st->pressed[i] = 1;
            repeat_at[i] = now + REPEAT_DELAY;
        } else if (h && repeatable && (Sint32)(now - repeat_at[i]) >= 0) {
            st->pressed[i] = 1;
            repeat_at[i] = now + REPEAT_RATE;
        } else if (!h && prev[i]) {
            st->released[i] = 1;
        }
        prev[i] = h;
    }
}
