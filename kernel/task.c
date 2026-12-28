
#include "task.h"
#include "context.h"
#include "heap.h"
#include "panic.h"
#include "timer.h"

#include <string.h>

#include "pico.h"

#define STACK_MIN_SIZE  1024u
#define STACK_GUARD_SIZE  16u
#define STACK_GUARD  0xDEADBEEFu

typedef struct {
    int id;
    char name[TASK_NAME_MAX];

    task_state_t state;
    context_t context;

    task_entry_t entry;
    void *arg;

    uint8_t *stack;
    size_t stack_size;

    uint64_t sleep_start;
    uint64_t sleep_ticks;

    uint32_t switches;
} task_t;

static task_t tasks[TASK_MAX];

static task_t *current_task = NULL;

static context_t scheduler_context;

static unsigned int next_slot = 0;

static bool scheduler_running = false;


/* Scheduling must occur with interrupts enabled. */
static void check_interrupts(void)
{
    uint32_t mstatus;

    __asm__ volatile ("csrr %0, mstatus"
                      : "=r"(mstatus));

    if (!(mstatus & (1u << 3)))
        kernel_panic("Scheduling with IRQs disabled");
}


static task_t *require_current_task(void)
{
    if (!current_task ||
        current_task->state != TASK_RUNNING) {
        kernel_panic("No running task");
    }

    check_interrupts();

    return current_task;
}


/* Check the stack boundary marker and saved SP. */
static void check_stack(const task_t *task)
{
    const uint32_t *guard =
        (const uint32_t *)task->stack;

    for (unsigned int i = 0;
         i < STACK_GUARD_SIZE / sizeof(uint32_t);
         i++) {

        if (guard[i] != STACK_GUARD)
            kernel_panic("Task stack overflow");
    }

    uintptr_t bottom =
        (uintptr_t)task->stack + STACK_GUARD_SIZE;

    uintptr_t top =
        bottom + task->stack_size;

    uintptr_t sp = task->context.sp;

    if (sp < bottom || sp > top ||
        (sp & 0xFu) != 0) {
        kernel_panic("Invalid task stack pointer");
    }
}


/* Entry point for every newly created task. */
static _Noreturn void task_bootstrap(void)
{
    task_t *task = require_current_task();

    task->entry(task->arg);

    /*
     * A task that returns from its entry
     * function is automatically terminated.
     */
    task_exit();
}


int task_create(
    const char *name,
    task_entry_t entry,
    void *arg,
    size_t stack_size)
{
    if (!name || !entry)
        return -1;

    if (stack_size < STACK_MIN_SIZE)
        return -1;

    if (stack_size >
        KERNEL_HEAP_SIZE - STACK_GUARD_SIZE
                         - HEAP_ALIGNMENT) {
        return -1;
    }

    /* Maintain the RISC-V ABI stack alignment. */
    stack_size = (stack_size + 15u)
                 & ~(size_t)15u;

    task_t *task = NULL;

    for (unsigned int i = 0; i < TASK_MAX; i++) {
        if (tasks[i].state == TASK_UNUSED) {
            task = &tasks[i];
            break;
        }
    }

    if (!task)
        return -1;

    uint8_t *stack =
        kmalloc(stack_size + STACK_GUARD_SIZE);

    if (!stack)
        return -1;

    memset(task, 0, sizeof(*task));

    task->id = (int)(task - tasks) + 1;

    strncpy(
        task->name,
        name,
        TASK_NAME_MAX - 1
    );

    task->entry = entry;
    task->arg = arg;

    task->stack = stack;
    task->stack_size = stack_size;

    /* Stack fill pattern for later diagnostics. */
    memset(stack, 0xA5,
           stack_size + STACK_GUARD_SIZE);

    uint32_t *guard = (uint32_t *)stack;

    for (unsigned int i = 0;
         i < STACK_GUARD_SIZE / sizeof(uint32_t);
         i++) {
        guard[i] = STACK_GUARD;
    }

    uintptr_t stack_top =
        (uintptr_t)stack +
        STACK_GUARD_SIZE +
        stack_size;

    /*
     * Fabricate an initial CPU context.
     *
     * The first context_switch() into this
     * task will return into task_bootstrap().
     */
    task->context.sp = (uint32_t)stack_top;

    task->context.ra =
        (uint32_t)(uintptr_t)task_bootstrap;

    task->state = TASK_READY;

    return task->id;
}


