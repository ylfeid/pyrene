// SPDX-License-Identifier: GPL-2.0-only
#include <stddef.h>
#include "string.h"
#include "user_programs.h"

const struct user_program *user_program_find(const char *name)
{
    for (const struct user_program *p = user_programs; p->name; p++)
        if (!strcmp(p->name, name))
            return p;
    return NULL;
}
