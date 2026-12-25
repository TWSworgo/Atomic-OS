#ifndef ATOM_MM_ZRAM_H
#define ATOM_MM_ZRAM_H

#include <stdint.h>
#include <stddef.h>

#define ZRAM_MAX_SLOTS 256
#define ZRAM_INVALID_SLOT 0xFFFFFFFFU

typedef struct {
    uint32_t used_slots;
    uint32_t zero_pages;
    uint64_t raw_bytes_stored;
    uint64_t compressed_bytes_stored;
} zram_stats_t;

void zram_init(void);
uint32_t zram_store_page(const uint8_t *page_data);
int zram_load_page(uint32_t slot, uint8_t *out_page);
void zram_free_slot(uint32_t slot);
void zram_get_stats(zram_stats_t *out);

#endif /* ATOM_MM_ZRAM_H */
