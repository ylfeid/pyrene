// SPDX-License-Identifier: GPL-2.0-only
/* Jumps into its writable data, which is never executable. */
#include "ulib.h"

static unsigned code[] = { 0xd65f03c0 };   /* ret */

int main(void)
{
    ((void (*)(void))(uintptr_t)code)();
    return 0;
}
