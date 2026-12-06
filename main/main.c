// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Duke Nukem 3D for Tanmatsu: brings up the badge, finds the game data on
// the SD card and hands over to the game (components/duke3d).

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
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

static char const TAG[] = "main";

// Draws a screen with a title, a message and a footer. Only used before the
// engine owns the display. The engine does not clear the panel, so the
// screen stays up until the game draws its first picture.
static void show_screen(const char* message, const char* footer) {
    size_t                     h_res = 0, v_res = 0;
    bsp_display_color_format_t format = 0;
    bsp_display_endianness_t   endian = 0;
    if (bsp_display_get_parameters(&h_res, &v_res, &format, &endian) == ESP_OK) {
        pax_buf_t fb = {0};
        pax_buf_init(&fb, NULL, h_res, v_res, PAX_BUF_16_565RGB);
        pax_buf_reversed(&fb, endian == BSP_DISPLAY_ENDIAN_BIG);
        switch (bsp_display_get_default_rotation()) {
            case BSP_DISPLAY_ROTATION_90:
                pax_buf_set_orientation(&fb, PAX_O_ROT_CCW);
                break;
            case BSP_DISPLAY_ROTATION_180:
                pax_buf_set_orientation(&fb, PAX_O_ROT_HALF);
                break;
            case BSP_DISPLAY_ROTATION_270:
                pax_buf_set_orientation(&fb, PAX_O_ROT_CW);
                break;
            default:
                break;
        }
        pax_background(&fb, 0xFF000000);
        pax_draw_text(&fb, 0xFFFFA020, pax_font_sky_mono, 24, 48, 40, "Duke Nukem 3D");
        pax_draw_text(&fb, 0xFFFFFFFF, pax_font_sky_mono, 16, 48, 80, message);
        pax_draw_text(&fb, 0xFFA0A0A0, pax_font_sky_mono, 16, 48, pax_buf_get_height(&fb) - 56, footer);
        bsp_display_blit(0, 0, h_res, v_res, pax_buf_get_pixels(&fb));
        bsp_display_wait(UINT32_MAX);
        pax_buf_destroy(&fb);
    }
}

// Shows a message on the panel until a key is pressed, then returns to the
// launcher.
static void fatal_message(const char* message) {
    ESP_LOGE(TAG, "%s", message);
    show_screen(message, "Press any key to return to the launcher");

    QueueHandle_t queue = NULL;
    if (bsp_input_get_queue(&queue) == ESP_OK) {
        bsp_input_event_t event;
        // A key that was down when the game stopped is released about now:
        // that is not an answer. Nor is a button of a USB mouse.
        vTaskDelay(pdMS_TO_TICKS(500));
        xQueueReset(queue);
        while (xQueueReceive(queue, &event, portMAX_DELAY) == pdTRUE) {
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

// The game takes the first file in its folder that is called duke3d*.grp,
// in capitals or not (findGRPToUse() in game.c).
static bool grp_file_exists(void) {
    DIR* dir = opendir(DUKE_DATA_DIR);
    if (dir == NULL) {
        return false;
    }
    bool           found = false;
    struct dirent* entry;
    while (!found && (entry = readdir(dir)) != NULL) {
        const size_t len = strlen(entry->d_name);
        found = len >= 10 && strncasecmp(entry->d_name, "duke3d", 6) == 0 &&
                strcasecmp(entry->d_name + len - 4, ".grp") == 0;
    }
    closedir(dir);
    return found;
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
        setvbuf(game_log, NULL, _IOLBF, 512);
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

    if (!grp_file_exists()) {
        fatal_message("Game data not found.\n\n"
                      "Copy DUKE3D.GRP to the folder " DUKE_FOLDER "\non the SD card.\n\n"
                      "The Atomic Edition, the World Tour\n"
                      "version, version 1.3D and the\n"
                      "shareware version all work.");
        return;
    }

    show_screen("Loading...", "Leave the game with Quit Game in the main menu");
    ESP_LOGI(TAG, "Starting the game");
#ifndef DUKE_RELEASE
    sdlog_flush();
#endif
    duke_tanmatsu_start(fatal_message);
}
