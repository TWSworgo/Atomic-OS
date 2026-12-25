#include "context.h"
#include "sync.h"

static atom_thread_t   g_threads[ATOM_MAX_THREADS];
static atom_spinlock_t g_sched_lock;
static uint32_t        g_next_tid = 1;
static int             g_current_idx = -1;
static uint64_t        g_context_switches = 0;
static uint64_t        g_total_ticks = 0;

/* Approximate CFS weight scaling by nice value (-20..+19 -> lower nice grows vruntime slower) */
static uint64_t nice_to_weight(int8_t nice) {
    if (nice < -20) nice = -20;
    if (nice >  19) nice =  19;
    /* Nice 0 -> weight 1024; every -5 ~ 3x faster weight, +5 ~ 1/3 weight */
    static const uint32_t w_table[9] = {
        88761, 29154, 9548, 3121, 1024, 335, 110, 36, 15
    };
    int idx = (nice + 20) / 5;
    if (idx < 0) idx = 0;
    if (idx > 8) idx = 8;
    return (uint64_t)w_table[idx];
}

static uint64_t calc_delta_vruntime(uint64_t delta_ns, int8_t nice) {
    uint64_t w = nice_to_weight(nice);
    return (delta_ns * 1024ULL) / w;
}

static void c_zero(void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0; i < n; i++) p[i] = 0;
}

static void c_copy_name(char *dst, const char *src, size_t max_len) {
    size_t i = 0;
    if (src) {
        while (i + 1 < max_len && src[i]) {
            dst[i] = src[i];
            i++;
        }
    }
    dst[i] = '\0';
}

static int find_idx_by_tid(uint32_t tid) {
    for (int i = 0; i < ATOM_MAX_THREADS; i++) {
        if (g_threads[i].state != THREAD_UNUSED && g_threads[i].tid == tid) {
            return i;
        }
    }
    return -1;
}

static uint64_t min_ready_vruntime(void) {
    uint64_t min_vr = UINT64_MAX;
    for (int i = 0; i < ATOM_MAX_THREADS; i++) {
        if (g_threads[i].state == THREAD_READY || g_threads[i].state == THREAD_RUNNING) {
            if (g_threads[i].vruntime_ns < min_vr) {
                min_vr = g_threads[i].vruntime_ns;
            }
        }
    }
    return (min_vr == UINT64_MAX) ? 0 : min_vr;
}

void atom_context_switch(cpu_context_t *prev, const cpu_context_t *next) {
#if defined(__x86_64__) && !defined(ATOM_SCHED_HOST_TEST)
    __asm__ volatile(
        "movq %%rbx,  0(%0)\n\t"
        "movq %%rbp,  8(%0)\n\t"
        "movq %%r12, 16(%0)\n\t"
        "movq %%r13, 24(%0)\n\t"
        "movq %%r14, 32(%0)\n\t"
        "movq %%r15, 40(%0)\n\t"
        "movq %%rsp, 48(%0)\n\t"
        "leaq 1f(%%rip), %%rax\n\t"
        "movq %%rax, 56(%0)\n\t"
        "pushfq\n\t"
        "popq %%rax\n\t"
        "movq %%rax, 64(%0)\n\t"

        "movq  0(%1), %%rbx\n\t"
        "movq  8(%1), %%rbp\n\t"
        "movq 16(%1), %%r12\n\t"
        "movq 24(%1), %%r13\n\t"
        "movq 32(%1), %%r14\n\t"
        "movq 40(%1), %%r15\n\t"
        "movq 48(%1), %%rsp\n\t"
        "pushq 64(%1)\n\t"
        "popfq\n\t"
        "jmp *56(%1)\n\t"
        "1:\n\t"
        :
        : "r"(prev), "r"(next)
        : "rax", "memory"
    );
#else
    (void)prev;
    (void)next;
#endif
}

void sched_v2_init(void) {
    c_zero(g_threads, sizeof(g_threads));
    atom_spinlock_init(&g_sched_lock);
    g_next_tid         = 1;
    g_current_idx      = -1;
    g_context_switches = 0;
    g_total_ticks      = 0;
}

