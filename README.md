# Pyrene

From the ancient greek πυρήν - core, kernel. 

Written from scratch in C for aarch64 and riscv64.

## Status

Early bring-up. Boots on QEMU `virt` (aarch64), reads its hardware layout from the devicetree.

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
- [ ] SMP
  - [x] Secondary cpu bring-up via PSCI
  - [x] Spinlocks, per-cpu data, IPIs
  - [ ] Scheduling on every cpu
- [ ] Userspace
- [ ] virtio and networking
- [ ] Raspberry Pi 4