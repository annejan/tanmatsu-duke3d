// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// SDL 1.2 events for the Build engine (Engine/src/display.c), made from the
// badge's keyboard.
//
// The BSP reports PC set 1 scancodes; they become SDL 1.2 key events, which
// the engine turns back into PC scancodes for the game. The three space bar
// keys:
//   left space    left Ctrl: fire
//   middle space  space: open doors, use switches
//   right space   left Alt: strafe (the arrow keys then step sideways)
// All three can be bound to something else in the game's keyboard setup.
//
// The badge has six function keys and the game uses twelve: with Fn held,
// F1 to F6 are F7 to F12. The badge has no Page Up, Page Down, Home and End
// either, which look and aim up and down: with Fn held, they are the up,
// down, left and right arrow keys. Other keys the game uses and the badge
// does not have, with Fn held: Backspace is Delete, Tab is Insert, Enter is
// keypad 5 (centre view), P is Pause, C is Caps Lock (auto run) and H is
// Scroll Lock (holster weapon). Fn with F shows the frame rate. The volume
// keys change the speaker volume; the power button leaves the game.
//
// A USB mouse in the USB-A port (port/usb_mouse.c) gives SDL mouse events.
// The engine only wants the distance moved, and the buttons.
//
// A USB gamepad (port/usb_pad.c) is keys here while the game shows a menu, a
// film or a question. In play its buttons are actions of the game
// (port/duke_pad.c).

#include <SDL.h>

#include <string.h>

#include "audio.h"
#include "bsp/input.h"
#include "duke_pad.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "sdl12_tanmatsu.h"
#include "usb_mouse.h"
#include "usb_pad.h"

#ifndef DUKE_RELEASE
static char const TAG[] = "sdl-events";
#endif

typedef struct {
    uint16_t pc;
    uint16_t sym;
} scancode_map_t;

