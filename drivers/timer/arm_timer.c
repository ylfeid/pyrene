// SPDX-License-Identifier: GPL-2.0-only
#include <stddef.h>
#include <stdint.h>
#include "irq.h"
#include "panic.h"
#include "sched.h"
#include "sysreg.h"
#include "timer.h"

#define CNT_CTL_ENABLE  (1UL << 0)
#define CNT_CTL_IMASK   (1UL << 1)

static uint64_t freq;
static uint64_t interval;
static volatile uint64_t ticks;
static uint64_t boot_count;
static uint64_t deadline;

static void timer_irq(unsigned intid, void *arg)
{
    (void)intid;
    (void)arg;

    /*
     * Step the absolute deadline instead of reloading a relative one, so
     * interrupt latency does not accumulate into the tick period.
     */
    deadline += interval;
    write_sysreg(cntv_cval_el0, deadline);
    ticks++;
    sched_tick();
}

/* Starts the el1 virtual timer as a periodic HZ tick on the given ppi. */
void timer_init(unsigned intid)
{
    freq = read_sysreg(cntfrq_el0);
    if (!freq)
        panic("timer: cntfrq_el0 is not set");

    interval = freq / HZ;
    boot_count = read_sysreg(cntvct_el0);

    deadline = boot_count + interval;
    irq_register(intid, timer_irq, NULL);
    write_sysreg(cntv_cval_el0, deadline);
    write_sysreg(cntv_ctl_el0, CNT_CTL_ENABLE);
}

uint64_t timer_ticks(void)
{
    return ticks;
}

uint64_t timer_freq(void)
{
    return freq;
}

uint64_t timer_uptime_ns(void)
{
    uint64_t delta = read_sysreg(cntvct_el0) - boot_count;

    return delta / freq * 1000000000UL + delta % freq * 1000000000UL / freq;
}
