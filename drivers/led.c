
#include "led.h"
#include "pico/cyw43_arch.h"
#include "timer.h"

static bool blinking = false;
static bool blink_state = false;
static uint32_t blink_interval = 500;
static uint64_t last_toggle = 0;
static bool initialized = false;

int led_init(void)
{
    if (cyw43_arch_init() != 0) {
        return -1;
    }

    initialized = true;

    cyw43_arch_gpio_put(
        CYW43_WL_GPIO_LED_PIN, 0
    );

    return 0;
}

void led_set(bool on)
{
    if (!initialized) {
        return;
    }

    cyw43_arch_gpio_put(
        CYW43_WL_GPIO_LED_PIN, on
    );
}

void led_blink_start(uint32_t interval_ms)
{
    if (interval_ms == 0)
        return;

    blink_interval = interval_ms;
    last_toggle = timer_get_ms();

    blink_state = true;
    blinking = true;

    led_set(blink_state);
}

void led_blink_stop(void)
{
    blinking = false;
    blink_state = false;

    led_set(false);
}

void led_poll(void)
{
    if (!blinking)
        return;

    uint64_t now = timer_get_ms();

    if (now - last_toggle >= blink_interval) {
        last_toggle = now;

        blink_state = !blink_state;
        led_set(blink_state);
    }
}
