/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stdint.h>
#include "irqflags.h"

/*
 * Ticket lock: fair between cpus. Only valid once the mmu is on, since
 * exclusive accesses need normal cacheable memory.
 *
 * Interrupts must be off while a lock is held or waited for (use the
 * _irqsave variants from thread context): a thread preempted while holding
 * a ticket stalls every cpu queued behind it for a whole timeslice.
 */
typedef struct {
    uint16_t owner;
    uint16_t next;
} spinlock_t;

#define SPINLOCK_INIT   { 0, 0 }

static inline void spin_lock(spinlock_t *lock)
{
    uint16_t ticket = __atomic_fetch_add(&lock->next, 1, __ATOMIC_RELAXED);

    while (__atomic_load_n(&lock->owner, __ATOMIC_ACQUIRE) != ticket)
        __asm__ volatile("wfe");
}

static inline void spin_unlock(spinlock_t *lock)
{
    __atomic_store_n(&lock->owner, lock->owner + 1, __ATOMIC_RELEASE);
    __asm__ volatile("dsb ishst\n\tsev" ::: "memory");
}

static inline uint64_t spin_lock_irqsave(spinlock_t *lock)
{
    uint64_t flags = local_irq_save();

    spin_lock(lock);
    return flags;
}

static inline void spin_unlock_irqrestore(spinlock_t *lock, uint64_t flags)
{
    spin_unlock(lock);
    local_irq_restore(flags);
}
