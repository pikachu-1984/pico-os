
#ifndef PICO_OS_LED_H
#define PICO_OS_LED_H

#include <stdbool.h>
#include <stdint.h>

void led_blink_start(uint32_t interval_ms);
void led_blink_stop(void);
void led_poll(void);

int led_init(void);
void led_set(bool on);

#endif

