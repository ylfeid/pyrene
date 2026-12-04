# Pyrene

From the ancient greek πυρήν - core, kernel. 

Written from scratch in C for aarch64 and riscv64.

## Status

Boots on QEMU `virt` (aarch64) on any number of cpus, reads its hardware layout
from the devicetree, schedules kernel threads on every cpu and runs user
programs in their own address spaces.

## Running

`make run` boots the kernel in QEMU, `make itest` boots it once per selftest
and checks the output. Boot arguments go in `APPEND`, as in
`make run APPEND="init=syscalls"`:

- `init=<program>` picks the first user program (default `hello`). The
  programs live in `user/` and are built into the kernel image.
  `make run APPEND=init=sh` starts a small interactive shell that runs them
  by name.
- `selftest=<name>` runs a selftest before init, for example `pmm`, `threads`,
  `preempt`, `smp`, `user`, `isolate` or `ufault`. See `kernel/main.c`.

## Milestones

- [x] Boot, early UART console
- [x] printk
- [x] Devicetree parsing (RAM, CPUs, UART)
- [x] Exceptions
  - [x] Vector table and register save/restore
  - [x] Syndrome decoding and register dump
  - [x] Backtrace
- [x] Physical memory allocator
- [x] Virtual memory (MMU)
- [ ] riscv64 port
- [x] Interrupts and timer
- [x] Threads and scheduler
- [x] SMP
  - [x] Secondary cpu bring-up via PSCI
  - [x] Spinlocks, per-cpu data, IPIs
  - [x] Scheduling on every cpu
- [x] Userspace
  - [x] Per-process address spaces and an ELF loader
  - [x] Syscalls: exit, write, read, getpid, yield, sleep, getcpu, spawn, wait
  - [x] Console input and a tiny shell
  - [x] User faults kill the process, not the kernel
- [ ] virtio and networking
- [ ] Raspberry Pi 4