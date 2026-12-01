/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stdint.h>
#include "sysreg.h"

#define MAX_CPUS        8
#define MPIDR_AFF_MASK  0xff00ffffffUL

struct cpu {
    unsigned id;
    uint64_t mpidr;
    volatile int online;
    uintptr_t stack_top;    /* boot stack for secondaries */
};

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
