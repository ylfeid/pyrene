// SPDX-License-Identifier: GPL-2.0-only
#include <stdint.h>
#include "gic.h"
#include "kernel.h"
#include "mmu.h"
#include "panic.h"
#include "percpu.h"
#include "pmm.h"
#include "printk.h"
#include "string.h"
#include "sysreg.h"
#include "vm.h"

extern char __text_start[], __text_end[], __rodata_start[], __rodata_end[];
extern char __data_start[], __kernel_end[];

static pte_t *kernel_root;

static pte_t *table_alloc(void)
{
    phys_addr_t pa = pmm_alloc_page();

    if (!pa)
        panic("mmu: out of memory for page tables");
    memset((void *)(uintptr_t)pa, 0, PAGE_SIZE);
    return (pte_t *)(uintptr_t)pa;
}

/* Returns the entry for va at the given level, allocating tables above it. */
static pte_t *walk_create(pte_t *root, virt_addr_t va, unsigned target)
{
    pte_t *table = root;

    for (unsigned level = 1; level < target; level++) {
        pte_t *entry = &table[PT_INDEX(va, level)];

        if (!(*entry & PTE_VALID))
            *entry = (uintptr_t)table_alloc() | PTE_TABLE | PTE_VALID;
        else if (!(*entry & PTE_TABLE))
            panic("mmu: %p already mapped by a level %u block", (void *)va, level);
        table = (pte_t *)(uintptr_t)(*entry & PTE_ADDR_MASK);
    }
    return &table[PT_INDEX(va, target)];
}

/* Picks the largest level whose block fits at va/pa with size bytes left. */
static unsigned map_level(virt_addr_t va, phys_addr_t pa, uint64_t size)
{
    for (unsigned level = 1; level < 3; level++) {
        uint64_t block = PT_BLOCK_SIZE(level);

        if (IS_ALIGNED(va | pa, block) && size >= block)
            return level;
    }
    return 3;
}

