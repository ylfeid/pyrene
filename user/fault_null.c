// SPDX-License-Identifier: GPL-2.0-only
/* Reads address zero, which no user mapping covers. */
#include "ulib.h"

int main(void)
{
    return *(volatile int *)0;
}