// PC set 1 (BSP) to SDL 1.2 key symbol.
static const scancode_map_t scancode_map[] = {
    {BSP_INPUT_SCANCODE_ESC, SDLK_ESCAPE},
    {BSP_INPUT_SCANCODE_1, SDLK_1},
    {BSP_INPUT_SCANCODE_2, SDLK_2},
    {BSP_INPUT_SCANCODE_3, SDLK_3},
    {BSP_INPUT_SCANCODE_4, SDLK_4},
    {BSP_INPUT_SCANCODE_5, SDLK_5},
    {BSP_INPUT_SCANCODE_6, SDLK_6},
    {BSP_INPUT_SCANCODE_7, SDLK_7},
    {BSP_INPUT_SCANCODE_8, SDLK_8},
    {BSP_INPUT_SCANCODE_9, SDLK_9},
    {BSP_INPUT_SCANCODE_0, SDLK_0},
    {BSP_INPUT_SCANCODE_MINUS, SDLK_MINUS},
    {BSP_INPUT_SCANCODE_EQUAL, SDLK_EQUALS},
    {BSP_INPUT_SCANCODE_BACKSPACE, SDLK_BACKSPACE},
    {BSP_INPUT_SCANCODE_TAB, SDLK_TAB},
    {BSP_INPUT_SCANCODE_Q, SDLK_q},
    {BSP_INPUT_SCANCODE_W, SDLK_w},
    {BSP_INPUT_SCANCODE_E, SDLK_e},
    {BSP_INPUT_SCANCODE_R, SDLK_r},
    {BSP_INPUT_SCANCODE_T, SDLK_t},
    {BSP_INPUT_SCANCODE_Y, SDLK_y},
    {BSP_INPUT_SCANCODE_U, SDLK_u},
    {BSP_INPUT_SCANCODE_I, SDLK_i},
    {BSP_INPUT_SCANCODE_O, SDLK_o},
    {BSP_INPUT_SCANCODE_P, SDLK_p},
    {BSP_INPUT_SCANCODE_LEFTBRACE, SDLK_LEFTBRACKET},
    {BSP_INPUT_SCANCODE_RIGHTBRACE, SDLK_RIGHTBRACKET},
    {BSP_INPUT_SCANCODE_ENTER, SDLK_RETURN},
    {BSP_INPUT_SCANCODE_LEFTCTRL, SDLK_LCTRL},
    {BSP_INPUT_SCANCODE_A, SDLK_a},
    {BSP_INPUT_SCANCODE_S, SDLK_s},
    {BSP_INPUT_SCANCODE_D, SDLK_d},
    {BSP_INPUT_SCANCODE_F, SDLK_f},
    {BSP_INPUT_SCANCODE_G, SDLK_g},
    {BSP_INPUT_SCANCODE_H, SDLK_h},
    {BSP_INPUT_SCANCODE_J, SDLK_j},
    {BSP_INPUT_SCANCODE_K, SDLK_k},
    {BSP_INPUT_SCANCODE_L, SDLK_l},
    {BSP_INPUT_SCANCODE_SEMICOLON, SDLK_SEMICOLON},
    {BSP_INPUT_SCANCODE_APOSTROPHE, SDLK_QUOTE},
    {BSP_INPUT_SCANCODE_GRAVE, SDLK_BACKQUOTE},
    {BSP_INPUT_SCANCODE_LEFTSHIFT, SDLK_LSHIFT},
    {BSP_INPUT_SCANCODE_BACKSLASH, SDLK_BACKSLASH},
    {BSP_INPUT_SCANCODE_Z, SDLK_z},
    {BSP_INPUT_SCANCODE_X, SDLK_x},
    {BSP_INPUT_SCANCODE_C, SDLK_c},
    {BSP_INPUT_SCANCODE_V, SDLK_v},
    {BSP_INPUT_SCANCODE_B, SDLK_b},
    {BSP_INPUT_SCANCODE_N, SDLK_n},
    {BSP_INPUT_SCANCODE_M, SDLK_m},
    {BSP_INPUT_SCANCODE_COMMA, SDLK_COMMA},
    {BSP_INPUT_SCANCODE_DOT, SDLK_PERIOD},
    {BSP_INPUT_SCANCODE_SLASH, SDLK_SLASH},
    {BSP_INPUT_SCANCODE_RIGHTSHIFT, SDLK_RSHIFT},
    {BSP_INPUT_SCANCODE_KPASTERISK, SDLK_KP_MULTIPLY},
    {BSP_INPUT_SCANCODE_LEFTALT, SDLK_LALT},
    {BSP_INPUT_SCANCODE_CAPSLOCK, SDLK_CAPSLOCK},
    {BSP_INPUT_SCANCODE_F1, SDLK_F1},
    {BSP_INPUT_SCANCODE_F2, SDLK_F2},
    {BSP_INPUT_SCANCODE_F3, SDLK_F3},
    {BSP_INPUT_SCANCODE_F4, SDLK_F4},
    {BSP_INPUT_SCANCODE_F5, SDLK_F5},
    {BSP_INPUT_SCANCODE_F6, SDLK_F6},
    {BSP_INPUT_SCANCODE_F7, SDLK_F7},
    {BSP_INPUT_SCANCODE_F8, SDLK_F8},
    {BSP_INPUT_SCANCODE_F9, SDLK_F9},
    {BSP_INPUT_SCANCODE_F10, SDLK_F10},
    {BSP_INPUT_SCANCODE_NUMLOCK, SDLK_NUMLOCK},
    {BSP_INPUT_SCANCODE_SCROLLLOCK, SDLK_SCROLLOCK},
    {BSP_INPUT_SCANCODE_KP7, SDLK_KP7},
    {BSP_INPUT_SCANCODE_KP8, SDLK_KP8},
    {BSP_INPUT_SCANCODE_KP9, SDLK_KP9},
    {BSP_INPUT_SCANCODE_KPMINUS, SDLK_KP_MINUS},
    {BSP_INPUT_SCANCODE_KP4, SDLK_KP4},
    {BSP_INPUT_SCANCODE_KP5, SDLK_KP5},
    {BSP_INPUT_SCANCODE_KP6, SDLK_KP6},
    {BSP_INPUT_SCANCODE_KPPLUS, SDLK_KP_PLUS},
    {BSP_INPUT_SCANCODE_KP1, SDLK_KP1},
    {BSP_INPUT_SCANCODE_KP2, SDLK_KP2},
    {BSP_INPUT_SCANCODE_KP3, SDLK_KP3},
    {BSP_INPUT_SCANCODE_KP0, SDLK_KP0},
    {BSP_INPUT_SCANCODE_KPDOT, SDLK_KP_PERIOD},
    {BSP_INPUT_SCANCODE_F11, SDLK_F11},
    {BSP_INPUT_SCANCODE_F12, SDLK_F12},
    {BSP_INPUT_SCANCODE_ESCAPED_KPENTER, SDLK_KP_ENTER},
    {BSP_INPUT_SCANCODE_ESCAPED_RCTRL, SDLK_RCTRL},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_KPSLASH, SDLK_KP_DIVIDE},
    {BSP_INPUT_SCANCODE_ESCAPED_RALT, SDLK_RALT},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_HOME, SDLK_HOME},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_UP, SDLK_UP},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_PGUP, SDLK_PAGEUP},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_LEFT, SDLK_LEFT},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_RIGHT, SDLK_RIGHT},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_END, SDLK_END},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_DOWN, SDLK_DOWN},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_PGDN, SDLK_PAGEDOWN},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_INSERT, SDLK_INSERT},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_DEL, SDLK_DELETE},
};

