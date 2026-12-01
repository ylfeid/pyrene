/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stdint.h>
#include "context.h"
#include "list.h"
#include "pmm.h"

#define THREAD_STACK_PAGES  4
#define THREAD_STACK_SIZE   (THREAD_STACK_PAGES * PAGE_SIZE)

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
};

typedef void (*thread_fn)(void *arg);

void sched_init(void);
struct thread *thread_create(const char *name, thread_fn fn, void *arg);
struct thread *current_thread(void);
void thread_yield(void);
void thread_exit(void) __attribute__((noreturn));
void schedule(void);
void thread_start(thread_fn fn, void *arg);
