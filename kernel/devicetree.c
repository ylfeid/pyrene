// SPDX-License-Identifier: GPL-2.0-only
#include <stddef.h>
#include <stdint.h>
#include "devicetree.h"
#include "fdt.h"
#include "string.h"

struct dt_state {
    struct dt_info *info;
    int is_memory;
    int is_uart;
    int is_gic;
    int is_timer;
    const uint8_t *irqs;
    uint32_t irqs_len;
    int is_chosen;
    int is_cpu;
    int is_psci;
    int have_reg;
    uint64_t reg_base;
    const uint8_t *reg;
    uint32_t reg_len;
};

static int name_is(const char *name, const char *base)
{
    size_t n = strlen(base);

    return !strncmp(name, base, n) && (name[n] == '\0' || name[n] == '@');
}

static int on_node(void *arg, const struct fdt_node *node)
{
    struct dt_state *st = arg;

    st->is_memory = node->depth == 1 && name_is(node->name, "memory");
    st->is_uart = 0;
    st->is_gic = 0;
    st->is_timer = 0;
    st->irqs = NULL;
    st->irqs_len = 0;
    st->reg = NULL;
    st->reg_len = 0;
    st->is_chosen = node->depth == 1 && name_is(node->name, "chosen");
    st->have_reg = 0;
    st->is_psci = node->depth == 1 && name_is(node->name, "psci");
    st->is_cpu = node->depth == 2 && !strncmp(node->name, "cpu@", 4);

    if (st->is_cpu)
        st->info->ncpus++;
    return 0;
}

/* A gic interrupt specifier is <type number flags>: type 0 is an spi, 1 a ppi. */
static unsigned gic_intid(const uint8_t *spec)
{
    uint64_t type = fdt_read_cells(spec, 1);
    uint64_t num = fdt_read_cells(spec + 4, 1);

    return (unsigned)(type == 1 ? 16 + num : 32 + num);
}

static int on_prop(void *arg, const struct fdt_node *node, const char *name,
                   const void *data, uint32_t len)
{
    struct dt_state *st = arg;
    struct dt_info *info = st->info;
    
    if (st->is_psci && !strcmp(name, "method")) {
        if (!strcmp(data, "hvc"))
            info->psci = PSCI_HVC;
        else if (!strcmp(data, "smc"))
            info->psci = PSCI_SMC;
    }

    if (st->is_chosen) {
        if (!strcmp(name, "bootargs"))
            info->bootargs = data;
        else if (!strcmp(name, "stdout-path"))
            info->stdout_path = data;
    }

    if (!strcmp(name, "reg")) {
        unsigned a = node->parent_addr_cells;
        unsigned s = node->parent_size_cells;
        uint32_t stride = (a + s) * 4;

        if (st->is_memory && stride) {
            for (uint32_t off = 0; off + stride <= len && info->nram < DT_MAX_REGIONS; off += stride) {
                const uint8_t *e = (const uint8_t *)data + off;

                info->ram[info->nram].base = fdt_read_cells(e, a);
                info->ram[info->nram].size = fdt_read_cells(e + a * 4, s);
                info->nram++;
            }
        } else if (st->is_cpu && len >= a * 4) {
            if (info->ncpus <= DT_MAX_CPUS)
                info->cpu_mpidr[info->ncpus - 1] = fdt_read_cells(data, a);
        } else if (len >= a * 4) {
            st->reg = data;
            st->reg_len = len;
            st->have_reg = 1;
            st->reg_base = fdt_read_cells(data, a);
        }
    } else if (!strcmp(name, "interrupts")) {
        st->irqs = data;
        st->irqs_len = len;
    } else if (!strcmp(name, "compatible")) {
        if (fdt_compatible(data, len, "arm,pl011"))
            st->is_uart = 1;
        if (fdt_compatible(data, len, "arm,cortex-a15-gic") ||
            fdt_compatible(data, len, "arm,gic-400"))
            st->is_gic = 1;
        if (fdt_compatible(data, len, "arm,armv8-timer"))
            st->is_timer = 1;
    }

    if (st->is_uart && st->have_reg && !info->has_uart) {
        info->uart_base = st->reg_base;
        info->has_uart = 1;
    }

    if (st->is_uart && st->irqs && st->irqs_len >= 12 && st->have_reg &&
        info->has_uart && info->uart_base == st->reg_base && !info->uart_irq)
        info->uart_irq = gic_intid(st->irqs);

    if (st->is_gic && st->reg && !info->has_gic) {
        unsigned a = node->parent_addr_cells;
        unsigned sc = node->parent_size_cells;
        uint32_t stride = (a + sc) * 4;

        if (stride && st->reg_len >= 2 * stride) {
            info->gic_dist = fdt_read_cells(st->reg, a);
            info->gic_cpu = fdt_read_cells(st->reg + stride, a);
            info->has_gic = 1;
        }
    }
    /*
     * The architected timer lists four PPIs: secure physical, non-secure
     * physical, virtual and hypervisor. Each is <type number flags>.
     */
    if (st->is_timer && st->irqs && st->irqs_len >= 3 * 12 && !info->timer_irq)
        info->timer_irq = gic_intid(st->irqs + 2 * 12);
    return 0;
}

int dt_parse(const void *fdt, struct dt_info *info)
{
    struct dt_state st = { .info = info };
    uint64_t addr, size;

    memset(info, 0, sizeof(*info));
    if (fdt_check(fdt))
        return -1;

    info->fdt.base = (uintptr_t)fdt;
    info->fdt.size = fdt32_to_cpu(((const struct fdt_header *)fdt)->totalsize);

    for (unsigned i = 0; info->nreserved < DT_MAX_REGIONS &&
                         !fdt_memreserve(fdt, i, &addr, &size); i++) {
        info->reserved[info->nreserved].base = addr;
        info->reserved[info->nreserved].size = size;
        info->nreserved++;
    }

    return fdt_walk(fdt, on_node, on_prop, &st);
}