/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "sysreg.h"

static inline size_t dcache_line_size(void)
{
    return 4UL << ((read_sysreg(ctr_el0) >> 16) & 0xf);
}

/* Write a range back to the point of coherency, for observers with caches off. */
static inline void dcache_clean_range(const void *start, size_t size)
{
    size_t line = dcache_line_size();
    uintptr_t p = (uintptr_t)start & ~(line - 1);
    uintptr_t end = (uintptr_t)start + size;

    for (; p < end; p += line)
        __asm__ volatile("dc cvac, %0" :: "r"(p) : "memory");
    __asm__ volatile("dsb sy" ::: "memory");
}
