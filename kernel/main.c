// SPDX-License-Identifier: GPL-2.0-only
#include <stdint.h>
#include "console.h"
#include "devicetree.h"
#include "gic.h"
#include "irqflags.h"
#include "kernel.h"
#include "panic.h"
#include "percpu.h"
#include "pl011.h"
#include "pmm.h"
#include "printk.h"
#include "process.h"
#include "psci.h"
#include "sched.h"
#include "smp.h"
#include "spinlock.h"
#include "string.h"
#include "trap.h"
#include "user_programs.h"
#include "vm.h"
#include "sysreg.h"
#include "timer.h"

#define EARLY_UART  0x09000000UL

extern char _start[], __kernel_end[];

static unsigned current_el(void)
{
    return (read_sysreg(CurrentEL) >> 2) & 3;
}

static __attribute__((noinline)) void selftest_brk(void)
{
    __asm__ volatile("brk #0x42");
}

#define CHECK(cond) do {                                            \
    if (!(cond))                                                    \
        panic("selftest: %s:%d: %s", __FILE__, __LINE__, #cond);    \
} while (0)

static void selftest_pmm(void)
{
    size_t before = pmm_nr_free();
    phys_addr_t one, run, again;

    one = pmm_alloc_page();
    CHECK(one && IS_ALIGNED(one, PAGE_SIZE));
    CHECK(pmm_nr_free() == before - 1);
    memset((void *)(uintptr_t)one, 0xa5, PAGE_SIZE);

    run = pmm_alloc_pages(16);
    CHECK(run && IS_ALIGNED(run, PAGE_SIZE));
    CHECK(run + 16 * PAGE_SIZE <= one || run >= one + PAGE_SIZE);
    CHECK(pmm_nr_free() == before - 17);

    CHECK(!pmm_alloc_pages(0));
    CHECK(!pmm_alloc_pages(pmm_nr_total() + 1));

    pmm_free_page(one);
    again = pmm_alloc_page();
    CHECK(again == one);

    pmm_free_page(again);
    pmm_free_pages(run, 16);
    CHECK(pmm_nr_free() == before);
    printk("selftest pmm: ok\n");
}

static __attribute__((noinline)) void selftest_wx(void)
{
    *(volatile uint32_t *)(uintptr_t)selftest_brk = 0xd503201f;  /* nop */
}

static uint32_t nx_code[] = { 0xd65f03c0 };                     /* ret */

static __attribute__((noinline)) void selftest_nx(void)
{
    ((void (*)(void))(uintptr_t)nx_code)();
}

static __attribute__((noinline)) void selftest_unmapped(void)
{
    (void)*(volatile uint64_t *)0x1000;
}

static void selftest_timer(void)
{
    uint64_t start = timer_ticks();
    uint64_t t0 = timer_uptime_ns();
    uint64_t ms;

    CHECK(!irqs_disabled());
    while (timer_ticks() - start < 10)
        wait_for_interrupt();

    ms = (timer_uptime_ns() - t0) / 1000000;
    printk("selftest timer: 10 ticks in %lu ms\n", ms);
    CHECK(ms >= 90 && ms < 1000);
    printk("selftest timer: ok\n");
}

#define COOP_THREADS    3
#define COOP_ROUNDS     4

static char coop_log[COOP_THREADS * COOP_ROUNDS + 1];
static unsigned coop_pos;
static unsigned coop_done;

static void coop_worker(void *arg)
{
    char id = (char)(uintptr_t)arg;

    for (unsigned i = 0; i < COOP_ROUNDS; i++) {
        coop_log[__atomic_fetch_add(&coop_pos, 1, __ATOMIC_RELAXED)] = id;
        thread_yield();
    }
    __atomic_fetch_add(&coop_done, 1, __ATOMIC_RELEASE);
}

/* Exited threads are freed by whichever cpu switches away from them. */
static void wait_for_free_pages(size_t expected)
{
    uint64_t deadline = timer_uptime_ns() + 100000000UL;

    while (pmm_nr_free() != expected && timer_uptime_ns() < deadline)
        thread_yield();
}

