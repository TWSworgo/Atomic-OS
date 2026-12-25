#include <stdio.h>
#include <assert.h>

#include "sync.h"
#include "context.h"

static void test_sync_primitives(void) {
    atom_spinlock_t sl;
    atom_spinlock_init(&sl);
    assert(!atom_spinlock_is_locked(&sl));
    assert(atom_spinlock_trylock(&sl) == 1);
    assert(atom_spinlock_trylock(&sl) == 0);
    atom_spinlock_unlock(&sl);
    assert(!atom_spinlock_is_locked(&sl));

    atom_mutex_t m;
    atom_mutex_init(&m);
    assert(atom_mutex_lock(&m, 1) == 0);
    assert(atom_mutex_lock(&m, 1) == -1); /* self-deadlock rejected */
    assert(atom_mutex_lock(&m, 2) == 1);  /* contended */
    assert(atom_mutex_unlock(&m, 2) == -1); /* wrong owner rejected */
    assert(atom_mutex_unlock(&m, 1) == 0);

    atom_semaphore_t sem;
    atom_sem_init(&sem, 2);
    assert(atom_sem_trywait(&sem) == 1);
    assert(atom_sem_trywait(&sem) == 1);
    assert(atom_sem_trywait(&sem) == 0);
    atom_sem_post(&sem);
    assert(atom_sem_value(&sem) == 1);

    atom_rcu_t rcu;
    atom_rcu_init(&rcu);
    atom_rcu_read_lock(&rcu);
    assert(atom_rcu_try_advance_gp(&rcu) == 0); /* blocked by reader */
    atom_rcu_read_unlock(&rcu);
    assert(atom_rcu_try_advance_gp(&rcu) == 1);
    assert(atom_rcu_gp_count(&rcu) == 1);

    fprintf(stderr, "[PASS] Sync Primitives (Spinlock, Mutex, Semaphore, RCU)\n");
}

static void test_cfs_scheduler(void) {
    sched_v2_init();

    uint32_t t_hi = 0, t_lo = 0, t_slp = 0;
    assert(sched_v2_create_thread("compositor", 10, THREAD_KIND_USER, -5, 0x401000, 0x7FFF0000, 0x100000, &t_hi) == 0);
    assert(sched_v2_create_thread("bg_indexer", 11, THREAD_KIND_USER, +5, 0x402000, 0x7FFE0000, 0x200000, &t_lo) == 0);
    assert(sched_v2_create_thread("idle_worker", 12, THREAD_KIND_KERNEL, 0, 0x105000, 0x220000, 0, &t_slp) == 0);

    /* Put sleeper to sleep until tick 50 */
    assert(sched_v2_sleep(t_slp, 50) == 0);

    /* Run 100 ticks of 1ms each; high-priority (nice -5) must get strictly more runtime than low (nice +5) */
    for (int i = 1; i <= 100; i++) {
        if (i == 50) assert(sched_v2_wake_expired(50) == 1);
        sched_v2_tick(1000000ULL);
    }

    const atom_thread_t *hi = sched_v2_get_thread(t_hi);
    const atom_thread_t *lo = sched_v2_get_thread(t_lo);
    assert(hi && lo);
    assert(hi->runtime_ns > lo->runtime_ns);

    /* Block/unblock and zombie reaping */
    assert(sched_v2_block(t_slp) == 0);
    assert(sched_v2_unblock(t_slp) == 0);
    assert(sched_v2_exit(t_slp, 0) == 0);
    assert(sched_v2_reap_zombies() == 1);

    sched_v2_stats_t st;
    sched_v2_get_stats(&st);
    assert(st.total_ticks == 100);
    assert(st.context_switches > 5);
    fprintf(stderr, "[PASS] CFS Preemptive Scheduler (hi=%llu ms > lo=%llu ms, switches=%llu)\n",
            (unsigned long long)(hi->runtime_ns / 1000000ULL),
            (unsigned long long)(lo->runtime_ns / 1000000ULL),
            (unsigned long long)st.context_switches);
}

int main(void) {
    test_sync_primitives();
    test_cfs_scheduler();
    return 0;
}
