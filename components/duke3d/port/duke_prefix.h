// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Included before every Chocolate Duke3D source file (see CMakeLists.txt).

#pragma once

// riscv32-esp-elf GCC makes int32_t a long. The game mixes int32_t and int
// freely: prototypes with one and definitions with the other, and its own
// "typedef int int32". Both are 32 bits here, so make int32_t an int again
// for the game. C functions do not see the difference.
#undef __INT32_TYPE__
#define __INT32_TYPE__ int
#undef __UINT32_TYPE__
#define __UINT32_TYPE__ unsigned int
#undef __INT_LEAST32_TYPE__
#define __INT_LEAST32_TYPE__ int
#undef __UINT_LEAST32_TYPE__
#define __UINT_LEAST32_TYPE__ unsigned int

#include <stdio.h>
#include <string.h>

// The game asks questions on the console ("Do you want to continue anyway?
// (Y/N)") and waits for a key before it gives up. There is no console on the
// badge: the answer is always yes (port/duke_engine_tanmatsu.c).
int duke_tanmatsu_getchar(void);
#undef getchar
#define getchar() duke_tanmatsu_getchar()

// Gives the mouse buttons something to do when the settings do not
// (port/duke_engine_tanmatsu.c).
void duke_tanmatsu_mouse_defaults(void);
// Takes a screen size out of the settings that the port does not have.
void duke_tanmatsu_mode_default(void);

// The video set-up menu tells the log what it holds, in the debug build
// (port/duke_engine_tanmatsu.c).
#ifdef DUKE_RELEASE
#define duke_tanmatsu_video_menu(changed, mode, bars) (bars)
#else
int duke_tanmatsu_video_menu(int changed, int mode, int bars);
#endif

// Error() gives its text to the port, for the panel (port/duke_tanmatsu.c).
#include <stdarg.h>
void duke_tanmatsu_error(const char* format, va_list args);
// gameexit() does the same with its text.
void duke_tanmatsu_exit_reason(const char* text);

// Only declared for Linux and macOS upstream (filesystem.h).
int filelength(int fd);

// The game tells the byte order from BYTE_ORDER (global.h).
#include <endian.h>

// The game has its own strlwr(), strupr(), itoa() and ltoa(), with other
// types than the C library's.
#include <stdlib.h>
#define strlwr duke_strlwr
#define strupr duke_strupr
#define itoa   duke_itoa
#define ltoa   duke_ltoa

// The gamepad (port/duke_pad.c): its sticks, and a name for a saved game.
void duke_pad_move(int walk, int* forward, int* left, int* turn, int* look);
void duke_pad_save_name(char* name);
void duke_pad_save_name_undo(void);

// The GRP file (port/duke_engine_tanmatsu.c): its checksum without reading
// all of it, the checksum as the game is to see it, and reading from it.
_Bool        duke_tanmatsu_known_grp(int fd, unsigned int* crc);
unsigned int duke_tanmatsu_grp_crc(unsigned int crc);
int          duke_tanmatsu_grp_read(int fd, int offset, void* buffer, int length);