static void selftest_threads(void)
{
    size_t before = pmm_nr_free();

    for (unsigned i = 0; i < COOP_THREADS; i++)
        CHECK(thread_create("coop", coop_worker, (void *)(uintptr_t)('a' + i)));
    while (__atomic_load_n(&coop_done, __ATOMIC_ACQUIRE) < COOP_THREADS)
        thread_yield();

    /* With several cpus the interleaving varies; every round must be there. */
    printk("selftest threads: %s\n", coop_log);
    for (unsigned i = 0; i < COOP_THREADS; i++) {
        unsigned n = 0;

        for (unsigned j = 0; j < COOP_THREADS * COOP_ROUNDS; j++)
            n += coop_log[j] == (char)('a' + i);
        CHECK(n == COOP_ROUNDS);
    }
    wait_for_free_pages(before);
    CHECK(pmm_nr_free() == before);
    printk("selftest threads: ok\n");
}

#define SPIN_TICKS  30

struct spinner {
    uint64_t end;
    uint64_t first_tick;
    uint64_t loops;
    volatile int done;
};

static void spin_worker(void *arg)
{
    struct spinner *s = arg;

    s->first_tick = timer_ticks();
    while (timer_ticks() < s->end)
        s->loops++;
    s->done = 1;
}

/*
 * One more spinner than there are cpus: without preemption the last one
 * could not start before the others finish.
 */
static void selftest_preempt(void)
{
    struct spinner spin[MAX_CPUS + 1] = { 0 };
    unsigned n = nr_cpus + 1;
    uint64_t end = timer_ticks() + SPIN_TICKS;
    uint64_t last = 0;

    for (unsigned i = 0; i < n; i++) {
        spin[i].end = end;
        CHECK(thread_create("spin", spin_worker, &spin[i]));
    }
    for (unsigned i = 0; i < n; i++)
        while (!spin[i].done)
            wait_for_interrupt();

    for (unsigned i = 0; i < n; i++) {
        CHECK(spin[i].loops);
        last = MAX(last, spin[i].first_tick);
    }
    printk("selftest preempt: %u spinners on %u cpus, last started at tick %lu, ended at %lu\n",
           n, nr_cpus, last, end);
    CHECK(last < end);
    printk("selftest preempt: ok\n");
}

struct sleeper {
    char id;
    uint64_t ticks;
    uint64_t slept;
};

static char sleep_log[4];
static volatile unsigned sleep_pos;

static void sleep_worker(void *arg)
{
    struct sleeper *s = arg;
    uint64_t start = timer_ticks();

    thread_sleep(s->ticks);
    s->slept = timer_ticks() - start;
    sleep_log[sleep_pos++] = s->id;
}

static void selftest_sleep(void)
{
    struct sleeper sl[3] = { { 'a', 30, 0 }, { 'b', 10, 0 }, { 'c', 20, 0 } };

    for (unsigned i = 0; i < 3; i++)
        CHECK(thread_create("sleep", sleep_worker, &sl[i]));
    while (sleep_pos < 3)
        wait_for_interrupt();

    printk("selftest sleep: woke in order %s\n", sleep_log);
    CHECK(!strcmp(sleep_log, "bca"));
    /* Never early; the upper bound only has to survive a busy emulator host. */
    for (unsigned i = 0; i < 3; i++)
        CHECK(sl[i].slept >= sl[i].ticks && sl[i].slept <= sl[i].ticks + 10);
    printk("selftest sleep: ok\n");
}

static void brk_worker(void *arg)
{
    (void)arg;
    selftest_brk();
}

static void selftest_thread_brk(void)
{
    CHECK(thread_create("brk", brk_worker, NULL));
    thread_yield();
}

static void selftest_ipi(void)
{
    uint64_t deadline;

    CHECK(nr_cpus > 1);
    for (unsigned i = 1; i < nr_cpus; i++) {
        unsigned long before = cpus[i].ipi_count;

        smp_send_ipi(i, IPI_PING);
        deadline = timer_uptime_ns() + 100000000UL;
        while (cpus[i].ipi_count == before)
            CHECK(timer_uptime_ns() < deadline);
        printk("selftest ipi: cpu %u answered\n", i);
    }
    CHECK(cpus[0].ipi_count == 0);
    printk("selftest ipi: ok\n");
}