int sched_v2_create_thread(const char *name, uint32_t pid, thread_kind_t kind,
                           int8_t nice, uint64_t entry_rip, uint64_t rsp,
                           uint64_t cr3_phys, uint32_t *out_tid) {
    atom_spinlock_lock(&g_sched_lock);

    int slot = -1;
    for (int i = 0; i < ATOM_MAX_THREADS; i++) {
        if (g_threads[i].state == THREAD_UNUSED) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        atom_spinlock_unlock(&g_sched_lock);
        return -1;
    }

    uint64_t base_vr = min_ready_vruntime();
    atom_thread_t *t = &g_threads[slot];
    c_zero(t, sizeof(*t));
    t->tid          = g_next_tid++;
    t->pid          = pid;
    c_copy_name(t->name, name, ATOM_THREAD_NAME_LEN);
    t->kind         = kind;
    t->state        = THREAD_READY;
    t->nice         = nice;
    t->vruntime_ns  = base_vr;
    t->slice_rem_ns = ATOM_DEFAULT_SLICE_NS;
    t->cr3_phys     = cr3_phys;
    t->ctx.rip      = entry_rip;
    t->ctx.rsp      = rsp;
    t->ctx.rflags   = 0x202; /* IF enabled */

    if (out_tid) *out_tid = t->tid;
    atom_spinlock_unlock(&g_sched_lock);
    return 0;
}

static int pick_next_idx_locked(void) {
    int best = -1;
    uint64_t best_vr = UINT64_MAX;
    for (int i = 0; i < ATOM_MAX_THREADS; i++) {
        if (g_threads[i].state == THREAD_READY) {
            if (g_threads[i].vruntime_ns < best_vr) {
                best_vr = g_threads[i].vruntime_ns;
                best = i;
            }
        }
    }
    return best;
}

uint32_t sched_v2_pick_next(void) {
    atom_spinlock_lock(&g_sched_lock);
    int next = pick_next_idx_locked();
    if (next < 0) {
        uint32_t cur_tid = (g_current_idx >= 0 && g_threads[g_current_idx].state == THREAD_RUNNING)
                               ? g_threads[g_current_idx].tid : 0;
        atom_spinlock_unlock(&g_sched_lock);
        return cur_tid;
    }

    int prev = g_current_idx;
    if (prev >= 0 && g_threads[prev].state == THREAD_RUNNING) {
        g_threads[prev].state = THREAD_READY;
    }
    g_threads[next].state        = THREAD_RUNNING;
    g_threads[next].slice_rem_ns = ATOM_DEFAULT_SLICE_NS;
    g_current_idx = next;
    g_context_switches++;

    uint32_t chosen_tid = g_threads[next].tid;
    atom_spinlock_unlock(&g_sched_lock);
    return chosen_tid;
}

int sched_v2_tick(uint64_t delta_ns) {
    atom_spinlock_lock(&g_sched_lock);
    g_total_ticks++;

    if (g_current_idx < 0 || g_threads[g_current_idx].state != THREAD_RUNNING) {
        int next = pick_next_idx_locked();
        if (next >= 0) {
            g_threads[next].state = THREAD_RUNNING;
            g_threads[next].slice_rem_ns = ATOM_DEFAULT_SLICE_NS;
            g_current_idx = next;
            g_context_switches++;
            atom_spinlock_unlock(&g_sched_lock);
            return 1;
        }
        atom_spinlock_unlock(&g_sched_lock);
        return 0;
    }

    atom_thread_t *cur = &g_threads[g_current_idx];
    cur->runtime_ns  += delta_ns;
    cur->vruntime_ns += calc_delta_vruntime(delta_ns, cur->nice);

    if (cur->slice_rem_ns > delta_ns) {
        cur->slice_rem_ns -= delta_ns;
    } else {
        cur->slice_rem_ns = 0;
    }

    int next = pick_next_idx_locked();
    if (next >= 0 && (cur->slice_rem_ns == 0 || g_threads[next].vruntime_ns < cur->vruntime_ns)) {
        cur->state = THREAD_READY;
        g_threads[next].state = THREAD_RUNNING;
        g_threads[next].slice_rem_ns = ATOM_DEFAULT_SLICE_NS;
        g_current_idx = next;
        g_context_switches++;
        atom_spinlock_unlock(&g_sched_lock);
        return 1;
    }

    atom_spinlock_unlock(&g_sched_lock);
    return 0;
}

