/* Bench helpers. These never drive a pin. */
.section .iram1.trace,"ax",@progbits
.option push
.option norvc
.option norelax
.balign 16
/* void trace_bench(uint16_t *): cycles for 16 of each, cold then warm.
 * [0] forward taken, [1] forward not taken, [2] backward not taken,
 * [3] nop reference, then the same four again.
 */
.global trace_bench
.type trace_bench,@function
trace_bench:
    li t2,2
.Lpass:
    csrr t0,0x7e2
    .rept 16
        beqz zero,1f
        nop
1:
    .endr
    csrr t1,0x7e2
    sub t1,t1,t0
    sh t1,0(a0)
    csrr t0,0x7e2
    .rept 16
        bnez zero,.Lforward
    .endr
    csrr t1,0x7e2
    sub t1,t1,t0
    sh t1,2(a0)
    csrr t0,0x7e2
    .rept 16
        bnez zero,.Lbackward
    .endr
    csrr t1,0x7e2
    sub t1,t1,t0
    sh t1,4(a0)
    csrr t0,0x7e2
    .rept 16
        nop
    .endr
    csrr t1,0x7e2
    sub t1,t1,t0
    sh t1,6(a0)
    addi a0,a0,8
    addi t2,t2,-1
    bnez t2,.Lpass
.Lforward:
    ret
.set .Lbackward,.Lpass
.option pop
