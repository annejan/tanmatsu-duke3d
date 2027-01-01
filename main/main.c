// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Duke Nukem 3D for Tanmatsu: brings up the badge, finds the game data on
// the SD card, lets the player choose when there are add-ons, and hands over
// to the game (components/duke3d).

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "audio.h"
#include "autorun.h"
#include "bsp/device.h"
#include "bsp/display.h"
#include "bsp/input.h"
#include "bsp/storage.h"
#include "crashlog.h"
#include "duke_tanmatsu.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "pax_fonts.h"
#include "pax_gfx.h"
#include "pax_text.h"
#include "sdlog.h"
#include "tpk_audio_launcher.h"
#include "usb_mouse.h"
#include "usb_pad.h"

static char const TAG[] = "main";

// The game and its add-ons, in the order of the list on the panel.
enum {
    GAME_DUKE3D,
    GAME_DC,
    GAME_NWINTER,
    GAME_VACATION,
    GAME_COUNT,
};

// The add-ons were made for the Atomic Edition: the game loads one on top
// of DUKE3D.GRP. They are known by their size, so a file can have any name,
// or else by their name. The names are those of the original files and of
// the Steam version ("Megaton Edition", in gameroot/addons).
typedef struct {
    const char*  title;
    long         size;
    const char*  name;
    duke_addon_t addon;
} game_t;

static const game_t games[GAME_COUNT] = {
    [GAME_DUKE3D]   = {"Duke Nukem 3D", 0, NULL, {NULL, NULL, NULL}},
    [GAME_DC]       = {"Duke It Out in D.C.", 8410183, "dukedc.grp", {NULL, NULL, "dukedc"}},
    [GAME_NWINTER]  = {"Nuclear Winter", 16169365, "nwinter.grp", {NULL, "NWINTER.CON", "nwinter"}},
    [GAME_VACATION] = {"Caribbean: Life's a Beach", 22213819, "vacation.grp", {NULL, NULL, "vacation"}},
};

// The Atomic Edition: version 1.5, and 1.4 (the Plutonium Pak).
#define SIZE_ATOMIC_15 44356548L
#define SIZE_ATOMIC_14 44348015L

// The file of each game as it is called on the card, or "" when it is not
// there.
static char grp_names[GAME_COUNT][64];
static long base_size;  // of the game's DUKE3D.GRP

// Why a GRP file on the card is not in the list, or "" when all of them are.
static char list_note[80];

// Makes a picture as large as the panel, turned the way the panel is, with
// the title on it. Only used before the engine owns the display.
static bool screen_begin(pax_buf_t* fb, size_t* h_res, size_t* v_res) {
    bsp_display_color_format_t format = 0;
    bsp_display_endianness_t   endian = 0;
    if (bsp_display_get_parameters(h_res, v_res, &format, &endian) != ESP_OK) {
        return false;
    }
    pax_buf_init(fb, NULL, *h_res, *v_res, PAX_BUF_16_565RGB);
    pax_buf_reversed(fb, endian == BSP_DISPLAY_ENDIAN_BIG);
    switch (bsp_display_get_default_rotation()) {
        case BSP_DISPLAY_ROTATION_90:
            pax_buf_set_orientation(fb, PAX_O_ROT_CCW);
            break;
        case BSP_DISPLAY_ROTATION_180:
            pax_buf_set_orientation(fb, PAX_O_ROT_HALF);
            break;
        case BSP_DISPLAY_ROTATION_270:
            pax_buf_set_orientation(fb, PAX_O_ROT_CW);
            break;
        default:
            break;
    }
    pax_background(fb, 0xFF000000);
    pax_draw_text(fb, 0xFFFFA020, pax_font_sky_mono, 24, 48, 40, "Duke Nukem 3D");
    return true;
}

// Puts the picture on the panel. The engine does not clear the panel, so
// the screen stays up until the game draws its first picture.
static void screen_end(pax_buf_t* fb, size_t h_res, size_t v_res, const char* footer) {
    pax_draw_text(fb, 0xFFA0A0A0, pax_font_sky_mono, 16, 48, pax_buf_get_height(fb) - 56, footer);
    bsp_display_blit(0, 0, h_res, v_res, pax_buf_get_pixels(fb));
    // The panel driver copies the picture after the call: wait for that
    // before the picture goes away.
    bsp_display_wait(UINT32_MAX);
    pax_buf_destroy(fb);
}