static SDLKey to_sym(uint32_t pc)
{
    for (size_t i = 0; i < sizeof(scancode_map) / sizeof(scancode_map[0]); i++) {
        if (scancode_map[i].pc == pc) {
            return (SDLKey)scancode_map[i].sym;
        }
    }
    return SDLK_UNKNOWN;
}

// Event queue

#define QUEUE_SIZE 128
static SDL_Event queue[QUEUE_SIZE];
static int queue_head, queue_count;

static void push(const SDL_Event* ev)
{
    if (queue_count == QUEUE_SIZE) {
        return;
    }
    queue[(queue_head + queue_count) % QUEUE_SIZE] = *ev;
    queue_count++;
}

int SDL_PushEvent(SDL_Event* event)
{
    if (event == NULL) {
        return -1;
    }
    push(event);
    return 0;
}

// Keyboard state

static Uint8 key_state[SDLK_LAST];
static SDLMod mod_state;
static bool unicode_enabled;

static SDLMod mod_of(SDLKey sym)
{
    switch (sym) {
        case SDLK_LSHIFT: return KMOD_LSHIFT;
        case SDLK_RSHIFT: return KMOD_RSHIFT;
        case SDLK_LCTRL: return KMOD_LCTRL;
        case SDLK_RCTRL: return KMOD_RCTRL;
        case SDLK_LALT: return KMOD_LALT;
        case SDLK_RALT: return KMOD_RALT;
        default: return KMOD_NONE;
    }
}

// The character of a key on a US layout.
static Uint16 unicode_of(SDLKey sym)
{
    const bool shift = (mod_state & KMOD_SHIFT) != 0;
    if (sym >= SDLK_a && sym <= SDLK_z) {
        const bool upper = shift != ((mod_state & KMOD_CAPS) != 0);
        return upper ? (Uint16)(sym - SDLK_a + 'A') : (Uint16)sym;
    }
    if (sym == SDLK_RETURN || sym == SDLK_BACKSPACE || sym == SDLK_TAB || sym == SDLK_ESCAPE) {
        return (Uint16)sym;
    }
    if (sym >= 128) {
        return 0;
    }
    if (!shift) {
        return (Uint16)sym;
    }
    static const char unshifted[] = "1234567890-=[]\\;',./`";
    static const char shifted[] = "!@#$%^&*()_+{}|:\"<>?~";
    const char* p = strchr(unshifted, (int)sym);
    return (p != NULL && *p != '\0') ? (Uint16)shifted[p - unshifted] : (Uint16)sym;
}

// The modifiers a key event carries. Fire is Ctrl and strafe is Alt, and the
// engine has desktop shortcuts on them: Ctrl-M lets the mouse go and
// Alt-Enter changes to a window (Engine/src/display.c). With M for the
// medkit and Enter for the inventory, both happen in play. So key events do
// not say that Ctrl or Alt is down. SDL_GetModState() still does.
static SDLMod event_mod(void)
{
    return (SDLMod)(mod_state & ~(KMOD_CTRL | KMOD_ALT));
}

// Key repeat, as SDL_EnableKeyRepeat() asks for.
static int repeat_delay_ms, repeat_interval_ms;
static SDLKey repeat_sym = SDLK_UNKNOWN;
static int64_t repeat_next_us;

static bool fn_held;  // the badge's Fn key is down

