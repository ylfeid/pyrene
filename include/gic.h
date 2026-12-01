/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stdint.h>

#define GIC_DIST_SIZE       0x1000
#define GIC_CPU_SIZE        0x2000

/* Distributor */
#define GICD_CTLR           0x000
#define GICD_TYPER          0x004
#define GICD_ISENABLER(n)   (0x100 + 4 * (n))
#define GICD_ICENABLER(n)   (0x180 + 4 * (n))
#define GICD_ICPENDR(n)     (0x280 + 4 * (n))
#define GICD_IPRIORITYR(n)  (0x400 + 4 * (n))
#define GICD_ITARGETSR(n)   (0x800 + 4 * (n))
#define GICD_ICFGR(n)       (0xc00 + 4 * (n))
#define GICD_SGIR           0xf00

/* CPU interface */
#define GICC_CTLR           0x000
#define GICC_PMR            0x004
#define GICC_BPR            0x008
#define GICC_IAR            0x00c
#define GICC_EOIR           0x010

#define GIC_INTID_MASK      0x3ff
#define GIC_SPURIOUS        1023
#define GIC_PRIO_DEFAULT    0xa0

void gic_init(uintptr_t dist, uintptr_t cpu);
uint8_t gic_cpu_init(void);
uint8_t gic_cpu_mask(void);
unsigned gic_nr_irqs(void);
void gic_enable(unsigned intid);
void gic_disable(unsigned intid);
uint32_t gic_ack(void);
void gic_eoi(uint32_t iar);
void gic_send_sgi(unsigned intid, uint8_t targets);
