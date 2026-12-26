#include "uefi_boot.h"

int uefi_validate_boot_info(const atom_boot_info_t *info) {
    if (!info) return -1;
    if (info->magic != ATOM_UEFI_BOOT_MAGIC) return -1;
    if (info->mmap_count == 0 || info->mmap_count > ATOM_UEFI_MAX_MMAP) return -1;
    if (info->fb.width == 0 || info->fb.height == 0 || info->fb.bpp < 24) return -1;
    return 0;
}

void uefi_summarize_memory(const atom_boot_info_t *info, uefi_mem_summary_t *out) {
    if (!out) return;
    out->total_usable_bytes   = 0;
    out->total_reclaim_bytes  = 0;
    out->largest_usable_start = 0;
    out->largest_usable_bytes = 0;
    out->usable_regions       = 0;

    if (!info || info->mmap_count > ATOM_UEFI_MAX_MMAP) return;

    for (uint32_t i = 0; i < info->mmap_count; i++) {
        const uefi_mmap_entry_t *e = &info->mmap[i];
        uint64_t bytes = e->page_count * 4096ULL;
        if (e->kind == UEFI_MEM_USABLE) {
            out->total_usable_bytes += bytes;
            out->usable_regions++;
            if (bytes > out->largest_usable_bytes) {
                out->largest_usable_bytes = bytes;
                out->largest_usable_start = e->phys_start;
            }
        } else if (e->kind == UEFI_MEM_ACPI_RECLAIM) {
            out->total_reclaim_bytes += bytes;
        }
    }
}
