/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include "devicetree.h"

#define IPI_PING        1
#define IPI_RESCHEDULE  2
#define IPI_STOP        3

void smp_boot(const struct dt_info *info);
void smp_send_ipi(unsigned cpu, unsigned ipi);
void smp_kick_idle_cpu(void);
void smp_stop_others(void);
void secondary_entry(void);
void secondary_main(void);
