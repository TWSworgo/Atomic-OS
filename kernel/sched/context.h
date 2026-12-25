#ifndef ATOM_SCHED_CONTEXT_H
#define ATOM_SCHED_CONTEXT_H

#include <stdint.h>
#include <stddef.h>

#define ATOM_MAX_THREADS        64
#define ATOM_THREAD_NAME_LEN    32
#define ATOM_DEFAULT_SLICE_NS   4000000ULL  /* 4 ms quantum */

typedef enum {
    THREAD_UNUSED = 0,
    THREAD_NEW,
    THREAD_READY,
    THREAD_RUNNING,
    THREAD_BLOCKED,
    THREAD_SLEEPING,
    THREAD_ZOMBIE
} thread_state_t;

typedef enum {
    THREAD_KIND_KERNEL = 0,
    THREAD_KIND_USER
} thread_kind_t;

/* x86-64 callee-saved context frame for preemptive context switching */
typedef struct {
    uint64_t rbx;
    uint64_t rbp;
    uint64_t r12;
    uint64_t r13;
    uint64_t r14;
    uint64_t r15;
    uint64_t rsp;
    uint64_t rip;
    uint64_t rflags;
} cpu_context_t;

typedef struct {
    uint32_t       tid;
    uint32_t       pid;
    char           name[ATOM_THREAD_NAME_LEN];
    thread_kind_t  kind;
    thread_state_t state;
    int8_t         nice;            /* -20 (highest priority) .. +19 (lowest) */
    uint64_t       vruntime_ns;     /* CFS virtual runtime */
    uint64_t       runtime_ns;      /* Total actual CPU time */
    uint64_t       slice_rem_ns;    /* Remaining time slice before preemption */
    uint64_t       wake_tick;       /* For THREAD_SLEEPING */
    int32_t        exit_code;
    uint64_t       stack_phys;
    uint64_t       stack_size;
    uint64_t       cr3_phys;        /* Per-process address space (0 = kernel) */
    cpu_context_t  ctx;
} atom_thread_t;

typedef struct {
    uint32_t total_threads;
    uint32_t ready_threads;
    uint32_t running_tid;
    uint32_t sleeping_threads;
    uint32_t blocked_threads;
    uint32_t zombie_threads;
    uint64_t context_switches;
    uint64_t total_ticks;
} sched_v2_stats_t;

void sched_v2_init(void);

int  sched_v2_create_thread(const char *name, uint32_t pid, thread_kind_t kind,
                            int8_t nice, uint64_t entry_rip, uint64_t rsp,
                            uint64_t cr3_phys, uint32_t *out_tid);

/* CFS scheduler core operations */
uint32_t sched_v2_pick_next(void);
int      sched_v2_tick(uint64_t delta_ns);  /* Returns 1 if preemption switch occurred */
int      sched_v2_yield(void);

/* State transitions */
int sched_v2_block(uint32_t tid);
int sched_v2_unblock(uint32_t tid);
int sched_v2_sleep(uint32_t tid, uint64_t wake_tick);
uint32_t sched_v2_wake_expired(uint64_t now_tick);
int sched_v2_exit(uint32_t tid, int32_t exit_code);
uint32_t sched_v2_reap_zombies(void);

/* Low-level register context switch (no-op stub in host unit tests) */
void atom_context_switch(cpu_context_t *prev, const cpu_context_t *next);

/* Diagnostics for UI / System Monitor */
const atom_thread_t *sched_v2_get_thread(uint32_t tid);
void sched_v2_get_stats(sched_v2_stats_t *out);

#endif /* ATOM_SCHED_CONTEXT_H */