// Draws a screen with the title, a message and a footer.
static void show_screen(const char* message, const char* footer) {
    pax_buf_t fb    = {0};
    size_t    h_res = 0, v_res = 0;
    if (screen_begin(&fb, &h_res, &v_res)) {
        pax_draw_text(&fb, 0xFFFFFFFF, pax_font_sky_mono, 16, 48, 80, message);
        screen_end(&fb, h_res, v_res, footer);
    }
}

// Draws the list of games, with a mark at the one that Enter starts.
static void show_games(const int* ids, int count, int selected) {
    pax_buf_t fb    = {0};
    size_t    h_res = 0, v_res = 0;
    if (screen_begin(&fb, &h_res, &v_res)) {
        pax_draw_text(&fb, 0xFFFFFFFF, pax_font_sky_mono, 16, 48, 80, "Which game?");
        for (int i = 0; i < count; i++) {
            char line[48];
            snprintf(line, sizeof(line), "%s %s", i == selected ? ">" : " ", games[ids[i]].title);
            pax_draw_text(&fb, i == selected ? 0xFFFFFFFF : 0xFF909090, pax_font_sky_mono, 24, 48, 130 + 40 * i, line);
        }
        if (list_note[0] != '\0') {
            pax_draw_text(&fb, 0xFF909090, pax_font_sky_mono, 16, 48, 130 + 40 * count + 16, list_note);
        }
        screen_end(&fb, h_res, v_res, "Up and down to choose, Enter or (A) to start, Esc or (B) to leave");
    }
}

// Waits for a badge key or a button of the gamepad. True for a key, which is
// then in `event`. False for the gamepad: `buttons` has what was pressed.
static bool wait_input(QueueHandle_t queue, bsp_input_event_t* event, unsigned* buttons) {
    for (;;) {
        if (xQueueReceive(queue, event, pdMS_TO_TICKS(10)) == pdTRUE) {
            return true;
        }
        usb_pad_sample();
        usb_pad_buttons(buttons);
        if (*buttons != 0) {
            return false;
        }
    }
}

#define PRESSED(buttons, button) (((buttons) >> (button) & 1) != 0)

// Shows a message on the panel until a key is pressed, then returns to the
// launcher.
static void fatal_message(const char* message) {
    ESP_LOGE(TAG, "%s", message);
    show_screen(message, "Press any key to return to the launcher");
    usb_host_start(0);  // a gamepad closes the message too

    QueueHandle_t queue = NULL;
    if (bsp_input_get_queue(&queue) == ESP_OK) {
        bsp_input_event_t event;
        unsigned          buttons;
        // A key that was down when the game stopped is released about now:
        // that is not an answer. Nor is a button of a USB mouse.
        vTaskDelay(pdMS_TO_TICKS(500));
        xQueueReset(queue);
        usb_pad_sample();
        usb_pad_buttons(&buttons);
        while (wait_input(queue, &event, &buttons)) {
            if (event.type == INPUT_EVENT_TYPE_KEYBOARD) {
                break;
            }
            if (event.type == INPUT_EVENT_TYPE_NAVIGATION && event.args_navigation.state &&
                event.args_navigation.key != BSP_INPUT_NAVIGATION_KEY_GAMEPAD_A &&
                event.args_navigation.key != BSP_INPUT_NAVIGATION_KEY_GAMEPAD_B) {
                break;
            }
        }
    }
    bsp_device_restart_to_launcher();
}

// The BSP owns the SD card. A card that was busy in the launcher a moment ago
// can need a second try.
static esp_err_t mount_sd_card(void) {
    esp_err_t err = ESP_FAIL;
    for (int attempt = 0; attempt < 3; attempt++) {
        err = bsp_storage_mount(BSP_STORAGE_TYPE_SDCARD, DUKE_SD_MOUNT);
        if (err == ESP_OK) {
            return ESP_OK;
        }
        ESP_LOGW(TAG, "SD mount attempt %d failed: %s", attempt + 1, esp_err_to_name(err));
        vTaskDelay(pdMS_TO_TICKS(300));
    }
    return err;
}

// Which add-on a GRP file is: by its size, or else by its name. -1 for a
// file that is neither.
static int identify_addon(const char* name, long size, bool* by_size) {
    *by_size = false;
    for (int id = GAME_DC; id < GAME_COUNT; id++) {
        if (size == games[id].size) {
            *by_size = true;
            return id;
        }
    }
    for (int id = GAME_DC; id < GAME_COUNT; id++) {
        if (strcasecmp(name, games[id].name) == 0) {
            return id;
        }
    }
    return -1;
}

