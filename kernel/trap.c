#include "trap.h"
#include "panic.h"

#include "hardware/exception.h"

#define READ_CSR(csr, destination)                 \
    __asm__ volatile ("csrr %0, " #csr             \
                      : "=r" (destination))

static const char *trap_reason(uint32_t cause)
{
    if (cause & 0x80000000u)
        return "Unexpected interrupt";

    switch (cause) {
        case 0:
            return "Instruction address misaligned";

        case 1:
            return "Instruction access fault";

        case 2:
            return "Illegal instruction";

        case 3:
            return "Breakpoint";

        case 4:
            return "Load address misaligned";

        case 5:
            return "Load access fault";

        case 6:
            return "Store address misaligned";

        case 7:
            return "Store access fault";

        case 8:
            return "User-mode environment call";

        case 11:
            return "Machine-mode environment call";

        default:
            return "Unknown exception";
    }
}

static _Noreturn void trap_handler(void)
{
    trap_frame_t frame;

    READ_CSR(mhartid, frame.mhartid);
    READ_CSR(mcause,  frame.mcause);
    READ_CSR(mepc,    frame.mepc);
    READ_CSR(mtval,   frame.mtval);
    READ_CSR(mstatus, frame.mstatus);
    READ_CSR(mtvec,   frame.mtvec);

    kernel_panic_trap(
        trap_reason(frame.mcause),
        &frame
    );
}

void trap_init(void)
{
    exception_set_exclusive_handler(
        INSTR_ILLEGAL_EXCEPTION, trap_handler);

    exception_set_exclusive_handler(
        INSTR_FAULT_EXCEPTION, trap_handler);

    exception_set_exclusive_handler(
        LOAD_ALIGN_EXCEPTION, trap_handler);

    exception_set_exclusive_handler(
        LOAD_FAULT_EXCEPTION, trap_handler);

    exception_set_exclusive_handler(
        STORE_ALIGN_EXCEPTION, trap_handler);

    exception_set_exclusive_handler(
        STORE_FAULT_EXCEPTION, trap_handler);

    exception_set_exclusive_handler(
        EBREAK_EXCEPTION, trap_handler);

    exception_set_exclusive_handler(
        ECALL_UMODE_EXCEPTION, trap_handler);

    exception_set_exclusive_handler(
        ECALL_MMODE_EXCEPTION, trap_handler);
}

void trap_test(void)
{
    __asm__ volatile (".word 0" ::: "memory");
}
