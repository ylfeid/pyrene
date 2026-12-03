/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "vm.h"

#define USER_STACK_PAGES    4
/* One unmapped guard page sits between the stack and the end of the slot. */
#define USER_STACK_TOP      (USER_END - PAGE_SIZE)

/* Exit code of a process killed by the kernel. */
#define EXIT_KILLED         (-1)

struct process {
    pte_t *root;
    unsigned pid;
    const char *name;
    uintptr_t entry;
    int exit_code;
    int exited;
};

struct process *process_spawn(const char *name, const void *elf, size_t size);
void process_exit(int code) __attribute__((noreturn));
int process_wait(struct process *p);
struct process *current_process(void);
