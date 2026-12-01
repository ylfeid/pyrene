// SPDX-License-Identifier: GPL-2.0-only
#include <stdint.h>
#include "cache.h"
#include "gic.h"
#include "irqflags.h"
#include "percpu.h"
#include "pmm.h"
#include "printk.h"
#include "psci.h"
#include "smp.h"
#include "timer.h"
#include "trap.h"
#include "vm.h"

#define SECONDARY_STACK_PAGES   4
#define ONLINE_TIMEOUT_TICKS    (HZ / 2)

/* First C code on a secondary cpu, still with the mmu off. */
void secondary_main(void)
{
    struct cpu *cpu;

    mmu_init_secondary();
    exceptions_init();
    gic_cpu_init();

    cpu = this_cpu();
    __atomic_store_n(&cpu->online, 1, __ATOMIC_RELEASE);
    __asm__ volatile("sev");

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

    deadline = timer_ticks() + ONLINE_TIMEOUT_TICKS;
    while (!__atomic_load_n(&cpu->online, __ATOMIC_ACQUIRE)) {
        if (timer_ticks() > deadline) {
            printk("smp: cpu %u (mpidr %lx) did not come online\n", idx, mpidr);
            return -1;
        }
        wait_for_interrupt();
    }
    return 0;
}

void smp_boot(const struct dt_info *info)
{
    uint64_t self = this_cpu()->mpidr;

    for (unsigned i = 0; i < info->ncpus && i < DT_MAX_CPUS && nr_cpus < MAX_CPUS; i++) {
        if (info->cpu_mpidr[i] == self)
            continue;
        if (!boot_cpu(nr_cpus, info->cpu_mpidr[i]))
            nr_cpus++;
    }
    printk("  smp:             %u cpus online\n", nr_cpus);
}
