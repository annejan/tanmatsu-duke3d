// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// SDL 1.2 video for the Build engine (Engine/src/display.c).
//
// The engine sets an 8-bit mode and draws straight into the screen surface's
// pixels, whose address it keeps. SDL_UpdateRect() ends a frame. Here that
// turns the palette indices into an RGB565 picture for display.c and hands
// the picture to the PPA task, which scales and rotates it onto the panel
// while the game draws the next frame. There are two pictures: the PPA reads
// one while the next frame is converted into the other.
//
// A palette change shows without a new frame, as on a VGA card: the game
// fades the screen with a loop of palette changes and nothing else.

#include <SDL.h>

#include <stdlib.h>
#include <string.h>

#include "display.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_memory_utils.h"
#include "esp_timer.h"
#include "sdl12_tanmatsu.h"

static char const TAG[] = "sdl-video";

// The panel is 800x480. Smaller modes are scaled up by the PPA.
#define MAX_W 800
#define MAX_H 480

// Kept with the screen surface: the palette as RGB565.
struct private_hwdata {
    Uint16 lut[256];
};

static SDL_Surface* screen;
static Uint16*      pictures[2];  // RGB565, alternating

// A screen in internal RAM, for every mode up to 320x240. It is made at the
// first mode set, when internal RAM is still free, and never freed: the game
// fills internal RAM, so a screen that is freed for another mode does not
// come back.
#define INTERNAL_SCREEN_SIZE (320 * 240)
static void* internal_screen;
static bool  internal_screen_tried;
static unsigned frame_number;  // counts the frames the game has shown
static int          back;         // index of the picture to convert into
static bool         display_ready;
static bool         presented;    // the game has shown a frame in this mode

// A palette change that is not on the panel yet, and since when. One change
// is held back: the game changes the palette and then draws a frame in every
// frame of a damage flash, and that must not cost two pictures. A second
// change without a frame in between is a fade, and shows at once.
static bool    palette_pending;
static int64_t palette_pending_since;

static bool    show_fps;
static int     fps_now;  // frames in the last second
static int     fps_count;
static int64_t fps_second_start;

#ifndef DUKE_RELEASE
static int64_t stat_convert_us;  // 8-bit to RGB565
static int64_t stat_present_us;  // in display_present_async()
static int64_t stat_start;
static int     stat_frames;
#endif

static IRAM_ATTR void convert(Uint16* out, const Uint8* in, const Uint16* lut, int n)
{
    // Four pixels at a time: one 32-bit read and two 32-bit writes instead
    // of four of each. The pictures are in PSRAM, so the number of accesses
    // is what costs.
    int i = 0;
    if ((((uintptr_t)in | (uintptr_t)out) & 3) == 0) {
        for (; i + 4 <= n; i += 4) {
            const uint32_t p = *(const uint32_t*)(in + i);
            uint32_t*      q = (uint32_t*)(out + i);
            q[0] = lut[p & 0xFF] | ((uint32_t)lut[(p >> 8) & 0xFF] << 16);
            q[1] = lut[(p >> 16) & 0xFF] | ((uint32_t)lut[p >> 24] << 16);
        }
    }
    for (; i < n; i++) {
        out[i] = lut[in[i]];
    }
}

// A 3x5 digit font for the frame rate, one bit for each pixel, top row first.
static const Uint16 digit_font[10] = {
    075557, 022222, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717,
};

static void draw_fps(Uint16* picture, int w, int h)
{
    if (w < 40 || h < 20) {
        return;
    }
    char text[8];
    int  len = snprintf(text, sizeof(text), "%d", fps_now);
    for (int c = 0; c < len; c++) {
        const Uint16 glyph = digit_font[text[c] - '0'];
        for (int y = 0; y < 5; y++) {
            for (int x = 0; x < 3; x++) {
                const bool on = (glyph >> (14 - (y * 3 + x))) & 1;
                // Each font pixel is 2x2, on a black box.
                for (int sy = 0; sy < 2; sy++) {
                    Uint16* p = picture + (2 + y * 2 + sy) * w + 2 + c * 8 + x * 2;
                    p[0] = p[1] = on ? 0xFFFF : 0;
                }
            }
        }
    }
}

