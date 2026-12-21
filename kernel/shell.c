
#include <stdint.h>
#include <string.h>
#include "panic.h"
#include "trap.h"

#include "pico/stdlib.h"
#include "hardware/watchdog.h"

#include "uart.h"
#include "shell.h"
#include "led.h"
#include "timer.h"

#define SHELL_BUFFER_SIZE 128

static char command[SHELL_BUFFER_SIZE];
static unsigned int length = 0;
static bool previous_cr = false;

static uint32_t read_mhartid(void)
{
    uint32_t value;

    __asm__ volatile (
        "csrr %0, mhartid" : "=r"(value)
    );

    return value;
}

static uint32_t read_misa(void)
{
    uint32_t value;

    __asm__ volatile (
        "csrr %0, misa" : "=r"(value)
    );

    return value;
}

static uint32_t read_mstatus(void)
{
    uint32_t value;

    __asm__ volatile (
        "csrr %0, mstatus" : "=r"(value)
    );

    return value;
}

static void show_help(void)
{
    console_puts(
        "help     	Show available commands\n"
        "cpu      	Show CPU information\n"
        "uptime   	Show system uptime\n"
        "panic		Trigger a kernel panic\n"
        "trap		Trigger an illegal instruction\n"
        "led on   	Turn LED on\n"
        "led off  	Turn LED off\n"
        "echo     	Print text\n"
        "clear    	Clear terminal\n"
        "ticks	  	Kernel tick counter\n"
        "led blink 	Blink the LED\n"
        "led stop 	Stop LED blinking\n"
        "reboot   	Restart system\n"
    );
}

static void show_cpu(void)
{
    console_puts("Architecture: RV32\n");

    console_puts("Hart ID: ");
    console_putdec(read_mhartid());
    console_puts("\n");

    console_puts("misa:    ");
    console_puthex(read_misa());
    console_puts("\n");

    console_puts("mstatus: ");
    console_puthex(read_mstatus());
    console_puts("\n");
}

static void show_uptime(void)
{
    uint32_t seconds = time_us_64() / 1000000ULL;

    console_puts("Uptime: ");
    console_putdec(seconds);
    console_puts(" seconds\n");
}

static void cmd_ticks(void)
{
    uint64_t ticks = timer_get_ticks();

    console_puts("Kernel ticks: ");
    console_putdec64(ticks);
    console_puts("\n");

    console_puts("Tick frequency: ");
    console_putdec(TIMER_HZ);
    console_puts(" Hz\n");
}

static void execute_command(const char *cmd)
{
    if (strcmp(cmd, "") == 0) {
        return;
    }
    else if (strcmp(cmd, "help") == 0) {
        show_help();
    }
    else if (strcmp(cmd, "cpu") == 0) {
        show_cpu();
    }
    else if (strcmp(cmd, "uptime") == 0) {
        show_uptime();
    }
    else if (strcmp(command, "panic") == 0) {
        kernel_panic("Manual panic requested");
    }
    else if (strcmp(command, "trap") == 0) {
        trap_test();
    }
    else if (strcmp(cmd, "led on") == 0) {
//        gpio_put(PICO_DEFAULT_LED_PIN, 1);
        led_blink_stop();
        led_set(true);
        console_puts("LED enabled.\n");
    }
    else if (strcmp(cmd, "led off") == 0) {
//        gpio_put(PICO_DEFAULT_LED_PIN, 0);
        led_blink_stop();
        led_set(false);
        console_puts("LED disabled.\n");
    }
    else if (strncmp(cmd, "echo ", 5) == 0) {
        console_puts(cmd + 5);
        console_puts("\n");
    }
    else if (strcmp(cmd, "echo") == 0) {
        console_puts("\n");
    }
    else if (strcmp(cmd, "clear") == 0) {
        console_puts("\033[2J\033[H");
    }
    else if (strcmp(command, "ticks") == 0) {
        cmd_ticks();
    }
    else if (strcmp(command, "led blink") == 0) {
        led_blink_start(500);
    }
    else if (strcmp(command, "led stop") == 0) {
        led_blink_stop();
    }
    else if (strcmp(cmd, "reboot") == 0) {
        console_puts("Rebooting...\n");
        sleep_ms(50);
        watchdog_reboot(0, 0, 0);

        while (1)
            tight_loop_contents();
    }
    else {
        console_puts("Unknown command: ");
        console_puts(cmd);
        console_puts("\n");
    }
}

void shell_init(void)
{
    length = 0;
    previous_cr = false;
    command[0] = '\0';

    console_puts("pico> ");
}

void shell_poll(void)
{
    char c;

    if (!console_try_getc(&c))
        return;

    /* Ignore LF following CR. */
    if (c == '\n' && previous_cr) {
        previous_cr = false;
        return;
    }

    previous_cr = (c == '\r');

    /* Enter key */
    if (c == '\r' || c == '\n') {
        console_puts("\n");

        command[length] = '\0';
        execute_command(command);

        length = 0;
        console_puts("pico> ");
    }

    /* Backspace or delete */
    else if (c == 0x08 || c == 0x7F) {
        if (length > 0) {
            length--;
            console_puts("\b \b");
        }
    }

    /* Ctrl+C */
    else if (c == 0x03) {
        length = 0;
        console_puts("^C\npico> ");
    }

    /* Printable ASCII */
    else if (c >= 32 && c <= 126) {
        if (length < SHELL_BUFFER_SIZE - 1) {
            command[length++] = c;
            console_putc(c);
        }
    }
}
