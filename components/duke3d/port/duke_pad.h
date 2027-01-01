// SPDX-FileCopyrightText: 2027 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The gamepad in the game itself (duke_pad.c). In menus, films and questions
// its buttons are keys: sdl12_events.c.

#pragma once

#include <stdbool.h>

/// True while the player walks around in a level. False in the menus, the
/// demo, the help pages and everything that waits for a key.
bool duke_pad_in_play(void);

/// True while the demo plays with no menu over it.
bool duke_pad_in_demo(void);

/// A button (usb_pad.h) goes down, or up, in play.
void duke_pad_action(int button, bool down);

/// How many times the game has looked at its controls.
unsigned duke_pad_looks(void);

/// The sticks, for getinput() in player.c, which calls this before it limits
/// the movement. `walk` is how fast a key walks.
void duke_pad_move(int walk, int* forward, int* left, int* turn, int* look);

/// A name for a game that is saved: the level's, when the gamepad chose the
/// place, because a gamepad has no letters. For somebody at a keyboard `name`
/// stays as it is. The second one puts the old name back, when the player does
/// not save.
void duke_pad_save_name(char* name);
void duke_pad_save_name_undo(void);

/// True when the last key of a menu came from the gamepad.
bool sdl12_events_by_pad(void);
