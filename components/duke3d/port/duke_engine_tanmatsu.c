// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// What the game needs from its platform and upstream only has for desktop
// systems: the music player's functions (in place of upstream's
// midi/sdl_midi.c, which needs SDL_mixer), and a few small things. Built
// with the game's own compiler options (CMakeLists.txt).

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "platform.h"
#include "filesystem.h"

#ifndef cdecl
#define cdecl
#endif
#include "audiolib/music.h"
#include "duke3d.h"

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "music_tanmatsu.h"
#include "sdl12_tanmatsu.h"

static const char TAG[] = "duke3d";

// The game's questions on the console (port/duke_prefix.h): always yes.
int duke_tanmatsu_getchar(void) {
    return 'y';
}

int filelength(int fd) {
    struct stat stats;
    if (fstat(fd, &stats) != 0) {
        return 0;
    }
    return (int)stats.st_size;
}

// The power button

// Leaves the game as Quit Game in the menu does, so that the game writes
// its settings to duke3d.cfg. Called from SDL_PumpEvents(), on the game
// task. A second call, from inside the first one, returns to the launcher
// at once.
void duke_tanmatsu_leave(void) {
    extern uint8_t qe;  // game.c: set, gameexit() shows no closing screens
    static bool    leaving;
    if (leaving) {
        duke_tanmatsu_quit();
    }
    leaving = true;
    qe      = 1;
    gameexit(" ");  // a blank: no message
}

// Mouse buttons

// Without a duke3d.cfg the game gives the mouse buttons nothing to do, and
// it then writes that to the new duke3d.cfg. The DOS game came with a
// duke3d.cfg that had them. Called after the game has read the settings:
// when no button does anything, they get these. Button 0 is the left one, 1
// the right one, 2 the middle one, 3 and 4 the wheel up and down
// (sdl_mouse_button_filter() in Engine/src/display.c).
void duke_tanmatsu_mouse_defaults(void) {
    for (int i = 0; i < MAXMOUSEBUTTONS; i++) {
        if (MouseMapping[i] != -1) {
            return;
        }
    }
    CONTROL_MapButton(gamefunc_Fire, 0, false);
    CONTROL_MapButton(gamefunc_Jump, 1, false);
    CONTROL_MapButton(gamefunc_Open, 2, false);
    CONTROL_MapButton(gamefunc_Previous_Weapon, 3, false);
    CONTROL_MapButton(gamefunc_Next_Weapon, 4, false);
}

// A mode in the settings that the port does not have becomes 640x480 in the
// engine (_setgamemode() in Engine/src/display.c), which is the slowest
// one. It becomes 320x200 here.
void duke_tanmatsu_mode_default(void) {
    static const int modes[][2] = {{320, 200}, {320, 240}, {640, 350}, {640, 400}, {640, 480}};
    for (size_t i = 0; i < sizeof(modes) / sizeof(modes[0]); i++) {
        if (ScreenWidth == modes[i][0] && ScreenHeight == modes[i][1]) {
            return;
        }
    }
    ESP_LOGW(TAG, "No %dx%d mode: 320x200 instead", (int)ScreenWidth, (int)ScreenHeight);
    ScreenWidth  = 320;
    ScreenHeight = 200;
}

bool duke_tanmatsu_menu(int* menu, int* row) {
    *menu = current_menu;
    *row  = probey;
    return (ps[myconnectindex].gm & MODE_MENU) != 0;
}

#ifndef DUKE_RELEASE
// For the log: what the video set-up menu holds, when it changes. `changed`
// is the menu's own flag for a resolution that is chosen and not yet set
// with Enter. Returns `bars`, which the menu calculates in the same line
// (see the patch of menues.c in CMakeLists.txt).
int duke_tanmatsu_video_menu(int changed, int mode, int bars) {
    static int before = -1;
    const int  now    = (changed << 16) | (mode << 8) | (probey & 0xFF);
    if (now != before) {
        before = now;
        ESP_LOGI(TAG, "Video menu: row %d, mode %d (%dx%d)%s", (int)probey, mode, (int)validmodexdim[mode],
                 (int)validmodeydim[mode], changed ? ", Enter sets it" : "");
    }
    return bars;
}
#endif

// The GRP file

