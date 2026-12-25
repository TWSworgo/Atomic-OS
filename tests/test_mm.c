#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>

#include "pmm.h"
#include "slab.h"
#include "vmm.h"
#include "zram.h"

extern void slab_set_phys_map_fn(pmm_phys_map_fn fn);

#define ARENA_SIZE (64ULL * 1024ULL * 1024ULL)
static uint8_t *g_arena = NULL;

static void *host_phys_map(uint64_t phys) {
    assert(phys < ARENA_SIZE);
    return (void *)(g_arena + phys);
}

static void test_pmm_buddy(void) {
    pmm_stats_t st0, st1, st2;
    pmm_get_stats(&st0);
    assert(st0.free_frames > 10000);
    assert(st0.used_frames == 0);

    uint64_t p1 = pmm_alloc_page();
    uint64_t p2 = pmm_alloc_page();
    uint64_t p3 = pmm_alloc_order(3);
    assert(p1 && p2 && p3);
    assert(p1 != p2 && p1 != p3 && p2 != p3);
    assert((p3 & ((8ULL * PMM_PAGE_SIZE) - 1ULL)) == 0);

    pmm_get_stats(&st1);
    assert(st1.used_frames == 10);

    pmm_free_page(p1);
    pmm_free_page(p1);
    pmm_free_page(p2);
    pmm_free_order(p3, 3);

    pmm_get_stats(&st2);
    assert(st2.used_frames == 0);
    assert(st2.free_frames == st0.free_frames);

    uint64_t shared = pmm_alloc_page();
    assert(pmm_ref_get(shared) == 1);
    assert(pmm_ref_inc(shared) == 2);
    assert(pmm_ref_dec(shared) == 1);
    pmm_get_stats(&st1);
    assert(st1.used_frames == 1);
    assert(pmm_ref_dec(shared) == 0);
    pmm_get_stats(&st2);
    assert(st2.used_frames == 0);

    fprintf(stderr, "[PASS] PMM Buddy Allocator + Coalescing + Refcount\n");
}

static void test_slab(void) {
    slab_stats_t st;
    void *a = slab_alloc(12);
    void *b = slab_alloc(100);
    void *c = slab_calloc(64, 8);
    void *big = slab_alloc(12288);
    assert(a && b && c && big);

    for (size_t i = 0; i < 64 * 8; i++) assert(((uint8_t *)c)[i] == 0);
    memset(a, 0xAA, 12);
    void *a2 = slab_realloc(a, 200);
    assert(a2 != NULL);
    for (int i = 0; i < 12; i++) assert(((uint8_t *)a2)[i] == 0xAA);

    slab_free(a2);
    slab_free(b);
    slab_free(c);
    slab_free(big);

    slab_get_stats(&st);
    assert(st.active_allocs == 0);
    assert(st.used_bytes == 0);
    fprintf(stderr, "[PASS] Slab Allocator (small classes, calloc, realloc, large)\n");
}

