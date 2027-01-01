// SPDX-FileCopyrightText: 2027 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The gamepad in the game itself, see duke_pad.h. Built with the game's own
// compiler options (CMakeLists.txt).
//
// The engine has SDL 1.2 joystick code, with its settings in duke3d.cfg. A
// duke3d.cfg that the game wrote has none of them, its run doubles the speed of
// the mouse, and two buttons for one action undo each other. So the buttons set
// the joystick's action bits here, and the sticks add to what the keys do.

#include "duke_pad.h"

#include <stdint.h>
#include <string.h>

#include "duke3d.h"
#include "usb_pad.h"

// At the end of the right stick, for each of the game's 30 looks a second. The
// game turns by two times the first number, of 2048 for a full circle: 230
// degrees a second. And it looks up by half of the second.
#define TURN 22.0f
#define LOOK 18.0f

#define NOTHING (-1)

static const int8_t actions[PAD_BUTTONS] = {
    [PAD_A]     = gamefunc_Jump,
    [PAD_B]     = gamefunc_Crouch,
    [PAD_X]     = gamefunc_Open,
    [PAD_Y]     = gamefunc_Inventory,
    [PAD_BACK]  = gamefunc_Map,
    [PAD_START] = NOTHING,  // always the Esc key
    [PAD_L1]    = gamefunc_Previous_Weapon,
    [PAD_R1]    = gamefunc_Next_Weapon,
    [PAD_L2]    = gamefunc_Quick_Kick,
    [PAD_R2]    = gamefunc_Fire,
    [PAD_L3]    = gamefunc_AutoRun,
    [PAD_R3]    = gamefunc_Center_View,
    [PAD_UP]    = gamefunc_Jetpack,
    [PAD_DOWN]  = gamefunc_MedKit,
    [PAD_LEFT]  = gamefunc_Inventory_Left,
    [PAD_RIGHT] = gamefunc_Inventory_Right,
    [PAD_STICK_UP ... PAD_STICK_RIGHT] = NOTHING,
};

extern uint32 CONTROL_JoyButtonState1, CONTROL_JoyButtonState2;  // control.c

static unsigned looks;

bool duke_pad_in_play(void) {
    const int mode = ps[myconnectindex].gm;
    return (mode & MODE_GAME) != 0 && (mode & ~(MODE_GAME | MODE_SENDTOWHOM)) == 0 && !ud.show_help && ud.recstat != 2;
}

bool duke_pad_in_demo(void) {
    return ud.recstat == 2 && (ps[myconnectindex].gm & (MODE_MENU | MODE_TYPE)) == 0;
}

static int action_of(int button) {
    if (ud.overhead_on && (button == PAD_UP || button == PAD_DOWN)) {
        return button == PAD_UP ? gamefunc_Enlarge_Screen : gamefunc_Shrink_Screen;  // the map's size
    }
    if (button == PAD_A && sprite[ps[myconnectindex].i].extra <= 0) {
        return gamefunc_Open;  // dead: the level starts again
    }
    return actions[button];
}

void duke_pad_action(int button, bool down) {
    static int8_t doing[PAD_BUTTONS];  // what the button did when it went down
    if (down) {
        doing[button] = (int8_t)action_of(button);
    }
    const int action = doing[button];
    if (action == NOTHING) {
        return;
    }
    // The game clears a bit when it has seen it and does not want it again
    // (CONTROL_ClearAction()), so it is set one time for each press.
    uint32*      bits = action < 32 ? &CONTROL_JoyButtonState1 : &CONTROL_JoyButtonState2;
    const uint32 bit  = (uint32)1 << (action & 31);
    *bits             = down ? *bits | bit : *bits & ~bit;
}

unsigned duke_pad_looks(void) {
    return looks;
}

// The part of `value` that fits the game's whole numbers. The rest waits for
// the next time, or a small push would do nothing.
static int whole(float value, float* rest) {
    *rest += value;
    const int n = (int)*rest;
    *rest -= (float)n;
    return n;
}

void duke_pad_move(int walk, int* forward, int* left, int* turn, int* look) {
    static float turn_rest, look_rest;
    float        axes[4];
    looks++;
    if (!usb_pad_sticks(axes)) {
        return;
    }
    *forward -= (int)(axes[1] * (float)walk);
    *left    -= (int)(axes[0] * (float)walk);

    // Slow near the middle, to aim
    const float x = axes[2], y = ud.mouseflip ? -axes[3] : axes[3];
    *turn += whole(x * (0.3f + 0.7f * x * x) * TURN, &turn_rest);
    *look -= 2 * whole(y * (0.3f + 0.7f * y * y) * LOOK / 2, &look_rest);
    // The game looks up and down freely only with "mouse aiming" on.
    loc.bits |= 1 << 23;
}

static char* named;
static char  old_name[sizeof(ud.savegame[0])];

void duke_pad_save_name(char* name) {
    named = NULL;
    if (sdl12_events_by_pad()) {
        named = name;
        strcpy(old_name, name);
        strncpy(name, level_names[ud.volume_number * 11 + ud.level_number], 19);  // what fits in the menu
        name[19] = 0;
    }
}

void duke_pad_save_name_undo(void) {
    if (named != NULL) {
        strcpy(named, old_name);
        named = NULL;
    }
}