// Converts the screen into a picture and puts it on the panel.
static void present(void)
{
    if (screen == NULL || !display_ready) {
        return;
    }
#ifndef DUKE_RELEASE
    const int64_t t0 = esp_timer_get_time();
#endif
    Uint16* picture = pictures[back];
    convert(picture, (const Uint8*)screen->pixels, screen->hwdata->lut, screen->w * screen->h);
    if (show_fps) {
        draw_fps(picture, screen->w, screen->h);
    }
#ifndef DUKE_RELEASE
    const int64_t t1 = esp_timer_get_time();
#endif
    // display_present_async() returns once the previous picture is on the
    // panel, so the other picture is free to convert into.
    display_present_async(picture);
    back ^= 1;
    palette_pending = false;
#ifndef DUKE_RELEASE
    stat_convert_us += t1 - t0;
    stat_present_us += esp_timer_get_time() - t1;
#endif
}

void sdl12_video_size(int* w, int* h)
{
    *w = screen ? screen->w : 320;
    *h = screen ? screen->h : 200;
}

void sdl12_video_toggle_fps(void)
{
    show_fps = !show_fps;
}

void sdl12_video_idle(void)
{
    // A single palette change, and no frame for 50 ms: the game is waiting
    // for a key or for a file, with the old colours still on the panel.
    if (palette_pending && presented && esp_timer_get_time() - palette_pending_since > 50000) {
        present();
    }
}

void SDL_FreeSurface(SDL_Surface* s)
{
    // The engine only has the screen surface, which stays.
    (void)s;
}

int SDL_SetColors(SDL_Surface* s, SDL_Color* colors, int first, int ncolors)
{
    if (s == NULL || s->format->palette == NULL) {
        return 0;
    }
    SDL_Palette* p       = s->format->palette;
    bool         changed = false;
    for (int i = 0; i < ncolors && first + i < p->ncolors; i++) {
        const SDL_Color c   = colors[i];
        const Uint16    rgb = (Uint16)(((c.r >> 3) << 11) | ((c.g >> 2) << 5) | (c.b >> 3));
        p->colors[first + i] = c;
        if (s->hwdata->lut[first + i] != rgb) {
            s->hwdata->lut[first + i] = rgb;
            changed                   = true;
        }
    }
    if (changed && s == screen && presented) {
        if (palette_pending) {
            present();  // the second change without a frame: a fade
        } else {
            palette_pending       = true;
            palette_pending_since = esp_timer_get_time();
        }
    }
    return 1;
}

int SDL_SetPalette(SDL_Surface* s, int flags, SDL_Color* colors, int first, int ncolors)
{
    (void)flags;
    return SDL_SetColors(s, colors, first, ncolors);
}

int SDL_LockSurface(SDL_Surface* s)
{
    (void)s;
    return 0;
}

void SDL_UnlockSurface(SDL_Surface* s)
{
    (void)s;
}

// The engine sets a colour key on the window icon, which there is none of.
int SDL_SetColorKey(SDL_Surface* s, Uint32 flag, Uint32 key)
{
    (void)s;
    (void)flag;
    (void)key;
    return 0;
}

int SDL_FillRect(SDL_Surface* dst, SDL_Rect* dstrect, Uint32 color)
{
    if (dst == NULL || dst->pixels == NULL) {
        return 0;
    }
    int x0 = dstrect ? dstrect->x : 0;
    int y0 = dstrect ? dstrect->y : 0;
    int x1 = dstrect ? x0 + dstrect->w : dst->w;
    int y1 = dstrect ? y0 + dstrect->h : dst->h;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > dst->w) x1 = dst->w;
    if (y1 > dst->h) y1 = dst->h;
    for (int y = y0; y < y1 && x1 > x0; y++) {
        memset((Uint8*)dst->pixels + y * dst->pitch + x0, (int)color, (size_t)(x1 - x0));
    }
    return 0;
}

