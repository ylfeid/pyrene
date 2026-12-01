/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stdint.h>
#include "devicetree.h"
#include "pmm.h"

typedef uint64_t pte_t;
typedef uint64_t virt_addr_t;

void vm_map(pte_t *root, virt_addr_t va, phys_addr_t pa, uint64_t size, uint64_t prot);
pte_t *vm_walk(pte_t *root, virt_addr_t va, unsigned *level);

void mmu_init(const struct dt_info *info);
pte_t *vm_kernel_root(void);
void mmu_init_secondary(void);
