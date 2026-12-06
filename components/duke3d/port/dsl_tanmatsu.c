// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The sound driver under the game's mixer (audiolib/multivoc.c), in place of
// upstream's audiolib/dsl.c, which needs SDL_mixer.
//
// MultiVoc mixes "pages" of 256 frames into a ring of pages and expects a
// sound card interrupt to ask for the next one. Here the audio task asks,
// through the SDL audio callback (sdl12_audio.c), which also brings the
// mixer's rate to the codec's.

#include <SDL.h>

#include <stdint.h>
#include <string.h>

#include "audiolib/dsl.h"

extern volatile int MV_MixPage;

static int DSL_ErrorCode = DSL_Ok;
static int started;

static void (*page_callback)(void);
static volatile char* buffer_start;
static int            page_bytes;
static unsigned       sample_rate;
static int            page_left;  // bytes of the current page not played yet

char* DSL_ErrorString(int ErrorNumber) {
    switch (ErrorNumber) {
        case DSL_Warning:
        case DSL_Error:
            return DSL_ErrorString(DSL_ErrorCode);
        case DSL_Ok:
            return "Sound driver ok.";
        case DSL_SDLInitFailure:
            return "Audio initialization failed.";
        case DSL_MixerActive:
            return "The mixer is already running.";
        case DSL_MixerInitFailure:
            return "The mixer did not start.";
        default:
            return "Unknown sound driver error.";
    }
}

int DSL_Init(void) {
    DSL_ErrorCode = DSL_Ok;
    return DSL_Ok;
}

void DSL_Shutdown(void) {
    DSL_StopPlayback();
}

// Called on the audio task, with the audio lock held.
static void fill(void* userdata, Uint8* stream, int len) {
    (void)userdata;
    while (len > 0) {
        if (page_left == 0) {
            page_callback();  // MV_ServiceVoc(): mixes the next page, moves MV_MixPage on
            page_left = page_bytes;
        }
        const int n = len < page_left ? len : page_left;
        memcpy(stream, (const char*)buffer_start + MV_MixPage * page_bytes + (page_bytes - page_left), n);
        stream    += n;
        len       -= n;
        page_left -= n;
    }
}

int DSL_BeginBufferedPlayback(char* BufferStart, int BufferSize, int NumDivisions, unsigned SampleRate, int MixMode,
                              void (*CallBackFunc)(void)) {
    if (started) {
        DSL_ErrorCode = DSL_MixerActive;
        return DSL_Error;
    }

    page_callback = CallBackFunc;
    buffer_start  = BufferStart;
    page_bytes    = BufferSize / NumDivisions;
    sample_rate   = SampleRate;
    page_left     = 0;

    SDL_AudioSpec spec;
    memset(&spec, 0, sizeof(spec));
    spec.freq     = (int)SampleRate;
    spec.format   = (MixMode & SIXTEEN_BIT) ? AUDIO_S16LSB : AUDIO_U8;
    spec.channels = (MixMode & STEREO) ? 2 : 1;
    // One page for each callback.
    spec.samples  = (Uint16)(page_bytes / (spec.channels * ((MixMode & SIXTEEN_BIT) ? 2 : 1)));
    spec.callback = fill;
    if (SDL_OpenAudio(&spec, NULL) < 0) {
        DSL_ErrorCode = DSL_MixerInitFailure;
        return DSL_Error;
    }
    SDL_PauseAudio(0);
    started = 1;
    return DSL_Ok;
}

void DSL_StopPlayback(void) {
    if (started) {
        SDL_CloseAudio();
    }
    started = 0;
}

unsigned DSL_GetPlaybackRate(void) {
    return sample_rate;
}

// MultiVoc brackets its work on the voice lists with these, as it did with
// the sound card's interrupt on DOS. Upstream's SDL driver left them empty,
// and the mixer ran on SDL's audio thread without any lock. Here they take
// the audio lock, which the audio task holds while it mixes a page. The lock
// is recursive: MultiVoc nests these calls.
unsigned long DisableInterrupts(void) {
    SDL_LockAudio();
    return 0;
}

void RestoreInterrupts(unsigned long flags) {
    (void)flags;
    SDL_UnlockAudio();
}

// The game's "this sound is done" callback (TestCallBack() in sounds.c)
// changes the game's count of playing sounds. The sound library calls it
// from the sound task, and from the game task when the game stops a sound.
// Both now do so under the audio lock, which the game's own counting takes
// too (see the patch of sounds.c). Linked with -Wl,--wrap=FX_SetCallBack.
static void (*game_callback)(int32_t);

static void locked_callback(int32_t value) {
    SDL_LockAudio();
    game_callback(value);
    SDL_UnlockAudio();
}

int __real_FX_SetCallBack(void (*function)(int32_t));
int __wrap_FX_SetCallBack(void (*function)(int32_t)) {
    game_callback = function;
    return __real_FX_SetCallBack(function != NULL ? locked_callback : NULL);
}
