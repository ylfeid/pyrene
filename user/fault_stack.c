// SPDX-License-Identifier: GPL-2.0-only
/* Recurses until the stack runs into the unmapped guard page. */
#include "ulib.h"

static volatile int limit = 1 << 30;

static int deep(int n)
{
    volatile char pad[512];

    pad[0] = (char)n;
    if (n == limit)
        return 0;
    return deep(n + 1) + pad[0];
}

int main(void)
{
    return deep(0);
}
