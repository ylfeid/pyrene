// SPDX-License-Identifier: GPL-2.0-only
/* Writes over its own code, which is mapped read-only. */
#include "ulib.h"

int main(void)
{
    *(volatile unsigned *)(uintptr_t)main = 0xd503201f;
    return 0;
}