// Looks which GRP files are in the game's folder, and fills ids[] with the
// games that can be played, in the order of the list. Returns how many.
static int find_games(int* ids) {
    bool sure[GAME_COUNT] = {false};
    memset(grp_names, 0, sizeof(grp_names));
    list_note[0] = '\0';

    DIR* dir = opendir(DUKE_DATA_DIR);
    if (dir != NULL) {
        struct dirent* entry;
        while ((entry = readdir(dir)) != NULL) {
            const size_t len = strlen(entry->d_name);
            if (len < 5 || len >= sizeof(grp_names[0]) || strcasecmp(entry->d_name + len - 4, ".grp") != 0) {
                continue;
            }
            char        path[sizeof(DUKE_DATA_DIR) + 1 + sizeof(entry->d_name)];
            struct stat st;
            snprintf(path, sizeof(path), DUKE_DATA_DIR "/%s", entry->d_name);
            if (stat(path, &st) != 0 || S_ISDIR(st.st_mode)) {
                continue;
            }
            // The game takes the first file in its folder that is called
            // duke3d*.grp, in capitals or not (findGRPToUse() in game.c).
            if (len >= 10 && strncasecmp(entry->d_name, "duke3d", 6) == 0) {
                if (grp_names[GAME_DUKE3D][0] == '\0') {
                    strlcpy(grp_names[GAME_DUKE3D], entry->d_name, sizeof(grp_names[0]));
                    base_size = (long)st.st_size;
                }
                ESP_LOGI(TAG, "%s, %ld bytes: the game", entry->d_name, (long)st.st_size);
                continue;
            }
            bool by_size = false;
            int  id      = identify_addon(entry->d_name, (long)st.st_size, &by_size);
            ESP_LOGI(TAG, "%s, %ld bytes: %s", entry->d_name, (long)st.st_size, id < 0 ? "not known" : games[id].title);
            // A file with the right size goes before one with only the
            // right name.
            if (id >= 0 && (grp_names[id][0] == '\0' || (by_size && !sure[id]))) {
                strlcpy(grp_names[id], entry->d_name, sizeof(grp_names[id]));
                sure[id] = by_size;
            }
        }
        closedir(dir);
    }

    int count = 0;
    if (grp_names[GAME_DUKE3D][0] == '\0') {
        return 0;
    }
    ids[count++] = GAME_DUKE3D;
    const bool atomic = base_size == SIZE_ATOMIC_15 || base_size == SIZE_ATOMIC_14;
    for (int id = GAME_DC; id < GAME_COUNT; id++) {
        if (grp_names[id][0] == '\0') {
            continue;
        }
        if (!atomic) {
            ESP_LOGW(TAG, "%s needs the Atomic Edition: not in the list", games[id].title);
            snprintf(list_note, sizeof(list_note), "The add-ons need DUKE3D.GRP of the Atomic Edition");
            continue;
        }
        if (!sure[id]) {
            ESP_LOGW(TAG, "%s is not the %s that the port knows (%ld bytes)", grp_names[id], games[id].title,
                     games[id].size);
        }
        ids[count++] = id;
    }
    return count;
}

// Lets the player choose one of the games in ids[]. Returns its place in
// ids[], or -1 when the player wants to leave.
static int choose_game(const int* ids, int count) {
    QueueHandle_t queue = NULL;
    if (bsp_input_get_queue(&queue) != ESP_OK) {
        return 0;
    }
    int selected = 0;
    show_games(ids, count, selected);
    usb_host_start(0);
    // The key that started the app in the launcher is not an answer.
    vTaskDelay(pdMS_TO_TICKS(300));
    xQueueReset(queue);

    for (;;) {
        bsp_input_event_t event;
        unsigned          buttons;
        if (!wait_input(queue, &event, &buttons)) {
            if (PRESSED(buttons, PAD_A) || PRESSED(buttons, PAD_START)) {
                return selected;
            }
            if (PRESSED(buttons, PAD_B) || PRESSED(buttons, PAD_BACK)) {
                return -1;
            }
            const int step = (PRESSED(buttons, PAD_DOWN) || PRESSED(buttons, PAD_STICK_DOWN)) -
                             (PRESSED(buttons, PAD_UP) || PRESSED(buttons, PAD_STICK_UP));
            if (step != 0) {
                selected = (selected + count + step) % count;
                show_games(ids, count, selected);
            }
            continue;
        }
        // One key is several events. The navigation events have all the
        // keys of this menu, and the three space bars each have their own.
        if (event.type != INPUT_EVENT_TYPE_NAVIGATION || !event.args_navigation.state) {
            continue;
        }
        switch (event.args_navigation.key) {
            case BSP_INPUT_NAVIGATION_KEY_UP:
                selected = (selected + count - 1) % count;
                show_games(ids, count, selected);
                break;
            case BSP_INPUT_NAVIGATION_KEY_DOWN:
                selected = (selected + 1) % count;
                show_games(ids, count, selected);
                break;
            case BSP_INPUT_NAVIGATION_KEY_RETURN:
            case BSP_INPUT_NAVIGATION_KEY_SPACE_L:
            case BSP_INPUT_NAVIGATION_KEY_SPACE_M:
            case BSP_INPUT_NAVIGATION_KEY_SPACE_R:
                return selected;
            case BSP_INPUT_NAVIGATION_KEY_ESC:
                return -1;
            default:
                break;
        }
    }
}

