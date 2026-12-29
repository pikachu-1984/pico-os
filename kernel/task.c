
#include "task.h"
#include "context.h"
#include "heap.h"
#include "panic.h"
#include "timer.h"

#include <string.h>

#include "pico.h"
#include "pico/time.h"
#include "hardware/sync.h"
#include "softirq.h"

#define STACK_MIN_SIZE  1024u
#define STACK_GUARD_SIZE  16u
#define STACK_GUARD  0xDEADBEEFu

typedef struct {
    int id;
    char name[TASK_NAME_MAX];

    volatile task_state_t state;
    context_t context;

    task_entry_t entry;
    void *arg;

    uint8_t *stack;
    size_t stack_size;

    uint64_t sleep_start;
    uint64_t sleep_ticks;

    uint32_t switches;

    size_t stack_peak;
    uint64_t runtime_us;

    volatile bool preempt_enabled;
    volatile bool preempt_active;
    uint32_t preemptions;

} task_t;

static task_t tasks[TASK_MAX];

//static task_t *current_task = NULL;

static task_t * volatile current_task;

static context_t scheduler_context;

static unsigned int next_slot = 0;

static bool scheduler_running = false;

static uint64_t scheduler_started_us;
static uint64_t dispatch_started_us;

static uint64_t total_active_us;
static uint64_t total_idle_us;
static uint64_t total_dispatches;

static task_t *idle_task = NULL;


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
static void check_stack(task_t *task)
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

    size_t used = top - sp;

    if (used > task->stack_peak)
        task->stack_peak = used;
}

