#ifndef ATOM_MM_VMM_H
#define ATOM_MM_VMM_H

#include <stdint.h>
#include <stddef.h>
#include "pmm.h"

#define VMM_PTE_PRESENT   (1ULL << 0)
#define VMM_PTE_WRITABLE  (1ULL << 1)
#define VMM_PTE_USER      (1ULL << 2)
#define VMM_PTE_PWT       (1ULL << 3)
#define VMM_PTE_PCD       (1ULL << 4)
#define VMM_PTE_ACCESSED  (1ULL << 5)
#define VMM_PTE_DIRTY     (1ULL << 6)
#define VMM_PTE_HUGE      (1ULL << 7)
#define VMM_PTE_GLOBAL    (1ULL << 8)
#define VMM_PTE_COW       (1ULL << 9)
#define VMM_PTE_SWAPPED   (1ULL << 10)
#define VMM_PTE_NX        (1ULL << 63)

#define VMM_ADDR_MASK     0x000FFFFFFFFFF000ULL

#define VMM_PROT_NONE     0x00
#define VMM_PROT_READ     0x01
#define VMM_PROT_WRITE    0x02
#define VMM_PROT_EXEC     0x04

#define VMM_MAP_ANONYMOUS 0x01
#define VMM_MAP_PRIVATE   0x02
#define VMM_MAP_SHARED    0x04
#define VMM_MAP_DEMAND    0x08
#define VMM_MAP_FIXED     0x10

#define VMM_MAX_VMAS      64

#define VMM_PF_PRESENT    (1ULL << 0)
#define VMM_PF_WRITE      (1ULL << 1)
#define VMM_PF_USER       (1ULL << 2)

typedef struct {
    uint64_t start;
    uint64_t end;
    uint32_t prot;
    uint32_t flags;
    uint8_t  in_use;
} vmm_vma_t;

typedef struct {
    uint64_t  root_phys;
    uint8_t   la57;
    vmm_vma_t vmas[VMM_MAX_VMAS];
    uint64_t  mapped_pages;
    uint64_t  cow_faults;
    uint64_t  demand_faults;
    uint64_t  swap_in_faults;
} vmm_space_t;

int  vmm_create_space(vmm_space_t *space, uint8_t la57);
void vmm_destroy_space(vmm_space_t *space);
uint8_t vmm_cpu_supports_la57(void);
void    vmm_switch_space(const vmm_space_t *space);
void    vmm_invlpg(uint64_t virt_addr);
int      vmm_map_page(vmm_space_t *space, uint64_t virt, uint64_t phys, uint64_t pte_flags);
int      vmm_unmap_page(vmm_space_t *space, uint64_t virt);
int      vmm_protect_page(vmm_space_t *space, uint64_t virt, uint64_t pte_flags);
uint64_t vmm_virt_to_phys(const vmm_space_t *space, uint64_t virt);
uint64_t *vmm_get_pte(const vmm_space_t *space, uint64_t virt);
int vmm_mmap(vmm_space_t *space, uint64_t virt_start, uint64_t length, uint32_t prot, uint32_t flags);
int vmm_munmap(vmm_space_t *space, uint64_t virt_start, uint64_t length);
int vmm_clone_space_cow(vmm_space_t *dst, vmm_space_t *src);
int vmm_handle_page_fault(vmm_space_t *space, uint64_t fault_addr, uint64_t error_code);
void vmm_set_phys_map_fn(pmm_phys_map_fn fn);

#endif /* ATOM_MM_VMM_H */
