#ifndef ATOM_BOOT_UEFI_H
#define ATOM_BOOT_UEFI_H

#include <stdint.h>
#include <stddef.h>

#define ATOM_UEFI_BOOT_MAGIC        0x41544F4D55454649ULL /* "ATOMUEFI" */
#define ATOM_UEFI_MAX_MMAP          64

typedef enum {
    UEFI_MEM_RESERVED = 0,
    UEFI_MEM_USABLE,
    UEFI_MEM_ACPI_RECLAIM,
    UEFI_MEM_ACPI_NVS,
    UEFI_MEM_FRAMEBUFFER,
    UEFI_MEM_KERNEL_RUNTIME
} uefi_mem_kind_t;

typedef struct {
    uint64_t        phys_start;
    uint64_t        page_count; /* 4 KiB pages */
    uefi_mem_kind_t kind;
} uefi_mmap_entry_t;

typedef struct {
    uint64_t fb_phys;
    uint32_t width;
    uint32_t height;
    uint32_t pitch;
    uint32_t bpp;
} uefi_framebuffer_t;

/* Normalized handoff structure passed by UEFI stub (or Multiboot2 bridge) to atom_kernel_main */
typedef struct {
    uint64_t           magic;
    uint32_t           version;
    uint64_t           rsdp_phys;
    uefi_framebuffer_t fb;
    uint32_t           mmap_count;
    uefi_mmap_entry_t  mmap[ATOM_UEFI_MAX_MMAP];
} atom_boot_info_t;

typedef struct {
    uint64_t total_usable_bytes;
    uint64_t total_reclaim_bytes;
    uint64_t largest_usable_start;
    uint64_t largest_usable_bytes;
    uint32_t usable_regions;
} uefi_mem_summary_t;

int  uefi_validate_boot_info(const atom_boot_info_t *info);
void uefi_summarize_memory(const atom_boot_info_t *info, uefi_mem_summary_t *out);

#endif /* ATOM_BOOT_UEFI_H */
