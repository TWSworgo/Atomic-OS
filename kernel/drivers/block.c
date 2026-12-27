#include "block.h"

static block_device_t g_bdevs[ATOM_MAX_BLOCK_DEVS];
static uint32_t       g_bdev_count = 0;

static int b_streq(const char *a, const char *b) {
    if (!a || !b) return 0;
    size_t i = 0;
    while (a[i] && b[i]) {
        if (a[i] != b[i]) return 0;
        i++;
    }
    return a[i] == b[i];
}

static void b_copy_name(char *dst, const char *src, size_t max_len) {
    size_t i = 0;
    if (src) {
        while (i + 1 < max_len && src[i]) {
            dst[i] = src[i];
            i++;
        }
    }
    dst[i] = '\0';
}

void block_init(void) {
    for (uint32_t i = 0; i < ATOM_MAX_BLOCK_DEVS; i++) {
        g_bdevs[i].active = 0;
        g_bdevs[i].name[0] = '\0';
        g_bdevs[i].sector_size = 0;
        g_bdevs[i].sector_count = 0;
        g_bdevs[i].ctx = NULL;
        g_bdevs[i].read = NULL;
        g_bdevs[i].write = NULL;
    }
    g_bdev_count = 0;
}

int block_register(const char *name, uint32_t sector_size, uint64_t sector_count,
                   void *ctx, block_io_fn read_fn, block_io_fn write_fn, uint32_t *out_id) {
    if (!name || sector_size == 0 || sector_count == 0 || !read_fn) return -1;
    if (g_bdev_count >= ATOM_MAX_BLOCK_DEVS) return -1;

    uint32_t id = g_bdev_count++;
    block_device_t *d = &g_bdevs[id];
    b_copy_name(d->name, name, ATOM_BLOCK_NAME_LEN);
    d->sector_size  = sector_size;
    d->sector_count = sector_count;
    d->ctx          = ctx;
    d->read         = read_fn;
    d->write        = write_fn;
    d->active       = 1;

    if (out_id) *out_id = id;
    return 0;
}

uint32_t block_count(void) {
    return g_bdev_count;
}

const block_device_t *block_get(uint32_t id) {
    if (id >= g_bdev_count || !g_bdevs[id].active) return NULL;
    return &g_bdevs[id];
}

const block_device_t *block_find(const char *name) {
    for (uint32_t i = 0; i < g_bdev_count; i++) {
        if (g_bdevs[i].active && b_streq(g_bdevs[i].name, name)) {
            return &g_bdevs[i];
        }
    }
    return NULL;
}

int block_read(const block_device_t *dev, uint64_t lba, uint32_t count, void *buf) {
    if (!dev || !dev->active || !dev->read || !buf || count == 0) return -1;
    if (lba >= dev->sector_count || (uint64_t)count > (dev->sector_count - lba)) return -1;
    return dev->read(dev->ctx, lba, count, buf);
}

int block_write(const block_device_t *dev, uint64_t lba, uint32_t count, const void *buf) {
    if (!dev || !dev->active || !dev->write || !buf || count == 0) return -1;
    if (lba >= dev->sector_count || (uint64_t)count > (dev->sector_count - lba)) return -1;
    return dev->write(dev->ctx, lba, count, (void *)buf);
}
