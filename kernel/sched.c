// SPDX-License-Identifier: GPL-2.0-only
#include <stddef.h>
#include <stdint.h>
#include "context.h"
#include "irqflags.h"
#include "list.h"
#include "panic.h"
#include "percpu.h"
#include "pmm.h"
#include "sched.h"
#include "spinlock.h"
#include "string.h"
#include "timer.h"

/* The boot thread becomes the idle thread: it runs only when nothing else can. */
static struct thread boot_thread = {
    .state = THREAD_RUNNING,
    .name = "idle",
};

static struct thread *current = &boot_thread;
static struct thread *idle = &boot_thread;
static struct thread *zombie;
static LIST_HEAD(runqueue);
static LIST_HEAD(sleepers);
static spinlock_t rq_lock = SPINLOCK_INIT;
static unsigned next_tid = 1;
static int need_resched;

void sched_init(void)
{
    list_init(&boot_thread.node);
}

extern char __stack_bottom[], __stack_top[];

void thread_stack_bounds(const struct thread *t, uintptr_t *lo, uintptr_t *hi)
{
    if (t->stack) {
        *lo = t->stack;
        *hi = t->stack + THREAD_STACK_SIZE;
    } else {
        *lo = (uintptr_t)__stack_bottom;
        *hi = (uintptr_t)__stack_top;
    }
}

struct thread *current_thread(void)
{
    return current;
}

/*
 * Runs on the thread that was just switched to. The run queue lock taken by
 * whoever switched away is dropped here, so no other cpu can pick up the
 * previous thread until its registers are saved. Then the thread that
 * exited on the way out, if any, is freed.
 */
static void finish_switch(void)
{
    struct thread *dead = zombie;

    zombie = NULL;
    spin_unlock(&rq_lock);
    if (dead) {
        pmm_free_pages(dead->stack, THREAD_STACK_PAGES);
        pmm_free_page((uintptr_t)dead);
    }
}

/* Picks and switches to the next thread. Interrupts off, rq_lock held. */
static void __schedule(void)
{
    struct thread *prev = current, *next;

    if (prev->state == THREAD_RUNNING) {
        prev->state = THREAD_READY;
        if (prev != idle)
            list_add_tail(&prev->node, &runqueue);
    } else if (prev->state == THREAD_DEAD) {
        zombie = prev;
    }

    if (!list_empty(&runqueue)) {
        next = list_first_entry(&runqueue, struct thread, node);
        list_del(&next->node);
    } else {
        next = idle;
    }

    next->state = THREAD_RUNNING;
    next->slice = SCHED_SLICE_TICKS;
    need_resched = 0;
    if (next != prev) {
        current = next;
        cpu_switch_to(&prev->ctx, &next->ctx);
    }
    finish_switch();
}

void schedule(void)
{
    uint64_t flags = local_irq_save();

    spin_lock(&rq_lock);
    __schedule();
    local_irq_restore(flags);
}

void thread_yield(void)
{
    schedule();
}

void thread_exit(void)
{
    local_irq_disable();
    if (current == idle)
        panic("sched: the idle thread cannot exit");
    spin_lock(&rq_lock);
    current->state = THREAD_DEAD;
    __schedule();
    panic("sched: dead thread %s was scheduled", current->name);
}

/* Called by thread_trampoline on a new thread's first run. */
void thread_start(thread_fn fn, void *arg)
{
    finish_switch();
    local_irq_enable();
    fn(arg);
    thread_exit();
}

struct thread *thread_create(const char *name, thread_fn fn, void *arg)
{
    phys_addr_t page = pmm_alloc_page();
    phys_addr_t stack;
    struct thread *t;
    uint64_t flags;

    if (!page)
        return NULL;
    stack = pmm_alloc_pages(THREAD_STACK_PAGES);
    if (!stack) {
        pmm_free_page(page);
        return NULL;
    }

    t = (struct thread *)(uintptr_t)page;
    memset(t, 0, sizeof(*t));
    t->name = name;
    t->stack = stack;
    t->ctx.x19 = (uintptr_t)fn;
    t->ctx.x20 = (uintptr_t)arg;
    t->ctx.lr = (uintptr_t)thread_trampoline;
    t->ctx.sp = stack + THREAD_STACK_SIZE;

    flags = spin_lock_irqsave(&rq_lock);
    t->tid = next_tid++;
    t->state = THREAD_READY;
    list_add_tail(&t->node, &runqueue);
    spin_unlock_irqrestore(&rq_lock, flags);
    return t;
}

/* Blocks the calling thread for at least the given number of timer ticks. */
void thread_sleep(uint64_t ticks)
{
    uint64_t flags;

    if (current == idle)
        panic("sched: the idle thread cannot sleep");

    /* Hold the lock until switched out so no cpu can wake us half-saved. */
    flags = spin_lock_irqsave(&rq_lock);
    current->wake_tick = timer_ticks() + ticks;
    current->state = THREAD_BLOCKED;
    list_add_tail(&current->node, &sleepers);
    __schedule();
    local_irq_restore(flags);
}

static void wake_sleepers(void)
{
    struct list_head *pos, *n;
    uint64_t now = timer_ticks();

    list_for_each_safe(pos, n, &sleepers) {
        struct thread *t = list_entry(pos, struct thread, node);

        if (t->wake_tick <= now) {
            list_del(&t->node);
            t->state = THREAD_READY;
            list_add_tail(&t->node, &runqueue);
        }
    }
}

/* Timer interrupt: charge the running thread and ask for a switch when due. */
void sched_tick(void)
{
    spin_lock(&rq_lock);
    wake_sleepers();
    spin_unlock(&rq_lock);
    if (current == idle) {
        if (!list_empty(&runqueue))
            need_resched = 1;
    } else if (current->slice && !--current->slice) {
        need_resched = 1;
    }
}

/*
 * Last thing on the irq path before returning to the interrupted code.
 * Threads only run on the boot cpu until the scheduler learns about smp.
 */
void sched_irq_exit(void)
{
    if (need_resched && cpu_id() == 0)
        schedule();
}
