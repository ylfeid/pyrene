// SPDX-License-Identifier: GPL-2.0-only
/*
 * void enter_user(uintptr_t entry, uintptr_t user_sp, uintptr_t kstack_top)
 *
 * Drops to el0 at entry with the given stack. The kernel stack is reset to
 * kstack_top, where traps from el0 will build their frames. Every general
 * register is cleared so no kernel values leak into user space.
 */
.section .text
.global enter_user
enter_user:
    msr     daifset, #0xf
    mov     sp, x2
    msr     sp_el0, x1
    msr     elr_el1, x0
    msr     spsr_el1, xzr           // el0t, interrupts unmasked
    mov     x0, xzr
    mov     x1, xzr
    mov     x2, xzr
    mov     x3, xzr
    mov     x4, xzr
    mov     x5, xzr
    mov     x6, xzr
    mov     x7, xzr
    mov     x8, xzr
    mov     x9, xzr
    mov     x10, xzr
    mov     x11, xzr
    mov     x12, xzr
    mov     x13, xzr
    mov     x14, xzr
    mov     x15, xzr
    mov     x16, xzr
    mov     x17, xzr
    mov     x18, xzr
    mov     x19, xzr
    mov     x20, xzr
    mov     x21, xzr
    mov     x22, xzr
    mov     x23, xzr
    mov     x24, xzr
    mov     x25, xzr
    mov     x26, xzr
    mov     x27, xzr
    mov     x28, xzr
    mov     x29, xzr
    mov     x30, xzr
    eret
