/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stdint.h>

struct user_program {
    const char *name;
    const uint8_t *start;
    const uint8_t *end;
};

extern const struct user_program user_programs[];

const struct user_program *user_program_find(const char *name);
