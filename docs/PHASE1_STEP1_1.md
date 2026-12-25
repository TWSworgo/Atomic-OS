# Phase 1, Step 1.1 — PMM (Buddy), Slab, VMM (PML4/PML5, Demand Paging, CoW, mmap) & zRAM

This change introduces Atomic OS's real physical and virtual memory management foundation under `kernel/mm/`, keeping full backward compatibility with the existing `kernel/memory.c` ABI (`mem_init`, `akmalloc`, `akcalloc`, `akfree`, `mem_total_kb`, `mem_used_kb`, `mem_free_kb`).

## Added Files
- `kernel/mm/pmm.h`, `kernel/mm/pmm.c` — Buddy Physical Memory Manager (orders 0..10, 4 KiB..4 MiB blocks), Multiboot2 memory map parsing, double-free rejection, and per-frame reference counting for CoW.
- `kernel/mm/slab.h`, `kernel/mm/slab.c` — Slab kernel object allocator (16..2048 B power-of-two caches + Buddy-backed large allocations, `slab_calloc`, `slab_realloc`, `slab_free`).
- `kernel/mm/vmm.h`, `kernel/mm/vmm.c` — Dynamic 4-level (`PML4`) / 5-level (`PML5` via CPUID `LA57`) paging VMM, `vmm_mmap`/`vmm_munmap`, lazy Demand Paging, Copy-on-Write (`vmm_clone_space_cow`), and `vmm_handle_page_fault` (CoW + Demand + zRAM Swap-In).
- `kernel/mm/zram.h`, `kernel/mm/zram.c` — In-memory compressed swap store (zero-page deduplication + byte-run RLE + raw fallback).
- `tests/test_mm.c` — Host-side automated unit test suite (64 MiB simulated RAM).

## Verification
1. Freestanding kernel build (`-ffreestanding -fno-stack-protector -mno-red-zone -O2 -Wall -Wextra -Werror`): **PASS (0 warnings)**.
2. Host unit test suite (`gcc -DATOM_MM_HOST_TEST -O2 -Wall -Wextra -Werror`): **PASS**:
   - PMM Buddy Allocator + Coalescing + Refcount
   - Slab Allocator (small classes, calloc, realloc, large)
   - zRAM Compression (zero-page + RLE roundtrip)
   - VMM (4-level PML4, mmap, Demand Paging, CoW, zRAM Swap-In)
   - Zero leaked frames (5 cached Slab backing pages across active size classes)

## Next Step (Integration)
Add `kernel/mm/*.c` to `Makefile`, then call `pmm_init`, `slab_init`, and `zram_init` from `mem_init()` in `kernel/memory.c`, and wire `vmm_handle_page_fault` into Exception 14 (`Page Fault`) in `kernel/gdt_idt.c`.
