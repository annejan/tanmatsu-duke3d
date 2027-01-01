// SPDX-FileCopyrightText: 2027 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The debug build plays the game by a script, with nobody at the badge.
//
// The script is keys.txt in the game's folder on the card; the app gives it
// the name keys-done.txt when it starts, so a crash does not start the same
// run again. A line has a time in seconds after the first picture, and one of:
//
//   <key> [ms]   a key of the keyboard, as a PC scancode in hex (1c is Enter),
//                down for 100 or so many milliseconds
//   shot         the picture, in test-save/keys_<seconds>.raw (RGB565)
//   cardtest     the card with the internal RAM full, see cardtest.c
//   leave        leave by the power button's way: the game saves its settings
//
// A line that starts with # is a comment. The run has saved games and a
// duke3d.cfg of its own, in the folder test-save, and begins without any. It
// takes the game itself, not an add-on. The release build has none of this.

#pragma once

#include <stdbool.h>

#define AUTORUN_SAVE_FOLDER "test-save"

#ifdef DUKE_RELEASE
static inline bool autorun_open(void) { return false; }
static inline bool autorun_active(void) { return false; }
static inline void autorun_start(void) {}
#else
/// Look for a script, and make its folder ready. True when there is one.
bool autorun_open(void);

/// True when autorun_open() found a script.
bool autorun_active(void);

/// Start the task that plays the script, if there is one.
void autorun_start(void);
#endif
