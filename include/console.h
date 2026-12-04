/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stddef.h>

void console_init_input(unsigned irq);
size_t console_read(char *buf, size_t len);
