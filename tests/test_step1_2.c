#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>

#include "tss.h"
#include "userspace.h"
#include "../mm/pmm.h"
#include "../mm/zram.h"
#include "../mm/slab.h"

extern void slab_set_phys_map_fn(pmm_phys_map_fn fn);

#define ARENA_SIZE (64ULL * 1024ULL * 1024ULL)
static uint8_t *g_arena = NULL;

static void *host_phys_map(uint64_t phys) {
    assert(phys < ARENA_SIZE);
    return (void *)(g_arena + phys);
}

static void test_gdt_tss(void) {
    gdt_tss_init(0xFFFF800000200000ULL, 0xFFFF800000210000ULL, 0xFFFF800000220000ULL);
    assert(GDT_SEL_KERNEL_CODE == 0x08);
    assert(GDT_SEL_KERNEL_DATA == 0x10);
    assert(GDT_SEL_USER_DATA   == 0x18 && GDT_USER_DS == 0x1B);
    assert(GDT_SEL_USER_CODE   == 0x20 && GDT_USER_CS == 0x23);
    assert(GDT_SEL_TSS         == 0x28);

    const gdt_ptr_t *gp = gdt_get_ptr();
    assert(gp->limit == (GDT_NUM_ENTRIES * 8) - 1);
    assert(gdt_get_entry_raw(0) == 0);

    uint64_t ucode = gdt_get_entry_raw(4);
    assert(((ucode >> 40) & 0xF0) == 0xF0);
    assert(((ucode >> 48) & 0x20) == 0x20);

    const tss64_t *tss = tss_get_active();
    assert(tss->rsp0 == 0xFFFF800000200000ULL);
    assert(tss->ist[0] == 0xFFFF800000210000ULL);
    assert(tss->ist[1] == 0xFFFF800000220000ULL);
    assert(tss->iopb_offset == sizeof(tss64_t));

    tss_set_kernel_stack(0xFFFF800000300000ULL);
    assert(tss_get_active()->rsp0 == 0xFFFF800000300000ULL);
    fprintf(stderr, "[PASS] 64-bit GDT (Ring 0/3 + STAR ordering) & TSS (IST1/IST2, IOPB)\n");
}

static void test_userspace_isolation(void) {
    user_space_t p1, p2;
    assert(uspace_create(&p1, 1001, 1000, 1000, 0) == 0);

    const uint8_t code[] = { 0x90, 0x90, 0xC3 };
    const uint8_t msg[]  = "Hello Ring 3!";
    uint64_t code_va = 0x0000000000401000ULL;
    uint64_t data_va = 0x0000000000402000ULL;

    assert(uspace_map_code(&p1, code_va, code, sizeof(code)) == 0);
    assert(uspace_map_data(&p1, data_va, msg, sizeof(msg), 1) == 0);

    uint64_t *code_pte = vmm_get_pte(&p1.vmm, code_va);
    uint64_t *data_pte = vmm_get_pte(&p1.vmm, data_va);
    assert(code_pte && (*code_pte & VMM_PTE_USER) && !(*code_pte & VMM_PTE_WRITABLE) && !(*code_pte & VMM_PTE_NX));
    assert(data_pte && (*data_pte & VMM_PTE_USER) &&  (*data_pte & VMM_PTE_WRITABLE) &&  (*data_pte & VMM_PTE_NX));

    assert(uspace_validate_user_ptr(&p1, code_va, sizeof(code), 0) == 1);
    assert(uspace_validate_user_ptr(&p1, code_va, sizeof(code), 1) == 0);
    assert(uspace_validate_user_ptr(&p1, data_va, sizeof(msg), 1) == 1);
    assert(uspace_validate_user_ptr(&p1, 0, 16, 0) == 0);
    assert(uspace_validate_user_ptr(&p1, KERNEL_VIRT_MIN, 16, 0) == 0);
    assert(uspace_validate_user_ptr(&p1, USER_SPACE_MAX - 2, 16, 0) == 0);
    assert(uspace_validate_user_ptr(&p1, USER_STACK_TOP - USER_STACK_PAGES * PMM_PAGE_SIZE - 4096, 8, 1) == 0);

    assert(uspace_clone_cow(&p2, &p1, 1002) == 0);
    assert(p2.vmm.root_phys != p1.vmm.root_phys);
    assert(p2.kstack_phys != p1.kstack_phys);

    uint64_t p1_dphys = vmm_virt_to_phys(&p1.vmm, data_va);
    assert(vmm_virt_to_phys(&p2.vmm, data_va) == p1_dphys);
    assert(vmm_handle_page_fault(&p2.vmm, data_va, VMM_PF_PRESENT | VMM_PF_WRITE | VMM_PF_USER) == 0);
    assert(vmm_virt_to_phys(&p2.vmm, data_va) != p1_dphys);
    assert(uspace_map_data(&p1, KERNEL_VIRT_MIN + 0x1000, msg, sizeof(msg), 1) == -1);

    uspace_destroy(&p2);
    uspace_destroy(&p1);

    pmm_stats_t st;
    pmm_get_stats(&st);
    assert(st.used_frames == 0);
    fprintf(stderr, "[PASS] Ring 3 Address Space, W^X, Guard Page, Ptr Validation & Zero Leaks\n");
}

int main(void) {
    g_arena = (uint8_t *)aligned_alloc(4096, ARENA_SIZE);
    assert(g_arena != NULL);
    memset(g_arena, 0, ARENA_SIZE);

    pmm_set_phys_map_fn(host_phys_map);
    slab_set_phys_map_fn(host_phys_map);
    vmm_set_phys_map_fn(host_phys_map);
    uspace_set_phys_map_fn(host_phys_map);

    pmm_mmap_entry_t mmap[] = {
        { 0x00100000, ARENA_SIZE - 0x00100000, PMM_MEM_AVAILABLE, 0 },
    };
    assert(pmm_init(mmap, 1, 0x00400000, ARENA_SIZE) == 0);
    slab_init();
    zram_init();

    test_gdt_tss();
    test_userspace_isolation();
    free(g_arena);
    return 0;
}
