// SPDX-License-Identifier: GPL-2.0-only
/* Executes a permanently undefined instruction. */
#include "ulib.h"

int main(void)
{
    __asm__ volatile("udf #0");
    return 0;
}
