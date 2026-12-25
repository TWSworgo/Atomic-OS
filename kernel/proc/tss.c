#include "tss.h"

static uint64_t  g_gdt[GDT_NUM_ENTRIES];
static gdt_ptr_t g_gdt_ptr;
static tss64_t   g_tss;

static void t_zero(void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0; i < n; i++) p[i] = 0;
}

static uint64_t make_seg_desc(uint8_t access, uint8_t flags) {
    gdt_entry_t e;
    e.limit_low   = 0xFFFF;
    e.base_low    = 0;
    e.base_mid    = 0;
    e.access      = access;
    e.granularity = (uint8_t)((flags & 0xF0) | 0x0F);
    e.base_high   = 0;
    uint64_t raw = 0;
    const uint8_t *s = (const uint8_t *)&e;
    uint8_t *d = (uint8_t *)&raw;
    for (size_t i = 0; i < sizeof(raw); i++) d[i] = s[i];
    return raw;
}

static void write_tss_desc(int slot, uint64_t base, uint32_t limit) {
    gdt_tss_entry_t td;
    td.limit_low   = (uint16_t)(limit & 0xFFFFU);
    td.base_low    = (uint16_t)(base & 0xFFFFULL);
    td.base_mid    = (uint8_t)((base >> 16) & 0xFFULL);
    td.access      = 0x89;
    td.granularity = (uint8_t)((limit >> 16) & 0x0FU);
    td.base_high   = (uint8_t)((base >> 24) & 0xFFULL);
    td.base_upper  = (uint32_t)((base >> 32) & 0xFFFFFFFFULL);
    td.reserved    = 0;
    uint8_t *dst = (uint8_t *)&g_gdt[slot];
    const uint8_t *src = (const uint8_t *)&td;
    for (size_t i = 0; i < sizeof(td); i++) dst[i] = src[i];
}

static void load_gdt_and_tss(void) {
#if defined(__x86_64__) && !defined(ATOM_PROC_HOST_TEST)
    __asm__ volatile(
        "lgdt (%0)\n\t"
        "pushq $0x08\n\t"
        "leaq 1f(%%rip), %%rax\n\t"
        "pushq %%rax\n\t"
        "lretq\n\t"
        "1:\n\t"
        "movw $0x10, %%ax\n\t"
        "movw %%ax, %%ds\n\t"
        "movw %%ax, %%es\n\t"
        "movw %%ax, %%fs\n\t"
        "movw %%ax, %%gs\n\t"
        "movw %%ax, %%ss\n\t"
        "movw $0x28, %%ax\n\t"
        "ltr %%ax\n\t"
        :: "r"(&g_gdt_ptr) : "rax", "memory"
    );
#endif
}

void gdt_tss_init(uint64_t kernel_rsp0, uint64_t ist1_double_fault, uint64_t ist2_nmi) {
    t_zero(g_gdt, sizeof(g_gdt));
    t_zero(&g_tss, sizeof(g_tss));
    g_gdt[0] = 0;
    g_gdt[1] = make_seg_desc(0x9A, 0xA0);
    g_gdt[2] = make_seg_desc(0x92, 0xC0);
    g_gdt[3] = make_seg_desc(0xF2, 0xC0);
    g_gdt[4] = make_seg_desc(0xFA, 0xA0);
    g_tss.rsp0 = kernel_rsp0;
    g_tss.ist[0] = ist1_double_fault;
    g_tss.ist[1] = ist2_nmi;
    g_tss.iopb_offset = (uint16_t)sizeof(tss64_t);
    write_tss_desc(5, (uint64_t)(uintptr_t)&g_tss, (uint32_t)(sizeof(tss64_t) - 1));
    g_gdt_ptr.limit = (uint16_t)(sizeof(g_gdt) - 1);
    g_gdt_ptr.base  = (uint64_t)(uintptr_t)&g_gdt[0];
    load_gdt_and_tss();
}

void tss_set_kernel_stack(uint64_t rsp0) { g_tss.rsp0 = rsp0; }
const tss64_t *tss_get_active(void) { return &g_tss; }
const gdt_ptr_t *gdt_get_ptr(void) { return &g_gdt_ptr; }
uint64_t gdt_get_entry_raw(int index) {
    return (index >= 0 && index < GDT_NUM_ENTRIES) ? g_gdt[index] : 0;
}