// The end of a frame. The engine always means the whole screen.
void SDL_UpdateRect(SDL_Surface* s, Sint32 x, Sint32 y, Uint32 w, Uint32 h)
{
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    if (s != screen || !display_ready) {
        return;
    }
    present();
    presented = true;
    frame_number++;

    const int64_t now = esp_timer_get_time();
    fps_count++;
    if (now - fps_second_start >= 1000000) {
        fps_now          = (int)((fps_count * 1000000LL + 500000) / (now - fps_second_start));
        fps_count        = 0;
        fps_second_start = now;
    }
#ifndef DUKE_RELEASE
    // The frame rate in the log every 5 s, and where a frame's time goes.
    stat_frames++;
    if (stat_start == 0) {
        stat_start      = now;
        stat_frames     = 0;
        stat_convert_us = 0;
        stat_present_us = 0;
    } else if (now - stat_start >= 5000000) {
        const double frame_ms   = (now - stat_start) / 1000.0 / stat_frames;
        const double convert_ms = stat_convert_us / 1000.0 / stat_frames;
        const double present_ms = stat_present_us / 1000.0 / stat_frames;
        ESP_LOGI(TAG, "%.1f fps at %dx%d: %.1f ms a frame, %.1f game, %.1f colour conversion, %.1f waiting for the panel",
                 1000.0 / frame_ms, screen->w, screen->h, frame_ms, frame_ms - convert_ms - present_ms, convert_ms,
                 present_ms);
        stat_start      = now;
        stat_frames     = 0;
        stat_convert_us = 0;
        stat_present_us = 0;
    }
#endif
}

unsigned sdl12_video_frame_number(void)
{
    return frame_number;
}

#ifndef DUKE_RELEASE
const uint16_t* sdl12_video_last_picture(int* w, int* h)
{
    if (screen == NULL || !display_ready || !presented) {
        return NULL;
    }
    *w = screen->w;
    *h = screen->h;
    return pictures[back ^ 1];
}
#endif

int SDL_Flip(SDL_Surface* s)
{
    SDL_UpdateRect(s, 0, 0, 0, 0);
    return 0;
}

int SDL_VideoModeOK(int width, int height, int bpp, Uint32 flags)
{
    (void)flags;
    return (bpp == 8 && width >= 320 && height >= 200 && width <= MAX_W && height <= MAX_H) ? 8 : 0;
}

// The modes the game offers in its video menu, besides the ones the engine
// always lists (320x200, 640x350 and 640x480 of them fit the panel). The
// engine draws every mode for a 4:3 monitor, so the modes with the panel's
// own 5:3 shape (400x240, 800x480) are not here: they would show stretched.
SDL_Rect** SDL_ListModes(SDL_PixelFormat* format, Uint32 flags)
{
    (void)format;
    (void)flags;
    static SDL_Rect modes[] = {
        {0, 0, 640, 480},
        {0, 0, 640, 400},
        {0, 0, 320, 240},
        {0, 0, 320, 200},
    };
    static SDL_Rect* list[] = {&modes[0], &modes[1], &modes[2], &modes[3], NULL};
    return list;
}

// How tall a pixel of a mode is, as a part of its width. The engine draws
// every mode for a 4:3 monitor (setview() in Engine/src/engine.c): 320x200
// and 640x400 have pixels of 1.2, and round things are round when 320x200
// shows as 640x475 on the panel.
static float pixel_aspect_of(int width, int height)
{
    return (3.0f * (float)width) / (4.0f * (float)height);
}

