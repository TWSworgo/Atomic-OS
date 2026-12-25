#ifndef ATOM_MM_PMM_H
#define ATOM_MM_PMM_H

#include <stdint.h>
#include <stddef.h>

#define PMM_PAGE_SIZE      4096ULL
#define PMM_PAGE_SHIFT     12
#define PMM_MAX_ORDER      10      /* Max block = 4 KiB * 2^10 = 4 MiB */
#define PMM_NUM_ORDERS     (PMM_MAX_ORDER + 1)

/* Multiboot2 memory map entry type */
#define PMM_MEM_AVAILABLE  1
#define PMM_MEM_RESERVED   2
#define PMM_MEM_ACPI       3
#define PMM_MEM_NVS        4
#define PMM_MEM_BAD        5

typedef struct {
    uint64_t base;
    uint64_t length;
    uint32_t type;
    uint32_t reserved;
} __attribute__((packed)) pmm_mmap_entry_t;

typedef struct {
    uint64_t total_frames;
    uint64_t usable_frames;
    uint64_t used_frames;
    uint64_t free_frames;
    uint64_t total_bytes;
    uint64_t used_bytes;
    uint64_t free_bytes;
    uint64_t free_blocks[PMM_NUM_ORDERS];
} pmm_stats_t;

int pmm_init(const pmm_mmap_entry_t *entries, size_t entry_count,
             uint64_t meta_base, uint64_t max_phys_addr);
void pmm_reserve_region(uint64_t base, uint64_t size);
uint64_t pmm_alloc_order(uint8_t order);
void pmm_free_order(uint64_t phys_addr, uint8_t order);
uint64_t pmm_alloc_page(void);
void pmm_free_page(uint64_t phys_addr);
uint16_t pmm_ref_inc(uint64_t phys_addr);
uint16_t pmm_ref_dec(uint64_t phys_addr);
uint16_t pmm_ref_get(uint64_t phys_addr);
void pmm_get_stats(pmm_stats_t *out);
uint64_t pmm_metadata_bytes(uint64_t max_phys_addr);
uint64_t pmm_total_kb(void);
uint64_t pmm_used_kb(void);
uint64_t pmm_free_kb(void);

typedef void *(*pmm_phys_map_fn)(uint64_t phys_addr);
void pmm_set_phys_map_fn(pmm_phys_map_fn fn);

#endif /* ATOM_MM_PMM_H */
