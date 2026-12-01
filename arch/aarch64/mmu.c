// SPDX-License-Identifier: GPL-2.0-only
#include <stdint.h>
#include "kernel.h"
#include "mmu.h"
#include "panic.h"
#include "pmm.h"
#include "printk.h"
#include "string.h"
#include "sysreg.h"
#include "vm.h"

static pte_t *kernel_root;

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

pte_t *vm_kernel_root(void)
{
    return kernel_root;
}

static uint64_t tcr_value(void)
{
    uint64_t parange = read_sysreg(id_aa64mmfr0_el1) & 0xf;

    return TCR_T0SZ(VA_BITS) | TCR_IRGN0_WBWA | TCR_ORGN0_WBWA | TCR_SH0_INNER |
           TCR_TG0_4K | TCR_EPD1 | (parange << TCR_IPS_SHIFT);
}

static void mmu_enable(pte_t *root)
{
    uint64_t sctlr;

    write_sysreg(mair_el1, MAIR_VALUE);
    write_sysreg(tcr_el1, tcr_value());
    write_sysreg(ttbr0_el1, (uintptr_t)root);
    __asm__ volatile("dsb ish\n\ttlbi vmalle1\n\tdsb ish\n\tisb" ::: "memory");

    sctlr = read_sysreg(sctlr_el1);
    sctlr |= SCTLR_M | SCTLR_C | SCTLR_I | SCTLR_SA;
    sctlr &= ~(SCTLR_A | SCTLR_WXN);
    write_sysreg(sctlr_el1, sctlr);
    __asm__ volatile("isb" ::: "memory");
}

/* Identity map ram and the console, then turn on translation and caches. */
void mmu_init(const struct dt_info *info)
{
    kernel_root = table_alloc();

    for (unsigned i = 0; i < info->nram; i++) {
        phys_addr_t start = ALIGN_DOWN(info->ram[i].base, PAGE_SIZE);
        phys_addr_t end = ALIGN_UP(info->ram[i].base + info->ram[i].size, PAGE_SIZE);

        vm_map(kernel_root, start, start, end - start, PROT_NORMAL_RWX);
    }
    if (info->has_uart)
        vm_map(kernel_root, ALIGN_DOWN(info->uart_base, PAGE_SIZE),
               ALIGN_DOWN(info->uart_base, PAGE_SIZE), PAGE_SIZE, PROT_DEVICE);

    mmu_enable(kernel_root);
}
