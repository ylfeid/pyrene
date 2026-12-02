// SPDX-License-Identifier: GPL-2.0-only
#include <stddef.h>
#include <stdint.h>
#include "cache.h"
#include "gic.h"
#include "irq.h"
#include "irqflags.h"
#include "percpu.h"
#include "pmm.h"
#include "printk.h"
#include "sched.h"
#include "psci.h"
#include "smp.h"
#include "timer.h"
#include "trap.h"
#include "vm.h"

#define SECONDARY_STACK_PAGES   THREAD_STACK_PAGES
#define ONLINE_TIMEOUT_NS       500000000UL

/*
 * First C code on a secondary cpu, still with the mmu off. Once set up it
 * becomes this cpu's idle thread and runs whatever the scheduler hands it.
 */
void secondary_main(void)
{
    struct cpu *cpu;

    mmu_init_secondary();
    exceptions_init();

    cpu = this_cpu();
    cpu->gic_mask = gic_cpu_init();
    sched_init_secondary();
    __atomic_store_n(&cpu->online, 1, __ATOMIC_RELEASE);
    __asm__ volatile("sev");

    timer_init_cpu();
    local_irq_enable();
    for (;;)
        wait_for_interrupt();
}

static int boot_cpu(unsigned idx, uint64_t mpidr)
{
    struct cpu *cpu = &cpus[idx];
    phys_addr_t stack = pmm_alloc_pages(SECONDARY_STACK_PAGES);
    uint64_t deadline;
    int ret;

    if (!stack)
        return -1;

    cpu->id = idx;
    cpu->mpidr = mpidr;
    cpu->online = 0;
    cpu->stack_top = stack + SECONDARY_STACK_PAGES * PAGE_SIZE;
    /* The new cpu reads this with its caches off. */
    dcache_clean_range(cpu, sizeof(*cpu));

    ret = psci_cpu_on(mpidr, (uintptr_t)secondary_entry, (uintptr_t)cpu);
    if (ret != PSCI_SUCCESS) {
        printk("smp: cpu %u (mpidr %lx) failed to start: %d\n", idx, mpidr, ret);
        pmm_free_pages(stack, SECONDARY_STACK_PAGES);
        return -1;
    }

    /* Poll the counter, not the tick, so this works with interrupts masked. */
    deadline = timer_uptime_ns() + ONLINE_TIMEOUT_NS;
    while (!__atomic_load_n(&cpu->online, __ATOMIC_ACQUIRE)) {
        if (timer_uptime_ns() > deadline) {
            printk("smp: cpu %u (mpidr %lx) did not come online\n", idx, mpidr);
            return -1;
        }
        __asm__ volatile("wfe");
    }
    return 0;
}

static void ipi_ping(unsigned intid, void *arg)
{
    (void)intid;
    (void)arg;
    __atomic_fetch_add(&this_cpu()->ipi_count, 1, __ATOMIC_RELAXED);
}

static void ipi_reschedule(unsigned intid, void *arg)
{
    (void)intid;
    (void)arg;
    this_cpu()->need_resched = 1;
}

/*
 * Nudges one idle cpu, other than this one, to look at the run queue now
 * rather than at its next tick. Reading other cpus' current is racy, but a
 * wrong guess only costs a spurious or a missed early wakeup.
 */
void smp_kick_idle_cpu(void)
{
    unsigned self = cpu_id();

    for (unsigned i = 0; i < nr_cpus; i++) {
        struct cpu *cpu = &cpus[i];

        if (i != self && cpu->online && cpu->current == cpu->idle) {
            smp_send_ipi(i, IPI_RESCHEDULE);
            return;
        }
    }
}

static void ipi_stop(unsigned intid, void *arg)
{
    (void)intid;
    (void)arg;
    __asm__ volatile("msr daifset, #0xf" ::: "memory");
    for (;;)
        __asm__ volatile("wfe");
}

/* Halts every other cpu, e.g. so a panic report is not interleaved. */
void smp_stop_others(void)
{
    unsigned self = cpu_id();

    for (unsigned i = 0; i < nr_cpus; i++)
        if (i != self && cpus[i].online)
            smp_send_ipi(i, IPI_STOP);
}

void smp_send_ipi(unsigned cpu, unsigned ipi)
{
    gic_send_sgi(ipi, cpus[cpu].gic_mask);
}

void smp_boot(const struct dt_info *info)
{
    uint64_t self = this_cpu()->mpidr;

    this_cpu()->gic_mask = gic_cpu_mask();
    irq_register(IPI_PING, ipi_ping, NULL);
    irq_register(IPI_RESCHEDULE, ipi_reschedule, NULL);
    irq_register(IPI_STOP, ipi_stop, NULL);

    for (unsigned i = 0; i < info->ncpus && i < DT_MAX_CPUS && nr_cpus < MAX_CPUS; i++) {
        if (info->cpu_mpidr[i] == self)
            continue;
        if (!boot_cpu(nr_cpus, info->cpu_mpidr[i]))
            nr_cpus++;
    }
    printk("  smp:             %u cpus online\n", nr_cpus);
}
