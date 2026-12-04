/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stdint.h>
#include "context.h"
#include "list.h"
#include "pmm.h"

#define THREAD_STACK_PAGES  4
#define THREAD_STACK_SIZE   (THREAD_STACK_PAGES * PAGE_SIZE)
#define SCHED_SLICE_TICKS   5

struct process;

enum thread_state {
    THREAD_RUNNING,
    THREAD_READY,
    THREAD_BLOCKED,
    THREAD_DEAD,
};

struct thread {
    struct cpu_context ctx;
    struct list_head node;
    enum thread_state state;
    unsigned tid;
    const char *name;
    uintptr_t stack;        /* lowest address of the stack, 0 for the boot thread */
    unsigned slice;         /* ticks left before preemption */
    uint64_t wake_tick;     /* while sleeping */
    struct process *proc;   /* user process this thread runs, or NULL */
};

typedef void (*thread_fn)(void *arg);

/* Threads blocked until someone calls wake_all on the queue. */
struct waitqueue {
    struct list_head threads;
};

#define WAITQUEUE_INIT(name)    { LIST_HEAD_INIT((name).threads) }

void sched_init(void);
void sched_init_secondary(void);
struct thread *thread_create(const char *name, thread_fn fn, void *arg);
struct thread *current_thread(void);
void thread_yield(void);
void thread_exit(void) __attribute__((noreturn));
void thread_sleep(uint64_t ticks);
void wait_until(struct waitqueue *wq, int (*cond)(void *arg), void *arg);
void wake_all(struct waitqueue *wq);
int thread_is_idle(void);
void schedule(void);
void thread_start(thread_fn fn, void *arg);
void sched_tick(void);
void thread_stack_bounds(const struct thread *t, uintptr_t *lo, uintptr_t *hi);
void sched_irq_exit(void);
