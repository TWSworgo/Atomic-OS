#include "vmm.h"
#include "zram.h"

static pmm_phys_map_fn g_vmm_phys_map = NULL;

static inline void *v_p2v(uint64_t phys) {
    if (g_vmm_phys_map) return g_vmm_phys_map(phys);
    return (void *)(uintptr_t)phys;
}

static void v_zero(void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0; i < n; i++) p[i] = 0;
}

static void v_copy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0; i < n; i++) d[i] = s[i];
}

void vmm_set_phys_map_fn(pmm_phys_map_fn fn) { g_vmm_phys_map = fn; }

uint8_t vmm_cpu_supports_la57(void) {
#if defined(__x86_64__) && !defined(ATOM_MM_HOST_TEST)
    uint32_t eax = 7, ebx = 0, ecx = 0, edx = 0;
    __asm__ volatile("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx) : "a"(7), "c"(0));
    return (uint8_t)((ecx >> 16) & 1U);
#else
    return 0;
#endif
}

void vmm_invlpg(uint64_t virt_addr) {
#if defined(__x86_64__) && !defined(ATOM_MM_HOST_TEST)
    __asm__ volatile("invlpg (%0)" :: "r"(virt_addr) : "memory");
#else
    (void)virt_addr;
#endif
}

void vmm_switch_space(const vmm_space_t *space) {
#if defined(__x86_64__) && !defined(ATOM_MM_HOST_TEST)
    if (!space || !space->root_phys) return;
    __asm__ volatile("mov %0, %%cr3" :: "r"(space->root_phys) : "memory");
#else
    (void)space;
#endif
}

static uint64_t alloc_zero_table(void) {
    uint64_t phys = pmm_alloc_page();
    if (!phys) return 0;
    v_zero(v_p2v(phys), PMM_PAGE_SIZE);
    return phys;
}

int vmm_create_space(vmm_space_t *space, uint8_t la57) {
    if (!space) return -1;
    v_zero(space, sizeof(*space));
    space->root_phys = alloc_zero_table();
    if (!space->root_phys) return -1;
    space->la57 = la57 ? 1 : 0;
    return 0;
}

static void free_table_recursive(uint64_t table_phys, int level) {
    uint64_t *entries = (uint64_t *)v_p2v(table_phys);
    for (int i = 0; i < 512; i++) {
        uint64_t e = entries[i];
        if (level == 1) {
            if (e & VMM_PTE_PRESENT) pmm_ref_dec(e & VMM_ADDR_MASK);
            else if (e & VMM_PTE_SWAPPED) zram_free_slot((uint32_t)((e >> 12) & 0xFFFFFFFFULL));
        } else if ((e & VMM_PTE_PRESENT) && !(e & VMM_PTE_HUGE)) {
            free_table_recursive(e & VMM_ADDR_MASK, level - 1);
        }
    }
    pmm_free_page(table_phys);
}

void vmm_destroy_space(vmm_space_t *space) {
    if (!space || !space->root_phys) return;
    free_table_recursive(space->root_phys, space->la57 ? 5 : 4);
    v_zero(space, sizeof(*space));
}

static uint64_t *walk_pte(const vmm_space_t *space, uint64_t virt, int create, uint64_t inter_flags) {
    if (!space || !space->root_phys) return NULL;
    int top_level = space->la57 ? 5 : 4;
    uint64_t table_phys = space->root_phys;
    for (int level = top_level; level > 1; level--) {
        uint64_t idx = (virt >> (12 + (level - 1) * 9)) & 0x1FFULL;
        uint64_t *table = (uint64_t *)v_p2v(table_phys);
        uint64_t entry = table[idx];
        if (!(entry & VMM_PTE_PRESENT)) {
            if (!create) return NULL;
            uint64_t next_phys = alloc_zero_table();
            if (!next_phys) return NULL;
            table[idx] = next_phys | VMM_PTE_PRESENT | VMM_PTE_WRITABLE | inter_flags;
            table_phys = next_phys;
        } else {
            if (inter_flags & VMM_PTE_USER) table[idx] |= VMM_PTE_USER;
            table_phys = entry & VMM_ADDR_MASK;
        }
    }
    return &((uint64_t *)v_p2v(table_phys))[(virt >> 12) & 0x1FFULL];
}

uint64_t *vmm_get_pte(const vmm_space_t *space, uint64_t virt) {
    return walk_pte(space, virt, 0, 0);
}

int vmm_map_page(vmm_space_t *space, uint64_t virt, uint64_t phys, uint64_t pte_flags) {
    if (!space) return -1;
    virt &= ~0xFFFULL;
    phys &= VMM_ADDR_MASK;
    uint64_t *pte = walk_pte(space, virt, 1, (pte_flags & VMM_PTE_USER) ? VMM_PTE_USER : 0);
    if (!pte) return -1;
    int was_present = (*pte & VMM_PTE_PRESENT) != 0;
    *pte = phys | (pte_flags & ~VMM_ADDR_MASK) | VMM_PTE_PRESENT;
    if (!was_present) space->mapped_pages++;
    vmm_invlpg(virt);
    return 0;
}

int vmm_unmap_page(vmm_space_t *space, uint64_t virt) {
    if (!space) return -1;
    virt &= ~0xFFFULL;
    uint64_t *pte = walk_pte(space, virt, 0, 0);
    if (!pte) return -1;
    if (*pte & VMM_PTE_PRESENT) {
        pmm_ref_dec(*pte & VMM_ADDR_MASK);
        *pte = 0;
        if (space->mapped_pages > 0) space->mapped_pages--;
        vmm_invlpg(virt);
        return 0;
    }
    if (*pte & VMM_PTE_SWAPPED) {
        zram_free_slot((uint32_t)((*pte >> 12) & 0xFFFFFFFFULL));
        *pte = 0;
        return 0;
    }
    return -1;
}

int vmm_protect_page(vmm_space_t *space, uint64_t virt, uint64_t pte_flags) {
    if (!space) return -1;
    virt &= ~0xFFFULL;
    uint64_t *pte = walk_pte(space, virt, 0, 0);
    if (!pte || !(*pte & VMM_PTE_PRESENT)) return -1;
    *pte = (*pte & VMM_ADDR_MASK) | (pte_flags & ~VMM_ADDR_MASK) | VMM_PTE_PRESENT;
    vmm_invlpg(virt);
    return 0;
}

uint64_t vmm_virt_to_phys(const vmm_space_t *space, uint64_t virt) {
    uint64_t *pte = walk_pte(space, virt, 0, 0);
    if (!pte || !(*pte & VMM_PTE_PRESENT)) return 0;
    return (*pte & VMM_ADDR_MASK) | (virt & 0xFFFULL);
}

static uint64_t prot_to_pte_flags(uint32_t prot) {
    uint64_t f = VMM_PTE_USER;
    if (prot & VMM_PROT_WRITE) f |= VMM_PTE_WRITABLE;
    if (!(prot & VMM_PROT_EXEC)) f |= VMM_PTE_NX;
    return f;
}

static vmm_vma_t *find_vma(vmm_space_t *space, uint64_t addr) {
    for (int i = 0; i < VMM_MAX_VMAS; i++) {
        if (space->vmas[i].in_use && addr >= space->vmas[i].start && addr < space->vmas[i].end)
            return &space->vmas[i];
    }
    return NULL;
}

int vmm_mmap(vmm_space_t *space, uint64_t virt_start, uint64_t length, uint32_t prot, uint32_t flags) {
    if (!space || length == 0) return -1;
    uint64_t start = virt_start & ~0xFFFULL;
    uint64_t end = (virt_start + length + 0xFFFULL) & ~0xFFFULL;
    if (end <= start) return -1;
    for (int i = 0; i < VMM_MAX_VMAS; i++) {
        if (space->vmas[i].in_use && start < space->vmas[i].end && end > space->vmas[i].start) return -1;
    }
    int slot = -1;
    for (int i = 0; i < VMM_MAX_VMAS; i++) if (!space->vmas[i].in_use) { slot = i; break; }
    if (slot < 0) return -1;
    space->vmas[slot].start = start;
    space->vmas[slot].end = end;
    space->vmas[slot].prot = prot;
    space->vmas[slot].flags = flags;
    space->vmas[slot].in_use = 1;
    if (!(flags & VMM_MAP_DEMAND)) {
        uint64_t pte_flags = prot_to_pte_flags(prot);
        for (uint64_t a = start; a < end; a += PMM_PAGE_SIZE) {
            uint64_t phys = pmm_alloc_page();
            if (!phys) return -1;
            v_zero(v_p2v(phys), PMM_PAGE_SIZE);
            if (vmm_map_page(space, a, phys, pte_flags) != 0) { pmm_free_page(phys); return -1; }
        }
    }
    return 0;
}

int vmm_munmap(vmm_space_t *space, uint64_t virt_start, uint64_t length) {
    if (!space || length == 0) return -1;
    uint64_t start = virt_start & ~0xFFFULL;
    uint64_t end = (virt_start + length + 0xFFFULL) & ~0xFFFULL;
    for (uint64_t a = start; a < end; a += PMM_PAGE_SIZE) vmm_unmap_page(space, a);
    for (int i = 0; i < VMM_MAX_VMAS; i++) {
        if (space->vmas[i].in_use && space->vmas[i].start >= start && space->vmas[i].end <= end)
            space->vmas[i].in_use = 0;
    }
    return 0;
}

static int clone_table_cow(uint64_t dst_phys, uint64_t src_phys, int level, uint64_t *mapped_out) {
    uint64_t *dst_tbl = (uint64_t *)v_p2v(dst_phys);
    uint64_t *src_tbl = (uint64_t *)v_p2v(src_phys);
    for (int i = 0; i < 512; i++) {
        uint64_t e = src_tbl[i];
        if (level == 1) {
            if (e & VMM_PTE_PRESENT) {
                uint64_t phys = e & VMM_ADDR_MASK;
                uint64_t flags = e & ~VMM_ADDR_MASK;
                if (flags & VMM_PTE_WRITABLE) {
                    flags = (flags & ~VMM_PTE_WRITABLE) | VMM_PTE_COW;
                    src_tbl[i] = phys | flags;
                }
                dst_tbl[i] = phys | flags;
                pmm_ref_inc(phys);
                (*mapped_out)++;
            } else dst_tbl[i] = 0;
        } else if ((e & VMM_PTE_PRESENT) && !(e & VMM_PTE_HUGE)) {
            uint64_t next_dst = alloc_zero_table();
            if (!next_dst) return -1;
            dst_tbl[i] = next_dst | (e & ~VMM_ADDR_MASK);
            if (clone_table_cow(next_dst, e & VMM_ADDR_MASK, level - 1, mapped_out) != 0) return -1;
        }
    }
    return 0;
}

int vmm_clone_space_cow(vmm_space_t *dst, vmm_space_t *src) {
    if (!dst || !src || !src->root_phys) return -1;
    if (vmm_create_space(dst, src->la57) != 0) return -1;
    for (int i = 0; i < VMM_MAX_VMAS; i++) dst->vmas[i] = src->vmas[i];
    if (clone_table_cow(dst->root_phys, src->root_phys, src->la57 ? 5 : 4, &dst->mapped_pages) != 0) {
        vmm_destroy_space(dst);
        return -1;
    }
    return 0;
}

int vmm_handle_page_fault(vmm_space_t *space, uint64_t fault_addr, uint64_t error_code) {
    if (!space) return -1;
    uint64_t page_addr = fault_addr & ~0xFFFULL;
    vmm_vma_t *vma = find_vma(space, page_addr);
    if (!vma) return -1;
    uint64_t *pte = walk_pte(space, page_addr, 0, 0);

    if ((error_code & VMM_PF_PRESENT) && (error_code & VMM_PF_WRITE)) {
        if (!pte || !(*pte & VMM_PTE_COW)) return -1;
        uint64_t old_phys = *pte & VMM_ADDR_MASK;
        uint64_t new_flags = ((*pte & ~VMM_ADDR_MASK) & ~VMM_PTE_COW) | VMM_PTE_WRITABLE;
        if (pmm_ref_get(old_phys) <= 1) {
            *pte = old_phys | new_flags;
        } else {
            uint64_t new_phys = pmm_alloc_page();
            if (!new_phys) return -1;
            v_copy(v_p2v(new_phys), v_p2v(old_phys), PMM_PAGE_SIZE);
            pmm_ref_dec(old_phys);
            *pte = new_phys | new_flags;
        }
        vmm_invlpg(page_addr);
        space->cow_faults++;
        return 0;
    }

    if (pte && !(*pte & VMM_PTE_PRESENT) && (*pte & VMM_PTE_SWAPPED)) {
        uint32_t slot = (uint32_t)((*pte >> 12) & 0xFFFFFFFFULL);
        uint64_t phys = pmm_alloc_page();
        if (!phys) return -1;
        if (zram_load_page(slot, (uint8_t *)v_p2v(phys)) != 0) { pmm_free_page(phys); return -1; }
        zram_free_slot(slot);
        *pte = phys | prot_to_pte_flags(vma->prot) | VMM_PTE_PRESENT;
        space->mapped_pages++;
        space->swap_in_faults++;
        vmm_invlpg(page_addr);
        return 0;
    }

    if (!(error_code & VMM_PF_PRESENT) && (vma->flags & VMM_MAP_DEMAND)) {
        if ((error_code & VMM_PF_WRITE) && !(vma->prot & VMM_PROT_WRITE)) return -1;
        uint64_t phys = pmm_alloc_page();
        if (!phys) return -1;
        v_zero(v_p2v(phys), PMM_PAGE_SIZE);
        if (vmm_map_page(space, page_addr, phys, prot_to_pte_flags(vma->prot)) != 0) {
            pmm_free_page(phys);
            return -1;
        }
        space->demand_faults++;
        return 0;
    }
    return -1;
}