#define SMP_THREADS     8
#define SMP_INCREMENTS  20000

static spinlock_t smp_lock = SPINLOCK_INIT;
static uint64_t smp_counter;
static unsigned smp_cpus_seen;
static unsigned smp_done;

static void smp_worker(void *arg)
{
    uint64_t end;

    (void)arg;
    for (unsigned i = 0; i < SMP_INCREMENTS; i++) {
        uint64_t flags = spin_lock_irqsave(&smp_lock);

        smp_counter++;
        spin_unlock_irqrestore(&smp_lock, flags);
    }
    /* Keep running for a few ticks so the threads spread out. */
    end = timer_ticks() + 3;
    do
        __atomic_fetch_or(&smp_cpus_seen, 1U << cpu_id(), __ATOMIC_RELAXED);
    while (timer_ticks() < end);
    __atomic_fetch_add(&smp_done, 1, __ATOMIC_RELEASE);
}

static void selftest_smp(void)
{
    unsigned ncpus;

    for (unsigned i = 0; i < SMP_THREADS; i++)
        CHECK(thread_create("smp", smp_worker, NULL));
    while (__atomic_load_n(&smp_done, __ATOMIC_ACQUIRE) < SMP_THREADS)
        wait_for_interrupt();

    ncpus = __builtin_popcount(smp_cpus_seen);
    printk("selftest smp: counter %lu, threads ran on %u of %u cpus\n",
           smp_counter, ncpus, nr_cpus);
    CHECK(smp_counter == (uint64_t)SMP_THREADS * SMP_INCREMENTS);
    CHECK(nr_cpus == 1 || ncpus > 1);
    printk("selftest smp: ok\n");
}

#define WAKEUP_SAMPLES  5

static volatile uint64_t wakeup_started;

static void wakeup_worker(void *arg)
{
    (void)arg;
    wakeup_started = timer_uptime_ns();
}

/*
 * How long a new thread waits for an idle cpu to pick it up. The boot cpu
 * keeps spinning meanwhile, so another cpu has to take it.
 */
static void selftest_wakeup(void)
{
    uint64_t lat[WAKEUP_SAMPLES];

    CHECK(nr_cpus > 1);
    for (unsigned i = 0; i < WAKEUP_SAMPLES; i++) {
        uint64_t t0;

        wakeup_started = 0;
        t0 = timer_uptime_ns();
        CHECK(thread_create("wakeup", wakeup_worker, NULL));
        while (!wakeup_started)
            ;
        lat[i] = wakeup_started - t0;
        /* The boot thread is cpu 0's idle thread and may not sleep; spin instead. */
        for (uint64_t t = timer_ticks(); timer_ticks() < t + 2;)
            ;
    }

    for (unsigned i = 1; i < WAKEUP_SAMPLES; i++)
        for (unsigned j = i; j && lat[j - 1] > lat[j]; j--) {
            uint64_t t = lat[j];

            lat[j] = lat[j - 1];
            lat[j - 1] = t;
        }
    printk("selftest wakeup: median %lu us, worst %lu us\n",
           lat[WAKEUP_SAMPLES / 2] / 1000, lat[WAKEUP_SAMPLES - 1] / 1000);
    /* Idle cpus are kicked by ipi; waiting for their tick would take ~10ms. */
    CHECK(lat[WAKEUP_SAMPLES / 2] < 2000000);
    printk("selftest wakeup: ok\n");
}

/* Runs an embedded user program to completion and returns its exit code. */
static int run_user(const char *name)
{
    const struct user_program *prog = user_program_find(name);
    struct process *p;

    CHECK(prog);
    p = process_spawn(name, prog->start, prog->end - prog->start);
    CHECK(p);
    return process_wait(p);
}

