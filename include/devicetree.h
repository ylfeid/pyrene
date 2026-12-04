/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stdint.h>

#define DT_MAX_REGIONS 8
#define DT_MAX_CPUS    8

enum psci_conduit {
    PSCI_NONE,
    PSCI_HVC,
    PSCI_SMC,
};

struct dt_region {
    uint64_t base;
    uint64_t size;
};

struct dt_info {
    struct dt_region fdt;
    struct dt_region ram[DT_MAX_REGIONS];
    unsigned nram;
    struct dt_region reserved[DT_MAX_REGIONS];
    unsigned nreserved;
    unsigned ncpus;
    uint64_t cpu_mpidr[DT_MAX_CPUS];
    enum psci_conduit psci;
    int has_uart;
    uint64_t uart_base;
    unsigned uart_irq;      /* 0 if the devicetree gives none */
    int has_gic;
    uint64_t gic_dist;
    uint64_t gic_cpu;
    unsigned timer_irq;     /* virtual timer interrupt id, 0 if absent */
    const char *bootargs;
    const char *stdout_path;
};

int dt_parse(const void *fdt, struct dt_info *info);