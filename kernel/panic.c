// SPDX-License-Identifier: GPL-2.0-only
#include <stdarg.h>
#include "panic.h"
#include "printk.h"
#include "smp.h"

static int panicking;

void panic(const char *fmt, ...)
{
    va_list ap;

    __asm__ volatile("msr daifset, #0xf");

    /* Only the first cpu to panic reports; the rest stop quietly. */
    if (__atomic_exchange_n(&panicking, 1, __ATOMIC_ACQ_REL))
        for (;;)
            __asm__ volatile("wfe");
    smp_stop_others();
    printk_disable_locking();

    printk("\nKERNEL PANIC: ");
    va_start(ap, fmt);
    vprintk(fmt, ap);
    va_end(ap);
    printk("\n");

    for (;;)
        __asm__ volatile("wfe");
}