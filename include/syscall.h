/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include "trap.h"
#include "uapi/syscall.h"

void syscall_handle(struct trap_frame *tf);
