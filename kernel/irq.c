// SPDX-License-Identifier: GPL-2.0-only
#include <stddef.h>
#include "gic.h"
#include "irq.h"
#include "panic.h"
#include "printk.h"

#define NR_IRQS 256

struct irq_desc {
    irq_handler_t handler;
    void *arg;
    unsigned long count;
};

static struct irq_desc irqs[NR_IRQS];
static unsigned long spurious;

void irq_register(unsigned intid, irq_handler_t handler, void *arg)
{
    if (intid >= NR_IRQS || intid >= gic_nr_irqs())
        panic("irq: intid %u out of range", intid);
    if (irqs[intid].handler)
        panic("irq: intid %u already has a handler", intid);

    irqs[intid].handler = handler;
    irqs[intid].arg = arg;
    gic_enable(intid);
}

/* Called from the irq vector: drain and dispatch every pending interrupt. */
void irq_handle(void)
{
    for (;;) {
        uint32_t iar = gic_ack();
        unsigned intid = iar & GIC_INTID_MASK;

        if (intid >= GIC_SPURIOUS - 3) {
            if (intid == GIC_SPURIOUS)
                spurious++;
            return;
        }

        if (intid < NR_IRQS && irqs[intid].handler) {
            irqs[intid].count++;
            irqs[intid].handler(intid, irqs[intid].arg);
        } else {
            printk("irq: no handler for intid %u, disabling\n", intid);
            gic_disable(intid);
        }
        gic_eoi(iar);
    }
}

unsigned long irq_count(unsigned intid)
{
    return intid < NR_IRQS ? irqs[intid].count : 0;
}

unsigned long irq_spurious(void)
{
    return spurious;
}
