// SPDX-License-Identifier: GPL-2.0-only
#include <stdint.h>
#include "panic.h"
#include "psci.h"

static enum psci_conduit conduit;

static int64_t psci_call(uint64_t fn, uint64_t a1, uint64_t a2, uint64_t a3)
{
    register uint64_t x0 __asm__("x0") = fn;
    register uint64_t x1 __asm__("x1") = a1;
    register uint64_t x2 __asm__("x2") = a2;
    register uint64_t x3 __asm__("x3") = a3;

    if (conduit == PSCI_HVC)
        __asm__ volatile("hvc #0" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3) :: "memory");
    else if (conduit == PSCI_SMC)
        __asm__ volatile("smc #0" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3) :: "memory");
    else
        return PSCI_NOT_SUPPORTED;
    return (int64_t)x0;
}

int psci_init(enum psci_conduit c)
{
    conduit = c;
    return conduit == PSCI_NONE ? -1 : 0;
}

uint32_t psci_version(void)
{
    return (uint32_t)psci_call(PSCI_0_2_VERSION, 0, 0, 0);
}

int psci_cpu_on(uint64_t mpidr, uintptr_t entry, uint64_t context)
{
    return (int)psci_call(PSCI_0_2_CPU_ON_64, mpidr, entry, context);
}

void psci_system_off(void)
{
    psci_call(PSCI_0_2_SYSTEM_OFF, 0, 0, 0);
    panic("psci: system off returned");
}
