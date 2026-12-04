// SPDX-License-Identifier: GPL-2.0-only
/*
 * Console input with a minimal line discipline: typed characters are
 * echoed, backspace erases, and a line becomes readable once enter is
 * pressed.
 */
#include <stddef.h>
#include <stdint.h>
#include "console.h"
#include "irq.h"
#include "kernel.h"
#include "pl011.h"
#include "printk.h"
#include "sched.h"
#include "spinlock.h"

#define LINE_MAX    128
#define INPUT_SIZE  512     /* power of two */

static spinlock_t input_lock = SPINLOCK_INIT;
static char line[LINE_MAX];
static size_t line_len;
static char input[INPUT_SIZE];
static size_t input_head, input_tail;   /* free-running indices */
static struct waitqueue readers = WAITQUEUE_INIT(readers);

static void echo(const char *s)
{
    printk("%s", s);
}

/* Moves the finished line, newline included, to the readable buffer. */
static void commit_line(void)
{
    for (size_t i = 0; i < line_len && input_head - input_tail < INPUT_SIZE; i++)
        input[input_head++ % INPUT_SIZE] = line[i];
    line_len = 0;
}

static int input_byte(char c)
{
    char s[2] = { c, '\0' };

    if (c == '\r')
        c = '\n';
    if (c == 0x7f || c == '\b') {
        if (line_len) {
            line_len--;
            echo("\b \b");
        }
        return 0;
    }
    if (c == '\n') {
        line[line_len++] = '\n';
        echo("\n");
        commit_line();
        return 1;
    }
    if (c < ' ' || line_len >= LINE_MAX - 1)
        return 0;
    line[line_len++] = c;
    echo(s);
    return 0;
}

static void uart_irq(unsigned intid, void *arg)
{
    int c, lines = 0;

    (void)intid;
    (void)arg;
    spin_lock(&input_lock);
    while ((c = pl011_getc()) >= 0)
        lines += input_byte((char)c);
    spin_unlock(&input_lock);
    if (lines)
        wake_all(&readers);
}

void console_init_input(unsigned irq)
{
    irq_register(irq, uart_irq, NULL);
    pl011_enable_rx_irq();
}

static int have_input(void *arg)
{
    (void)arg;
    return __atomic_load_n(&input_head, __ATOMIC_ACQUIRE) !=
           __atomic_load_n(&input_tail, __ATOMIC_ACQUIRE);
}

/* Blocks for a line, then returns up to len bytes of it, ending at '\n'. */
size_t console_read(char *buf, size_t len)
{
    size_t n = 0;
    uint64_t flags;

    if (!len)
        return 0;
    /* Another reader may drain the buffer first; then wait again. */
    while (!n) {
        wait_until(&readers, have_input, NULL);

        flags = spin_lock_irqsave(&input_lock);
        while (n < len && input_tail != input_head) {
            char c = input[input_tail++ % INPUT_SIZE];

            buf[n++] = c;
            if (c == '\n')
                break;
        }
        spin_unlock_irqrestore(&input_lock, flags);
    }
    return n;
}
