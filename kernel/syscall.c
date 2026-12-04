// SPDX-License-Identifier: GPL-2.0-only
#include <stddef.h>
#include <stdint.h>
#include "console.h"
#include "irqflags.h"
#include "kernel.h"
#include "percpu.h"
#include "printk.h"
#include "process.h"
#include "sched.h"
#include "string.h"
#include "syscall.h"
#include "user_programs.h"
#include "vm.h"

#define WRITE_CHUNK 256

typedef int64_t (*syscall_fn)(uint64_t a0, uint64_t a1, uint64_t a2);

static int64_t sys_exit(uint64_t code, uint64_t a1, uint64_t a2)
{
    (void)a1;
    (void)a2;
    process_exit((int)code);
}

/* Console output for fds 1 and 2, copied through a kernel buffer. */
static int64_t sys_write(uint64_t fd, uint64_t buf, uint64_t len)
{
    char chunk[WRITE_CHUNK + 1];
    uint64_t done = 0;

    if (fd != 1 && fd != 2)
        return -EBADF;
    if (!vm_user_access_ok(current_process()->root, buf, len, 0))
        return -EFAULT;

    while (done < len) {
        size_t n = MIN(len - done, (uint64_t)WRITE_CHUNK);

        memcpy(chunk, (const void *)(uintptr_t)(buf + done), n);
        chunk[n] = '\0';
        printk("%s", chunk);
        done += n;
    }
    return (int64_t)len;
}

static int64_t sys_getpid(uint64_t a0, uint64_t a1, uint64_t a2)
{
    (void)a0;
    (void)a1;
    (void)a2;
    return current_process()->pid;
}

static int64_t sys_yield(uint64_t a0, uint64_t a1, uint64_t a2)
{
    (void)a0;
    (void)a1;
    (void)a2;
    thread_yield();
    return 0;
}

static int64_t sys_sleep(uint64_t ticks, uint64_t a1, uint64_t a2)
{
    (void)a1;
    (void)a2;
    thread_sleep(ticks);
    return 0;
}

static int64_t sys_getcpu(uint64_t a0, uint64_t a1, uint64_t a2)
{
    (void)a0;
    (void)a1;
    (void)a2;
    return cpu_id();
}

/* Console input for fd 0: blocks for a line, returns at most one line. */
static int64_t sys_read(uint64_t fd, uint64_t buf, uint64_t len)
{
    char chunk[WRITE_CHUNK];
    size_t n;

    if (fd != 0)
        return -EBADF;
    if (!vm_user_access_ok(current_process()->root, buf, len, 1))
        return -EFAULT;

    n = console_read(chunk, MIN(len, (uint64_t)sizeof(chunk)));
    memcpy((void *)(uintptr_t)buf, chunk, n);
    return (int64_t)n;
}

#define NAME_MAX    32

/* Starts an embedded program by name and returns its pid. */
static int64_t sys_spawn(uint64_t name, uint64_t len, uint64_t a2)
{
    char kname[NAME_MAX];
    const struct user_program *prog;
    struct process *p;

    (void)a2;
    if (!len || len >= NAME_MAX)
        return -EINVAL;
    if (!vm_user_access_ok(current_process()->root, name, len, 0))
        return -EFAULT;
    memcpy(kname, (const void *)(uintptr_t)name, len);
    kname[len] = '\0';

    prog = user_program_find(kname);
    if (!prog)
        return -ENOENT;
    /* The table entry's name lives in the kernel image, unlike kname. */
    p = process_spawn(prog->name, prog->start, prog->end - prog->start);
    return p ? (int64_t)p->pid : -EINVAL;
}

/* Waits for a child to exit and returns its exit code. */
static int64_t sys_wait(uint64_t pid, uint64_t a1, uint64_t a2)
{
    struct process *child = process_find_child(current_process()->pid, (unsigned)pid);

    (void)a1;
    (void)a2;
    if (!child)
        return -ECHILD;
    return process_wait(child);
}

static const syscall_fn syscalls[NR_SYSCALLS] = {
    [SYS_EXIT]   = sys_exit,
    [SYS_WRITE]  = sys_write,
    [SYS_GETPID] = sys_getpid,
    [SYS_YIELD]  = sys_yield,
    [SYS_SLEEP]  = sys_sleep,
    [SYS_GETCPU] = sys_getcpu,
    [SYS_READ]   = sys_read,
    [SYS_SPAWN]  = sys_spawn,
    [SYS_WAIT]   = sys_wait,
};

/*
 * Runs with interrupts on so long calls can be preempted, and turns them
 * off again before the frame is restored: an interrupt between restoring
 * elr/spsr and the eret would clobber them.
 */
void syscall_handle(struct trap_frame *tf)
{
    uint64_t nr = tf->x[8];

    local_irq_enable();
    if (nr < NR_SYSCALLS && syscalls[nr])
        tf->x[0] = (uint64_t)syscalls[nr](tf->x[0], tf->x[1], tf->x[2]);
    else
        tf->x[0] = (uint64_t)-ENOSYS;
    local_irq_disable();
}
