# SPDX-License-Identifier: GPL-2.0-only
LLVM     ?= /opt/homebrew/opt/llvm/bin
CC       := $(LLVM)/clang
OBJCOPY  := $(LLVM)/llvm-objcopy
LD       := ld.lld
TARGET   := --target=aarch64-none-elf

CFLAGS   := $(TARGET) -std=gnu11 -ffreestanding -fno-builtin -nostdlib -mgeneral-regs-only -mstrict-align \
            -Wall -Wextra -Werror -O2 -g -Iinclude -MMD -MP -fno-omit-frame-pointer -mno-omit-leaf-frame-pointer
ASFLAGS  := $(TARGET) -g -Iinclude -MMD -MP

SRCS     := arch/aarch64/boot.S \
			arch/aarch64/vectors.S \
			arch/aarch64/trap.c \
			arch/aarch64/mmu.c \
			arch/aarch64/psci.c \
			arch/aarch64/switch.S \
			arch/aarch64/usermode.S \
            kernel/main.c \
            kernel/printk.c \
			kernel/panic.c \
            kernel/devicetree.c \
            kernel/irq.c \
            kernel/sched.c \
            kernel/percpu.c \
            kernel/smp.c \
            kernel/elf.c \
            kernel/process.c \
            kernel/syscall.c \
            kernel/programs.c \
            kernel/console.c \
            lib/fdt.c \
            lib/string.c \
            lib/bitmap.c \
            mm/pmm.c \
            drivers/irqchip/gic.c \
            drivers/serial/pl011.c \
            drivers/timer/arm_timer.c

OBJS     := $(addprefix build/,$(addsuffix .o,$(basename $(SRCS)))) build/kernel/user_programs.o

USER_PROGS := hello sh syscalls isolate fault_null fault_kernel fault_wtext fault_xdata fault_udf fault_stack
USER_LIB   := build/user/crt0.o build/user/ulib.o
USER_ELFS  := $(USER_PROGS:%=build/user/%.elf)
USER_BINS  := $(USER_PROGS:%=build/user/%.prog)
LDSCRIPT := arch/aarch64/linker.ld

QEMU     := qemu-system-aarch64 -machine virt -cpu cortex-a53 -smp 4 -m 512M -nographic

all: build/Image

build/Image: build/kernel.elf
	$(OBJCOPY) -O binary $< $@

build/kernel.elf: $(OBJS) $(LDSCRIPT)
	$(LD) -T $(LDSCRIPT) -o $@ $(OBJS)

build/user/%.elf: build/user/%.o $(USER_LIB) user/linker.ld
	$(LD) -T user/linker.ld -z max-page-size=4096 -o $@ $(USER_LIB) $<

# What gets embedded: the program without symbols or debug info.
build/user/%.prog: build/user/%.elf
	$(OBJCOPY) --strip-all $< $@

build/user_programs.inc: Makefile
	@mkdir -p build
	@printf 'program %s\n' $(USER_PROGS) > $@

build/kernel/user_programs.o: kernel/user_programs.S build/user_programs.inc $(USER_BINS)
	@mkdir -p $(dir $@)
	$(CC) $(ASFLAGS) -Ibuild -c $< -o $@

build/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/%.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(ASFLAGS) -c $< -o $@

run: build/Image
	$(QEMU) -kernel $< -append "$(APPEND)"

itest: build/Image
	@LLVM=$(LLVM) sh tools/itest.sh

dumpdtb:
	@mkdir -p build
	$(QEMU) -machine dumpdtb=build/virt.dtb
	dtc -I dtb -O dts build/virt.dtb -o build/virt.dts

clean:
	rm -rf build

-include $(OBJS:.o=.d) $(USER_LIB:.o=.d) $(USER_PROGS:%=build/user/%.d)

.SECONDARY: $(USER_LIB) $(USER_PROGS:%=build/user/%.o) $(USER_ELFS)
.PHONY: all run dumpdtb clean
.PHONY: all run itest dumpdtb clean