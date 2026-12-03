/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "sysreg.h"

#define MAX_CPUS        8
#define MPIDR_AFF_MASK  0xff00ffffffUL

struct thread;

struct cpu {
    unsigned id;
    uint64_t mpidr;
    volatile int online;
    uintptr_t stack_top;    /* boot stack for secondaries */
    uint8_t gic_mask;       /* this cpu's bit in gic sgi target lists */
    volatile unsigned long ipi_count;

    /* scheduler state, only touched by this cpu with interrupts off */
    struct thread *current;
    struct thread *idle;
    struct thread *zombie;  /* exited thread to free after the switch */
    int need_resched;
    uint64_t timer_deadline;
    uintptr_t active_root;  /* translation table loaded in ttbr0_el1 */
};

/* secondary_entry in boot.S loads the stack from here */
#define CPU_STACK_TOP_OFFSET    24
_Static_assert(offsetof(struct cpu, stack_top) == CPU_STACK_TOP_OFFSET,
               "struct cpu layout must match boot.S");

extern struct cpu cpus[MAX_CPUS];
extern unsigned nr_cpus;

static inline struct cpu *this_cpu(void)
{
    return (struct cpu *)read_sysreg(tpidr_el1);
}

static inline unsigned cpu_id(void)
{
    return this_cpu()->id;
}

void percpu_init_boot(uint64_t mpidr);