static void selftest_user(void)
{
    size_t before = pmm_nr_free();
    int code = run_user("hello");

    printk("selftest user: hello exited with %d\n", code);
    CHECK(code == 42);
    wait_for_free_pages(before);
    CHECK(pmm_nr_free() == before);
    printk("selftest user: ok\n");
}

static void selftest_syscalls(void)
{
    int code = run_user("syscalls");

    printk("selftest syscalls: %d failures\n", code);
    CHECK(code == 0);
    printk("selftest syscalls: ok\n");
}

/* Each program faults on purpose: it must die, and the kernel must not. */
static void selftest_ufault(void)
{
    static const char *const progs[] = {
        "fault_null", "fault_kernel", "fault_wtext", "fault_xdata", "fault_udf",
        "fault_stack",
    };
    size_t before = pmm_nr_free();

    for (unsigned i = 0; i < ARRAY_SIZE(progs); i++)
        CHECK(run_user(progs[i]) == EXIT_KILLED);
    wait_for_free_pages(before);
    CHECK(pmm_nr_free() == before);
    printk("selftest ufault: ok\n");
}

#define ISOLATE_COPIES  6

/* Several copies of one program at once, on every cpu, at the same addresses. */
static void selftest_isolate(void)
{
    const struct user_program *prog = user_program_find("isolate");
    struct process *p[ISOLATE_COPIES];
    size_t before = pmm_nr_free();

    CHECK(prog);
    for (unsigned i = 0; i < ISOLATE_COPIES; i++) {
        p[i] = process_spawn("isolate", prog->start, prog->end - prog->start);
        CHECK(p[i]);
    }
    for (unsigned i = 0; i < ISOLATE_COPIES; i++)
        CHECK(process_wait(p[i]) == 0);
    wait_for_free_pages(before);
    CHECK(pmm_nr_free() == before);
    printk("selftest isolate: ok\n");
}

static void selftest(const char *bootargs)
{
    if (!bootargs)
        return;
    if (strstr(bootargs, "selftest=timer"))
        selftest_timer();
    if (strstr(bootargs, "selftest=threads"))
        selftest_threads();
    if (strstr(bootargs, "selftest=preempt"))
        selftest_preempt();
    if (strstr(bootargs, "selftest=sleep"))
        selftest_sleep();
    if (strstr(bootargs, "selftest=thread-brk"))
        selftest_thread_brk();
    if (strstr(bootargs, "selftest=ipi"))
        selftest_ipi();
    if (strstr(bootargs, "selftest=smp"))
        selftest_smp();
    if (strstr(bootargs, "selftest=wakeup"))
        selftest_wakeup();
    if (strstr(bootargs, "selftest=user"))
        selftest_user();
    if (strstr(bootargs, "selftest=syscalls"))
        selftest_syscalls();
    if (strstr(bootargs, "selftest=ufault"))
        selftest_ufault();
    if (strstr(bootargs, "selftest=isolate"))
        selftest_isolate();
    if (strstr(bootargs, "selftest=wx"))
        selftest_wx();
    if (strstr(bootargs, "selftest=nx"))
        selftest_nx();
    if (strstr(bootargs, "selftest=unmapped"))
        selftest_unmapped();
    if (strstr(bootargs, "selftest=pmm"))
        selftest_pmm();
    if (strstr(bootargs, "selftest=brk"))
        selftest_brk();
}

/* Copies the value of "key=value" from the bootargs into buf; 0 if found. */
static int bootarg(const char *bootargs, const char *key, char *buf, size_t len)
{
    size_t klen = strlen(key);

    for (const char *p = bootargs; p && *p;) {
        while (*p == ' ')
            p++;
        if (!strncmp(p, key, klen) && p[klen] == '=') {
            size_t n = 0;

            p += klen + 1;
            while (p[n] && p[n] != ' ' && n + 1 < len) {
                buf[n] = p[n];
                n++;
            }
            buf[n] = '\0';
            return 0;
        }
        while (*p && *p != ' ')
            p++;
    }
    return -1;
}

