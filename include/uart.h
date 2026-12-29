
#ifndef UART_H
#define UART_H

#include <stdint.h>
#include <stdbool.h>

bool console_try_getc(char *c);
void console_init(void);
void console_putc(char c);
void console_puts(const char *str);
void console_puthex(uint32_t value);
void console_putdec(uint32_t value);
void console_putdec64(uint64_t value);
char console_getc(void);

typedef struct {
    uint32_t received;
    uint32_t dropped;
    uint32_t interrupts;
    uint32_t buffered;
    uint32_t capacity;
} uart_rx_stats_t;

void console_rx_init(void);

void console_wait_rx(void);

void console_get_rx_stats(
    uart_rx_stats_t *stats
);

#endif

