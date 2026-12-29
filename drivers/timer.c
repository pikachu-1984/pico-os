#include "timer.h"

#include "pico/time.h"
#include "hardware/sync.h"
#include "task.h"

static volatile uint64_t ticks = 0;
static repeating_timer_t kernel_timer;

static bool timer_callback(repeating_timer_t *timer)
{
    (void)timer;

    ticks++;

    task_preempt_tick();

    return true;
}

bool timer_init(void)
{
    ticks = 0;

    return add_repeating_timer_ms(
        -(int32_t)TIMER_PERIOD_MS,
        timer_callback,
        NULL,
        &kernel_timer
    );
}

uint64_t timer_get_ticks(void)
{
    uint32_t irq_state;
    uint64_t value;

    irq_state = save_and_disable_interrupts();

    value = ticks;

    restore_interrupts(irq_state);

    return value;
}

uint64_t timer_get_ms(void)
{
    return timer_get_ticks() * TIMER_PERIOD_MS;
}
