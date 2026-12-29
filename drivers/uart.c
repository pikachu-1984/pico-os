
#include "uart.h"
#include "hardware/uart.h"
#include "hardware/gpio.h"

#include "task.h"

#include "hardware/irq.h"
#include "hardware/sync.h"

#define UART_PORT uart0
#define UART_BAUD 115200

#define UART_TX_PIN 0
#define UART_RX_PIN 1

#define RX_BUFFER_SIZE  1024u
#define RX_BUFFER_MASK  (RX_BUFFER_SIZE - 1u)

_Static_assert(
    (RX_BUFFER_SIZE & RX_BUFFER_MASK) == 0,
    "RX buffer size must be a power of two"
);

static uint8_t rx_buffer[RX_BUFFER_SIZE];

static volatile uint32_t rx_head = 0;
static volatile uint32_t rx_tail = 0;

static volatile uint32_t rx_received = 0;
static volatile uint32_t rx_dropped = 0;
static volatile uint32_t rx_interrupts = 0;

static task_event_t rx_event = TASK_EVENT_INIT;

static void uart_rx_irq_handler(void)
{
    bool data_added = false;

    rx_interrupts++;

    while (uart_is_readable(UART_PORT)) {

        uint8_t c =
            (uint8_t)uart_getc(UART_PORT);

        rx_received++;

        uint32_t next =
            (rx_head + 1u) & RX_BUFFER_MASK;

        /*
         * Buffer full: discard the incoming
         * byte without overwriting unread data.
         */
        if (next == rx_tail) {

            rx_dropped++;

            continue;
        }

        rx_buffer[rx_head] = c;

        rx_head = next;

        data_added = true;
    }

    if (data_added) {
        task_event_signal(&rx_event);
    }
}

void console_rx_init(void)
{
    irq_set_exclusive_handler(
        UART0_IRQ,
        uart_rx_irq_handler
    );

    irq_set_enabled(UART0_IRQ, true);

    uart_set_irqs_enabled(
        UART_PORT,
        true,
        false
    );
}

bool console_try_getc(char *c)
{
    uint32_t irq_state =
        save_and_disable_interrupts();

    if (rx_head == rx_tail) {

        restore_interrupts(irq_state);

        return false;
    }

    *c = (char)rx_buffer[rx_tail];

    rx_tail =
        (rx_tail + 1u) & RX_BUFFER_MASK;

    restore_interrupts(irq_state);

    return true;
}

void console_wait_rx(void)
{
    while (1) {

        uint32_t irq_state =
            save_and_disable_interrupts();

        bool available =
            (rx_head != rx_tail);

        restore_interrupts(irq_state);

        if (available)
            return;

        task_event_wait(&rx_event);
    }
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
    char c;

    while (!console_try_getc(&c)) {

        task_event_wait(&rx_event);
    }

    return c;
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

//Diagnostic functions

void console_get_rx_stats(uart_rx_stats_t *stats)
{
    if (!stats)
        return;

    uint32_t irq_state =
        save_and_disable_interrupts();

    stats->received = rx_received;
    stats->dropped = rx_dropped;
    stats->interrupts = rx_interrupts;

    stats->buffered =
        (rx_head - rx_tail) & RX_BUFFER_MASK;

    stats->capacity =
        RX_BUFFER_SIZE - 1u;

    restore_interrupts(irq_state);
}

//End of diagnostic functions