// The game tells its versions apart by the CRC-32 of the whole GRP file, and
// upstream reads all of it at start-up to calculate that: 11 to 44 MB from
// the SD card. A file with the size of an original GRP file is taken for
// that file, without reading it. Any other file is read.
//
// The GRP file of the 20th Anniversary World Tour (2016, the version Steam
// sells) is the Atomic Edition's, with four of the picture files retouched,
// and the same size. The game plays it as the Atomic Edition.

#define CRC_WORLD_TOUR 0x982AFE4A
#define CRC_ATOMIC_15  0xFD3DCFF1

static const struct {
    int32_t      size;
    unsigned int crc;
    const char*  name;
} known_grp[] = {
    {11035779, 0x983AD923, "Shareware 1.3D"},
    {26524524, 0xBBC9CE44, "Duke Nukem 3D 1.3D"},
    {44348015, 0xF514A6AC, "Plutonium Pak 1.4"},
    {44356548, CRC_ATOMIC_15, "Atomic Edition 1.5 or World Tour"},
    // The add-ons (main/main.c), which the game loads on top of the Atomic
    // Edition
    {8410183, 0xA8CF80DA, "Duke It Out in D.C."},
    {16169365, 0xF1CAE8E4, "Nuclear Winter"},
    {22213819, 0x18F01C5B, "Caribbean: Life's a Beach"},
};

// Called by initgroupfile() before it reads the next part of the file for
// the checksum. True: the checksum is in *crc, do not read.
bool duke_tanmatsu_known_grp(int fd, unsigned int* crc) {
    const int32_t size = filelength(fd);
    for (size_t i = 0; i < sizeof(known_grp) / sizeof(known_grp[0]); i++) {
        if (known_grp[i].size == size) {
            ESP_LOGI(TAG, "GRP file of %d bytes: %s", (int)size, known_grp[i].name);
            *crc = known_grp[i].crc;
            return true;
        }
    }
    return false;
}

unsigned int duke_tanmatsu_grp_crc(unsigned int crc) {
    ESP_LOGI(TAG, "GRP file checksum %08X", crc);
    return crc == CRC_WORLD_TOUR ? CRC_ATOMIC_15 : crc;
}

// Reading from the GRP file. The engine reads a level field by field and a
// lookup table four bytes at a time, each with a seek and a read of its
// own, and whole pictures and sounds into buffers anywhere in memory. The
// SD card controller can only DMA into buffers that are aligned to the cache
// line: for any other buffer the driver reads through a 2 KB bounce buffer,
// four sectors per command. So all reads go through a window on the file: an
// aligned buffer that is filled from a sector boundary, with at least
// WINDOW_MIN bytes at a time.

#define WINDOW_SIZE  (128 * 1024)
#define WINDOW_MIN   (16 * 1024)
#define WINDOW_ALIGN 128
#define FAT_SECTOR   4096  // CONFIG_FATFS_SECTOR_4096

static uint8_t* window;
static int      window_fd = -1;
static int32_t  window_start;  // file offset of the window's first byte
static int32_t  window_length; // bytes in the window

int32_t duke_tanmatsu_grp_read(int fd, int32_t offset, void* buffer, int32_t length) {
    if (window == NULL) {
        window = heap_caps_aligned_alloc(WINDOW_ALIGN, WINDOW_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_DMA);
        if (window == NULL) {
            // No window: read as upstream does.
            return lseek(fd, offset, SEEK_SET) == offset ? read(fd, buffer, length) : -1;
        }
    }
    int32_t done = 0;
    while (done < length) {
        const int32_t at = offset + done;
        if (fd != window_fd || at < window_start || at >= window_start + window_length) {
            const int32_t start = at - at % FAT_SECTOR;
            int32_t       want  = (at - start) + (length - done);
            want                = (want + FAT_SECTOR - 1) / FAT_SECTOR * FAT_SECTOR;
            if (want < WINDOW_MIN) {
                want = WINDOW_MIN;
            }
            if (want > WINDOW_SIZE) {
                want = WINDOW_SIZE;
            }
            window_fd     = -1;
            window_length = 0;
            if (lseek(fd, start, SEEK_SET) != start) {
                break;
            }
            const int got = read(fd, window, want);
            if (got <= 0) {
                break;
            }
            window_fd     = fd;
            window_start  = start;
            window_length = got;
            if (at >= window_start + window_length) {
                break;  // past the end of the file
            }
        }
        int32_t n = window_start + window_length - at;
        if (n > length - done) {
            n = length - done;
        }
        memcpy((uint8_t*)buffer + done, window + (at - window_start), n);
        done += n;
    }
    return done;
}