// Without memory for a new mode the game keeps the mode it has: the engine
// takes the size from the surface it gets (init_new_res_vars() in
// Engine/src/display.c). It stops with an error only when there is no mode
// at all.
SDL_Surface* SDL_SetVideoMode(int width, int height, int bpp, Uint32 flags)
{
    ESP_LOGI(TAG, "Video mode %dx%d asked for", width, height);
    if (!SDL_VideoModeOK(width, height, bpp, flags)) {
        SDL_SetError("Mode %dx%d with %d bits is not supported", width, height, bpp);
        return NULL;
    }

    if (screen == NULL) {
        screen                  = (SDL_Surface*)calloc(1, sizeof(SDL_Surface));
        SDL_PixelFormat* format = (SDL_PixelFormat*)calloc(1, sizeof(SDL_PixelFormat));
        SDL_Palette*     pal    = (SDL_Palette*)calloc(1, sizeof(SDL_Palette));
        SDL_Color*       colors = (SDL_Color*)calloc(256, sizeof(SDL_Color));
        struct private_hwdata* hw =
            (struct private_hwdata*)heap_caps_calloc(1, sizeof(struct private_hwdata), MALLOC_CAP_INTERNAL);
        if (screen == NULL || format == NULL || pal == NULL || colors == NULL || hw == NULL) {
            SDL_SetError("Out of memory");
            screen = NULL;
            return NULL;
        }
        pal->ncolors          = 256;
        pal->colors           = colors;
        format->palette       = pal;
        format->BitsPerPixel  = 8;
        format->BytesPerPixel = 1;
        format->alpha         = 255;
        screen->format        = format;
        screen->hwdata        = hw;
        screen->refcount      = 1;
    }
    const bool had_mode = screen->pixels != NULL;

    // The new screen and pictures, before the old ones go. The engine draws
    // in columns, all over the picture: up to 320x240 that goes to internal
    // RAM, which is several times faster than PSRAM for it.
    if (!internal_screen_tried) {
        internal_screen_tried = true;
        internal_screen       = heap_caps_malloc(INTERNAL_SCREEN_SIZE, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    }
    const size_t size   = (size_t)width * height;
    void*        pixels = (size <= INTERNAL_SCREEN_SIZE) ? internal_screen : NULL;
    if (pixels == NULL) {
        pixels = heap_caps_aligned_alloc(64, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    Uint16* new_pictures[2] = {display_alloc_buffer(width, height), display_alloc_buffer(width, height)};

    esp_err_t res = (pixels != NULL && new_pictures[0] != NULL && new_pictures[1] != NULL) ? ESP_OK : ESP_ERR_NO_MEM;
    if (res == ESP_OK) {
        if (display_ready) {
            display_present_wait();
        }
        display_set_pixel_aspect(pixel_aspect_of(width, height));
        res = display_ready ? display_set_picture_size(width, height) : display_init(width, height);
        if (res != ESP_OK && had_mode) {
            display_set_pixel_aspect(pixel_aspect_of(screen->w, screen->h));
            display_set_picture_size(screen->w, screen->h);
        }
    }
    if (res != ESP_OK) {
        if (pixels != internal_screen) {
            heap_caps_free(pixels);
        }
        heap_caps_free(new_pictures[0]);
        heap_caps_free(new_pictures[1]);
        if (had_mode) {
            ESP_LOGW(TAG, "No %dx%d mode (%s): the game stays in %dx%d", width, height, esp_err_to_name(res),
                     screen->w, screen->h);
            return screen;
        }
        SDL_SetError("No %dx%d mode: %s", width, height, esp_err_to_name(res));
        return NULL;
    }

    if (screen->pixels != pixels && screen->pixels != internal_screen) {
        heap_caps_free(screen->pixels);
    }
    memset(pixels, 0, size);
    screen->pixels = pixels;
    for (int i = 0; i < 2; i++) {
        heap_caps_free(pictures[i]);
        pictures[i] = new_pictures[i];
    }
    display_ready   = true;
    back            = 0;
    presented       = false;
    palette_pending = false;

    screen->flags       = SDL_SWSURFACE | SDL_HWPALETTE | (flags & SDL_FULLSCREEN);
    screen->w           = width;
    screen->h           = height;
    screen->pitch       = (Uint16)width;
    screen->clip_rect.x = 0;
    screen->clip_rect.y = 0;
    screen->clip_rect.w = (Uint16)width;
    screen->clip_rect.h = (Uint16)height;
    ESP_LOGI(TAG, "Video mode %dx%d, screen in %s", width, height,
             esp_ptr_external_ram(screen->pixels) ? "PSRAM" : "internal RAM");
    return screen;
}

SDL_Surface* SDL_GetVideoSurface(void)
{
    return screen;
}

const SDL_VideoInfo* SDL_GetVideoInfo(void)
{
    static SDL_PixelFormat format;
    static SDL_VideoInfo   info;
    format.BitsPerPixel  = 8;
    format.BytesPerPixel = 1;
    info.vfmt            = &format;
    info.current_w       = screen ? screen->w : MAX_W;
    info.current_h       = screen ? screen->h : MAX_H;
    return &info;
}

char* SDL_VideoDriverName(char* namebuf, int maxlen)
{
    if (namebuf != NULL && maxlen > 0) {
        strncpy(namebuf, "tanmatsu", maxlen - 1);
        namebuf[maxlen - 1] = '\0';
    }
    return namebuf;
}

// Window manager: there is no window.

void SDL_WM_SetCaption(const char* title, const char* icon)
{
    (void)title;
    (void)icon;
}

void SDL_WM_SetIcon(SDL_Surface* icon, Uint8* mask)
{
    (void)icon;
    (void)mask;
}

int SDL_WM_ToggleFullScreen(SDL_Surface* surface)
{
    (void)surface;
    return 1;
}

SDL_GrabMode SDL_WM_GrabInput(SDL_GrabMode mode)
{
    static SDL_GrabMode grab = SDL_GRAB_OFF;
    if (mode != SDL_GRAB_QUERY) {
        grab = mode;
    }
    return grab;
}

// Only used for the window icon.
SDL_Surface* SDL_LoadBMP_RW(SDL_RWops* src, int freesrc)
{
    if (src != NULL && freesrc) {
        SDL_RWclose(src);
    }
    SDL_SetError("No BMP support");
    return NULL;
}

// The game's screenshots (F12): an 8-bit BMP file with the palette.
int SDL_SaveBMP_RW(SDL_Surface* s, SDL_RWops* dst, int freedst)
{
    int result = -1;
    if (s != NULL && dst != NULL && s->format->palette != NULL) {
        const Uint32 row    = ((Uint32)s->w + 3) & ~3u;
        const Uint32 offset = 14 + 40 + 256 * 4;
        const Uint32 size   = offset + row * (Uint32)s->h;
        Uint8        head[14 + 40];
        memset(head, 0, sizeof(head));
        head[0] = 'B';
        head[1] = 'M';
        memcpy(head + 2, &size, 4);
        memcpy(head + 10, &offset, 4);
        const Uint32 info_size = 40, colors = 256;
        const Sint32 w = s->w, h = s->h;
        const Uint16 planes = 1, bits = 8;
        memcpy(head + 14, &info_size, 4);
        memcpy(head + 18, &w, 4);
        memcpy(head + 22, &h, 4);
        memcpy(head + 26, &planes, 2);
        memcpy(head + 28, &bits, 2);
        memcpy(head + 46, &colors, 4);
        Uint8 pal[256 * 4];
        for (int i = 0; i < 256; i++) {
            const SDL_Color c = s->format->palette->colors[i];
            pal[i * 4]     = c.b;
            pal[i * 4 + 1] = c.g;
            pal[i * 4 + 2] = c.r;
            pal[i * 4 + 3] = 0;
        }
        result = (SDL_RWwrite(dst, head, sizeof(head), 1) == 1 && SDL_RWwrite(dst, pal, sizeof(pal), 1) == 1) ? 0 : -1;
        static const Uint8 padding[3];
        for (int y = s->h - 1; y >= 0 && result == 0; y--) {  // a BMP file starts with the bottom row
            if (SDL_RWwrite(dst, (const Uint8*)s->pixels + y * s->pitch, (int)s->w, 1) != 1 ||
                (row > (Uint32)s->w && SDL_RWwrite(dst, padding, (int)(row - (Uint32)s->w), 1) != 1)) {
                result = -1;
            }
        }
    }
    if (dst != NULL && freedst) {
        SDL_RWclose(dst);
    }
    return result;
}
