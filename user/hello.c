// SPDX-License-Identifier: GPL-2.0-only
#include "ulib.h"

static const char greeting[] = "hello from user space";
static int counter = 41;
static char scratch[64];

int main(void)
{
    puts(greeting);
    puts(", pid ");
    putnum(getpid());
    puts(", cpu ");
    putnum(getcpu());
    puts("\n");

    /* data and bss are writable */
    counter++;
    scratch[0] = 'x';
    if (counter != 42 || scratch[0] != 'x')
        return 1;
    return 42;
}
