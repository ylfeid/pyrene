// SPDX-License-Identifier: GPL-2.0-only
#include <stddef.h>
#include <stdint.h>
#include "elf.h"
#include "kernel.h"
#include "mmu.h"
#include "pmm.h"
#include "printk.h"
#include "string.h"
#include "vm.h"

static uint64_t segment_prot(uint32_t flags)
{
    if (flags & PF_X)
        return PROT_USER_RX;
    if (flags & PF_W)
        return PROT_USER_RW;
    return PROT_USER_RO;
}

/* Maps one PT_LOAD segment, page by page, copying its file bytes in. */
static int load_segment(pte_t *root, const uint8_t *image, const Elf64_Phdr *ph)
{
    uint64_t start = ALIGN_DOWN(ph->p_vaddr, PAGE_SIZE);
    uint64_t end = ALIGN_UP(ph->p_vaddr + ph->p_memsz, PAGE_SIZE);
    uint64_t file_end = ph->p_vaddr + ph->p_filesz;

    for (uint64_t va = start; va < end; va += PAGE_SIZE) {
        phys_addr_t pa;
        uint64_t lo, hi;

        if (vm_walk(root, va, NULL)) {
            printk("elf: segments overlap at %p\n", (void *)va);
            return -1;
        }
        pa = pmm_alloc_page();
        if (!pa)
            return -1;
        memset((void *)(uintptr_t)pa, 0, PAGE_SIZE);
        vm_map(root, va, pa, PAGE_SIZE, segment_prot(ph->p_flags));

        lo = MAX(va, ph->p_vaddr);
        hi = MIN(va + PAGE_SIZE, file_end);
        if (lo < hi)
            memcpy((void *)(uintptr_t)(pa + (lo - va)),
                   image + ph->p_offset + (lo - ph->p_vaddr), hi - lo);
    }
    return 0;
}

/*
 * Loads a static aarch64 executable into a user address space. Segments
 * must sit inside the user slot and may not be both writable and
 * executable. Pages mapped before a failure are freed with the address
 * space.
 */
int elf_load(pte_t *root, const void *image, size_t size, uintptr_t *entry)
{
    const Elf64_Ehdr *eh = image;
    const uint8_t *bytes = image;

    if (size < sizeof(*eh) || memcmp(eh->e_ident, ELFMAG, 4) ||
        eh->e_ident[4] != ELFCLASS64 || eh->e_ident[5] != ELFDATA2LSB ||
        eh->e_type != ET_EXEC || eh->e_machine != EM_AARCH64 ||
        eh->e_phentsize != sizeof(Elf64_Phdr) ||
        eh->e_phoff > size || eh->e_phnum > (size - eh->e_phoff) / sizeof(Elf64_Phdr)) {
        printk("elf: not a static aarch64 executable\n");
        return -1;
    }

    for (unsigned i = 0; i < eh->e_phnum; i++) {
        const Elf64_Phdr *ph = (const void *)(bytes + eh->e_phoff + i * sizeof(*ph));

        if (ph->p_type != PT_LOAD || !ph->p_memsz)
            continue;
        if (ph->p_filesz > ph->p_memsz || ph->p_offset > size ||
            ph->p_filesz > size - ph->p_offset ||
            ph->p_vaddr < USER_BASE || ph->p_memsz > USER_END - ph->p_vaddr ||
            ph->p_vaddr >= USER_END) {
            printk("elf: segment %u is out of bounds\n", i);
            return -1;
        }
        if ((ph->p_flags & PF_W) && (ph->p_flags & PF_X)) {
            printk("elf: segment %u is writable and executable\n", i);
            return -1;
        }
        if (load_segment(root, bytes, ph))
            return -1;
    }

    if (eh->e_entry < USER_BASE || eh->e_entry >= USER_END)
        return -1;
    *entry = eh->e_entry;
    return 0;
}
