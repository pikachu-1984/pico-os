
#include "uart.h"
#include "hardware/uart.h"
#include "hardware/gpio.h"

#define UART_PORT uart0
#define UART_BAUD 115200

#define UART_TX_PIN 0
#define UART_RX_PIN 1

bool console_try_getc(char *c)
{
    if (!uart_is_readable(UART_PORT))
        return false;

    *c = uart_getc(UART_PORT);

    return true;
}

void console_init(void)
{
    uart_init(UART_PORT, UART_BAUD);

    gpio_set_function(UART_TX_PIN, GPIO_FUNC_UART);
    gpio_set_function(UART_RX_PIN, GPIO_FUNC_UART);

    uart_set_format(UART_PORT, 8, 1, UART_PARITY_NONE);
    uart_set_hw_flow(UART_PORT, false, false);
    uart_set_fifo_enabled(UART_PORT, true);
}

void console_putc(char c)
{
    if (c == '\n')
        uart_putc_raw(UART_PORT, '\r');

    uart_putc_raw(UART_PORT, c);
}

void console_puts(const char *str)
{
    while (*str)
        console_putc(*str++);
}

char console_getc(void)
{
    return uart_getc(UART_PORT);
}

void console_puthex(uint32_t value)
{
    const char hex[] = "0123456789ABCDEF";

    console_puts("0x");

    for (int i = 28; i >= 0; i -= 4)
        console_putc(hex[(value >> i) & 0xF]);
}

void console_putdec(uint32_t value)
{
    char buffer[10];
    int i = 0;

    do {
        buffer[i++] = '0' + (value % 10);
        value /= 10;
    } while (value);

    while (i > 0)
        console_putc(buffer[--i]);
}

void console_putdec64(uint64_t value)
{
    char buffer[20];
    unsigned int i = 0;

    do {
        buffer[i++] = '0' + (value % 10);
        value /= 10;
    } while (value != 0);

    while (i > 0)
        console_putc(buffer[--i]);
}