void app_main(void) {
    esp_err_t res = nvs_flash_init();
    if (res == ESP_ERR_NVS_NO_FREE_PAGES || res == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }

    const bsp_configuration_t bsp_configuration = {
        .display =
            {
                .requested_color_format = BSP_DISPLAY_COLOR_FORMAT_16_565RGB,
                .num_fbs                = 2,  // the PPA draws into one while the other is on screen
            },
    };
    res = bsp_device_initialize(&bsp_configuration);
    if (res != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize BSP: %s", esp_err_to_name(res));
        return;
    }

    // The volume that the player set in the launcher. The volume keys change it
    // for this run only.
    audio_set_volume(tpk_audio_launcher_volume());

    if (mount_sd_card() != ESP_OK) {
        fatal_message("No SD card found.\n\nCopy DUKE3D.GRP to the folder " DUKE_FOLDER "\non the SD card.");
        return;
    }

    mkdir(DUKE_DATA_DIR, 0777);
#ifndef DUKE_RELEASE
    // The P4 has no serial console on the Tanmatsu: keep the log on the card.
    sdlog_start(DUKE_DATA_DIR "/log.txt", DUKE_DATA_DIR "/log.old.txt");
    // The game's own messages, on stdout and stderr. With picolibc, stderr
    // is a plain global pointer that shares one static stream with stdout,
    // and freopen() on that does not take: point them at a new stream
    // instead. sdlog keeps the console it saw at the start.
    FILE* game_log = fopen(DUKE_DATA_DIR "/stdout.txt", "w");
    if (game_log != NULL) {
        // Not 512 bytes: a buffer of one sector goes to the card as it is, and
        // it can be in the SPM, where the card's transfer is refused.
        setvbuf(game_log, NULL, _IOLBF, 2048);
        stderr = game_log;
        stdout = game_log;
    }
    ESP_LOGI(TAG, "Duke Nukem 3D for Tanmatsu starting");
    // A crash early in start-up must not take its own report with it: write
    // the previous one now, and get it onto the card.
    crashlog_report();
    crashlog_report_stall();
    sdlog_flush();
#endif

    int ids[GAME_COUNT];
    int count = find_games(ids);
    if (count == 0) {
        fatal_message("Game data not found.\n\n"
                      "Copy DUKE3D.GRP to the folder " DUKE_FOLDER "\non the SD card.\n\n"
                      "The Atomic Edition, the World Tour\n"
                      "version, version 1.3D and the\n"
                      "shareware version all work.");
        return;
    }

    // With an add-on that is not in the list the player gets the list also
    // for one game: it says why the add-on is not there.
    // A run by script takes the game itself.
    int        chosen   = 0;
    const bool scripted = autorun_open();
    if (autorun_list()) {
        autorun_start();
    }
    if ((!scripted || autorun_list()) && (count > 1 || list_note[0] != '\0')) {
        chosen = choose_game(ids, count);
        if (chosen < 0) {
#ifndef DUKE_RELEASE
            sdlog_stop();
#endif
            bsp_device_restart_to_launcher();
            return;
        }
    }

    const int    id    = ids[chosen];
    duke_addon_t addon = games[id].addon;
    addon.grp          = grp_names[id];
    show_screen("Loading...", "Leave the game with Quit Game in the main menu");
    ESP_LOGI(TAG, "Starting %s (%s)", games[id].title, grp_names[id]);
#ifndef DUKE_RELEASE
    sdlog_flush();
#endif
    duke_tanmatsu_start(id == GAME_DUKE3D ? NULL : &addon, fatal_message);
}
