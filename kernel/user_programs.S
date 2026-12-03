// SPDX-License-Identifier: GPL-2.0-only
/*
 * The user programs built from user/ are linked into the kernel image here,
 * with a table of { name, start, end } that user_program_find() searches.
 */
.macro program name
    .section .rodata.progdata, "a"
    .balign 16
\name\()_elf_start:
    .incbin "build/user/\name\().prog"
\name\()_elf_end:

    .section .rodata.progname, "a"
\name\()_str:
    .asciz "\name"

    .section .rodata.progtab, "a"
    .quad   \name\()_str, \name\()_elf_start, \name\()_elf_end
.endm

    .section .rodata.progtab, "a"
    .balign 8
    .global user_programs
user_programs:

#include "user_programs.inc"

    .section .rodata.progtab, "a"
    .quad   0, 0, 0
