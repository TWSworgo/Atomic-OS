#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>

#include "syscall_fast.h"
#include "io_uring.h"
#include "../mm/pmm.h"
#include "../mm/slab.h"
#include "../proc/tss.h"

extern void slab_set_phys_map_fn(pmm_phys_map_fn fn);

#define ARENA_SIZE (32ULL * 1024ULL * 1024ULL)
static uint8_t *g_arena = NULL;

static void *host_phys_map(uint64_t phys) {
    assert(phys < ARENA_SIZE);
    return (void *)(g_arena + phys);
}

static int64_t mock_echo_add(const syscall_regs_t *regs) {
    return (int64_t)(regs->rdi + regs->rsi + regs->rdx + regs->r10);
}

static void test_syscall_fast(void) {
    syscall_fast_init(0xFFFF800000105000ULL);
    uint64_t kcs = (STAR_VALUE >> 32) & 0xFFFFULL;
    uint64_t ubase = (STAR_VALUE >> 48) & 0xFFFFULL;
    assert(kcs == GDT_SEL_KERNEL_CODE);
    assert(((ubase + 8) | GDT_RPL_USER) == GDT_USER_DS);
    assert(((ubase + 16) | GDT_RPL_USER) == GDT_USER_CS);
    assert((FMASK_VALUE & RFLAGS_IF) != 0);
    assert((FMASK_VALUE & RFLAGS_DF) != 0);

    syscall_regs_t r;
    memset(&r, 0, sizeof(r));
    r.rax = SYS_MEM_TOTAL_KB;
    assert(syscall_dispatch_fast(&r) == (int64_t)pmm_total_kb());

    memset(&r, 0, sizeof(r));
    r.rax = 55;
    assert(syscall_dispatch_fast(&r) == ATOM_ENOSYS);

    assert(syscall_register(40, mock_echo_add) == 0);
    memset(&r, 0, sizeof(r));
    r.rax = 40; r.rdi = 10; r.rsi = 20; r.rdx = 30; r.r10 = 40;
    assert(syscall_dispatch_fast(&r) == 100);

    syscall_stats_t st;
    syscall_get_stats(&st);
    assert(st.total_calls == 3 && st.invalid_calls == 1);
    fprintf(stderr, "[PASS] Fast syscall/sysret MSRs (STAR/LSTAR/FMASK) & dispatcher\n");
}

static void test_io_uring(void) {
    atom_uring_t ring;
    assert(atom_uring_setup(&ring, 3) == -1);
    assert(atom_uring_setup(&ring, 8) == 0);

    uint8_t src[16] = "AtomicOS-ioRing";
    uint8_t dst[16];
    memset(dst, 0xFF, sizeof(dst));

    atom_sqe_t sqe;
    memset(&sqe, 0, sizeof(sqe));
    sqe.opcode = ATOM_IORING_OP_NOP; sqe.user_data = 101;
    assert(atom_uring_push_sqe(&ring, &sqe) == 0);
    sqe.opcode = ATOM_IORING_OP_MEM_STATS; sqe.user_data = 102;
    assert(atom_uring_push_sqe(&ring, &sqe) == 0);
    sqe.opcode = ATOM_IORING_OP_ZERO_BUF; sqe.addr = (uint64_t)(uintptr_t)dst; sqe.len = sizeof(dst); sqe.user_data = 103;
    assert(atom_uring_push_sqe(&ring, &sqe) == 0);
    sqe.opcode = ATOM_IORING_OP_COPY_BUF; sqe.addr = (uint64_t)(uintptr_t)src; sqe.off = (uint64_t)(uintptr_t)dst; sqe.len = sizeof(src); sqe.user_data = 104;
    assert(atom_uring_push_sqe(&ring, &sqe) == 0);

    assert(atom_uring_submit(&ring, 8) == 4);
    atom_cqe_t cqe;
    assert(atom_uring_pop_cqe(&ring, &cqe) == 1 && cqe.user_data == 101 && cqe.res == 0);
    assert(atom_uring_pop_cqe(&ring, &cqe) == 1 && cqe.user_data == 102 && cqe.res == (int32_t)pmm_free_kb());
    assert(atom_uring_pop_cqe(&ring, &cqe) == 1 && cqe.user_data == 103 && cqe.res == 16);
    assert(atom_uring_pop_cqe(&ring, &cqe) == 1 && cqe.user_data == 104 && cqe.res == 16);
    assert(atom_uring_pop_cqe(&ring, &cqe) == 0);
    assert(memcmp(src, dst, sizeof(src)) == 0);

    atom_uring_destroy(&ring);
    slab_stats_t sst;
    slab_get_stats(&sst);
    assert(sst.active_allocs == 0 && sst.used_bytes == 0);
    fprintf(stderr, "[PASS] Async Zero-Copy io_uring (batch submit, CQE poll, zero leaks)\n");
}

int main(void) {
    g_arena = (uint8_t *)aligned_alloc(4096, ARENA_SIZE);
    assert(g_arena != NULL);
    memset(g_arena, 0, ARENA_SIZE);
    pmm_set_phys_map_fn(host_phys_map);
    slab_set_phys_map_fn(host_phys_map);
    pmm_mmap_entry_t mmap[] = { { 0x00100000, ARENA_SIZE - 0x00100000, PMM_MEM_AVAILABLE, 0 } };
    assert(pmm_init(mmap, 1, 0x00400000, ARENA_SIZE) == 0);
    slab_init();
    test_syscall_fast();
    test_io_uring();
    free(g_arena);
    return 0;
}
