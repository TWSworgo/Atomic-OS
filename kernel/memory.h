#ifndef ATOM_MEMORY_H
#define ATOM_MEMORY_H

#include "types.h"

typedef struct {
    uint64_t fb_addr;
    uint32_t fb_width;
    uint32_t fb_height;
    uint32_t fb_pitch;
    uint8_t  fb_bpp;
    uint64_t mod_wallpaper_addr;
    uint64_t mod_wallpaper_size;
    uint64_t total_ram_bytes;
} mb2_boot_info_t;

void     mb2_parse(uint64_t mb2_info_addr, mb2_boot_info_t* out);
void     mem_init(uint64_t heap_start, uint64_t total_ram_bytes);
void*    akmalloc(size_t size);
void*    akcalloc(size_t count, size_t size);
void     akfree(void* ptr);

uint64_t mem_total_kb(void);
uint64_t mem_used_kb(void);
uint64_t mem_free_kb(void);

#endif
