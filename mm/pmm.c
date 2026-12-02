// SPDX-License-Identifier: GPL-2.0-only
#include <stddef.h>
#include <stdint.h>
#include "bitmap.h"
#include "kernel.h"
#include "panic.h"
#include "pmm.h"
#include "spinlock.h"
#include "string.h"

extern char _start[], __kernel_end[];

static uint64_t *bitmap;
static phys_addr_t base;
static size_t npages;
static size_t nfree;
static size_t hint;
static spinlock_t pmm_lock = SPINLOCK_INIT;

static void range_free(phys_addr_t start, phys_addr_t end)
{
    phys_addr_t limit = base + ((phys_addr_t)npages << PAGE_SHIFT);

    start = MAX(ALIGN_UP(start, PAGE_SIZE), base);
    end = MIN(ALIGN_DOWN(end, PAGE_SIZE), limit);

    for (phys_addr_t pa = start; pa < end; pa += PAGE_SIZE) {
        size_t pfn = (pa - base) >> PAGE_SHIFT;

        if (bitmap_test(bitmap, pfn)) {
            bitmap_clear(bitmap, pfn);
            nfree++;
        }
    }
}

static void range_reserve(phys_addr_t start, phys_addr_t end)
{
    phys_addr_t limit = base + ((phys_addr_t)npages << PAGE_SHIFT);

    start = MAX(ALIGN_DOWN(start, PAGE_SIZE), base);
    end = MIN(ALIGN_UP(end, PAGE_SIZE), limit);

    for (phys_addr_t pa = start; pa < end; pa += PAGE_SIZE) {
        size_t pfn = (pa - base) >> PAGE_SHIFT;

        if (!bitmap_test(bitmap, pfn)) {
            bitmap_set(bitmap, pfn);
            nfree--;
        }
    }
}

void pmm_init(const struct dt_info *info)
{
    phys_addr_t lo = UINT64_MAX, hi = 0;

    if (!info->nram)
        panic("pmm: no memory in devicetree");

    for (unsigned i = 0; i < info->nram; i++) {
        lo = MIN(lo, info->ram[i].base);
        hi = MAX(hi, info->ram[i].base + info->ram[i].size);
    }

    base = ALIGN_DOWN(lo, PAGE_SIZE);
    npages = (ALIGN_UP(hi, PAGE_SIZE) - base) >> PAGE_SHIFT;
    bitmap = (uint64_t *)ALIGN_UP((uintptr_t)__kernel_end, PAGE_SIZE);
    memset(bitmap, 0xff, BITMAP_WORDS(npages) * sizeof(uint64_t));

    for (unsigned i = 0; i < info->nram; i++)
        range_free(info->ram[i].base, info->ram[i].base + info->ram[i].size);

    range_reserve((uintptr_t)_start, (uintptr_t)bitmap + BITMAP_WORDS(npages) * sizeof(uint64_t));
    range_reserve(info->fdt.base, info->fdt.base + info->fdt.size);
    for (unsigned i = 0; i < info->nreserved; i++)
        range_reserve(info->reserved[i].base, info->reserved[i].base + info->reserved[i].size);
}

/* Returns the physical address of count contiguous free pages, or 0. */
phys_addr_t pmm_alloc_pages(size_t count)
{
    uint64_t flags;
    size_t pfn;

    if (!count)
        return 0;

    flags = spin_lock_irqsave(&pmm_lock);
    pfn = count > nfree ? npages : bitmap_find_clear_run(bitmap, npages, hint, count);
    if (pfn == npages && hint && count <= nfree)
        pfn = bitmap_find_clear_run(bitmap, npages, 0, count);
    if (pfn == npages) {
        spin_unlock_irqrestore(&pmm_lock, flags);
        return 0;
    }

    for (size_t i = 0; i < count; i++)
        bitmap_set(bitmap, pfn + i);
    nfree -= count;
    hint = pfn + count;
    spin_unlock_irqrestore(&pmm_lock, flags);
    return base + ((phys_addr_t)pfn << PAGE_SHIFT);
}

void pmm_free_pages(phys_addr_t pa, size_t count)
{
    uint64_t flags;
    size_t pfn = (pa - base) >> PAGE_SHIFT;

    if (!IS_ALIGNED(pa, PAGE_SIZE) || pa < base || pfn + count > npages)
        panic("pmm: bad free of %lu pages at %p", count, (void *)pa);

    flags = spin_lock_irqsave(&pmm_lock);
    for (size_t i = 0; i < count; i++) {
        if (!bitmap_test(bitmap, pfn + i))
            panic("pmm: double free at %p", (void *)(pa + (i << PAGE_SHIFT)));
        bitmap_clear(bitmap, pfn + i);
    }
    nfree += count;
    if (pfn < hint)
        hint = pfn;
    spin_unlock_irqrestore(&pmm_lock, flags);
}

size_t pmm_nr_total(void)
{
    return npages;
}

size_t pmm_nr_free(void)
{
    return nfree;
}
