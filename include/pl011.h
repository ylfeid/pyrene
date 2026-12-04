/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stdint.h>

void pl011_init(uintptr_t base);
void pl011_putc(char c);int pl011_getc(void);
void pl011_enable_rx_irq(void);
