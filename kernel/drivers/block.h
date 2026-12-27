#ifndef ATOM_DRIVERS_BLOCK_H
#define ATOM_DRIVERS_BLOCK_H

#include <stdint.h>
#include <stddef.h>

#define ATOM_MAX_BLOCK_DEVS     16
#define ATOM_BLOCK_NAME_LEN     24

typedef int (*block_io_fn)(void *ctx, uint64_t lba, uint32_t count, void *buf);

typedef struct {
    char        name[ATOM_BLOCK_NAME_LEN];
    uint32_t    sector_size;
    uint64_t    sector_count;
    void       *ctx;
    block_io_fn read;
    block_io_fn write;
    int         active;
} block_device_t;

void block_init(void);
int  block_register(const char *name, uint32_t sector_size, uint64_t sector_count,
                    void *ctx, block_io_fn read_fn, block_io_fn write_fn, uint32_t *out_id);
uint32_t block_count(void);
const block_device_t *block_get(uint32_t id);
const block_device_t *block_find(const char *name);
int  block_read(const block_device_t *dev, uint64_t lba, uint32_t count, void *buf);
int  block_write(const block_device_t *dev, uint64_t lba, uint32_t count, const void *buf);

#endif /* ATOM_DRIVERS_BLOCK_H */
