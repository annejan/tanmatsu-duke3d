// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Starts Chocolate Duke3D on its own task and gives it a way out, and makes
// the game's relative paths work.

#include "duke_tanmatsu.h"

#include "autorun.h"
#include "crashlog.h"
#include "music_tanmatsu.h"
#include "sdl12_tanmatsu.h"
#include "sdlog.h"
#include "usb_mouse.h"

#include "bsp/device.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"

#include <SDL.h>

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <stdbool.h>
#include <unistd.h>

static const char TAG[] = "duke3d";

// Game/src/game.c
int main(int argc, char* argv[]);

// The game puts whole save games and the CON script's tables on the stack,
// and the CON compiler recurses. The stack lives in PSRAM.
#define GAME_STACK_SIZE (256 * 1024)

static TaskHandle_t game_handle = NULL;

// The add-on: the game's command line, and the folder for its saved games
// ("" for the game itself).
static char  arg_grp[80], arg_con[80];
static char* game_argv[4];
static int   game_argc;
static char  save_folder[32];

static void game_task(void* arg) {
    (void)arg;

    ESP_LOGI(TAG, "Starting Duke Nukem 3D, data in %s", DUKE_DATA_DIR);
    sdlog_flush();
    // The engine offers 800x600 and 1024x768 whatever the panel is
    // (Engine/src/display.c). This is its ceiling: the largest 4:3 mode
    // that fits the panel (see SDL_ListModes() in sdl12_video.c).
    setenv("BUILD_MAXSCREENRES", "640x480", 1);
    int result = main(game_argc, game_argv);
    ESP_LOGI(TAG, "The game returned %d", result);
    duke_tanmatsu_quit();
}

// A failed allocation is logged at once: what was asked for, and what was
// left.
static void alloc_failed(size_t size, uint32_t caps, const char* function) {
    ESP_LOGW(TAG, "Allocation of %u bytes (caps 0x%x) failed in %s; internal %u free (largest %u), PSRAM %u free",
             (unsigned)size, (unsigned)caps, function ? function : "?",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

#ifndef DUKE_RELEASE
// Every two seconds: is the game task alive, and how much memory is left.
// The game's messages go to a file on the card in the debug build
// (main/main.c). FAT only records the size of a file when it is closed or
// synced: without this the file is empty after a crash, and after a normal
// exit too, because nobody closes stdout.
static void game_messages_sync(void) {
    fflush(stdout);
    fsync(fileno(stdout));
}

static void heartbeat_task(void* arg) {
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(2000));
        ESP_LOGI(TAG, "alive: internal %u free (largest %u), PSRAM %u free (largest %u), game stack %u bytes left",
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM),
                 game_handle ? (unsigned)uxTaskGetStackHighWaterMark(game_handle) : 0u);
        sdlog_sync();
        game_messages_sync();
    }
}
#endif

static void (*show_error)(const char* message);

