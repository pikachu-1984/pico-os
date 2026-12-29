#include "softirq.h"

#include <stddef.h>

#include "hardware/regs/addressmap.h"
#include "hardware/regs/sio.h"
#include "pico/time.h"
#include "task.h"

#define MIE_MSIE (1u << 3)

#define SOFTIRQ_REG \
    (*(volatile uint32_t *) \
     (SIO_BASE + SIO_RISCV_SOFTIRQ_OFFSET))

_Static_assert(sizeof(riscv_trap_frame_t) == 144,
               "Invalid trap frame size");

_Static_assert(offsetof(riscv_trap_frame_t, mepc) == 128,
               "Invalid mepc offset");

_Static_assert(offsetof(riscv_trap_frame_t, mstatus) == 132,
               "Invalid mstatus offset");

volatile uint32_t softirq_count;
volatile uint32_t softirq_last_mepc;
volatile uint32_t softirq_last_mcause;
volatile uint32_t softirq_last_mstatus;

void softirq_init(void)
{
    /* Clear any pending software interrupt. */
    SOFTIRQ_REG = SIO_RISCV_SOFTIRQ_CORE0_CLR_BITS;

    __asm__ volatile ("fence iorw, iorw" ::: "memory");

    /* Enable machine software interrupts. */
    __asm__ volatile (
        "csrs mie, %0"
        :
        : "r"(MIE_MSIE)
        : "memory"
    );
}

void softirq_request(void)
{
    SOFTIRQ_REG = SIO_RISCV_SOFTIRQ_CORE0_SET_BITS;
}

bool softirq_handler(riscv_trap_frame_t *frame)
{
    SOFTIRQ_REG = SIO_RISCV_SOFTIRQ_CORE0_CLR_BITS;

    __asm__ volatile ("fence iorw, iorw" ::: "memory");

    softirq_last_mepc = frame->mepc;
    softirq_last_mcause = frame->mcause;
    softirq_last_mstatus = frame->mstatus;

    softirq_count++;

    return task_preempt_begin();
}

bool softirq_test(void)
{
    uint32_t before = softirq_count;
    uint64_t start = time_us_64();

    softirq_request();

    while (softirq_count == before) {
        if (time_us_64() - start >= 100000) {
            return false;
        }
    }

    return softirq_count == before + 1 &&
           softirq_last_mcause == 0x80000003u;
}
