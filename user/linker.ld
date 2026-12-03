/* SPDX-License-Identifier: GPL-2.0-only */
/* User programs load at the start of the user slot, one segment per permission. */
ENTRY(_start)

PHDRS
{
    text   PT_LOAD FLAGS(5);    /* r-x */
    rodata PT_LOAD FLAGS(4);    /* r-- */
    data   PT_LOAD FLAGS(6);    /* rw- */
}

SECTIONS
{
    . = 0x1000000000;

    .text : { *(.text.start) *(.text*) } :text

    . = ALIGN(4096);
    .rodata : { *(.rodata*) } :rodata

    . = ALIGN(4096);
    .data : { *(.data*) } :data
    .bss : { *(.bss*) *(COMMON) } :data

    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
