// SPDX-FileCopyrightText: 2027 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The card with the main internal RAM full: where does malloc() put a sector
// buffer then, and does the card take it? FatFs allocates in the same way as
// this test unless CONFIG_FATFS_ALLOC_PREFER_EXTRAM is set. The SPM cannot do
// the card's transfers, but the SD driver sees that only for a buffer on a
// 64-byte boundary; any other one it copies. So the test leaves malloc() just
// two places, both in the SPM and on such a boundary: f_open() takes two blocks
// of 512, the long name's and the sector's. The file is there before and keeps
// its length: a write that fails loses no cluster of the card.
// From tanmatsu-jazz2 0.1.1.

#include "cardtest.h"

#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_memory_utils.h"
#include "sdkconfig.h"
#include "soc/soc.h"

#define CARD_BYTES  100  // less than a sector: by way of FatFs's buffer
#define CARD_ROUNDS 3
#define MAIN_CAPS   (MALLOC_CAP_INTERNAL | MALLOC_CAP_DEFAULT)

static const char TAG[] = "cardtest";

static bool in_spm(uintptr_t at) {
    return at >= SOC_SPM_LOW && at < SOC_SPM_HIGH;
}

static const char* region(uintptr_t at) {
    return at == 0 ? "none" : in_spm(at) ? "SPM" : esp_ptr_external_ram((void*)at) ? "PSRAM" : "main internal RAM";
}

static bool card_round(const char* name, int number) {
    uint8_t out[CARD_BYTES], in[CARD_BYTES] = {0};
    for (int i = 0; i < CARD_BYTES; i++) {
        out[i] = (uint8_t)(number * 31 + i);
    }
    int  fd      = open(name, O_RDWR);
    bool written = fd >= 0 && write(fd, out, sizeof(out)) == sizeof(out);
    written      = fd >= 0 && close(fd) == 0 && written;
    fd           = open(name, O_RDONLY);
    bool same    = fd >= 0 && read(fd, in, sizeof(in)) == sizeof(in) && memcmp(in, out, sizeof(in)) == 0;
    if (fd >= 0) {
        close(fd);
    }
    return written && same;
}

// Takes the free blocks of these regions, from `from` bytes down to `to`; each
// block holds the address of the one before. Returns the bytes.
static size_t card_fill(void*** held, size_t from, size_t to, uint32_t caps) {
    size_t taken = 0;
    for (size_t size = from; size >= to;) {
        void** const block = heap_caps_get_largest_free_block(caps) >= size ? heap_caps_malloc(size, caps) : NULL;
        // malloc()'s caps fit the SPM too, after the main RAM.
        if (block == NULL || (caps == MAIN_CAPS && in_spm((uintptr_t)block))) {
            heap_caps_free(block);
            size /= 2;
            continue;
        }
        *block = *held;
        *held  = block;
        taken += size;
    }
    return taken;
}

void cardtest_run(const char* folder) {
    char name[96];
    snprintf(name, sizeof(name), "%s/cardtest.bin", folder);
    FILE* f     = fopen(name, "wb");
    bool  ready = f != NULL;
    for (int i = 0; ready && i < 1024; i++) {
        ready = fputc(0, f) != EOF;
    }
    ready = f != NULL && fclose(f) == 0 && ready;
    if (!ready || !card_round(name, 0)) {
        ESP_LOGE(TAG, "CARDTEST: FAIL, before the RAM was full");
        remove(name);
        return;
    }
    void* const place[2] = {heap_caps_aligned_alloc(64, 512, MALLOC_CAP_SPM), heap_caps_aligned_alloc(64, 512, MALLOC_CAP_SPM)};
    // All of the main internal RAM that malloc() can give, then the SPM to its
    // last 12 bytes. What is set aside for DMA stays free.
    void**       held     = NULL;
    const size_t main_ram = card_fill(&held, 32768, 512, MAIN_CAPS);
    const size_t dma_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    card_fill(&held, 12 << 8, 12, MALLOC_CAP_SPM);
    heap_caps_free(place[0]);
    heap_caps_free(place[1]);
    // volatile: the compiler may leave out a malloc() that only free() uses.
    void* volatile  long_name = malloc(512);
    void* volatile  sector    = malloc(512);
    const uintptr_t at        = (uintptr_t)sector;
    free(sector);
    free(long_name);
    int passed = 0;
    for (int i = 0; i < CARD_ROUNDS; i++) {
        passed += card_round(name, i + 1) ? 1 : 0;
    }
    while (held != NULL) {
        void** const before = *held;
        heap_caps_free(held);
        held = before;
    }
    remove(name);
#ifdef CONFIG_FATFS_ALLOC_PREFER_EXTRAM
    const char* const setting = "on";
#else
    const char* const setting = "off";
#endif
    ESP_LOGI(TAG, "CARDTEST: PREFER_EXTRAM %s; took %u bytes, for DMA %u free; malloc(512) then gives 0x%08x, %s", setting,
             (unsigned)main_ram, (unsigned)dma_free, (unsigned)at, region(at));
    ESP_LOGI(TAG, "CARDTEST: %s, %d of %d files written and read right",
             !in_spm(at) || at % 64 != 0 ? "SHOWS NOTHING" : passed == CARD_ROUNDS ? "PASS" : "FAIL", passed, CARD_ROUNDS);
}
