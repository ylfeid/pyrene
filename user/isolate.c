// SPDX-License-Identifier: GPL-2.0-only
/*
 * Every copy of this program uses the same addresses. Each stores its pid
 * in a global and a stack slot, then keeps getting switched out and
 * checks nobody else's value showed up. Exits 0 when isolated.
 */
#include "ulib.h"

#define ROUNDS  200

static volatile long owner;
static volatile long page[512];

int main(void)
{
    volatile long on_stack;
    long me = getpid();
    long cpus = 0;

    owner = me;
    on_stack = me;
    for (unsigned i = 0; i < 512; i++)
        page[i] = me + i;

    for (unsigned r = 0; r < ROUNDS; r++) {
        if (r % 4 == 0)
            sleep(1);
        else
            yield();
        cpus |= 1L << getcpu();
        if (owner != me || on_stack != me || page[r % 512] != me + (long)(r % 512))
            return 1;
    }

    /* One write per line, so concurrent copies do not interleave. */
    char line[64], *end = strappend(line, "isolate: pid ");

    end += numtostr(me, end);
    end = strappend(end, " ran on cpu mask ");
    end += numtostr(cpus, end);
    end = strappend(end, "\n");
    write(1, line, end - line);
    return 0;
}
