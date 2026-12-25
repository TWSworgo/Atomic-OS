#include "userspace.h"
#include "tss.h"

static pmm_phys_map_fn g_us_phys_map = NULL;

static inline void *u_p2v(uint64_t phys) {
    if (g_us_phys_map) return g_us_phys_map(phys);
    return (void *)(uintptr_t)phys;
}

static void u_zero(void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0; i < n; i++) p[i] = 0;
}

static void u_copy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0; i < n; i++) d[i] = s[i];
}

void uspace_set_phys_map_fn(pmm_phys_map_fn fn) { g_us_phys_map = fn; }

static int is_canonical_user_range(uint64_t start, size_t len) {
    if (len == 0 || start < USER_SPACE_MIN) return 0;
    uint64_t end = start + (uint64_t)len;
    if (end < start) return 0;
    if (end - 1ULL > USER_SPACE_MAX) return 0;
    return 1;
}

int uspace_create(user_space_t *us, uint32_t pid, uint32_t uid, uint32_t gid, uint8_t la57) {
    if (!us) return -1;
    u_zero(us, sizeof(*us));
    if (vmm_create_space(&us->vmm, la57) != 0) return -1;
    uint64_t kstack_phys = pmm_alloc_order(1);
    if (!kstack_phys) { vmm_destroy_space(&us->vmm); return -1; }
    u_zero(u_p2v(kstack_phys), KERNEL_STACK_PAGES * PMM_PAGE_SIZE);

    uint64_t ustack_size  = (uint64_t)USER_STACK_PAGES * PMM_PAGE_SIZE;
    uint64_t ustack_start = USER_STACK_TOP - ustack_size;
    if (vmm_mmap(&us->vmm, ustack_start, ustack_size,
                 VMM_PROT_READ | VMM_PROT_WRITE,
                 VMM_MAP_ANONYMOUS | VMM_MAP_PRIVATE) != 0) {
        pmm_free_order(kstack_phys, 1);
        vmm_destroy_space(&us->vmm);
        return -1;
    }
    us->pid = pid;
    us->uid = uid;
    us->gid = gid;
    us->kstack_phys = kstack_phys;
    us->kstack_top  = kstack_phys + (uint64_t)KERNEL_STACK_PAGES * PMM_PAGE_SIZE;
    us->user_rsp    = USER_STACK_TOP;
    us->state       = USPACE_CREATED;
    return 0;
}

void uspace_destroy(user_space_t *us) {
    if (!us) return;
    vmm_destroy_space(&us->vmm);
    if (us->kstack_phys) pmm_free_order(us->kstack_phys, 1);
    u_zero(us, sizeof(*us));
}

static int map_user_segment(user_space_t *us, uint64_t virt_addr,
                            const uint8_t *src, size_t len,
                            uint32_t prot, uint64_t pte_flags) {
    if (!us || !is_canonical_user_range(virt_addr, len)) return -1;
    uint64_t start = virt_addr & ~0xFFFULL;
    uint64_t end   = (virt_addr + (uint64_t)len + 0xFFFULL) & ~0xFFFULL;
    if (end <= start) return -1;
    if (vmm_mmap(&us->vmm, start, end - start, prot,
                 VMM_MAP_ANONYMOUS | VMM_MAP_PRIVATE | VMM_MAP_FIXED) != 0) return -1;
    size_t copied = 0;
    for (uint64_t page = start; page < end; page += PMM_PAGE_SIZE) {
        uint64_t phys = vmm_virt_to_phys(&us->vmm, page);
        if (!phys) return -1;
        if (src && copied < len) {
            uint64_t page_off = (page == start) ? (virt_addr & 0xFFFULL) : 0;
            size_t avail = PMM_PAGE_SIZE - (size_t)page_off;
            size_t chunk = (len - copied) < avail ? (len - copied) : avail;
            u_copy((uint8_t *)u_p2v(phys) + page_off, src + copied, chunk);
            copied += chunk;
        }
        vmm_protect_page(&us->vmm, page, pte_flags);
    }
    return 0;
}

