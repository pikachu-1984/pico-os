#ifndef PICO_OS_PANIC_H
#define PICO_OS_PANIC_H

#include <stdint.h>

typedef struct {
    uint32_t mhartid;
    uint32_t mcause;
    uint32_t mepc;
    uint32_t mtval;
    uint32_t mstatus;
    uint32_t mtvec;
} trap_frame_t;

_Noreturn void kernel_panic(const char *reason);

_Noreturn void kernel_panic_trap(
    const char *reason,
    const trap_frame_t *frame
);

#endif
