// SPDX-License-Identifier: GPL-2.0-only
#include <stddef.h>
#include <stdint.h>
#include "esr.h"
#include "irq.h"
#include "panic.h"
#include "percpu.h"
#include "printk.h"
#include "process.h"
#include "sched.h"
#include "syscall.h"
#include "sysreg.h"
#include "trap.h"

extern char vectors[];

static const char *const vector_names[16] = {
    "sync (el1t)",  "irq (el1t)",  "fiq (el1t)",  "serror (el1t)",
    "sync (el1h)",  "irq (el1h)",  "fiq (el1h)",  "serror (el1h)",
    "sync (el0 64)", "irq (el0 64)", "fiq (el0 64)", "serror (el0 64)",
    "sync (el0 32)", "irq (el0 32)", "fiq (el0 32)", "serror (el0 32)",
};

static const char *const ec_names[64] = {
    [ESR_EC_UNKNOWN]     = "unknown reason",
    [ESR_EC_WFX]         = "wfi/wfe",
    [ESR_EC_FP_ASIMD]    = "fp/simd access",
    [ESR_EC_ILLEGAL]     = "illegal execution state",
    [ESR_EC_SVC64]       = "svc",
    [ESR_EC_SYS64]       = "msr/mrs/sys",
    [ESR_EC_IABT_LOW]    = "instruction abort (lower el)",
    [ESR_EC_IABT_CUR]    = "instruction abort",
    [ESR_EC_PC_ALIGN]    = "pc alignment fault",
    [ESR_EC_DABT_LOW]    = "data abort (lower el)",
    [ESR_EC_DABT_CUR]    = "data abort",
    [ESR_EC_SP_ALIGN]    = "sp alignment fault",
    [ESR_EC_SERROR]      = "serror",
    [ESR_EC_BREAKPT_LOW] = "breakpoint (lower el)",
    [ESR_EC_BREAKPT_CUR] = "breakpoint",
    [ESR_EC_SOFTSTP_LOW] = "software step (lower el)",
    [ESR_EC_SOFTSTP_CUR] = "software step",
    [ESR_EC_WATCHPT_LOW] = "watchpoint (lower el)",
    [ESR_EC_WATCHPT_CUR] = "watchpoint",
    [ESR_EC_BRK64]       = "brk",
};

static int far_valid(unsigned ec)
{
    switch (ec) {
    case ESR_EC_IABT_LOW:
    case ESR_EC_IABT_CUR:
    case ESR_EC_PC_ALIGN:
    case ESR_EC_DABT_LOW:
    case ESR_EC_DABT_CUR:
    case ESR_EC_WATCHPT_LOW:
    case ESR_EC_WATCHPT_CUR:
        return 1;
    default:
        return 0;
    }
}

static void describe_abort(unsigned ec, uint64_t iss)
{
    unsigned fsc = ESR_xFSC(iss);
    const char *what = NULL;

    if (fsc == ESR_FSC_ALIGNMENT) {
        what = "alignment fault";
    } else if (fsc < 0x10) {
        switch (ESR_FSC_TYPE(fsc)) {
        case ESR_FSC_ADDR_SIZE:   what = "address size fault"; break;
        case ESR_FSC_TRANSLATION: what = "translation fault"; break;
        case ESR_FSC_ACCESS:      what = "access flag fault"; break;
        case ESR_FSC_PERMISSION:  what = "permission fault"; break;
        }
    } else if (fsc == ESR_FSC_EXTERNAL) {
        what = "synchronous external abort";
    }

    printk("  fault: %s", what ? what : "unknown");
    if (fsc < 0x10)
        printk(", level %u", ESR_FSC_LEVEL(fsc));
    if (ec == ESR_EC_DABT_LOW || ec == ESR_EC_DABT_CUR)
        printk(", %s", iss & ESR_WNR ? "write" : "read");
    else
        printk(", fetch");
    printk(" (fsc 0x%02x)\n", fsc);
}

static void dump_regs(const struct trap_frame *tf)
{
    for (unsigned i = 0; i < 31; i++)
        printk("  x%02u: %016lx%s", i, tf->x[i], (i & 3) == 3 ? "\n" : "");
    printk("  sp : %016lx\n", tf->sp);
}

static int frame_valid(uint64_t fp)
{
    uintptr_t lo, hi;

    thread_stack_bounds(current_thread(), &lo, &hi);
    return fp && !(fp & 7) && fp >= lo && fp + 16 <= hi;
}

static void backtrace(uint64_t pc, uint64_t fp)
{
    printk("  backtrace:\n");
    printk("    %p\n", (void *)pc);
    for (unsigned depth = 0; depth < 32 && frame_valid(fp); depth++) {
        const uint64_t *frame = (const uint64_t *)fp;

        if (!frame[1])
            break;
        printk("    %p\n", (void *)frame[1]);
        if (frame[0] && frame[0] <= fp)
            break;
        fp = frame[0];
    }
}

void exceptions_init(void)
{
    write_sysreg(vbar_el1, (uint64_t)vectors);
    __asm__ volatile("isb" ::: "memory");
}

/* A fault in user space kills the process, not the kernel. */
static void user_fault(struct trap_frame *tf, unsigned type, uint64_t esr, uint64_t far)
{
    struct process *p = current_process();
    unsigned ec = ESR_EC(esr);

    printk("\n%s[%u]: killed by %s (%s) at pc %p\n", p->name, p->pid,
           vector_names[type & 15], ec_names[ec] ? ec_names[ec] : "reserved",
           (void *)tf->elr);
    if (far_valid(ec))
        printk("  far: %p\n", (void *)far);
    if (ec == ESR_EC_IABT_LOW || ec == ESR_EC_DABT_LOW)
        describe_abort(ec, ESR_ISS(esr));
    process_exit(EXIT_KILLED);
}

void trap_handler(struct trap_frame *tf, unsigned type)
{
    uint64_t esr = read_sysreg(esr_el1);
    uint64_t far = read_sysreg(far_el1);
    unsigned ec = ESR_EC(esr);
    unsigned kind = type & 3;

    /* irq taken from el1 with sp_el1, or from 64-bit el0 */
    if (type == 5 || type == 9) {
        irq_handle();
        sched_irq_exit();
        return;
    }

    if (type == 8 && ec == ESR_EC_SVC64) {
        syscall_handle(tf);
        return;
    }
    if (type >= 8 && current_process())
        user_fault(tf, type, esr, far);

    printk("\nexception: %s on cpu %u in thread %u (%s)\n", vector_names[type & 15],
           cpu_id(), current_thread()->tid, current_thread()->name);
    if (kind == 0 || kind == 3) {
        printk("  esr: 0x%08lx  ec 0x%02x %s, iss 0x%07lx\n",
               esr, ec, ec_names[ec] ? ec_names[ec] : "reserved", ESR_ISS(esr));
        if (far_valid(ec))
            printk("  far: %p\n", (void *)far);
        if (ec == ESR_EC_IABT_LOW || ec == ESR_EC_IABT_CUR ||
            ec == ESR_EC_DABT_LOW || ec == ESR_EC_DABT_CUR)
            describe_abort(ec, ESR_ISS(esr));
    }
    printk("  elr: %p  spsr: 0x%08lx\n", (void *)tf->elr, tf->spsr);
    dump_regs(tf);
    backtrace(tf->elr, tf->x[29]);
    panic("unhandled exception");
}
