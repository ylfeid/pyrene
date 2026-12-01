/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include "devicetree.h"

void smp_boot(const struct dt_info *info);
void secondary_entry(void);
void secondary_main(void);
