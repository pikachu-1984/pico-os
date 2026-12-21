
#include "pico/stdlib.h"
#include "uart.h"
#include "shell.h"
#include "led.h"
#include "timer.h"
#include "panic.h"
#include "trap.h"
#include "heap.h"

#ifndef __riscv
#error "PicoOS must be compiled for RISC-V"
#endif

int main(void)
{
    console_init();

    trap_init();

    heap_init();
    

//    gpio_init(PICO_DEFAULT_LED_PIN);
//    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
//    gpio_put(PICO_DEFAULT_LED_PIN, 0);

    console_puts("\n");
    console_puts("================================\n");
    console_puts("         PicoOS v0.0.2\n");
    console_puts("     RP2350 / Hazard3 RISC-V\n");
    console_puts("================================\n");
    console_puts("\n");


    console_puts("[ OK ] UART initialized\n");

    console_puts("[ OK ] Kernel initialized\n");

    console_puts("[ OK ] Kernel heap initialized (64 KiB)\n");
 
    if (led_init() == 0) {
        console_puts("[ OK ] LED initialized\n");
    } else {
        console_puts("[FAIL] LED initialization\n");
    }

    if (!timer_init()) {
    console_puts("[FAIL] Kernel timer\n");

    while (1)
        tight_loop_contents();
    }

    console_puts("[ OK ] Kernel timer: 100 Hz\n");

    console_puts("\n");
    console_puts("Type 'help' for available commands.\n");
    console_puts("\n");

    shell_init();

    while (1) {
        shell_poll();
        led_poll();

        tight_loop_contents();
    }

return 0;
}

