
#ifndef UART_H
#define UART_H

#include <stdint.h>

void console_init(void);
void console_putc(char c);
void console_puts(const char *str);
void console_puthex(uint32_t value);
void console_putdec(uint32_t value);
char console_getc(void);

#endif

