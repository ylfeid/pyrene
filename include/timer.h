/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stdint.h>

#define HZ  100

void timer_init(unsigned intid);
void timer_init_cpu(void);
uint64_t timer_ticks(void);
uint64_t timer_freq(void);
uint64_t timer_uptime_ns(void);
