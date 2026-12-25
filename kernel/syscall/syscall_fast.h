#ifndef ATOM_SYSCALL_FAST_H
#define ATOM_SYSCALL_FAST_H

#include <stdint.h>
#include <stddef.h>

#define MSR_EFER          0xC0000080U
#define MSR_STAR          0xC0000081U
#define MSR_LSTAR         0xC0000082U
#define MSR_FMASK         0xC0000084U

#define EFER_SCE          (1ULL << 0)
#define RFLAGS_TF         (1ULL << 8)
#define RFLAGS_IF         (1ULL << 9)
#define RFLAGS_DF         (1ULL << 10)
#define RFLAGS_AC         (1ULL << 18)

#define STAR_KERNEL_CS    0x0008ULL
#define STAR_SYSRET_BASE  0x0010ULL
#define STAR_VALUE        ((STAR_SYSRET_BASE << 48) | (STAR_KERNEL_CS << 32))
#define FMASK_VALUE       (RFLAGS_IF | RFLAGS_DF | RFLAGS_TF | RFLAGS_AC)

#define SYS_UPTIME_MS     1
#define SYS_MEM_TOTAL_KB  2
#define SYS_MEM_USED_KB   3
#define SYS_LOG           4
#define SYS_MEM_FREE_KB   5
#define SYS_MMAP          6
#define SYS_MUNMAP        7
#define SYS_URING_SETUP   16
#define SYS_URING_SUBMIT  17
#define SYS_URING_POLL    18

#define SYS_MAX_NUM       64
#define ATOM_ENOSYS       (-38LL)
#define ATOM_EFAULT       (-14LL)
#define ATOM_EINVAL       (-22LL)

typedef struct {
    uint64_t rax;
    uint64_t rdi;
    uint64_t rsi;
    uint64_t rdx;
    uint64_t r10;
    uint64_t r8;
    uint64_t r9;
} syscall_regs_t;

typedef int64_t (*syscall_fn_t)(const syscall_regs_t *regs);

typedef struct {
    uint64_t total_calls;
    uint64_t invalid_calls;
    uint64_t star_msr;
    uint64_t lstar_msr;
    uint64_t fmask_msr;
} syscall_stats_t;

void    syscall_fast_init(uint64_t lstar_entry_addr);
int     syscall_register(uint32_t nr, syscall_fn_t handler);
int64_t syscall_dispatch_fast(syscall_regs_t *regs);
void    syscall_get_stats(syscall_stats_t *out);

#endif /* ATOM_SYSCALL_FAST_H */
