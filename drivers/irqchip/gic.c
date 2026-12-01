// SPDX-License-Identifier: GPL-2.0-only
#include <stdint.h>
#include "gic.h"
#include "io.h"

static uintptr_t gicd, gicc;
static unsigned nirqs;

void gic_init(uintptr_t dist, uintptr_t cpu)
{
    gicd = dist;
    gicc = cpu;

    mmio_write32(gicd + GICD_CTLR, 0);
    nirqs = 32 * ((mmio_read32(gicd + GICD_TYPER) & 0x1f) + 1);
    if (nirqs > GIC_SPURIOUS)
        nirqs = GIC_SPURIOUS;

    for (unsigned i = 0; i < nirqs / 32; i++) {
        mmio_write32(gicd + GICD_ICENABLER(i), ~0U);
        mmio_write32(gicd + GICD_ICPENDR(i), ~0U);
    }
    for (unsigned i = 0; i < nirqs / 4; i++)
        mmio_write32(gicd + GICD_IPRIORITYR(i), GIC_PRIO_DEFAULT * 0x01010101U);
    /* Route every shared interrupt to cpu 0; banked SGI/PPI targets are read-only. */
    for (unsigned i = 8; i < nirqs / 4; i++)
        mmio_write32(gicd + GICD_ITARGETSR(i), 0x01010101U);
    mmio_write32(gicd + GICD_CTLR, 1);

    (void)gic_cpu_init();
}

/*
 * Per-cpu setup: the cpu interface and the banked sgi/ppi registers.
 * Returns this cpu's bit in the sgi target list.
 */
uint8_t gic_cpu_init(void)
{
    mmio_write32(gicd + GICD_ICENABLER(0), ~0U);
    mmio_write32(gicd + GICD_ICPENDR(0), ~0U);
    for (unsigned i = 0; i < 8; i++)
        mmio_write32(gicd + GICD_IPRIORITYR(i), GIC_PRIO_DEFAULT * 0x01010101U);

    mmio_write32(gicc + GICC_PMR, 0xf0);
    mmio_write32(gicc + GICC_BPR, 0);
    mmio_write32(gicc + GICC_CTLR, 1);

    return gic_cpu_mask();
}

/* The banked targets of the private interrupts name the reading cpu. */
uint8_t gic_cpu_mask(void)
{
    return mmio_read32(gicd + GICD_ITARGETSR(0)) & 0xff;
}

unsigned gic_nr_irqs(void)
{
    return nirqs;
}

void gic_enable(unsigned intid)
{
    mmio_write32(gicd + GICD_ISENABLER(intid / 32), 1U << (intid % 32));
}

void gic_disable(unsigned intid)
{
    mmio_write32(gicd + GICD_ICENABLER(intid / 32), 1U << (intid % 32));
}

uint32_t gic_ack(void)
{
    return mmio_read32(gicc + GICC_IAR);
}

void gic_eoi(uint32_t iar)
{
    mmio_write32(gicc + GICC_EOIR, iar);
}

void gic_send_sgi(unsigned intid, uint8_t targets)
{
    __asm__ volatile("dsb ishst" ::: "memory");
    mmio_write32(gicd + GICD_SGIR, ((uint32_t)targets << 16) | (intid & 0xf));
}
