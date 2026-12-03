/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once

/*
 * 4 KiB granule, 39-bit virtual addresses: three levels of translation,
 * starting at level 1. A level 1 entry covers 1 GiB, level 2 covers 2 MiB,
 * level 3 covers 4 KiB.
 */
#define VA_BITS             39
#define PT_ENTRIES          512
#define PT_SHIFT(level)     (12 + 9 * (3 - (level)))
#define PT_INDEX(va, level) (((va) >> PT_SHIFT(level)) & (PT_ENTRIES - 1))
#define PT_BLOCK_SIZE(lvl)  (1UL << PT_SHIFT(lvl))

/* Descriptor bits */
#define PTE_VALID           (1UL << 0)
#define PTE_TABLE           (1UL << 1)      /* levels 0-2: next level table */
#define PTE_PAGE            (1UL << 1)      /* level 3: page */
#define PTE_BLOCK           (0UL << 1)      /* levels 1-2: block */
#define PTE_ATTRINDX(n)     ((unsigned long)(n) << 2)
#define PTE_NS              (1UL << 5)
#define PTE_AP_RW           (0UL << 6)      /* EL1 read/write, EL0 none */
#define PTE_AP_EL0          (1UL << 6)
#define PTE_AP_RO           (2UL << 6)      /* EL1 read-only, EL0 none */
#define PTE_SH_INNER        (3UL << 8)
#define PTE_AF              (1UL << 10)
#define PTE_NG              (1UL << 11)
#define PTE_PXN             (1UL << 53)
#define PTE_UXN             (1UL << 54)
#define PTE_ADDR_MASK       0x0000fffffffff000UL

/* MAIR_EL1 attribute slots */
#define MT_DEVICE_nGnRnE    0
#define MT_DEVICE_nGnRE     1
#define MT_NORMAL_NC        2
#define MT_NORMAL           3

#define MAIR_ATTR(attr, idx)    ((unsigned long)(attr) << ((idx) * 8))
#define MAIR_VALUE                                  \
    (MAIR_ATTR(0x00, MT_DEVICE_nGnRnE) |            \
     MAIR_ATTR(0x04, MT_DEVICE_nGnRE)  |            \
     MAIR_ATTR(0x44, MT_NORMAL_NC)     |            \
     MAIR_ATTR(0xff, MT_NORMAL))

/* Mapping protections built from the bits above */
#define PROT_NORMAL_RW  (PTE_ATTRINDX(MT_NORMAL) | PTE_SH_INNER | PTE_AF | PTE_AP_RW | PTE_PXN | PTE_UXN)
#define PROT_NORMAL_RO  (PTE_ATTRINDX(MT_NORMAL) | PTE_SH_INNER | PTE_AF | PTE_AP_RO | PTE_PXN | PTE_UXN)
#define PROT_NORMAL_RX  (PTE_ATTRINDX(MT_NORMAL) | PTE_SH_INNER | PTE_AF | PTE_AP_RO | PTE_UXN)
#define PROT_DEVICE     (PTE_ATTRINDX(MT_DEVICE_nGnRE) | PTE_AF | PTE_AP_RW | PTE_PXN | PTE_UXN)

/*
 * User mappings: reachable from el0, never executable at el1, and not
 * global, so they belong to the address space that is loaded.
 */
#define PTE_AP_USER_RW  (PTE_AP_RW | PTE_AP_EL0)
#define PTE_AP_USER_RO  (PTE_AP_RO | PTE_AP_EL0)
#define PROT_USER_BASE  (PTE_ATTRINDX(MT_NORMAL) | PTE_SH_INNER | PTE_AF | PTE_NG | PTE_PXN)
#define PROT_USER_RW    (PROT_USER_BASE | PTE_AP_USER_RW | PTE_UXN)
#define PROT_USER_RO    (PROT_USER_BASE | PTE_AP_USER_RO | PTE_UXN)
#define PROT_USER_RX    (PROT_USER_BASE | PTE_AP_USER_RO)
#define PTE_AP_MASK     (3UL << 6)

/* TCR_EL1 */
#define TCR_T0SZ(bits)      (64UL - (bits))
#define TCR_IRGN0_WBWA      (1UL << 8)
#define TCR_ORGN0_WBWA      (1UL << 10)
#define TCR_SH0_INNER       (3UL << 12)
#define TCR_TG0_4K          (0UL << 14)
#define TCR_EPD1            (1UL << 23)
#define TCR_IPS_SHIFT       32

/* SCTLR_EL1 */
#define SCTLR_M             (1UL << 0)
#define SCTLR_A             (1UL << 1)
#define SCTLR_C             (1UL << 2)
#define SCTLR_SA            (1UL << 3)
#define SCTLR_I             (1UL << 12)
#define SCTLR_WXN           (1UL << 19)
