// SPDX-License-Identifier: GPL-2.0-only
/* Bad syscall arguments must come back as errors, not faults. */
#include "ulib.h"

static int failures;

static void expect(const char *what, long got, long want)
{
    if (got == want)
        return;
    puts("syscalls: ");
    puts(what);
    puts(" returned ");
    putnum(got);
    puts("\n");
    failures++;
}

int main(void)
{
    static const char msg[] = "syscalls: ok so far\n";

    expect("write to a kernel pointer", write(1, (void *)0x40080000UL, 4), -EFAULT);
    expect("write to address zero", write(1, (void *)0, 1), -EFAULT);
    expect("write past the user slot", write(1, msg, 1UL << 40), -EFAULT);
    expect("write to a bad fd", write(7, msg, 1), -EBADF);
    expect("unknown syscall", syscall3(999, 0, 0, 0), -ENOSYS);
    expect("write", write(1, msg, sizeof(msg) - 1), sizeof(msg) - 1);
    expect("yield", yield(), 0);
    expect("sleep", sleep(2), 0);
    return failures;
}
