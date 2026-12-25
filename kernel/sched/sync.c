#include "sync.h"

static inline void cpu_relax(void) {
#if defined(__x86_64__)
    __asm__ volatile("pause" ::: "memory");
#endif
}

/* ---- Spinlock ---- */
void atom_spinlock_init(atom_spinlock_t *lock) {
    if (!lock) return;
    lock->locked = 0;
    lock->contention_count = 0;
}

int atom_spinlock_trylock(atom_spinlock_t *lock) {
    if (!lock) return 0;
    uint32_t expected = 0;
    return __atomic_compare_exchange_n(&lock->locked, &expected, 1U, 0,
                                       __ATOMIC_ACQUIRE, __ATOMIC_RELAXED) ? 1 : 0;
}

void atom_spinlock_lock(atom_spinlock_t *lock) {
    if (!lock) return;
    while (!atom_spinlock_trylock(lock)) {
        lock->contention_count++;
        cpu_relax();
    }
}

void atom_spinlock_unlock(atom_spinlock_t *lock) {
    if (!lock) return;
    __atomic_store_n(&lock->locked, 0U, __ATOMIC_RELEASE);
}

int atom_spinlock_is_locked(const atom_spinlock_t *lock) {
    if (!lock) return 0;
    return __atomic_load_n(&lock->locked, __ATOMIC_ACQUIRE) != 0;
}

/* ---- Mutex ---- */
void atom_mutex_init(atom_mutex_t *m) {
    if (!m) return;
    atom_spinlock_init(&m->guard);
    m->locked    = 0;
    m->owner_tid = 0;
    m->waiters   = 0;
}

int atom_mutex_trylock(atom_mutex_t *m, uint32_t tid) {
    if (!m) return 0;
    atom_spinlock_lock(&m->guard);
    int acquired = 0;
    if (!m->locked) {
        m->locked    = 1;
        m->owner_tid = tid;
        acquired     = 1;
    }
    atom_spinlock_unlock(&m->guard);
    return acquired;
}

int atom_mutex_lock(atom_mutex_t *m, uint32_t tid) {
    if (!m) return -1;
    atom_spinlock_lock(&m->guard);
    if (!m->locked) {
        m->locked    = 1;
        m->owner_tid = tid;
        atom_spinlock_unlock(&m->guard);
        return 0;
    }
    if (m->owner_tid == tid) {
        /* Non-recursive mutex: reject self-deadlock */
        atom_spinlock_unlock(&m->guard);
        return -1;
    }
    m->waiters++;
    atom_spinlock_unlock(&m->guard);
    return 1; /* Contended: caller should block/yield thread */
}

int atom_mutex_unlock(atom_mutex_t *m, uint32_t tid) {
    if (!m) return -1;
    atom_spinlock_lock(&m->guard);
    if (!m->locked || m->owner_tid != tid) {
        atom_spinlock_unlock(&m->guard);
        return -1; /* Only owner may unlock */
    }
    m->locked    = 0;
    m->owner_tid = 0;
    if (m->waiters > 0) m->waiters--;
    atom_spinlock_unlock(&m->guard);
    return 0;
}

/* ---- Semaphore ---- */
void atom_sem_init(atom_semaphore_t *s, int32_t initial_count) {
    if (!s) return;
    atom_spinlock_init(&s->guard);
    s->count   = initial_count;
    s->waiters = 0;
}

int atom_sem_trywait(atom_semaphore_t *s) {
    if (!s) return 0;
    atom_spinlock_lock(&s->guard);
    int ok = 0;
    if (s->count > 0) {
        s->count--;
        ok = 1;
    }
    atom_spinlock_unlock(&s->guard);
    return ok;
}

void atom_sem_post(atom_semaphore_t *s) {
    if (!s) return;
    atom_spinlock_lock(&s->guard);
    s->count++;
    if (s->waiters > 0) s->waiters--;
    atom_spinlock_unlock(&s->guard);
}

int32_t atom_sem_value(const atom_semaphore_t *s) {
    if (!s) return 0;
    return __atomic_load_n(&s->count, __ATOMIC_ACQUIRE);
}

/* ---- RCU ---- */
void atom_rcu_init(atom_rcu_t *rcu) {
    if (!rcu) return;
    rcu->active_readers = 0;
    rcu->grace_period   = 0;
    rcu->completed_gps  = 0;
}

void atom_rcu_read_lock(atom_rcu_t *rcu) {
    if (!rcu) return;
    __atomic_fetch_add(&rcu->active_readers, 1U, __ATOMIC_ACQUIRE);
}

void atom_rcu_read_unlock(atom_rcu_t *rcu) {
    if (!rcu) return;
    __atomic_fetch_sub(&rcu->active_readers, 1U, __ATOMIC_RELEASE);
}

int atom_rcu_try_advance_gp(atom_rcu_t *rcu) {
    if (!rcu) return 0;
    if (__atomic_load_n(&rcu->active_readers, __ATOMIC_ACQUIRE) != 0) {
        return 0; /* Readers still active in critical section */
    }
    rcu->grace_period++;
    rcu->completed_gps++;
    return 1;
}

uint64_t atom_rcu_gp_count(const atom_rcu_t *rcu) {
    if (!rcu) return 0;
    return rcu->completed_gps;
}
