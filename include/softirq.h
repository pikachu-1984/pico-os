#ifndef SOFTIRQ_H
#define SOFTIRQ_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    uint32_t x[32];
    uint32_t mepc;
    uint32_t mstatus;
    uint32_t mcause;
    uint32_t mtval;
} riscv_trap_frame_t;

void softirq_init(void);
void softirq_request(void);
bool softirq_test(void);

bool softirq_handler(riscv_trap_frame_t *frame);

#endif
