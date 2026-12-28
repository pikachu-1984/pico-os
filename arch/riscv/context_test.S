
    .section .text.context_selftest, "ax", @progbits
    .balign 4

    .global context_selftest
    .type context_selftest, @function

    .macro check_saved reg, value
        li t0, \value

        bne \reg, t0, .Lfail
    .endm

context_selftest:

    /* Preserve original caller context. */

    addi sp, sp, -64

    sw ra,   0(sp)

    sw s0,   4(sp)
    sw s1,   8(sp)
    sw s2,  12(sp)
    sw s3,  16(sp)
    sw s4,  20(sp)
    sw s5,  24(sp)
    sw s6,  28(sp)
    sw s7,  32(sp)
    sw s8,  36(sp)
    sw s9,  40(sp)
    sw s10, 44(sp)
    sw s11, 48(sp)

    /* Store remaining iteration count. */

    sw a0, 52(sp)

    beqz a0, .Lsuccess

    /*
     * s0 contains the expected SP.
     * Other registers contain test patterns.
     */

    mv s0, sp

    li s1,  0x11111111
    li s2,  0x22222222
    li s3,  0x33333333
    li s4,  0x44444444
    li s5,  0x55555555
    li s6,  0x66666666
    li s7,  0x77777777
    li s8,  0x88888888
    li s9,  0x99999999
    li s10, 0xaaaaaaaa
    li s11, 0xbbbbbbbb

.Lloop:

    /* Give another task the CPU. */

    call task_yield

    /* Verify every saved register. */

    bne s0, sp, .Lfail

    check_saved s1,  0x11111111
    check_saved s2,  0x22222222
    check_saved s3,  0x33333333
    check_saved s4,  0x44444444
    check_saved s5,  0x55555555
    check_saved s6,  0x66666666
    check_saved s7,  0x77777777
    check_saved s8,  0x88888888
    check_saved s9,  0x99999999
    check_saved s10, 0xaaaaaaaa
    check_saved s11, 0xbbbbbbbb

    lw t0, 52(sp)

    addi t0, t0, -1

    sw t0, 52(sp)

    bnez t0, .Lloop

.Lsuccess:

    li a0, 1

    j .Lrestore

.Lfail:

    li a0, 0

.Lrestore:

    lw ra,   0(sp)

    lw s0,   4(sp)
    lw s1,   8(sp)
    lw s2,  12(sp)
    lw s3,  16(sp)
    lw s4,  20(sp)
    lw s5,  24(sp)
    lw s6,  28(sp)
    lw s7,  32(sp)
    lw s8,  36(sp)
    lw s9,  40(sp)
    lw s10, 44(sp)
    lw s11, 48(sp)

    addi sp, sp, 64

    ret

    .size context_selftest, . - context_selftest

