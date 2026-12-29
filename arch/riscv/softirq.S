.section .time_critical.picoos_softirq, "ax", @progbits
.p2align 2

.global isr_riscv_machine_soft_irq
.type isr_riscv_machine_soft_irq, @function

isr_riscv_machine_soft_irq:

    # Allocate complete trap frame
    addi sp, sp, -144

    # Save general-purpose registers
    sw zero,   0(sp)
    sw ra,     4(sp)
    sw t0,    20(sp)

    # Save original stack pointer
    addi t0, sp, 144
    sw t0,     8(sp)

    sw gp,    12(sp)
    sw tp,    16(sp)
    sw t1,    24(sp)
    sw t2,    28(sp)
    sw s0,    32(sp)
    sw s1,    36(sp)
    sw a0,    40(sp)
    sw a1,    44(sp)
    sw a2,    48(sp)
    sw a3,    52(sp)
    sw a4,    56(sp)
    sw a5,    60(sp)
    sw a6,    64(sp)
    sw a7,    68(sp)
    sw s2,    72(sp)
    sw s3,    76(sp)
    sw s4,    80(sp)
    sw s5,    84(sp)
    sw s6,    88(sp)
    sw s7,    92(sp)
    sw s8,    96(sp)
    sw s9,   100(sp)
    sw s10,  104(sp)
    sw s11,  108(sp)
    sw t3,   112(sp)
    sw t4,   116(sp)
    sw t5,   120(sp)
    sw t6,   124(sp)

    # Save machine trap state
    csrr t0, mepc
    sw t0, 128(sp)

    csrr t0, mstatus
    sw t0, 132(sp)

    csrr t0, mcause
    sw t0, 136(sp)

    csrr t0, mtval
    sw t0, 140(sp)

    # Pass trap frame to C handler
    mv a0, sp
    call softirq_handler

    # No preemption requested?
    beqz a0, .Lsoftirq_restore

    # Redirect execution to scheduling trampoline.
    # Preserve the original trap frame on the stack.
    la t0, .Lpreempt_trampoline
    csrw mepc, t0

    # Clear MPIE so the first mret leaves IRQs disabled.
    li t0, 0x80
    csrc mstatus, t0

    mret

.Lpreempt_trampoline:

    # Now executing outside the software interrupt.
    # The complete original trap frame remains on the stack.
    csrsi mstatus, 8

    # Invoke our existing cooperative scheduler.
    call task_yield

    # Execution resumes here when this task is dispatched again.
    csrci mstatus, 8

    # Allow future preemption of this task.
    call task_preempt_finish

.Lsoftirq_restore:

    # Restore exception return state
    # Restore exception return state
    lw t0, 128(sp)
    csrw mepc, t0

    lw t0, 132(sp)
    csrw mstatus, t0

    # Restore general-purpose registers
    lw ra,     4(sp)
    lw gp,    12(sp)
    lw tp,    16(sp)
    lw t1,    24(sp)
    lw t2,    28(sp)
    lw s0,    32(sp)
    lw s1,    36(sp)
    lw a0,    40(sp)
    lw a1,    44(sp)
    lw a2,    48(sp)
    lw a3,    52(sp)
    lw a4,    56(sp)
    lw a5,    60(sp)
    lw a6,    64(sp)
    lw a7,    68(sp)
    lw s2,    72(sp)
    lw s3,    76(sp)
    lw s4,    80(sp)
    lw s5,    84(sp)
    lw s6,    88(sp)
    lw s7,    92(sp)
    lw s8,    96(sp)
    lw s9,   100(sp)
    lw s10,  104(sp)
    lw s11,  108(sp)
    lw t3,   112(sp)
    lw t4,   116(sp)
    lw t5,   120(sp)
    lw t6,   124(sp)
    lw t0,    20(sp)

    # Restore original stack pointer
    lw sp,     8(sp)

    # Return from machine-mode trap
    mret

.size isr_riscv_machine_soft_irq, \
    . - isr_riscv_machine_soft_irq
