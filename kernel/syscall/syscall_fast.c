#include "syscall_fast.h"
#include "../mm/pmm.h"

static syscall_fn_t    g_table[SYS_MAX_NUM];
static syscall_stats_t g_stats;

static void write_msr(uint32_t msr, uint64_t val) {
#if defined(__x86_64__) && !defined(ATOM_SYSCALL_HOST_TEST)
    uint32_t lo = (uint32_t)(val & 0xFFFFFFFFULL);
    uint32_t hi = (uint32_t)(val >> 32);
    __asm__ volatile("wrmsr" :: "c"(msr), "a"(lo), "d"(hi) : "memory");
#else
    (void)msr;
    (void)val;
#endif
}

static uint64_t read_msr(uint32_t msr) {
#if defined(__x86_64__) && !defined(ATOM_SYSCALL_HOST_TEST)
    uint32_t lo = 0, hi = 0;
    __asm__ volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));
    return ((uint64_t)hi << 32) | (uint64_t)lo;
#else
    (void)msr;
    return 0;
#endif
}

static int64_t sys_mem_total_handler(const syscall_regs_t *regs) { (void)regs; return (int64_t)pmm_total_kb(); }
static int64_t sys_mem_used_handler(const syscall_regs_t *regs)  { (void)regs; return (int64_t)pmm_used_kb(); }
static int64_t sys_mem_free_handler(const syscall_regs_t *regs)  { (void)regs; return (int64_t)pmm_free_kb(); }

void syscall_fast_init(uint64_t lstar_entry_addr) {
    for (int i = 0; i < SYS_MAX_NUM; i++) g_table[i] = NULL;
    g_stats.total_calls   = 0;
    g_stats.invalid_calls = 0;
    g_stats.star_msr      = STAR_VALUE;
    g_stats.lstar_msr     = lstar_entry_addr;
    g_stats.fmask_msr     = FMASK_VALUE;

    syscall_register(SYS_MEM_TOTAL_KB, sys_mem_total_handler);
    syscall_register(SYS_MEM_USED_KB,  sys_mem_used_handler);
    syscall_register(SYS_MEM_FREE_KB,  sys_mem_free_handler);

    uint64_t efer = read_msr(MSR_EFER);
    write_msr(MSR_EFER,  efer | EFER_SCE);
    write_msr(MSR_STAR,  STAR_VALUE);
    write_msr(MSR_LSTAR, lstar_entry_addr);
    write_msr(MSR_FMASK, FMASK_VALUE);
}

int syscall_register(uint32_t nr, syscall_fn_t handler) {
    if (nr >= SYS_MAX_NUM || !handler) return -1;
    g_table[nr] = handler;
    return 0;
}

int64_t syscall_dispatch_fast(syscall_regs_t *regs) {
    if (!regs) return ATOM_EINVAL;
    g_stats.total_calls++;
    uint64_t nr = regs->rax;
    if (nr >= SYS_MAX_NUM || !g_table[nr]) {
        g_stats.invalid_calls++;
        regs->rax = (uint64_t)ATOM_ENOSYS;
        return ATOM_ENOSYS;
    }
    int64_t ret = g_table[nr](regs);
    regs->rax = (uint64_t)ret;
    return ret;
}

void syscall_get_stats(syscall_stats_t *out) {
    if (out) *out = g_stats;
}
