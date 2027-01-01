// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Starts Chocolate Duke3D on the badge.

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#ifndef DUKE_SD_MOUNT  // the PC test has another one (tools/host)
#define DUKE_SD_MOUNT "/sd"
#endif
// The game's folder as the user sees it on the SD card, and as the app does.
#define DUKE_FOLDER   "/duke3d"
#define DUKE_DATA_DIR DUKE_SD_MOUNT DUKE_FOLDER

/// An add-on that the game loads on top of DUKE3D.GRP.
typedef struct {
    const char* grp;     ///< its GRP file in DUKE_DATA_DIR
    const char* con;     ///< its CON file, when it is not GAME.CON; or NULL
    const char* folder;  ///< a folder in DUKE_DATA_DIR for its saved games
} duke_addon_t;

/// Start the game on its own task. Returns at once.
///
/// `addon` is NULL for the game itself. When the game stops with an error
/// message, it calls `show_error` with the text. `show_error` shows it, waits
/// for the user and does not return.
void duke_tanmatsu_start(const duke_addon_t* addon, void (*show_error)(const char* message));

/// Leave the game and return to the launcher. Does not return.
void duke_tanmatsu_quit(void);

#ifdef __cplusplus
}
#endif