int uspace_map_code(user_space_t *us, uint64_t virt_addr, const uint8_t *code, size_t len) {
    if (map_user_segment(us, virt_addr, code, len,
                         VMM_PROT_READ | VMM_PROT_EXEC, VMM_PTE_USER) != 0) return -1;
    us->user_entry = virt_addr;
    us->state = USPACE_READY;
    return 0;
}

int uspace_map_data(user_space_t *us, uint64_t virt_addr, const uint8_t *data, size_t len, int writable) {
    uint32_t prot  = VMM_PROT_READ | (writable ? VMM_PROT_WRITE : 0);
    uint64_t flags = VMM_PTE_USER | VMM_PTE_NX | (writable ? VMM_PTE_WRITABLE : 0);
    return map_user_segment(us, virt_addr, data, len, prot, flags);
}

int uspace_clone_cow(user_space_t *dst, user_space_t *src, uint32_t new_pid) {
    if (!dst || !src) return -1;
    u_zero(dst, sizeof(*dst));
    if (vmm_clone_space_cow(&dst->vmm, &src->vmm) != 0) return -1;
    uint64_t kstack_phys = pmm_alloc_order(1);
    if (!kstack_phys) { vmm_destroy_space(&dst->vmm); return -1; }
    u_zero(u_p2v(kstack_phys), KERNEL_STACK_PAGES * PMM_PAGE_SIZE);
    dst->pid = new_pid;
    dst->uid = src->uid;
    dst->gid = src->gid;
    dst->kstack_phys = kstack_phys;
    dst->kstack_top  = kstack_phys + (uint64_t)KERNEL_STACK_PAGES * PMM_PAGE_SIZE;
    dst->user_entry  = src->user_entry;
    dst->user_rsp    = src->user_rsp;
    dst->state       = USPACE_READY;
    return 0;
}

int uspace_validate_user_ptr(const user_space_t *us, uint64_t user_ptr, size_t len, int require_write) {
    if (!us || !is_canonical_user_range(user_ptr, len)) return 0;
    uint64_t start = user_ptr & ~0xFFFULL;
    uint64_t end   = (user_ptr + (uint64_t)len + 0xFFFULL) & ~0xFFFULL;
    for (uint64_t page = start; page < end; page += PMM_PAGE_SIZE) {
        uint64_t *pte = vmm_get_pte(&us->vmm, page);
        if (!pte || !(*pte & VMM_PTE_PRESENT)) return 0;
        if (!(*pte & VMM_PTE_USER)) return 0;
        if (require_write && !(*pte & VMM_PTE_WRITABLE)) return 0;
    }
    return 1;
}

void uspace_activate(const user_space_t *us) {
    if (!us) return;
    tss_set_kernel_stack(us->kstack_top);
    vmm_switch_space(&us->vmm);
}

void uspace_enter_ring3(uint64_t entry_rip, uint64_t user_rsp) {
#if defined(__x86_64__) && !defined(ATOM_PROC_HOST_TEST)
    __asm__ volatile(
        "movw %w0, %%ax\n\t"
        "movw %%ax, %%ds\n\t"
        "movw %%ax, %%es\n\t"
        "movw %%ax, %%fs\n\t"
        "movw %%ax, %%gs\n\t"
        "pushq %0\n\t"
        "pushq %1\n\t"
        "pushq $0x202\n\t"
        "pushq %2\n\t"
        "pushq %3\n\t"
        "iretq\n\t"
        :: "r"((uint64_t)GDT_USER_DS), "r"(user_rsp),
           "r"((uint64_t)GDT_USER_CS), "r"(entry_rip)
        : "rax", "memory"
    );
#else
    (void)entry_rip;
    (void)user_rsp;
#endif
}
