// SPDX-License-Identifier: GPL-2.0-only
#include "uapi/syscall.h"

.section .text.start
.global _start
_start:
    mov     x29, xzr
    mov     x30, xzr
    bl      main
    mov     x8, #SYS_EXIT
    svc     #0
1:  b       1b
