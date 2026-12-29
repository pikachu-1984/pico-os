
#include "pico/stdlib.h"
#include "uart.h"
#include "shell.h"
#include "led.h"
#include "timer.h"
#include "panic.h"
#include "trap.h"
#include "heap.h"
#include "task.h"
#include "softirq.h"

#ifndef __riscv
#error "PicoOS must be compiled for RISC-V"
#endif

static void shell_task(void *arg)
{
    (void)arg;

    shell_init();

    while (1) {

        console_wait_rx();

        shell_poll();

        task_yield();
    }
}

static void led_task(void *arg)
{
    (void)arg;

    while (1) {
        led_poll();

        task_sleep(10);
    }
}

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
    console_puts("         PicoOS v0.0.6\n");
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

    console_rx_init();

    console_puts(
        "[ OK ] UART receive interrupts enabled\n"
    );

    if (task_create("shell", shell_task,
                    NULL, 8192) < 0) {
        kernel_panic("Failed to create shell task");
    }

    if (task_create("led", led_task,
                    NULL, 8192) < 0) {
        kernel_panic("Failed to create LED task");
    }

    console_puts("[ OK ] Kernel tasks created\n");
    console_puts("[ OK ] Starting scheduler\n");

    softirq_init();

    console_puts(
        "[ OK ] Machine software interrupts enabled\n"
    );

    console_puts("\n");
    console_puts("Type 'help' for available commands.\n");
    console_puts("\n");

    scheduler_start();

}