static void push_key(SDLKey sym, bool pressed)
{
    if (sym == SDLK_UNKNOWN) {
        return;
    }
    const SDLMod mod = mod_of(sym);
    if (mod != KMOD_NONE) {
        mod_state = (SDLMod)(pressed ? (mod_state | mod) : (mod_state & ~mod));
    }
    if (sym == SDLK_CAPSLOCK && pressed) {
        mod_state = (SDLMod)(mod_state ^ KMOD_CAPS);
    }
    key_state[sym] = pressed ? SDL_PRESSED : SDL_RELEASED;
#ifndef DUKE_RELEASE
    int menu, row;
    if (duke_tanmatsu_menu(&menu, &row)) {
        // Few keys, and what a menu did with one is otherwise not in the log.
        ESP_LOGI(TAG, "Key %d %s in menu %d, row %d%s", (int)sym, pressed ? "down" : "up", menu, row,
                 fn_held ? ", Fn held" : "");
    }
#endif

    SDL_Event ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = pressed ? SDL_KEYDOWN : SDL_KEYUP;
    ev.key.state = pressed ? SDL_PRESSED : SDL_RELEASED;
    ev.key.keysym.sym = sym;
    ev.key.keysym.mod = event_mod();
    if (pressed && unicode_enabled) {
        ev.key.keysym.unicode = unicode_of(sym);
    }
    push(&ev);

    if (pressed && mod == KMOD_NONE && repeat_delay_ms > 0) {
        repeat_sym = sym;
        repeat_next_us = esp_timer_get_time() + (int64_t)repeat_delay_ms * 1000;
    } else if (!pressed && sym == repeat_sym) {
        repeat_sym = SDLK_UNKNOWN;
    }
}

static void repeat_keys(void)
{
    if (repeat_sym == SDLK_UNKNOWN || repeat_interval_ms <= 0) {
        return;
    }
    const int64_t now = esp_timer_get_time();
    if (now < repeat_next_us) {
        return;
    }
    repeat_next_us = now + (int64_t)repeat_interval_ms * 1000;
    SDL_Event ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = SDL_KEYDOWN;
    ev.key.state = SDL_PRESSED;
    ev.key.keysym.sym = repeat_sym;
    ev.key.keysym.mod = event_mod();
    if (unicode_enabled) {
        ev.key.keysym.unicode = unicode_of(repeat_sym);
    }
    push(&ev);
}

int SDL_EnableKeyRepeat(int delay, int interval)
{
    repeat_delay_ms = delay;
    repeat_interval_ms = interval;
    if (delay == 0) {
        repeat_sym = SDLK_UNKNOWN;
    }
    return 0;
}

int SDL_EnableUNICODE(int enable)
{
    const int previous = unicode_enabled;
    if (enable >= 0) {
        unicode_enabled = enable != 0;
    }
    return previous;
}

Uint8* SDL_GetKeyState(int* numkeys)
{
    if (numkeys != NULL) {
        *numkeys = SDLK_LAST;
    }
    return key_state;
}

SDLMod SDL_GetModState(void)
{
    return mod_state;
}

void SDL_SetModState(SDLMod modstate)
{
    mod_state = modstate;
}

// Mouse

static int   cursor_visible = SDL_ENABLE;
static Uint8 mouse_buttons;  // SDL_BUTTON() bits of the buttons that are down
static int   mouse_dx, mouse_dy;  // moved since SDL_GetRelativeMouseState()

Uint8 SDL_GetMouseState(int* x, int* y)
{
    if (x != NULL) *x = 0;
    if (y != NULL) *y = 0;
    return mouse_buttons;
}

Uint8 SDL_GetRelativeMouseState(int* x, int* y)
{
    if (x != NULL) *x = mouse_dx;
    if (y != NULL) *y = mouse_dy;
    mouse_dx = mouse_dy = 0;
    return mouse_buttons;
}

static void push_mouse_button(Uint8 button, bool pressed)
{
#ifndef DUKE_RELEASE
    int menu, row;
    if (duke_tanmatsu_menu(&menu, &row)) {
        ESP_LOGI(TAG, "Mouse button %d %s in menu %d, row %d", (int)button, pressed ? "down" : "up", menu, row);
    }
#endif
    SDL_Event ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = pressed ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
    ev.button.button = button;
    ev.button.state = pressed ? SDL_PRESSED : SDL_RELEASED;
    push(&ev);
}

// Tell the game that a mouse button (0 left, 1 right, 2 middle) is down or
// up, when that is news to it. The engine turns a button off by flipping
// its bit (sdl_mouse_button_filter() in Engine/src/display.c), so it must
// not get the same event two times.
static void mouse_button(int b, bool pressed)
{
    static const Uint8 sdl_button[3] = {SDL_BUTTON_LEFT, SDL_BUTTON_RIGHT, SDL_BUTTON_MIDDLE};
    if (((mouse_buttons & SDL_BUTTON(sdl_button[b])) != 0) == pressed) {
        return;
    }
    mouse_buttons = (Uint8)(pressed ? (mouse_buttons | SDL_BUTTON(sdl_button[b]))
                                    : (mouse_buttons & ~SDL_BUTTON(sdl_button[b])));
    push_mouse_button(sdl_button[b], pressed);
}

