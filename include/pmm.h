/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "devicetree.h"

#define PAGE_SHIFT  12
#define PAGE_SIZE   (1UL << PAGE_SHIFT)

typedef uint64_t phys_addr_t;

void pmm_init(const struct dt_info *info);
phys_addr_t pmm_alloc_pages(size_t count);
void pmm_free_pages(phys_addr_t pa, size_t count);
size_t pmm_nr_total(void);
size_t pmm_nr_free(void);

static inline phys_addr_t pmm_alloc_page(void)
{
    return pmm_alloc_pages(1);
}

static inline void pmm_free_page(phys_addr_t pa)
{
    pmm_free_pages(pa, 1);
}
