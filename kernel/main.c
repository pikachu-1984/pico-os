
#include "pico/stdlib.h"
#include "uart.h"
#include "shell.h"
#include "led.h"

#ifndef __riscv
#error "PicoOS must be compiled for RISC-V"
#endif

int main(void)
{
    console_init();

    if (led_init() == 0) {
    console_puts("[ OK ] LED initialized\n");
} else {
    console_puts("[FAIL] LED initialization\n");
}

//    gpio_init(PICO_DEFAULT_LED_PIN);
//    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
//    gpio_put(PICO_DEFAULT_LED_PIN, 0);

    console_puts("\n");
    console_puts("================================\n");
    console_puts("        PicoOS v0.0.1\n");
    console_puts("     RP2350 / Hazard3 RISC-V\n");
    console_puts("================================\n");
    console_puts("\n");

    console_puts("[ OK ] UART initialized\n");
    console_puts("[ OK ] Kernel initialized\n");

    console_puts("\n");
    console_puts("Type 'help' for available commands.\n");
    console_puts("\n");

    shell_run();

    while (1)
        __asm__ volatile ("wfi");

    return 0;
}