static void poll_mouse(void)
{
    static uint8_t before;  // the buttons at the last report: bit 0 left, bit 1 right, bit 2 middle
    // A click that began and ended between two frames. The game looks at
    // the buttons one time in a frame, and events that undo each other
    // before that are no click to it. So it gets the first half at once,
    // and the second half two frames later.
    static uint8_t  owed;
    static unsigned owed_frame;
    if (owed != 0 && sdl12_video_frame_number() - owed_frame >= 2) {
        for (int b = 0; b < 3; b++) {
            if (owed & (1 << b)) {
                mouse_button(b, (before >> b) & 1);
            }
        }
        owed = 0;
    }

    int dx, dy, wheel;
    uint8_t now, changed;
    if (!usb_mouse_poll(&dx, &dy, &wheel, &now, &changed)) {
        return;
    }
    if (dx != 0 || dy != 0) {
        mouse_dx += dx;
        mouse_dy += dy;
        SDL_Event ev;
        memset(&ev, 0, sizeof(ev));
        ev.type = SDL_MOUSEMOTION;
        ev.motion.state = mouse_buttons;
        ev.motion.xrel = (Sint16)dx;
        ev.motion.yrel = (Sint16)dy;
        push(&ev);
    }
    for (int b = 0; b < 3; b++) {
        const bool pressed = (now >> b) & 1;
        if ((now ^ before) & (1 << b)) {
            mouse_button(b, pressed);
        } else if ((changed & (1 << b)) && !(owed & (1 << b))) {
            mouse_button(b, !pressed);
            owed       |= (uint8_t)(1 << b);
            owed_frame  = sdl12_video_frame_number();
        }
    }
    before = now;
    // One step of the wheel is a press and a release of button 4 (up) or 5.
    for (; wheel > 0; wheel--) {
        push_mouse_button(SDL_BUTTON_WHEELUP, true);
        push_mouse_button(SDL_BUTTON_WHEELUP, false);
    }
    for (; wheel < 0; wheel++) {
        push_mouse_button(SDL_BUTTON_WHEELDOWN, true);
        push_mouse_button(SDL_BUTTON_WHEELDOWN, false);
    }
}

// Gamepad

static bool by_pad;  // the last key came from the gamepad

bool sdl12_events_by_pad(void)
{
    return by_pad;
}

// What a button is as a key. The demo only listens to Esc, which opens the
// menu: there A does that too. Start is Esc everywhere.
static SDLKey pad_key(int button)
{
    switch (button) {
        case PAD_A: return duke_pad_in_demo() ? SDLK_ESCAPE : SDLK_RETURN;
        case PAD_B:
        case PAD_BACK:
        case PAD_START: return SDLK_ESCAPE;
        case PAD_X: return SDLK_BACKSPACE;
        case PAD_Y: return SDLK_DELETE;
        case PAD_UP:
        case PAD_STICK_UP: return SDLK_UP;
        case PAD_DOWN:
        case PAD_STICK_DOWN: return SDLK_DOWN;
        case PAD_LEFT:
        case PAD_STICK_LEFT: return SDLK_LEFT;
        case PAD_RIGHT:
        case PAD_STICK_RIGHT: return SDLK_RIGHT;
        default: return SDLK_UNKNOWN;
    }
}

// What each button became when it went down: it stays that until it is let go.
// A menu that opens lets go of the actions, and the button then does nothing
// until it is pressed again.
static enum { PAD_FREE, PAD_KEY, PAD_ACTION, PAD_SPENT } pad_as[PAD_BUTTONS];

static void pad_change(int i, bool down, bool play)
{
    static SDLKey key[PAD_BUTTONS];
    if (!down) {
        if (pad_as[i] == PAD_KEY) {
            push_key(key[i], false);
        } else if (pad_as[i] == PAD_ACTION) {
            duke_pad_action(i, false);
        }
        pad_as[i] = PAD_FREE;
    } else if (play && i != PAD_START) {
        pad_as[i] = PAD_ACTION;
        duke_pad_action(i, true);
    } else {
        pad_as[i] = PAD_KEY;
        key[i]    = pad_key(i);
        push_key(key[i], true);
        by_pad = true;
        if (repeat_sym == key[i]) {
            repeat_sym = SDLK_UNKNOWN;  // the menus repeat the arrows themselves
        }
    }
}

