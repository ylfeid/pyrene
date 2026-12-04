/* SPDX-License-Identifier: GPL-2.0-only */
/* Shared with user programs: the syscall abi. */
#pragma once

/*
 * svc #0 with the number in x8 and arguments in x0-x5. The result comes
 * back in x0; negative values are errors.
 */
#define SYS_EXIT        0
#define SYS_WRITE       1
#define SYS_GETPID      2
#define SYS_YIELD       3
#define SYS_SLEEP       4
#define SYS_GETCPU      5
#define SYS_READ        6
#define NR_SYSCALLS     7

#define EBADF           9
#define EFAULT          14
#define EINVAL          22
#define ENOSYS          38
