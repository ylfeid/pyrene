/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stdint.h>
#include "sysreg.h"

#define DAIF_IRQ    (1UL << 7)

static inline void local_irq_enable(void)
{
    __asm__ volatile("msr daifclr, #2" ::: "memory");
}

static inline void local_irq_disable(void)
{
    __asm__ volatile("msr daifset, #2" ::: "memory");
}

static inline uint64_t local_irq_save(void)
{
    uint64_t flags = read_sysreg(daif);

    local_irq_disable();
    return flags;
}

static inline void local_irq_restore(uint64_t flags)
{
    write_sysreg(daif, flags);
}

static inline int irqs_disabled(void)
{
    return !!(read_sysreg(daif) & DAIF_IRQ);
}

static inline void wait_for_interrupt(void)
{
    __asm__ volatile("wfi" ::: "memory");
}
