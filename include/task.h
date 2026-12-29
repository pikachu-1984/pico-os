#ifndef PICO_OS_TASK_H
#define PICO_OS_TASK_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define TASK_MAX       8
#define TASK_NAME_MAX  16

typedef void (*task_entry_t)(void *arg);

typedef enum {
    TASK_UNUSED = 0,
    TASK_READY,
    TASK_RUNNING,
    TASK_SLEEPING,
    TASK_BLOCKED,
    TASK_ZOMBIE
} task_state_t;

typedef struct {
    volatile bool pending;
    volatile int waiter_id;
} task_event_t;

#define TASK_EVENT_INIT { false, 0 }

void task_event_wait(task_event_t *event);
void task_event_signal(task_event_t *event);

typedef struct {
    int id;
    char name[TASK_NAME_MAX];
    task_state_t state;

    size_t stack_size;
    size_t stack_used;

    uint32_t switches;
    uint64_t runtime_us;
    
    uint32_t preemptions;
    bool preempt_enabled;
} task_info_t;

typedef struct {
    uint64_t elapsed_us;
    uint64_t active_us;
    uint64_t idle_us;
    uint64_t scheduler_us;

    uint64_t dispatches;
} scheduler_stats_t;

int task_create(
    const char *name,
    task_entry_t entry,
    void *arg,
    size_t stack_size
);

void task_yield(void);
void task_sleep(uint32_t ms);
_Noreturn void task_exit(void);

int task_current_id(void);

bool task_get_info(
    unsigned int slot,
    task_info_t *info
);

const char *task_state_name(task_state_t state);

void scheduler_get_stats(scheduler_stats_t *stats);

_Noreturn void scheduler_start(void);

void task_preempt_enable(void);
void task_preempt_disable(void);

void task_preempt_tick(void);
bool task_preempt_begin(void);
void task_preempt_finish(void);

#endif