/* The first user program: init=<name> on the command line, else hello. */
static void run_init(const char *bootargs)
{
    char name[32] = "hello";
    const struct user_program *prog;
    struct process *p;

    bootarg(bootargs, "init", name, sizeof(name));
    prog = user_program_find(name);
    if (!prog) {
        printk("init: no program called %s\n", name);
        return;
    }
    p = process_spawn(name, prog->start, prog->end - prog->start);
    if (!p) {
        printk("init: could not start %s\n", name);
        return;
    }
    printk("init: %s exited with %d\n", name, process_wait(p));
}

static void idle(void)
{
    for (;;)
        wait_for_interrupt();
}

void kernel_main(uintptr_t dtb)
{
    struct dt_info info;
    size_t free_before_mmu;

    percpu_init_boot(read_sysreg(mpidr_el1) & MPIDR_AFF_MASK);
    pl011_init(EARLY_UART);
    exceptions_init();

    printk("pyrene booting\n");
    printk("  exception level: EL%u\n", current_el());
    printk("  kernel image:    %p - %p\n", (void *)_start, (void *)__kernel_end);
    printk("  dtb:             %p\n", (void *)dtb);

    if (dt_parse((const void *)dtb, &info))
        panic("invalid devicetree at %p", (void *)dtb);
    printk("  dtb size:        %lu bytes\n", info.fdt.size);

    if (info.has_uart)
        pl011_init(info.uart_base);

    printk("  console:         pl011 @ %p, irq %u\n", (void *)(uintptr_t)info.uart_base,
           info.uart_irq);

    if (info.has_gic)
        printk("  gic:             dist %p, cpu %p\n",
               (void *)(uintptr_t)info.gic_dist, (void *)(uintptr_t)info.gic_cpu);

    if (info.timer_irq)
        printk("  timer:           virtual, irq %u\n", info.timer_irq);

    if (!psci_init(info.psci)) {
        uint32_t v = psci_version();

        printk("  psci:            %s, version %u.%u\n",
               info.psci == PSCI_HVC ? "hvc" : "smc", v >> 16, v & 0xffff);
    }

    if (info.stdout_path)
        printk("  stdout-path:     %s\n", info.stdout_path);
    if (info.bootargs)
        printk("  bootargs:        %s\n", info.bootargs);
        
    printk("  cpus:            %u (mpidr", info.ncpus);
    for (unsigned i = 0; i < info.ncpus && i < DT_MAX_CPUS; i++)
        printk(" %lx", info.cpu_mpidr[i]);
    printk(")\n");
    for (unsigned i = 0; i < info.nram; i++)
        printk("  ram:             %p - %p (%lu MiB)\n",
               (void *)(uintptr_t)info.ram[i].base,
               (void *)(uintptr_t)(info.ram[i].base + info.ram[i].size),
               info.ram[i].size >> 20);
    if (!info.nreserved)
        printk("  reserved:        none\n");
    for (unsigned i = 0; i < info.nreserved; i++)
        printk("  reserved:        %p - %p\n",
               (void *)(uintptr_t)info.reserved[i].base,
               (void *)(uintptr_t)(info.reserved[i].base + info.reserved[i].size));

    pmm_init(&info);
    free_before_mmu = pmm_nr_free();
    printk("  memory:          %lu KiB free of %lu KiB\n",
           pmm_nr_free() * (PAGE_SIZE >> 10), pmm_nr_total() * (PAGE_SIZE >> 10));

    mmu_init(&info);
    printk_enable_locking();
    printk("  mmu:             on, %lu KiB of page tables\n",
           (free_before_mmu - pmm_nr_free()) * (PAGE_SIZE >> 10));

    if (!info.has_gic)
        panic("no interrupt controller in devicetree");
    if (!info.timer_irq)
        panic("no architected timer in devicetree");
    sched_init();
    gic_init(info.gic_dist, info.gic_cpu);
    timer_init(info.timer_irq);
    if (info.uart_irq)
        console_init_input(info.uart_irq);
    printk("  timer:           %lu Hz counter, %u Hz tick\n", timer_freq(), HZ);
    local_irq_enable();
    smp_boot(&info);

    selftest(info.bootargs);
    run_init(info.bootargs);
    printk("boot complete\n");
    idle();
}