void task_yield(void)
{
    task_t *task = require_current_task();

    task->state = TASK_READY;

    context_switch(
        &task->context,
        &scheduler_context
    );
}


void task_sleep(uint32_t ms)
{
    if (ms == 0) {
        task_yield();
        return;
    }

    task_t *task = require_current_task();

    task->sleep_start = timer_get_ticks();

    /*
     * Round up to whole ticks and add one
     * tick to account for the partial first
     * timer interval.
     */
    task->sleep_ticks =
        ((uint64_t)ms + TIMER_PERIOD_MS - 1)
        / TIMER_PERIOD_MS + 1;

    task->state = TASK_SLEEPING;

    context_switch(
        &task->context,
        &scheduler_context
    );
}


_Noreturn void task_exit(void)
{
    task_t *task = require_current_task();

    task->state = TASK_ZOMBIE;

    context_switch(
        &task->context,
        &scheduler_context
    );

    kernel_panic("Terminated task resumed");
}


int task_current_id(void)
{
    return current_task ? current_task->id : 0;
}


static void wake_sleeping_tasks(void)
{
    uint64_t now = timer_get_ticks();

    for (unsigned int i = 0; i < TASK_MAX; i++) {

        task_t *task = &tasks[i];

        if (task->state != TASK_SLEEPING)
            continue;

        if (now - task->sleep_start >=
            task->sleep_ticks) {
            task->state = TASK_READY;
        }
    }
}


static task_t *select_next_task(void)
{
    for (unsigned int i = 0; i < TASK_MAX; i++) {

        unsigned int slot =
            (next_slot + i) % TASK_MAX;

        if (tasks[slot].state == TASK_READY) {

            next_slot = (slot + 1) % TASK_MAX;

            return &tasks[slot];
        }
    }

    return NULL;
}


static void reap_task(task_t *task)
{
    /*
     * We are executing on the scheduler stack,
     * so freeing the terminated task's stack
     * is now safe.
     */
    kfree(task->stack);

    memset(task, 0, sizeof(*task));
}


bool task_get_info(
    unsigned int slot,
    task_info_t *info)
{
    if (slot >= TASK_MAX || !info)
        return false;

    task_t *task = &tasks[slot];

    if (task->state == TASK_UNUSED)
        return false;

    info->id = task->id;

    memcpy(
        info->name,
        task->name,
        sizeof(info->name)
    );

    info->state = task->state;
    info->stack_size = task->stack_size;
    info->switches = task->switches;

    return true;
}


const char *task_state_name(task_state_t state)
{
    switch (state) {
        case TASK_UNUSED:
            return "UNUSED";

        case TASK_READY:
            return "READY";

        case TASK_RUNNING:
            return "RUNNING";

        case TASK_SLEEPING:
            return "SLEEPING";

        case TASK_ZOMBIE:
            return "ZOMBIE";

        default:
            return "UNKNOWN";
    }
}


_Noreturn void scheduler_start(void)
{
    if (scheduler_running)
        kernel_panic("Scheduler already running");

    check_interrupts();

    scheduler_running = true;

    while (1) {

        wake_sleeping_tasks();

        task_t *next = select_next_task();

        if (!next) {
            tight_loop_contents();
            continue;
        }

        check_stack(next);

        current_task = next;

        next->state = TASK_RUNNING;
        next->switches++;

        /*
         * Save the scheduler context and
         * resume the selected task.
         */
        context_switch(
            &scheduler_context,
            &next->context
        );

        /*
         * Execution resumes here when the
         * task yields, sleeps or exits.
         */
        current_task = NULL;

        check_interrupts();
        check_stack(next);

        if (next->state == TASK_ZOMBIE) {
            reap_task(next);
        }
    }
}

