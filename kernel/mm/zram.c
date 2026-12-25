#include "zram.h"
#include "slab.h"
#include "pmm.h"

#define ZRAM_FLAG_NONE 0
#define ZRAM_FLAG_ZERO 1
#define ZRAM_FLAG_RLE  2
#define ZRAM_FLAG_RAW  3

typedef struct {
    uint8_t  in_use;
    uint8_t  mode;
    uint16_t comp_size;
    uint8_t *data;
} zram_slot_t;

static zram_slot_t  g_slots[ZRAM_MAX_SLOTS];
static zram_stats_t g_stats;

static void z_zero(void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0; i < n; i++) p[i] = 0;
}

static void z_copy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0; i < n; i++) d[i] = s[i];
}

void zram_init(void) {
    z_zero(g_slots, sizeof(g_slots));
    z_zero(&g_stats, sizeof(g_stats));
}

static int is_all_zero(const uint8_t *buf, size_t n) {
    for (size_t i = 0; i < n; i++) if (buf[i] != 0) return 0;
    return 1;
}

static size_t rle_compress(const uint8_t *in, size_t n, uint8_t *out, size_t out_cap) {
    size_t i = 0, o = 0;
    while (i < n) {
        uint8_t val = in[i];
        size_t run = 1;
        while (i + run < n && in[i + run] == val && run < 255) run++;
        if (o + 2 > out_cap) return 0;
        out[o++] = (uint8_t)run;
        out[o++] = val;
        i += run;
    }
    return o;
}

static int rle_decompress(const uint8_t *in, size_t in_len, uint8_t *out, size_t out_len) {
    size_t i = 0, o = 0;
    while (i + 1 < in_len) {
        uint8_t run = in[i++];
        uint8_t val = in[i++];
        if (o + run > out_len) return -1;
        for (uint8_t k = 0; k < run; k++) out[o++] = val;
    }
    return (o == out_len) ? 0 : -1;
}

uint32_t zram_store_page(const uint8_t *page_data) {
    if (!page_data) return ZRAM_INVALID_SLOT;
    uint32_t slot = ZRAM_INVALID_SLOT;
    for (uint32_t i = 0; i < ZRAM_MAX_SLOTS; i++) {
        if (!g_slots[i].in_use) { slot = i; break; }
    }
    if (slot == ZRAM_INVALID_SLOT) return ZRAM_INVALID_SLOT;

    if (is_all_zero(page_data, PMM_PAGE_SIZE)) {
        g_slots[slot].in_use = 1;
        g_slots[slot].mode = ZRAM_FLAG_ZERO;
        g_slots[slot].comp_size = 0;
        g_slots[slot].data = NULL;
        g_stats.used_slots++;
        g_stats.zero_pages++;
        g_stats.raw_bytes_stored += PMM_PAGE_SIZE;
        return slot;
    }

    uint8_t tmp[PMM_PAGE_SIZE];
    size_t comp_len = rle_compress(page_data, PMM_PAGE_SIZE, tmp, PMM_PAGE_SIZE);
    if (comp_len > 0 && comp_len < PMM_PAGE_SIZE) {
        uint8_t *buf = (uint8_t *)slab_alloc(comp_len);
        if (!buf) return ZRAM_INVALID_SLOT;
        z_copy(buf, tmp, comp_len);
        g_slots[slot].in_use = 1;
        g_slots[slot].mode = ZRAM_FLAG_RLE;
        g_slots[slot].comp_size = (uint16_t)comp_len;
        g_slots[slot].data = buf;
        g_stats.used_slots++;
        g_stats.raw_bytes_stored += PMM_PAGE_SIZE;
        g_stats.compressed_bytes_stored += comp_len;
        return slot;
    }

    uint8_t *buf = (uint8_t *)slab_alloc(PMM_PAGE_SIZE);
    if (!buf) return ZRAM_INVALID_SLOT;
    z_copy(buf, page_data, PMM_PAGE_SIZE);
    g_slots[slot].in_use = 1;
    g_slots[slot].mode = ZRAM_FLAG_RAW;
    g_slots[slot].comp_size = (uint16_t)PMM_PAGE_SIZE;
    g_slots[slot].data = buf;
    g_stats.used_slots++;
    g_stats.raw_bytes_stored += PMM_PAGE_SIZE;
    g_stats.compressed_bytes_stored += PMM_PAGE_SIZE;
    return slot;
}

int zram_load_page(uint32_t slot, uint8_t *out_page) {
    if (slot >= ZRAM_MAX_SLOTS || !out_page || !g_slots[slot].in_use) return -1;
    if (g_slots[slot].mode == ZRAM_FLAG_ZERO) { z_zero(out_page, PMM_PAGE_SIZE); return 0; }
    if (g_slots[slot].mode == ZRAM_FLAG_RLE)
        return rle_decompress(g_slots[slot].data, g_slots[slot].comp_size, out_page, PMM_PAGE_SIZE);
    if (g_slots[slot].mode == ZRAM_FLAG_RAW) { z_copy(out_page, g_slots[slot].data, PMM_PAGE_SIZE); return 0; }
    return -1;
}

void zram_free_slot(uint32_t slot) {
    if (slot >= ZRAM_MAX_SLOTS || !g_slots[slot].in_use) return;
    if (g_slots[slot].data) { slab_free(g_slots[slot].data); g_slots[slot].data = NULL; }
    if (g_stats.used_slots > 0) g_stats.used_slots--;
    if (g_stats.raw_bytes_stored >= PMM_PAGE_SIZE) g_stats.raw_bytes_stored -= PMM_PAGE_SIZE;
    if (g_slots[slot].mode == ZRAM_FLAG_ZERO) {
        if (g_stats.zero_pages > 0) g_stats.zero_pages--;
    } else if (g_stats.compressed_bytes_stored >= g_slots[slot].comp_size) {
        g_stats.compressed_bytes_stored -= g_slots[slot].comp_size;
    }
    g_slots[slot].in_use = 0;
    g_slots[slot].mode = ZRAM_FLAG_NONE;
    g_slots[slot].comp_size = 0;
}

void zram_get_stats(zram_stats_t *out) {
    if (out) *out = g_stats;
}
