/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once

typedef void (*irq_handler_t)(unsigned intid, void *arg);

void irq_register(unsigned intid, irq_handler_t handler, void *arg);
void irq_handle(void);
unsigned long irq_count(unsigned intid);
unsigned long irq_spurious(void);
