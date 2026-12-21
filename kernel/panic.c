#include "panic.h"
#include "uart.h"

#include "hardware/sync.h"
#include "pico/platform.h"

static void panic_put_hex(uint32_t value)
{
    static const char digits[] = "0123456789abcdef";

    console_puts("0x");

    for (int shift = 28; shift >= 0; shift -= 4) {
        console_putc(digits[(value >> shift) & 0xF]);
    }
}

static void panic_register(const char *name, uint32_t value)
{
    console_puts(name);
    panic_put_hex(value);
    console_puts("\n");
}

static _Noreturn void panic_halt(void)
{
    console_puts("\nKernel halted.\n");
    console_puts("================================\n");

    while (1) {
        __asm__ volatile ("wfi" ::: "memory");
    }
}

static void panic_header(const char *reason)
{
    console_puts("\n");
    console_puts("================================\n");
    console_puts("          KERNEL PANIC\n");
    console_puts("================================\n");

    console_puts("Reason : ");
    console_puts(reason);
    console_puts("\n");

    panic_register("Core   : ", get_core_num());
}

_Noreturn void kernel_panic(const char *reason)
{
    (void)save_and_disable_interrupts();

    panic_header(reason);

    panic_halt();
}

_Noreturn void kernel_panic_trap(
    const char *reason,
    const trap_frame_t *frame)
{
    (void)save_and_disable_interrupts();

    panic_header(reason);

    panic_register("MHARTID: ", frame->mhartid);
    panic_register("MCAUSE : ", frame->mcause);
    panic_register("MEPC   : ", frame->mepc);
    panic_register("MTVAL  : ", frame->mtval);
    panic_register("MSTATUS: ", frame->mstatus);
    panic_register("MTVEC  : ", frame->mtvec);

    panic_halt();
}