static size_t task_stack_used(task_t *task)
{
    const volatile uint8_t *bottom =
        task->stack + STACK_GUARD_SIZE;

    size_t untouched = 0;

    while (untouched < task->stack_size &&
           bottom[untouched] == 0xA5u) {

        untouched++;
    }

    size_t used =
        task->stack_size - untouched;

    /*
     * Also inspect the live SP if this is
     * the currently executing task.
     */
    if (task == current_task) {

        uintptr_t sp;

        __asm__ volatile ("mv %0, sp"
                          : "=r"(sp));

        uintptr_t low =
            (uintptr_t)bottom;

        uintptr_t top =
            low + task->stack_size;

        if (sp < low || sp > top)
            kernel_panic("Current stack overflow");

        size_t live_used = top - sp;

        if (live_used > used)
            used = live_used;
    }

    if (used > task->stack_peak)
        task->stack_peak = used;

    return task->stack_peak;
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


int create_task(
    const char *name,
    task_entry_t entry,
    void *arg,
    size_t stack_size,
    bool is_idle
)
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

    unsigned int begin =
        is_idle ? TASK_MAX - 1 : 0;

    unsigned int end =
        is_idle ? TASK_MAX : TASK_MAX - 1;

    for (unsigned int i = begin; i < end; i++) {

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

int task_create(
    const char *name,
    task_entry_t entry,
    void *arg,
    size_t stack_size
)
{
    return create_task(
        name,
        entry,
        arg,
        stack_size,
        false
    );
}

static void idle_entry(void *arg)
{
    (void)arg;

    while (1) {

        __asm__ volatile ("wfi" ::: "memory");

        task_yield();
    }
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


void task_event_wait(task_event_t *event)
{
    task_t *task = require_current_task();

    if (!event)
        kernel_panic("Invalid task event");

    while (1) {

        uint32_t irq_state =
            save_and_disable_interrupts();

        /*
         * Consume a previously signaled event.
         */
        if (event->pending) {

            event->pending = false;

            restore_interrupts(irq_state);

            return;
        }

        /*
         * Each event currently supports
         * a single waiting task.
         */
        if (event->waiter_id != 0) {
            kernel_panic("Event already has waiter");
        }

        event->waiter_id = task->id;

        task->state = TASK_BLOCKED;

        /*
         * Restore interrupts before switching.
         *
         * An interrupt arriving here may make
         * the task READY again. This is safe
         * with cooperative scheduling.
         */
        restore_interrupts(irq_state);

        context_switch(
            &task->context,
            &scheduler_context
        );

        /*
         * When resumed, loop back and
         * consume the pending event.
         */
    }
}

void task_event_signal(task_event_t *event)
{
    uint32_t irq_state =
        save_and_disable_interrupts();

    event->pending = true;

    int id = event->waiter_id;

    if (id > 0) {

        task_t *task = &tasks[id - 1];

        event->waiter_id = 0;

        task->state = TASK_READY;
    }

    restore_interrupts(irq_state);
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
    const unsigned int normal_slots =
        TASK_MAX - 1;

    for (unsigned int i = 0;
         i < normal_slots;
         i++) {

        unsigned int slot =
            (next_slot + i) % normal_slots;

        if (tasks[slot].state == TASK_READY) {

            next_slot =
                (slot + 1) % normal_slots;

            return &tasks[slot];
        }
    }

    return idle_task;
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
    info->preemptions = task->preemptions;
    info->preempt_enabled = task->preempt_enabled;

    info->stack_used = task_stack_used(task);

    info->runtime_us = task->runtime_us;

    if (task == current_task) {

        info->runtime_us +=
            time_us_64() - dispatch_started_us;
    }

    return true;
}

void scheduler_get_stats(scheduler_stats_t *stats)
{
    if (!stats)
        return;

    memset(stats, 0, sizeof(*stats));

    if (!scheduler_running)
        return;

    uint64_t now = time_us_64();

    stats->elapsed_us =
        now - scheduler_started_us;

    stats->active_us = total_active_us;
    stats->idle_us = total_idle_us;

    stats->dispatches = total_dispatches;

    /*
     * Include the current dispatch interval.
     */
    if (current_task) {

        uint64_t elapsed =
            now - dispatch_started_us;

        if (current_task == idle_task)
            stats->idle_us += elapsed;
        else
            stats->active_us += elapsed;
    }

    stats->scheduler_us =
        stats->elapsed_us
        - stats->active_us
        - stats->idle_us;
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

        case TASK_BLOCKED:
            return "BLOCKED";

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

    int idle_id = create_task(
        "idle",
        idle_entry,
        NULL,
        2048,
        true
    );

    if (idle_id < 0)
        kernel_panic("Failed to create idle task");

    idle_task = &tasks[idle_id - 1];

    total_active_us = 0;
    total_idle_us = 0;
    total_dispatches = 0;

    scheduler_started_us = time_us_64();

    scheduler_running = true;

    while (1) {

        wake_sleeping_tasks();

        task_t *next = select_next_task();

        check_stack(next);

        current_task = next;

        next->state = TASK_RUNNING;
        next->switches++;

        total_dispatches++;

        dispatch_started_us = time_us_64();

        context_switch(
            &scheduler_context,
            &next->context
        );

        /*
         * Execution has returned to the scheduler.
         * Measure time spent in the dispatched
         * context, including interrupt service time.
         */
        uint64_t elapsed =
            time_us_64() - dispatch_started_us;

        next->runtime_us += elapsed;

        if (next == idle_task)
            total_idle_us += elapsed;
        else
            total_active_us += elapsed;

        current_task = NULL;

        check_interrupts();
        check_stack(next);

        if (next->state == TASK_ZOMBIE) {

            if (next == idle_task)
                kernel_panic("Idle task terminated");

            reap_task(next);
        }
    }
}


void task_preempt_enable(void)
{
    uint32_t irq = save_and_disable_interrupts();

    if (current_task != NULL) {
        current_task->preempt_enabled = true;
    }

    restore_interrupts(irq);
}

void task_preempt_disable(void)
{
    uint32_t irq = save_and_disable_interrupts();

    if (current_task != NULL) {
        current_task->preempt_enabled = false;
    }

    restore_interrupts(irq);
}

static bool task_can_preempt(const task_t *task)
{
    return task != NULL &&
           task->state == TASK_RUNNING &&
           task->preempt_enabled &&
           !task->preempt_active;
}

void task_preempt_tick(void)
{
    if (task_can_preempt(current_task)) {
        softirq_request();
    }
}

bool task_preempt_begin(void)
{
    task_t *task = current_task;

    if (!task_can_preempt(task)) {
        return false;
    }

    task->preempt_active = true;
    task->preemptions++;

    return true;
}

void task_preempt_finish(void)
{
    current_task->preempt_active = false;
}