static void poll_pad(void)
{
    static bool     was_play;
    static unsigned unseen;  // changed, and the game did not look yet
    static unsigned frame, looks;
    static int64_t  changed;

    const bool play = duke_pad_in_play();
    if (play != was_play) {
        was_play = play;
        for (int i = 0; i < PAD_BUTTONS; i++) {
            if (pad_as[i] == PAD_ACTION) {
                duke_pad_action(i, false);
                pad_as[i] = PAD_SPENT;
            }
        }
    }

    // The game looks at its keys once a frame, and in play 30 times a second. In
    // a menu each change waits until the game has seen the one before: three
    // times down and then A is just that. In play only the same button waits,
    // and everything after Start, which opens the menu. Some screens show no
    // frames.
    if ((sdl12_video_frame_number() - frame >= 2 && (!play || duke_pad_looks() != looks)) ||
        esp_timer_get_time() - changed > 250000) {
        unseen = 0;
    }
    int  i;
    bool down;
    while (usb_pad_change(&i, &down)) {
        if (unseen & (!play || (unseen & 1u << PAD_START) ? ~0u : 1u << i)) {
            break;
        }
        pad_change(i, down, play);
        usb_pad_change_done();
        if (play && i >= PAD_STICK_UP) {
            continue;  // no button for the game: see duke_pad_move()
        }
        unseen |= 1u << i;
        frame   = sdl12_video_frame_number();
        looks   = duke_pad_looks();
        changed = esp_timer_get_time();
    }
    unsigned held = 0;
    for (i = 0; i < PAD_BUTTONS; i++) {
        held |= (unsigned)(pad_as[i] != PAD_FREE) << i;
    }
    held = usb_pad_lost(held);
    for (i = 0; i < PAD_BUTTONS; i++) {
        if (held >> i & 1) {
            pad_change(i, false, play);
        }
    }
}

int SDL_ShowCursor(int toggle)
{
    if (toggle == SDL_ENABLE || toggle == SDL_DISABLE) {
        cursor_visible = toggle;
    }
    return cursor_visible;
}

// Badge input


// Keys that are another key with Fn held. `sent` is what the key sent when
// it went down, so that it releases the same key whatever Fn does in the
// meantime.
static struct {
    uint32_t pc;
    SDLKey   plain;
    SDLKey   with_fn;
    SDLKey   sent;
} fn_keys[] = {
    {BSP_INPUT_SCANCODE_F1, SDLK_F1, SDLK_F7, SDLK_UNKNOWN},
    {BSP_INPUT_SCANCODE_F2, SDLK_F2, SDLK_F8, SDLK_UNKNOWN},
    {BSP_INPUT_SCANCODE_F3, SDLK_F3, SDLK_F9, SDLK_UNKNOWN},
    {BSP_INPUT_SCANCODE_F4, SDLK_F4, SDLK_F10, SDLK_UNKNOWN},
    {BSP_INPUT_SCANCODE_F5, SDLK_F5, SDLK_F11, SDLK_UNKNOWN},
    {BSP_INPUT_SCANCODE_F6, SDLK_F6, SDLK_F12, SDLK_UNKNOWN},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_UP, SDLK_UP, SDLK_PAGEUP, SDLK_UNKNOWN},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_DOWN, SDLK_DOWN, SDLK_PAGEDOWN, SDLK_UNKNOWN},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_LEFT, SDLK_LEFT, SDLK_HOME, SDLK_UNKNOWN},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_RIGHT, SDLK_RIGHT, SDLK_END, SDLK_UNKNOWN},
    {BSP_INPUT_SCANCODE_BACKSPACE, SDLK_BACKSPACE, SDLK_DELETE, SDLK_UNKNOWN},
    {BSP_INPUT_SCANCODE_TAB, SDLK_TAB, SDLK_INSERT, SDLK_UNKNOWN},
    {BSP_INPUT_SCANCODE_ENTER, SDLK_RETURN, SDLK_KP5, SDLK_UNKNOWN},
    {BSP_INPUT_SCANCODE_P, SDLK_p, SDLK_PAUSE, SDLK_UNKNOWN},
    {BSP_INPUT_SCANCODE_C, SDLK_c, SDLK_CAPSLOCK, SDLK_UNKNOWN},
    {BSP_INPUT_SCANCODE_H, SDLK_h, SDLK_SCROLLOCK, SDLK_UNKNOWN},
};

