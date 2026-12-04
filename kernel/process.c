// SPDX-License-Identifier: GPL-2.0-only
#include <stddef.h>
#include <stdint.h>
#include "elf.h"
#include "irqflags.h"
#include "mmu.h"
#include "panic.h"
#include "pmm.h"
#include "printk.h"
#include "process.h"
#include "sched.h"
#include "spinlock.h"
#include "string.h"
#include "vm.h"

void enter_user(uintptr_t entry, uintptr_t user_sp, uintptr_t kstack_top)
    __attribute__((noreturn));

static unsigned next_pid = 1;
static spinlock_t table_lock = SPINLOCK_INIT;
static LIST_HEAD(table);
static struct waitqueue exits = WAITQUEUE_INIT(exits);

struct process *current_process(void)
{
    return current_thread()->proc;
}

/* Body of a process's thread: adopt its address space and drop to el0. */
static void user_thread(void *arg)
{
    struct process *p = arg;
    struct thread *t = current_thread();

    local_irq_disable();
    t->proc = p;
    vm_switch(p->root);
    enter_user(p->entry, USER_STACK_TOP, t->stack + THREAD_STACK_SIZE);
}

static int map_stack(pte_t *root)
{
    for (unsigned i = 1; i <= USER_STACK_PAGES; i++) {
        phys_addr_t pa = pmm_alloc_page();

        if (!pa)
            return -1;
        memset((void *)(uintptr_t)pa, 0, PAGE_SIZE);
        vm_map(root, USER_STACK_TOP - i * PAGE_SIZE, pa, PAGE_SIZE, PROT_USER_RW);
    }
    return 0;
}

/* Creates a process from an elf image and starts its first thread. */
struct process *process_spawn(const char *name, const void *elf, size_t size)
{
    phys_addr_t page = pmm_alloc_page();
    struct process *p;

    if (!page)
        return NULL;
    p = (struct process *)(uintptr_t)page;
    memset(p, 0, sizeof(*p));
    p->name = name;
    p->pid = __atomic_fetch_add(&next_pid, 1, __ATOMIC_RELAXED);
    p->parent = current_process() ? current_process()->pid : 0;
    p->root = vm_create_user();

    if (elf_load(p->root, elf, size, &p->entry) || map_stack(p->root) ||
        !thread_create(name, user_thread, p)) {
        vm_destroy_user(p->root);
        pmm_free_page(page);
        return NULL;
    }

    uint64_t flags = spin_lock_irqsave(&table_lock);
    list_add_tail(&p->node, &table);
    spin_unlock_irqrestore(&table_lock, flags);
    return p;
}

/*
 * Ends the calling process: its address space is torn down here, and its
 * kernel thread exits. The struct stays until process_wait collects it.
 */
void process_exit(int code)
{
    struct thread *t = current_thread();
    struct process *p = t->proc;

    if (!p)
        panic("process_exit from kernel thread %s", t->name);

    local_irq_disable();
    t->proc = NULL;
    vm_switch(NULL);
    vm_destroy_user(p->root);
    p->root = NULL;
    p->exit_code = code;
    __atomic_store_n(&p->exited, 1, __ATOMIC_RELEASE);
    wake_all(&exits);
    thread_exit();
}

static int has_exited(void *arg)
{
    struct process *p = arg;

    return __atomic_load_n(&p->exited, __ATOMIC_ACQUIRE);
}

/*
 * Waits for a process to exit, frees it and returns its exit code. Threads
 * block; an idle thread (the boot thread running selftests and init) can
 * only doze until the next interrupt.
 */
int process_wait(struct process *p)
{
    int code;

    if (thread_is_idle()) {
        while (!has_exited(p))
            wait_for_interrupt();
    } else {
        wait_until(&exits, has_exited, p);
    }
    code = p->exit_code;

    uint64_t flags = spin_lock_irqsave(&table_lock);
    list_del(&p->node);
    spin_unlock_irqrestore(&table_lock, flags);
    pmm_free_page((uintptr_t)p);
    return code;
}

/* Looks up a process that parent spawned and nobody has waited for yet. */
struct process *process_find_child(unsigned parent, unsigned pid)
{
    struct list_head *pos, *n;
    struct process *found = NULL;
    uint64_t flags = spin_lock_irqsave(&table_lock);

    list_for_each_safe(pos, n, &table) {
        struct process *p = list_entry(pos, struct process, node);

        if (p->pid == pid && p->parent == parent) {
            found = p;
            break;
        }
    }
    spin_unlock_irqrestore(&table_lock, flags);
    return found;
}
