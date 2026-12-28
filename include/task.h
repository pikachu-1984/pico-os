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
    TASK_ZOMBIE
} task_state_t;

typedef struct {
    int id;
    char name[TASK_NAME_MAX];
    task_state_t state;
    size_t stack_size;
    uint32_t switches;
} task_info_t;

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

_Noreturn void scheduler_start(void);

#endif
