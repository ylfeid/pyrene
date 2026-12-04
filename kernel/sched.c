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
#include "smp.h"
#include "process.h"
#include "spinlock.h"
#include "string.h"
#include "timer.h"

/*
 * Each cpu's boot context becomes its idle thread, which runs only when
 * nothing else can. The boot cpu's idle thread is the one running
 * kernel_main.
 */
static struct thread idle_threads[MAX_CPUS];
static LIST_HEAD(runqueue);
static LIST_HEAD(sleepers);
static spinlock_t rq_lock = SPINLOCK_INIT;
static unsigned next_tid = 1;

static void init_idle(uintptr_t stack)
{
    struct cpu *cpu = this_cpu();
    struct thread *t = &idle_threads[cpu->id];

    t->state = THREAD_RUNNING;
    t->name = "idle";
    t->stack = stack;
    list_init(&t->node);
    cpu->idle = t;
    cpu->current = t;
}

void sched_init(void)
{
    init_idle(0);
}

/* Secondary cpus run on a THREAD_STACK_SIZE stack allocated by smp_boot. */
void sched_init_secondary(void)
{
    init_idle(this_cpu()->stack_top - THREAD_STACK_SIZE);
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
    return this_cpu()->current;
}

/* The idle threads must never block: they run when nothing else can. */
int thread_is_idle(void)
{
    uint64_t flags = local_irq_save();
    int idle = this_cpu()->current == this_cpu()->idle;

    local_irq_restore(flags);
    return idle;
}

/*
 * Runs on the thread that was just switched to. The run queue lock taken by
 * whoever switched away is dropped here, so no other cpu can pick up the
 * previous thread until its registers are saved. Then the thread that
 * exited on the way out, if any, is freed.
 */
static void finish_switch(void)
{
    struct cpu *cpu = this_cpu();
    struct thread *dead = cpu->zombie;

    cpu->zombie = NULL;
    spin_unlock(&rq_lock);
    if (dead) {
        pmm_free_pages(dead->stack, THREAD_STACK_PAGES);
        pmm_free_page((uintptr_t)dead);
    }
}

/* Picks and switches to the next thread. Interrupts off, rq_lock held. */
static void __schedule(void)
{
    struct cpu *cpu = this_cpu();
    struct thread *prev = cpu->current, *next;

    if (prev->state == THREAD_RUNNING) {
        prev->state = THREAD_READY;
        if (prev != cpu->idle)
            list_add_tail(&prev->node, &runqueue);
    } else if (prev->state == THREAD_DEAD) {
        cpu->zombie = prev;
    }

    if (!list_empty(&runqueue)) {
        next = list_first_entry(&runqueue, struct thread, node);
        list_del(&next->node);
    } else {
        next = cpu->idle;
    }

    next->state = THREAD_RUNNING;
    next->slice = SCHED_SLICE_TICKS;
    cpu->need_resched = 0;
    if (next != prev) {
        cpu->current = next;
        /* Kernel code is mapped in every address space, so this is safe here. */
        vm_switch(next->proc ? next->proc->root : NULL);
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
    struct thread *self;

    local_irq_disable();
    self = current_thread();
    if (self == this_cpu()->idle)
        panic("sched: the idle thread cannot exit");
    spin_lock(&rq_lock);
    self->state = THREAD_DEAD;
    __schedule();
    panic("sched: dead thread %s was scheduled", self->name);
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
    smp_kick_idle_cpu();
    return t;
}

/* Blocks the calling thread for at least the given number of timer ticks. */
void thread_sleep(uint64_t ticks)
{
    struct thread *self;
    uint64_t flags;

    /* Hold the lock until switched out so no cpu can wake us half-saved. */
    flags = spin_lock_irqsave(&rq_lock);
    self = current_thread();
    if (self == this_cpu()->idle)
        panic("sched: the idle thread cannot sleep");
    self->wake_tick = timer_ticks() + ticks;
    self->state = THREAD_BLOCKED;
    list_add_tail(&self->node, &sleepers);
    __schedule();
    local_irq_restore(flags);
}

/*
 * Blocks until cond(arg) holds. The condition is checked under the run
 * queue lock, and the thread stays on the queue until it is switched out,
 * so a wake_all that follows a change to the condition can never be lost.
 * Wakers must make the condition true before calling wake_all.
 */
void wait_until(struct waitqueue *wq, int (*cond)(void *arg), void *arg)
{
    for (;;) {
        uint64_t flags = spin_lock_irqsave(&rq_lock);
        struct thread *self = current_thread();

        if (cond(arg)) {
            spin_unlock_irqrestore(&rq_lock, flags);
            return;
        }
        if (self == this_cpu()->idle)
            panic("sched: the idle thread cannot wait");
        self->state = THREAD_BLOCKED;
        list_add_tail(&self->node, &wq->threads);
        __schedule();
        local_irq_restore(flags);
    }
}

/* Makes every thread waiting on the queue runnable again. */
void wake_all(struct waitqueue *wq)
{
    struct list_head *pos, *n;
    uint64_t flags = spin_lock_irqsave(&rq_lock);
    int woke = !list_empty(&wq->threads);

    list_for_each_safe(pos, n, &wq->threads) {
        struct thread *t = list_entry(pos, struct thread, node);

        list_del(&t->node);
        t->state = THREAD_READY;
        list_add_tail(&t->node, &runqueue);
    }
    spin_unlock_irqrestore(&rq_lock, flags);
    if (woke)
        smp_kick_idle_cpu();
}

static int wake_sleepers(void)
{
    struct list_head *pos, *n;
    uint64_t now = timer_ticks();
    int woke = 0;

    list_for_each_safe(pos, n, &sleepers) {
        struct thread *t = list_entry(pos, struct thread, node);

        if (t->wake_tick <= now) {
            list_del(&t->node);
            t->state = THREAD_READY;
            list_add_tail(&t->node, &runqueue);
            woke = 1;
        }
    }
    return woke;
}

/* Timer interrupt: charge the running thread and ask for a switch when due. */
void sched_tick(void)
{
    struct cpu *cpu = this_cpu();

    if (cpu->id == 0) {
        int woke;

        spin_lock(&rq_lock);
        woke = wake_sleepers();
        spin_unlock(&rq_lock);
        if (woke)
            smp_kick_idle_cpu();
    }

    if (cpu->current == cpu->idle) {
        if (!list_empty(&runqueue))
            cpu->need_resched = 1;
    } else if (cpu->current->slice && !--cpu->current->slice) {
        cpu->need_resched = 1;
    }
}

/* Last thing on the irq path before returning to the interrupted code. */
void sched_irq_exit(void)
{
    if (this_cpu()->need_resched)
        schedule();
}
