/* SPDX-License-Identifier: GPL-2.0-only */
ENTRY(_start)

SECTIONS
{
    . = 0x40080000;

    .text : {
        __text_start = .;
        KEEP(*(.text.boot))
        *(.text*)
    }
    . = ALIGN(4096);
    __text_end = .;

    .rodata : {
        __rodata_start = .;
        *(.rodata*)
    }
    . = ALIGN(4096);
    __rodata_end = .;

    .data : {
        __data_start = .;
        *(.data*)
    }

    .bss (NOLOAD) : ALIGN(16) {
        __bss_start = .;
        *(.bss*)
        *(COMMON)
        . = ALIGN(16);
        __bss_end = .;
    }

    . = ALIGN(16);
    __stack_bottom = .;
    . += 0x4000;
    __stack_top = .;

    . = ALIGN(4096);
    __kernel_end = .;
    __image_size = __kernel_end - _start;
}