int sched_v2_yield(void) {
    uint32_t next = sched_v2_pick_next();
    return next != 0 ? 0 : -1;
}

int sched_v2_block(uint32_t tid) {
    atom_spinlock_lock(&g_sched_lock);
    int idx = find_idx_by_tid(tid);
    if (idx < 0) { atom_spinlock_unlock(&g_sched_lock); return -1; }
    g_threads[idx].state = THREAD_BLOCKED;
    if (g_current_idx == idx) g_current_idx = -1;
    atom_spinlock_unlock(&g_sched_lock);
    return 0;
}

int sched_v2_unblock(uint32_t tid) {
    atom_spinlock_lock(&g_sched_lock);
    int idx = find_idx_by_tid(tid);
    if (idx < 0 || g_threads[idx].state != THREAD_BLOCKED) {
        atom_spinlock_unlock(&g_sched_lock);
        return -1;
    }
    g_threads[idx].state = THREAD_READY;
    g_threads[idx].vruntime_ns = min_ready_vruntime();
    atom_spinlock_unlock(&g_sched_lock);
    return 0;
}

int sched_v2_sleep(uint32_t tid, uint64_t wake_tick) {
    atom_spinlock_lock(&g_sched_lock);
    int idx = find_idx_by_tid(tid);
    if (idx < 0) { atom_spinlock_unlock(&g_sched_lock); return -1; }
    g_threads[idx].state = THREAD_SLEEPING;
    g_threads[idx].wake_tick = wake_tick;
    if (g_current_idx == idx) g_current_idx = -1;
    atom_spinlock_unlock(&g_sched_lock);
    return 0;
}

uint32_t sched_v2_wake_expired(uint64_t now_tick) {
    atom_spinlock_lock(&g_sched_lock);
    uint32_t woken = 0;
    uint64_t min_vr = min_ready_vruntime();
    for (int i = 0; i < ATOM_MAX_THREADS; i++) {
        if (g_threads[i].state == THREAD_SLEEPING && g_threads[i].wake_tick <= now_tick) {
            g_threads[i].state = THREAD_READY;
            g_threads[i].vruntime_ns = min_vr;
            woken++;
        }
    }
    atom_spinlock_unlock(&g_sched_lock);
    return woken;
}

int sched_v2_exit(uint32_t tid, int32_t exit_code) {
    atom_spinlock_lock(&g_sched_lock);
    int idx = find_idx_by_tid(tid);
    if (idx < 0) { atom_spinlock_unlock(&g_sched_lock); return -1; }
    g_threads[idx].state = THREAD_ZOMBIE;
    g_threads[idx].exit_code = exit_code;
    if (g_current_idx == idx) g_current_idx = -1;
    atom_spinlock_unlock(&g_sched_lock);
    return 0;
}

uint32_t sched_v2_reap_zombies(void) {
    atom_spinlock_lock(&g_sched_lock);
    uint32_t reaped = 0;
    for (int i = 0; i < ATOM_MAX_THREADS; i++) {
        if (g_threads[i].state == THREAD_ZOMBIE) {
            c_zero(&g_threads[i], sizeof(g_threads[i]));
            reaped++;
        }
    }
    atom_spinlock_unlock(&g_sched_lock);
    return reaped;
}

const atom_thread_t *sched_v2_get_thread(uint32_t tid) {
    int idx = find_idx_by_tid(tid);
    return idx >= 0 ? &g_threads[idx] : NULL;
}

void sched_v2_get_stats(sched_v2_stats_t *out) {
    if (!out) return;
    c_zero(out, sizeof(*out));
    for (int i = 0; i < ATOM_MAX_THREADS; i++) {
        switch (g_threads[i].state) {
            case THREAD_READY:    out->ready_threads++;    out->total_threads++; break;
            case THREAD_RUNNING:  out->running_tid = g_threads[i].tid; out->total_threads++; break;
            case THREAD_SLEEPING: out->sleeping_threads++; out->total_threads++; break;
            case THREAD_BLOCKED:  out->blocked_threads++;  out->total_threads++; break;
            case THREAD_ZOMBIE:   out->zombie_threads++;   out->total_threads++; break;
            default: break;
        }
    }
    out->context_switches = g_context_switches;
    out->total_ticks      = g_total_ticks;
}