void duke_tanmatsu_start(const duke_addon_t* addon, void (*show_error_function)(const char* message)) {
    show_error = show_error_function;
    static char arg0[] = "duke3d";
    game_argv[game_argc++] = arg0;
    if (addon != NULL) {
        snprintf(arg_grp, sizeof(arg_grp), "/g%s", addon->grp);
        game_argv[game_argc++] = arg_grp;
        if (addon->con != NULL) {
            snprintf(arg_con, sizeof(arg_con), "/x%s", addon->con);
            game_argv[game_argc++] = arg_con;
        }
        strlcpy(save_folder, addon->folder, sizeof(save_folder));
        char path[sizeof(DUKE_DATA_DIR) + 1 + sizeof(save_folder)];
        snprintf(path, sizeof(path), DUKE_DATA_DIR "/%s", save_folder);
        mkdir(path, 0777);
        ESP_LOGI(TAG, "Add-on %s%s%s, saved games in %s", addon->grp, addon->con ? " with " : "",
                 addon->con ? addon->con : "", path);
    }
    if (autorun_active()) {
        strlcpy(save_folder, AUTORUN_SAVE_FOLDER, sizeof(save_folder));
    }
    game_argv[game_argc] = NULL;
    heap_caps_register_failed_alloc_callback(alloc_failed);
    esp_reset_reason_t reason = esp_reset_reason();
    if (reason == ESP_RST_PANIC || reason == ESP_RST_INT_WDT || reason == ESP_RST_TASK_WDT || reason == ESP_RST_WDT) {
        ESP_LOGW(TAG, "The previous run crashed (reset reason %d)", (int)reason);
    }

    BaseType_t res = xTaskCreatePinnedToCoreWithCaps(game_task, "duke3d", GAME_STACK_SIZE, NULL, 5, &game_handle, 0,
                                                     MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (res != pdPASS) {
        ESP_LOGE(TAG, "Could not start the game task");
    }
    // Let the game get through its start before the USB host claims its share.
    usb_host_start(3000);
    autorun_start();
#ifndef DUKE_RELEASE
    xTaskCreatePinnedToCore(heartbeat_task, "duke-heartbeat", 3072, NULL, 2, NULL, 1);
#endif
}

void duke_tanmatsu_quit(void) {
    ESP_LOGI(TAG, "Quitting to the launcher");
    fflush(stdout);
    fflush(stderr);
    fsync(fileno(stdout));
    sdlog_stop();
    bsp_device_restart_to_launcher();
    for (;;) {
        vTaskDelay(portMAX_DELAY);
    }
}

// The game calls exit() when it is done or gives up. On the badge that means
// going back to the launcher (linked with -Wl,--wrap=exit).
// The game's Error() (global.c) prints why it stops and then calls exit().
// There is no console to read that on: keep the text for the panel.
static char error_text[400];

// Keeps `text` without the white space around it. An empty text changes
// nothing: gameexit() gives its reason first and then calls Error() with an
// empty one.
static void keep_error_text(const char* text) {
    while (isspace((unsigned char)*text)) {
        text++;
    }
    size_t n = strlen(text);
    while (n > 0 && isspace((unsigned char)text[n - 1])) {
        n--;
    }
    if (n == 0) {
        return;
    }
    if (n >= sizeof(error_text)) {
        n = sizeof(error_text) - 1;
    }
    memcpy(error_text, text, n);
    error_text[n] = '\0';
    ESP_LOGE(TAG, "The game stops: %s", error_text);
}

void duke_tanmatsu_error(const char* format, va_list args) {
    char text[sizeof(error_text)];
    vsnprintf(text, sizeof(text), format, args);
    printf("%s", text);
    keep_error_text(text);
}

// gameexit() (game.c) prints its reason itself. "Quick Exit." is what the
// player asked for: no reason to show.
void duke_tanmatsu_exit_reason(const char* text) {
    printf("\n%s\n", text);
    if (strstr(text, "Quick Exit.") == NULL) {
        keep_error_text(text);
    }
}

__attribute__((noreturn)) void __wrap_exit(int status) {
    ESP_LOGI(TAG, "exit(%d)", status);
    if (error_text[0] == '\0' && status != 0) {
        keep_error_text("The game stopped. See stdout.txt and log.txt of the debug build.");
    }
    if (error_text[0] != '\0' && show_error != NULL) {
        // No sound under the message. The sound task goes on, with silence.
        SDL_CloseAudio();
        music_tanmatsu_stop();
        fflush(stdout);
        fflush(stderr);
        sdlog_flush();
        // Let the picture that is on its way to the panel get there first.
        vTaskDelay(pdMS_TO_TICKS(100));
        // show_error waits for a key itself.
        sdl12_events_stop();
        show_error(error_text);
    }
    duke_tanmatsu_quit();
    for (;;) {
    }
}

// ESP-IDF has no working directory, and the game opens everything by
// relative paths: "duke3d.cfg", "game_0.sav", "./" to look for the GRP file.
// These wrappers (-Wl,--wrap=...) put DUKE_DATA_DIR in front of a relative
// path. Absolute paths pass unchanged. The game also joins some paths with a
// backslash ("screenshots\duke0000.bmp"): those become slashes.

#define PATH_SIZE 512

// The game looks for every file next to the GRP file first, and only then
// in it: each sound, each level, each song. A file that is not there costs
// 5 to 15 ms on the SD card. So keep a list of the names in DUKE_DATA_DIR,
// and say at once that a file is missing. Only for the game's relative
// paths, which only the game task uses: no lock.

#define LISTING_MAX 512

static char** listing;         // names in DUKE_DATA_DIR
static int    listing_count;
static bool   listing_valid;   // false: read the folder again first
static bool   listing_useless; // too many files, or no memory: always ask the card

static void listing_changed(void) {
    listing_valid = false;
}

static void listing_read(void) {
    for (int i = 0; i < listing_count; i++) {
        free(listing[i]);
    }
    listing_count = 0;
    listing_valid = true;
    if (listing == NULL) {
        listing = calloc(LISTING_MAX, sizeof(char*));
    }
    DIR* __real_opendir(const char* path);
    DIR* dir = listing ? __real_opendir(DUKE_DATA_DIR) : NULL;
    if (dir == NULL) {
        listing_useless = true;
        return;
    }
    struct dirent* entry;
    while ((entry = readdir(dir)) != NULL) {
        char* name = listing_count < LISTING_MAX ? strdup(entry->d_name) : NULL;
        if (name == NULL) {
            listing_useless = true;
            break;
        }
        listing[listing_count++] = name;
    }
    closedir(dir);
}

// An add-on keeps its saved games (game0.sav to game9.sav) in a folder of
// its own: a game saved in one add-on does not load in another. True when
// `path` is the name of a saved game, and the add-on has such a folder. A run
// by script (autorun.h) has its own settings there as well.
static bool is_saved_game(const char* path) {
    if (autorun_active() && path != NULL && strcasecmp(path, "duke3d.cfg") == 0) {
        return true;
    }
    return save_folder[0] != '\0' && path != NULL && strlen(path) == 9 && strncasecmp(path, "game", 4) == 0 &&
           path[4] >= '0' && path[4] <= '9' && strcasecmp(path + 5, ".sav") == 0;
}

// True when `path`, as the game gave it, is a name in DUKE_DATA_DIR that is
// not there. FAT does not tell capitals from small letters.
static bool known_missing(const char* path) {
    if (path == NULL || path[0] == '/' || listing_useless || is_saved_game(path)) {
        return false;
    }
    while (path[0] == '.' && (path[1] == '/' || path[1] == '\\')) {
        path += 2;
    }
    if (path[0] == '\0' || strpbrk(path, "/\\") != NULL) {
        return false;  // in a folder of its own: ask the card
    }
    if (!listing_valid) {
        listing_read();
        if (listing_useless) {
            return false;
        }
    }
    for (int i = 0; i < listing_count; i++) {
        if (strcasecmp(listing[i], path) == 0) {
            return false;
        }
    }
    return true;
}

static const char* absolute(const char* path, char* buf) {
    if (path == NULL || path[0] == '/') {
        return path;
    }
    while (path[0] == '.' && (path[1] == '/' || path[1] == '\\')) {
        path += 2;
    }
    if (path[0] == '.' && path[1] == '\0') {
        path++;
    }
    int n = is_saved_game(path) ? snprintf(buf, PATH_SIZE, "%s/%s/%s", DUKE_DATA_DIR, save_folder, path)
                                : snprintf(buf, PATH_SIZE, "%s%s%s", DUKE_DATA_DIR, path[0] ? "/" : "", path);
    if (n >= PATH_SIZE) {
        n = PATH_SIZE - 1;
    }
    for (int i = 0; i < n; i++) {
        if (buf[i] == '\\') {
            buf[i] = '/';
        }
    }
    // FatFS does not take a slash at the end of a folder name.
    while (n > 1 && buf[n - 1] == '/') {
        buf[--n] = '\0';
    }
    return buf;
}

FILE* __real_fopen(const char* path, const char* mode);
FILE* __wrap_fopen(const char* path, const char* mode) {
    char buf[PATH_SIZE];
    if (mode != NULL && mode[0] == 'r' && strchr(mode, '+') == NULL) {
        if (known_missing(path)) {
            errno = ENOENT;
            return NULL;
        }
    } else {
        listing_changed();
    }
    return __real_fopen(absolute(path, buf), mode);
}

int __real_open(const char* path, int flags, int mode);
int __wrap_open(const char* path, int flags, ...) {
    char    buf[PATH_SIZE];
    va_list ap;
    va_start(ap, flags);
    int mode = (flags & O_CREAT) ? va_arg(ap, int) : 0;
    va_end(ap);
    if ((flags & (O_CREAT | O_ACCMODE)) == O_RDONLY) {
        if (known_missing(path)) {
            errno = ENOENT;
            return -1;
        }
    } else {
        listing_changed();
    }
    return __real_open(absolute(path, buf), flags, mode);
}

DIR* __real_opendir(const char* path);
DIR* __wrap_opendir(const char* path) {
    char buf[PATH_SIZE];
    return __real_opendir(absolute(path, buf));
}

int __real_stat(const char* path, struct stat* st);
int __wrap_stat(const char* path, struct stat* st) {
    char buf[PATH_SIZE];
    if (known_missing(path)) {
        errno = ENOENT;
        return -1;
    }
    return __real_stat(absolute(path, buf), st);
}

int __real_access(const char* path, int mode);
int __wrap_access(const char* path, int mode) {
    char buf[PATH_SIZE];
    if (known_missing(path)) {
        errno = ENOENT;
        return -1;
    }
    return __real_access(absolute(path, buf), mode);
}

int __real_unlink(const char* path);
int __wrap_unlink(const char* path) {
    char buf[PATH_SIZE];
    listing_changed();
    return __real_unlink(absolute(path, buf));
}

int __real_remove(const char* path);
int __wrap_remove(const char* path) {
    char buf[PATH_SIZE];
    listing_changed();
    return __real_remove(absolute(path, buf));
}

int __real_rename(const char* from, const char* to);
int __wrap_rename(const char* from, const char* to) {
    char a[PATH_SIZE], b[PATH_SIZE];
    listing_changed();
    return __real_rename(absolute(from, a), absolute(to, b));
}

int __real_mkdir(const char* path, mode_t mode);
int __wrap_mkdir(const char* path, mode_t mode) {
    char buf[PATH_SIZE];
    listing_changed();
    return __real_mkdir(absolute(path, buf), mode);
}
