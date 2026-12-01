// SPDX-License-Identifier: GPL-2.0-only
#include <stdint.h>
#include "percpu.h"
#include "sysreg.h"

struct cpu cpus[MAX_CPUS];
unsigned nr_cpus = 1;

/* Must run before anything that asks which cpu it is on. */
void percpu_init_boot(uint64_t mpidr)
{
    cpus[0].id = 0;
    cpus[0].mpidr = mpidr;
    cpus[0].online = 1;
    write_sysreg(tpidr_el1, (uintptr_t)&cpus[0]);
}