static void handle_scancode(uint32_t code)
{
    const bool release = (code & BSP_INPUT_SCANCODE_RELEASE_MODIFIER) != 0;
    by_pad = false;
    code &= ~(uint32_t)BSP_INPUT_SCANCODE_RELEASE_MODIFIER;
    if (code == BSP_INPUT_SCANCODE_SPACE) {
        // The badge's three space keys, and the space bar of a USB keyboard
        // (components/badge_hid), also come as navigation events: those are
        // the ones that count.
        return;
    }
    if (code == BSP_INPUT_SCANCODE_FN) {
        fn_held = !release;
        return;
    }
    for (size_t i = 0; i < sizeof(fn_keys) / sizeof(fn_keys[0]); i++) {
        if (fn_keys[i].pc == code) {
            if (!release) {
                fn_keys[i].sent = fn_held ? fn_keys[i].with_fn : fn_keys[i].plain;
            }
            push_key(fn_keys[i].sent, !release);
            return;
        }
    }
    if (code == BSP_INPUT_SCANCODE_F) {
        // Fn with F shows the frame rate. An F that went down as a key also
        // goes up as a key, whatever Fn does in the meantime.
        static bool f_is_key;
        if (!release) {
            f_is_key = !fn_held;
            if (fn_held) {
                sdl12_video_toggle_fps();
            }
        }
        if (!f_is_key) {
            return;
        }
    }
    push_key(to_sym(code), !release);
}

static void handle_navigation(const bsp_input_event_args_navigation_t* nav)
{
    by_pad = false;
    switch (nav->key) {
        case BSP_INPUT_NAVIGATION_KEY_SPACE_L:
            push_key(SDLK_LCTRL, nav->state);
            break;
        case BSP_INPUT_NAVIGATION_KEY_SPACE_M:
            push_key(SDLK_SPACE, nav->state);
            break;
        case BSP_INPUT_NAVIGATION_KEY_SPACE_R:
            push_key(SDLK_LALT, nav->state);
            break;
        case BSP_INPUT_NAVIGATION_KEY_VOLUME_UP:
        case BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN:
            if (nav->state) {
                audio_set_volume(audio_get_volume() + (nav->key == BSP_INPUT_NAVIGATION_KEY_VOLUME_UP ? 5 : -5));
            }
            break;
        default:
            break;  // everything else also arrives as a scancode
    }
}

// The BSP's input queue has 32 places, and what does not fit is lost. The
// game only looks for input once a frame, and not at all while it loads a
// level. One key is three or four events, and a USB mouse sends one for
// every report while a button is down. A lost key release is a key that
// stays down. So a task takes the events from the BSP at once, and keeps
// the ones the game wants in a queue with more room. It also looks at the
// gamepad, every 10 ms.
static QueueHandle_t bsp_queue, game_queue;
static TaskHandle_t  drain_handle;

static void drain_task(void* arg)
{
    (void)arg;
    bsp_input_event_t event;
    for (;;) {
        const bool received = xQueueReceive(bsp_queue, &event, pdMS_TO_TICKS(10)) == pdTRUE;
        usb_pad_sample();
        if (!received) {
            continue;
        }
        bool wanted = false;
        switch (event.type) {
            case INPUT_EVENT_TYPE_SCANCODE:
                wanted = true;
                break;
            case INPUT_EVENT_TYPE_ACTION:
                wanted = true;
                // The game leaves at the first press of the power button,
                // when it next looks for input. A second press is for a
                // game that does not: leave without it.
                if (event.args_action.type == BSP_INPUT_ACTION_TYPE_POWER_BUTTON && event.args_action.state) {
                    static int presses;
                    if (++presses > 1) {
                        duke_tanmatsu_quit();
                    }
                }
                break;
            case INPUT_EVENT_TYPE_NAVIGATION:
                switch (event.args_navigation.key) {
                    case BSP_INPUT_NAVIGATION_KEY_SPACE_L:
                    case BSP_INPUT_NAVIGATION_KEY_SPACE_M:
                    case BSP_INPUT_NAVIGATION_KEY_SPACE_R:
                    case BSP_INPUT_NAVIGATION_KEY_VOLUME_UP:
                    case BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN:
                        wanted = true;
                        break;
                    default:
                        break;  // everything else also arrives as a scancode
                }
                break;
            default:
                break;
        }
        if (wanted) {
            xQueueSend(game_queue, &event, 0);
        }
    }
}

