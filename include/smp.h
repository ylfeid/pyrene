/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include "devicetree.h"

#define IPI_PING    1

void smp_boot(const struct dt_info *info);
void smp_send_ipi(unsigned cpu, unsigned ipi);
void secondary_entry(void);
void secondary_main(void);
