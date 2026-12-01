// SPDX-License-Identifier: GPL-2.0-only
#include <stdint.h>
#include "kernel.h"
#include "mmu.h"
#include "panic.h"
#include "pmm.h"
#include "string.h"
#include "vm.h"

static pte_t *table_alloc(void)
{
    phys_addr_t pa = pmm_alloc_page();

    if (!pa)
        panic("mmu: out of memory for page tables");
    memset((void *)(uintptr_t)pa, 0, PAGE_SIZE);
    return (pte_t *)(uintptr_t)pa;
}

/* Returns the level 3 entry for va, allocating intermediate tables. */
static pte_t *walk_create(pte_t *root, virt_addr_t va)
{
    pte_t *table = root;

    for (unsigned level = 1; level < 3; level++) {
        pte_t *entry = &table[PT_INDEX(va, level)];

        if (!(*entry & PTE_VALID))
            *entry = (uintptr_t)table_alloc() | PTE_TABLE | PTE_VALID;
        else if (!(*entry & PTE_TABLE))
            panic("mmu: %p already mapped by a level %u block", (void *)va, level);
        table = (pte_t *)(uintptr_t)(*entry & PTE_ADDR_MASK);
    }
    return &table[PT_INDEX(va, 3)];
}

void vm_map(pte_t *root, virt_addr_t va, phys_addr_t pa, uint64_t size, uint64_t prot)
{
    if (!IS_ALIGNED(va | pa | size, PAGE_SIZE))
        panic("mmu: unaligned map %p -> %p (%lu)", (void *)va, (void *)pa, size);
    if ((va + size) >> VA_BITS)
        panic("mmu: %p is beyond the %u-bit address space", (void *)va, VA_BITS);

    for (uint64_t off = 0; off < size; off += PAGE_SIZE) {
        pte_t *pte = walk_create(root, va + off);

        *pte = ((pa + off) & PTE_ADDR_MASK) | prot | PTE_PAGE | PTE_VALID;
    }
}

/* Returns the leaf entry mapping va and its level, or NULL if unmapped. */
pte_t *vm_walk(pte_t *root, virt_addr_t va, unsigned *level)
{
    pte_t *table = root;

    for (unsigned l = 1; l <= 3; l++) {
        pte_t *entry = &table[PT_INDEX(va, l)];

        if (!(*entry & PTE_VALID))
            return NULL;
        if (l == 3 || !(*entry & PTE_TABLE)) {
            if (level)
                *level = l;
            return entry;
        }
        table = (pte_t *)(uintptr_t)(*entry & PTE_ADDR_MASK);
    }
    return NULL;
}
