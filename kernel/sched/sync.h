#ifndef ATOM_SCHED_SYNC_H
#define ATOM_SCHED_SYNC_H

#include <stdint.h>
#include <stddef.h>

/* Atomic Spinlock (safe for IRQ/SMP critical sections) */
typedef struct {
    volatile uint32_t locked;
    uint32_t          contention_count;
} atom_spinlock_t;

void atom_spinlock_init(atom_spinlock_t *lock);
void atom_spinlock_lock(atom_spinlock_t *lock);
int  atom_spinlock_trylock(atom_spinlock_t *lock);
void atom_spinlock_unlock(atom_spinlock_t *lock);
int  atom_spinlock_is_locked(const atom_spinlock_t *lock);

/* Ownership-tracked Mutex (sleeps/yields in scheduler when contended) */
typedef struct {
    atom_spinlock_t guard;
    uint32_t        locked;
    uint32_t        owner_tid;
    uint32_t        waiters;
} atom_mutex_t;

void atom_mutex_init(atom_mutex_t *m);
int  atom_mutex_lock(atom_mutex_t *m, uint32_t tid);
int  atom_mutex_trylock(atom_mutex_t *m, uint32_t tid);
int  atom_mutex_unlock(atom_mutex_t *m, uint32_t tid);

/* Counting Semaphore */
typedef struct {
    atom_spinlock_t guard;
    int32_t         count;
    uint32_t        waiters;
} atom_semaphore_t;

void atom_sem_init(atom_semaphore_t *s, int32_t initial_count);
int  atom_sem_trywait(atom_semaphore_t *s);
void atom_sem_post(atom_semaphore_t *s);
int32_t atom_sem_value(const atom_semaphore_t *s);

/* Read-Copy-Update (RCU) lightweight grace-period tracker */
typedef struct {
    volatile uint32_t active_readers;
    volatile uint64_t grace_period;
    uint64_t          completed_gps;
} atom_rcu_t;

void     atom_rcu_init(atom_rcu_t *rcu);
void     atom_rcu_read_lock(atom_rcu_t *rcu);
void     atom_rcu_read_unlock(atom_rcu_t *rcu);
int      atom_rcu_try_advance_gp(atom_rcu_t *rcu);
uint64_t atom_rcu_gp_count(const atom_rcu_t *rcu);

#endif /* ATOM_SCHED_SYNC_H */
