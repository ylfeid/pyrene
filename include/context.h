/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stdint.h>

/* Registers preserved across cpu_switch_to; layout must match switch.S. */
struct cpu_context {
    uint64_t x19, x20, x21, x22, x23, x24, x25, x26, x27, x28;
    uint64_t fp;
    uint64_t lr;
    uint64_t sp;
};

_Static_assert(sizeof(struct cpu_context) == 104, "cpu_context must match switch.S");

void cpu_switch_to(struct cpu_context *prev, struct cpu_context *next);
void thread_trampoline(void);
