/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stdint.h>
#include "devicetree.h"

#define PSCI_0_2_VERSION        0x84000000U
#define PSCI_0_2_CPU_OFF        0x84000002U
#define PSCI_0_2_SYSTEM_OFF     0x84000008U
#define PSCI_0_2_SYSTEM_RESET   0x84000009U
#define PSCI_0_2_CPU_ON_64      0xc4000003U

#define PSCI_SUCCESS            0
#define PSCI_NOT_SUPPORTED      -1
#define PSCI_INVALID_PARAMS     -2
#define PSCI_DENIED             -3
#define PSCI_ALREADY_ON         -4

int psci_init(enum psci_conduit conduit);
uint32_t psci_version(void);
int psci_cpu_on(uint64_t mpidr, uintptr_t entry, uint64_t context);
void psci_system_off(void) __attribute__((noreturn));
