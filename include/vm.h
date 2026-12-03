/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stdint.h>
#include "devicetree.h"
#include "pmm.h"

typedef uint64_t pte_t;
typedef uint64_t virt_addr_t;

/*
 * The kernel lives in the low identity map. User space gets one level 1
 * slot of its own, so a process's table is the kernel's level 1 entries
 * plus its private subtree under this slot.
 */
#define USER_BASE   0x1000000000UL
#define USER_SIZE   (1UL << 30)
#define USER_END    (USER_BASE + USER_SIZE)

void vm_map(pte_t *root, virt_addr_t va, phys_addr_t pa, uint64_t size, uint64_t prot);
pte_t *vm_walk(pte_t *root, virt_addr_t va, unsigned *level);

void mmu_init(const struct dt_info *info);
pte_t *vm_kernel_root(void);
void mmu_init_secondary(void);
pte_t *vm_create_user(void);
void vm_destroy_user(pte_t *root);
void vm_switch(pte_t *root);
int vm_user_access_ok(pte_t *root, virt_addr_t va, uint64_t len, int write);
