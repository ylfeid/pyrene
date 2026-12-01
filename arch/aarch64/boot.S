// SPDX-License-Identifier: GPL-2.0-only
.section .text.boot
.global _start

_start:
    b       primary_entry
    .long   0
    .quad   0x80000
    .quad   __image_size
    .quad   0
    .quad   0
    .quad   0
    .quad   0
    .long   0x644d5241
    .long   0

primary_entry:
    mov     x19, x0

    mrs     x1, mpidr_el1
    and     x1, x1, #0xff
    cbz     x1, primary

park:
    wfe
    b       park

primary:
    ldr     x1, =__stack_top
    mov     sp, x1

    ldr     x1, =__bss_start
    ldr     x2, =__bss_end
1:  cmp     x1, x2
    b.hs    2f
    str     xzr, [x1], #8
    b       1b

2:  mov     x29, xzr
    mov     x30, xzr
    mov     x0, x19
    bl      kernel_main
    b       park
/*
 * Secondary cpus arrive here from psci cpu_on with the mmu off and x0
 * pointing at their struct cpu, whose stack_top the primary filled in.
 */
.global secondary_entry
secondary_entry:
    msr     tpidr_el1, x0
    ldr     x1, [x0, #24]
    mov     sp, x1
    mov     x29, xzr
    mov     x30, xzr
    bl      secondary_main
    b       park
