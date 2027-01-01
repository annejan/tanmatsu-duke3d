// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// What the SDL 1.2 shim files (sdl12_*.c) share with each other and with the
// rest of the port.

#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// Size of the video mode the game set, or 320x200 before it set one.
void sdl12_video_size(int* w, int* h);

/// Called when the game looks for input. Puts a palette change on the panel
/// when the game did not draw a frame after it.
void sdl12_video_idle(void);

/// Show or hide the frame rate in the corner of the picture.
void sdl12_video_toggle_fps(void);

/// How many frames the game has shown.
unsigned sdl12_video_frame_number(void);

#ifndef DUKE_RELEASE
/// The picture that the game showed last, RGB565, or NULL. The game goes on
/// drawing: copy it at once.
const uint16_t* sdl12_video_last_picture(int* w, int* h);

/// Press or release a key (a PC scancode), or the power button, as if it came
/// from the keyboard. For a run by script (autorun.h).
void sdl12_events_script_key(uint32_t code, bool pressed);
void sdl12_events_script_power(void);
#endif

/// Stop taking the badge's input events, so that somebody else can read
/// them (the error screen).
void sdl12_events_stop(void);

/// Start the sound task, if it does not run yet. The music needs it also
/// when the game has its sound effects off. False when it could not start.
bool sdl12_audio_start(void);

/// Called when the power button is pressed: let the game save its settings
/// and stop (port/duke_engine_tanmatsu.c).
void duke_tanmatsu_leave(void);

/// Return to the launcher at once. Does not return.
void duke_tanmatsu_quit(void);

/// True when the game shows a menu: `menu` then gets its number (706 is the
/// video set-up, Game/src/menues.c) and `row` the line the cursor is on.
bool duke_tanmatsu_menu(int* menu, int* row);

#ifdef __cplusplus
}
#endif
