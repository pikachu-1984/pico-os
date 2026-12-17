
#include "led.h"
#include "pico/cyw43_arch.h"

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