// Music

char* MUSIC_ErrorString(int ErrorNumber) {
    (void)ErrorNumber;
    return "";
}

int MUSIC_Init(int SoundCard, int Address) {
    (void)SoundCard;
    (void)Address;
    // The sound task mixes the music, also when the game's sound is off.
    sdl12_audio_start();
    return MUSIC_Ok;
}

int MUSIC_Shutdown(void) {
    MUSIC_StopSong();
    return MUSIC_Ok;
}

// The game's music volume is 0 to 255.
static int music_volume = 255;

void MUSIC_SetVolume(int volume) {
    music_volume = volume;
    music_tanmatsu_set_volume(volume);
}

int MUSIC_GetVolume(void) {
    return music_volume;
}

int MUSIC_SongPlaying(void) {
    return music_tanmatsu_playing();
}

void MUSIC_Continue(void) {
    music_tanmatsu_pause(false);
}

void MUSIC_Pause(void) {
    music_tanmatsu_pause(true);
}

int MUSIC_StopSong(void) {
    music_tanmatsu_stop();
    return MUSIC_Ok;
}

// The song is a MIDI file, in the GRP file or next to it.
int MUSIC_PlaySong(char* songFilename, int loopflag) {
    int32_t fd = kopen4load(songFilename, 0);
    if (fd == -1) {
        ESP_LOGW(TAG, "Music %s not found", songFilename);
        return 0;
    }
    const int32_t size = kfilelength(fd);
    uint8_t*      data = NULL;
    if (size > 0 && size < 4 * 1024 * 1024) {
        data = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    if (data == NULL || kread(fd, data, size) != size) {
        ESP_LOGW(TAG, "Could not read music %s (%d bytes)", songFilename, (int)size);
        kclose(fd);
        free(data);
        return 0;
    }
    kclose(fd);
    const bool ok = music_tanmatsu_play(data, (size_t)size, loopflag != MUSIC_PlayOnce);
    free(data);
    ESP_LOGI(TAG, "Music %s (%d bytes)%s", songFilename, (int)size, ok ? "" : " did not start");
    return ok ? 1 : 0;
}

// This is the function the game calls.
void PlayMusic(char* fileName) {
    MUSIC_PlaySong(fileName, 1);
}

// The rest of the Apogee Sound System's music functions do nothing, as in
// upstream's SDL version.

void MUSIC_SetMaxFMMidiChannel(int channel) {
    (void)channel;
}

void MUSIC_SetMidiChannelVolume(int channel, int volume) {
    (void)channel;
    (void)volume;
}

void MUSIC_ResetMidiChannelVolumes(void) {
}

void MUSIC_SetLoopFlag(int loopflag) {
    (void)loopflag;
}

void MUSIC_SetContext(int context) {
    (void)context;
}

int MUSIC_GetContext(void) {
    return 0;
}

void MUSIC_SetSongTick(uint32_t PositionInTicks) {
    (void)PositionInTicks;
}

void MUSIC_SetSongTime(uint32_t milliseconds) {
    (void)milliseconds;
}

void MUSIC_SetSongPosition(int measure, int beat, int tick) {
    (void)measure;
    (void)beat;
    (void)tick;
}

void MUSIC_GetSongPosition(songposition* pos) {
    (void)pos;
}

void MUSIC_GetSongLength(songposition* pos) {
    (void)pos;
}

int MUSIC_FadeVolume(int tovolume, int milliseconds) {
    (void)tovolume;
    (void)milliseconds;
    return MUSIC_Ok;
}

int MUSIC_FadeActive(void) {
    return 0;
}

void MUSIC_StopFade(void) {
}

void MUSIC_RerouteMidiChannel(int channel, int cdecl (*function)(int event, int c1, int c2)) {
    (void)channel;
    (void)function;
}

// The game loads d3dtimbr.tmb from the GRP file and hands it over here.
// libADLMIDI has the same instruments built in (music_tanmatsu.cpp).
void MUSIC_RegisterTimbreBank(unsigned char* timbres) {
    (void)timbres;
}