static void test_vmm_demand_cow_swap(void) {
    vmm_space_t parent, child;
    assert(vmm_create_space(&parent, 0) == 0);

    uint64_t base = 0x0000000040000000ULL;
    assert(vmm_mmap(&parent, base, 3 * PMM_PAGE_SIZE,
                    VMM_PROT_READ | VMM_PROT_WRITE,
                    VMM_MAP_ANONYMOUS | VMM_MAP_PRIVATE | VMM_MAP_DEMAND) == 0);

    assert(vmm_virt_to_phys(&parent, base) == 0);
    assert(vmm_handle_page_fault(&parent, base + 128, VMM_PF_WRITE | VMM_PF_USER) == 0);
    assert(parent.demand_faults == 1);

    uint64_t p_phys = vmm_virt_to_phys(&parent, base);
    assert(p_phys != 0);
    strcpy((char *)host_phys_map(p_phys), "AtomicOS-Parent");

    assert(vmm_clone_space_cow(&child, &parent) == 0);
    assert(vmm_virt_to_phys(&child, base) == p_phys);
    assert(pmm_ref_get(p_phys) == 2);

    assert(vmm_handle_page_fault(&child, base, VMM_PF_PRESENT | VMM_PF_WRITE | VMM_PF_USER) == 0);
    assert(child.cow_faults == 1);
    uint64_t c_phys = vmm_virt_to_phys(&child, base);
    assert(c_phys != p_phys);
    strcpy((char *)host_phys_map(c_phys), "AtomicOS-Child");
    assert(strcmp((char *)host_phys_map(p_phys), "AtomicOS-Parent") == 0);
    assert(strcmp((char *)host_phys_map(c_phys), "AtomicOS-Child") == 0);

    uint32_t slot = zram_store_page((const uint8_t *)host_phys_map(p_phys));
    assert(slot != ZRAM_INVALID_SLOT);
    uint64_t *pte = vmm_get_pte(&parent, base);
    assert(pte != NULL);
    pmm_ref_dec(p_phys);
    *pte = ((uint64_t)slot << 12) | VMM_PTE_SWAPPED;
    parent.mapped_pages--;

    assert(vmm_virt_to_phys(&parent, base) == 0);
    assert(vmm_handle_page_fault(&parent, base, VMM_PF_USER) == 0);
    assert(parent.swap_in_faults == 1);
    uint64_t p_restored = vmm_virt_to_phys(&parent, base);
    assert(p_restored != 0);
    assert(strcmp((char *)host_phys_map(p_restored), "AtomicOS-Parent") == 0);

    vmm_destroy_space(&child);
    vmm_destroy_space(&parent);
    fprintf(stderr, "[PASS] VMM (4-level PML4, mmap, Demand Paging, CoW, zRAM Swap-In)\n");
}

static void test_zram(void) {
    uint8_t zero[PMM_PAGE_SIZE];
    uint8_t pat[PMM_PAGE_SIZE];
    uint8_t out[PMM_PAGE_SIZE];
    memset(zero, 0, sizeof(zero));
    for (size_t i = 0; i < PMM_PAGE_SIZE; i++) pat[i] = (uint8_t)((i / 64) & 0xFF);

    uint32_t s0 = zram_store_page(zero);
    uint32_t s1 = zram_store_page(pat);
    assert(s0 != ZRAM_INVALID_SLOT && s1 != ZRAM_INVALID_SLOT);

    assert(zram_load_page(s0, out) == 0 && memcmp(zero, out, PMM_PAGE_SIZE) == 0);
    assert(zram_load_page(s1, out) == 0 && memcmp(pat, out, PMM_PAGE_SIZE) == 0);

    zram_stats_t st;
    zram_get_stats(&st);
    assert(st.zero_pages == 1);
    assert(st.compressed_bytes_stored < PMM_PAGE_SIZE);

    zram_free_slot(s0);
    zram_free_slot(s1);
    zram_get_stats(&st);
    assert(st.used_slots == 0);
    fprintf(stderr, "[PASS] zRAM Compression (zero-page + RLE roundtrip)\n");
}

int main(void) {
    g_arena = (uint8_t *)aligned_alloc(4096, ARENA_SIZE);
    assert(g_arena != NULL);
    memset(g_arena, 0, ARENA_SIZE);

    pmm_set_phys_map_fn(host_phys_map);
    slab_set_phys_map_fn(host_phys_map);
    vmm_set_phys_map_fn(host_phys_map);

    pmm_mmap_entry_t mmap[] = {
        { 0x00000000, 0x0009FC00, PMM_MEM_AVAILABLE, 0 },
        { 0x00100000, ARENA_SIZE - 0x00100000, PMM_MEM_AVAILABLE, 0 },
    };
    assert(pmm_init(mmap, 2, 0x00400000, ARENA_SIZE) == 0);
    pmm_reserve_region(0x00100000, 0x00300000);

    slab_init();
    zram_init();

    test_pmm_buddy();
    test_slab();
    test_zram();
    test_vmm_demand_cow_swap();

    pmm_stats_t final_st;
    pmm_get_stats(&final_st);
    fprintf(stderr, "[INFO] Final PMM used_frames=%llu (cached Slab backing pages)\n",
            (unsigned long long)final_st.used_frames);
    fprintf(stderr, "[PASS] Phase 1 Step 1.1 suite verified! (Usable: %llu MB)\n",
            (unsigned long long)(final_st.total_bytes >> 20));
    free(g_arena);
    return 0;
}
