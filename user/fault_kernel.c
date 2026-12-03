// SPDX-License-Identifier: GPL-2.0-only
/* Reads kernel memory: mapped, but only for el1. */
#include "ulib.h"

int main(void)
{
    return *(volatile int *)0x40080000UL;
}
