#ifndef TIMER_H
#define TIMER_H

#include <stdint.h>
#include <stdbool.h>

#define TIMER_HZ 100u
#define TIMER_PERIOD_MS (1000u / TIMER_HZ)

bool timer_init(void);

uint64_t timer_get_ticks(void);
uint64_t timer_get_ms(void);

#endif