void vm_map(pte_t *root, virt_addr_t va, phys_addr_t pa, uint64_t size, uint64_t prot)
{
    if (!IS_ALIGNED(va | pa | size, PAGE_SIZE))
        panic("mmu: unaligned map %p -> %p (%lu)", (void *)va, (void *)pa, size);
    if ((va + size) >> VA_BITS)
        panic("mmu: %p is beyond the %u-bit address space", (void *)va, VA_BITS);

    while (size) {
        unsigned level = map_level(va, pa, size);
        uint64_t step = PT_BLOCK_SIZE(level);
        pte_t *pte = walk_create(root, va, level);

        if (*pte & PTE_VALID)
            panic("mmu: %p is already mapped", (void *)va);
        *pte = (pa & PTE_ADDR_MASK) | prot | PTE_VALID |
               (level == 3 ? PTE_PAGE : PTE_BLOCK);
        va += step;
        pa += step;
        size -= step;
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
    this_cpu()->active_root = (uintptr_t)root;
    uint64_t sctlr;

    write_sysreg(mair_el1, MAIR_VALUE);
    write_sysreg(tcr_el1, tcr_value());
    write_sysreg(ttbr0_el1, (uintptr_t)root);
    __asm__ volatile("dsb ish\n\ttlbi vmalle1\n\tdsb ish\n\tisb" ::: "memory");

    sctlr = read_sysreg(sctlr_el1);
    sctlr |= SCTLR_M | SCTLR_C | SCTLR_I | SCTLR_SA;
    sctlr |= SCTLR_WXN;
    sctlr &= ~SCTLR_A;
    write_sysreg(sctlr_el1, sctlr);
    __asm__ volatile("isb" ::: "memory");
}

static void map_identity(phys_addr_t start, phys_addr_t end, uint64_t prot)
{
    if (start < end)
        vm_map(kernel_root, start, start, end - start, prot);
}

static void map_ram(phys_addr_t start, phys_addr_t end)
{
    phys_addr_t kstart = (uintptr_t)__text_start;
    phys_addr_t kend = (uintptr_t)__kernel_end;

    if (end <= kstart || start >= kend) {
        map_identity(start, end, PROT_NORMAL_RW);
        return;
    }
    map_identity(start, kstart, PROT_NORMAL_RW);
    map_identity((uintptr_t)__text_start, (uintptr_t)__text_end, PROT_NORMAL_RX);
    map_identity((uintptr_t)__rodata_start, (uintptr_t)__rodata_end, PROT_NORMAL_RO);
    map_identity((uintptr_t)__data_start, kend, PROT_NORMAL_RW);
    map_identity(kend, end, PROT_NORMAL_RW);
}

static void map_device(phys_addr_t pa, uint64_t size)
{
    phys_addr_t start = ALIGN_DOWN(pa, PAGE_SIZE);

    map_identity(start, ALIGN_UP(pa + size, PAGE_SIZE), PROT_DEVICE);
}

/*
 * Identity map ram and the console, then turn on translation and caches.
 * Kernel text is read-only and executable, rodata is read-only, and
 * everything else is writable but never executable.
 */
void mmu_init(const struct dt_info *info)
{
    kernel_root = table_alloc();

    for (unsigned i = 0; i < info->nram; i++)
        map_ram(ALIGN_DOWN(info->ram[i].base, PAGE_SIZE),
                ALIGN_UP(info->ram[i].base + info->ram[i].size, PAGE_SIZE));
    if (info->has_uart)
        map_device(info->uart_base, PAGE_SIZE);
    if (info->has_gic) {
        map_device(info->gic_dist, GIC_DIST_SIZE);
        map_device(info->gic_cpu, GIC_CPU_SIZE);
    }

    mmu_enable(kernel_root);
}

/* Secondary cpus share the boot cpu's tables. */
void mmu_init_secondary(void)
{
    mmu_enable(kernel_root);
}

/* A fresh address space: the kernel's mappings and an empty user slot. */
pte_t *vm_create_user(void)
{
    pte_t *root = table_alloc();

    memcpy(root, kernel_root, PAGE_SIZE);
    if (root[PT_INDEX(USER_BASE, 1)])
        panic("mmu: the kernel uses the user slot");
    return root;
}

/* Frees every page and table under the user slot, then the root itself. */
void vm_destroy_user(pte_t *root)
{
    pte_t l1 = root[PT_INDEX(USER_BASE, 1)];

    if (l1 & PTE_VALID) {
        pte_t *l2 = (pte_t *)(uintptr_t)(l1 & PTE_ADDR_MASK);

        for (unsigned i = 0; i < PT_ENTRIES; i++) {
            pte_t *l3;

            if (!(l2[i] & PTE_VALID))
                continue;
            if (!(l2[i] & PTE_TABLE))
                panic("mmu: unexpected block in a user address space");
            l3 = (pte_t *)(uintptr_t)(l2[i] & PTE_ADDR_MASK);
            for (unsigned j = 0; j < PT_ENTRIES; j++)
                if (l3[j] & PTE_VALID)
                    pmm_free_page(l3[j] & PTE_ADDR_MASK);
            pmm_free_page((uintptr_t)l3);
        }
        pmm_free_page((uintptr_t)l2);
    }
    pmm_free_page((uintptr_t)root);
}

/*
 * Loads an address space on this cpu. There are no asids yet, so the whole
 * tlb goes with it.
 */
void vm_switch(pte_t *root)
{
    struct cpu *cpu = this_cpu();

    if (!root)
        root = kernel_root;
    if (cpu->active_root == (uintptr_t)root)
        return;
    cpu->active_root = (uintptr_t)root;
    write_sysreg(ttbr0_el1, (uintptr_t)root);
    __asm__ volatile("isb\n\ttlbi vmalle1\n\tdsb nsh\n\tisb" ::: "memory");
}

/* Whether [va, va + len) is user memory that el0 may read, or write. */
int vm_user_access_ok(pte_t *root, virt_addr_t va, uint64_t len, int write)
{
    virt_addr_t end = va + len;

    if (end < va || va < USER_BASE || end > USER_END)
        return 0;
    for (virt_addr_t p = ALIGN_DOWN(va, PAGE_SIZE); p < end; p += PAGE_SIZE) {
        unsigned level;
        pte_t *pte = vm_walk(root, p, &level);

        if (!pte || !(*pte & PTE_AP_EL0))
            return 0;
        if (write && (*pte & PTE_AP_MASK) != PTE_AP_USER_RW)
            return 0;
    }
    return 1;
}