static void start_drain(void)
{
    if (bsp_input_get_queue(&bsp_queue) != ESP_OK || bsp_queue == NULL) {
        return;
    }
    game_queue = xQueueCreate(256, sizeof(bsp_input_event_t));
    if (game_queue == NULL) {
        game_queue = bsp_queue;  // no memory: read the BSP's queue, as before
        return;
    }
    // Above the USB host's tasks, below the picture and the sound
    if (xTaskCreatePinnedToCore(drain_task, "duke-input", 3072, NULL, 6, &drain_handle, 1) != pdPASS) {
        vQueueDelete(game_queue);
        game_queue = bsp_queue;
    }
}

#ifndef DUKE_RELEASE
void sdl12_events_script_key(uint32_t code, bool pressed)
{
    bsp_input_event_t event = {0};
    if (code == BSP_INPUT_SCANCODE_SPACE) {
        event.type                  = INPUT_EVENT_TYPE_NAVIGATION;
        event.args_navigation.key   = BSP_INPUT_NAVIGATION_KEY_SPACE_M;
        event.args_navigation.state = pressed;
    } else {
        event.type                   = INPUT_EVENT_TYPE_SCANCODE;
        event.args_scancode.scancode = code | (pressed ? 0 : BSP_INPUT_SCANCODE_RELEASE_MODIFIER);
    }
    if (game_queue != NULL) {
        xQueueSend(game_queue, &event, 0);
    }
}

void sdl12_events_script_power(void)
{
    bsp_input_event_t event = {0};
    event.type              = INPUT_EVENT_TYPE_ACTION;
    event.args_action.type  = BSP_INPUT_ACTION_TYPE_POWER_BUTTON;
    event.args_action.state = true;
    if (game_queue != NULL) {
        xQueueSend(game_queue, &event, 0);
    }
}
#endif

void sdl12_events_stop(void)
{
    if (drain_handle != NULL) {
        vTaskDelete(drain_handle);
        drain_handle = NULL;
    }
}

void SDL_PumpEvents(void)
{
    if (game_queue == NULL) {
        start_drain();
    }
    QueueHandle_t     input_queue = game_queue;
    bsp_input_event_t event;
    while (input_queue != NULL && queue_count < QUEUE_SIZE - 4 && xQueueReceive(input_queue, &event, 0) == pdTRUE) {
        switch (event.type) {
            case INPUT_EVENT_TYPE_SCANCODE:
                handle_scancode(event.args_scancode.scancode);
                break;
            case INPUT_EVENT_TYPE_NAVIGATION:
                handle_navigation(&event.args_navigation);
                break;
            case INPUT_EVENT_TYPE_ACTION:
                if (event.args_action.type == BSP_INPUT_ACTION_TYPE_POWER_BUTTON && event.args_action.state) {
                    duke_tanmatsu_leave();
                }
                break;
            default:
                break;
        }
    }
    if (queue_count < QUEUE_SIZE - 16) {
        poll_mouse();
        poll_pad();
    }
    repeat_keys();
    sdl12_video_idle();
}

int SDL_PeepEvents(SDL_Event* events, int numevents, SDL_eventaction action, Uint32 mask)
{
    int found = 0;
    if (action == SDL_ADDEVENT) {
        for (int i = 0; i < numevents; i++) {
            push(&events[i]);
        }
        return numevents;
    }
    SDL_Event kept[QUEUE_SIZE];
    int n_kept = 0;
    for (int i = 0; i < queue_count; i++) {
        SDL_Event* ev = &queue[(queue_head + i) % QUEUE_SIZE];
        const bool match = (SDL_EVENTMASK(ev->type) & mask) != 0 && found < numevents;
        if (match) {
            if (events != NULL) {
                events[found] = *ev;
            }
            found++;
        }
        if (!match || action == SDL_PEEKEVENT) {
            kept[n_kept++] = *ev;
        }
    }
    if (action == SDL_GETEVENT) {
        memcpy(queue, kept, n_kept * sizeof(SDL_Event));
        queue_head = 0;
        queue_count = n_kept;
    }
    return found;
}

int SDL_PollEvent(SDL_Event* event)
{
    SDL_PumpEvents();
    return SDL_PeepEvents(event, 1, event ? SDL_GETEVENT : SDL_PEEKEVENT, SDL_ALLEVENTS);
}
