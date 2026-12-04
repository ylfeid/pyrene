/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "uapi/syscall.h"

static inline long syscall3(long nr, long a0, long a1, long a2)
{
    register long x0 __asm__("x0") = a0;
    register long x1 __asm__("x1") = a1;
    register long x2 __asm__("x2") = a2;
    register long x8 __asm__("x8") = nr;

    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x8) : "memory");
    return x0;
}

static inline void exit(int code)
{
    syscall3(SYS_EXIT, code, 0, 0);
    __builtin_unreachable();
}

static inline long write(int fd, const void *buf, size_t len)
{
    return syscall3(SYS_WRITE, fd, (long)buf, (long)len);
}

static inline long read(int fd, void *buf, size_t len)
{
    return syscall3(SYS_READ, fd, (long)buf, (long)len);
}

static inline long spawn(const char *name, size_t len)
{
    return syscall3(SYS_SPAWN, (long)name, (long)len, 0);
}

static inline long wait(long pid)    { return syscall3(SYS_WAIT, pid, 0, 0); }
static inline long getpid(void)      { return syscall3(SYS_GETPID, 0, 0, 0); }
static inline long yield(void)       { return syscall3(SYS_YIELD, 0, 0, 0); }
static inline long sleep(long ticks) { return syscall3(SYS_SLEEP, ticks, 0, 0); }
static inline long getcpu(void)      { return syscall3(SYS_GETCPU, 0, 0, 0); }

size_t strlen(const char *s);
int strcmp(const char *a, const char *b);
void puts(const char *s);
void putnum(long v);
size_t numtostr(long v, char *out);
char *strappend(char *dst, const char *s);
