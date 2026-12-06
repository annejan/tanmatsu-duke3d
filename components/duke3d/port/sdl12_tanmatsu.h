// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// What the SDL 1.2 shim files (sdl12_*.c) share with each other and with the
// rest of the port.

#pragma once

#include <stdbool.h>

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

/// Stop taking the badge's input events, so that somebody else can read
/// them (the error screen).
void sdl12_events_stop(void);

/// Called when the power button is pressed: leave the game.
void duke_tanmatsu_quit(void);

#ifdef __cplusplus
}
#endif
