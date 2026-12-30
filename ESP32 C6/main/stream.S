/* EOS Lite r0.14.4. LPC memory reads, Xenium registers 0xEE and 0xEF, EOS
 * command registers 0xEC and 0xED, and a Super I/O with one serial port at 0x2E,
 * 0x2F, and 0x3F8 to 0x3FF. The CPU alone serves them all.
 * No PARLIO and no DMA.
 *
 * LFRAME# is never sampled. It is held low from the first address nibble of a
 * memory read until LAD is released. That aborts the read for the Xyclops of a
 * 1.6, so that only this board answers. Older consoles ignore it, as with ModXo.
 *
 * CSR 0x804 inputs:  [0] LCLK, [3] reset asserted, [7:4] LAD.
 * CSR 0x805 outputs: [3:0] LAD, [4] LFRAME#, always 0. CSR 0x803 enables them,
 * so OE 16 drives LFRAME# alone and OE 31 drives both.
 *
 * Slots are CPU cycles after the probe that sees START. They rely on costs
 * measured on the C6: 1 cycle per instruction, 3 per taken branch.
 * One LCLK is 4.8 slots. A two-slot scan sees START 0 to 2 slots after it
 * settles, so nibble k is stable from 4.8k to 4.8k+2.8. Each sample below
 * is within half a slot of the middle of that window.
 */
#include "sdkconfig.h"
#define PINS 0x804
#define OUT  0x805
#define OE   0x803
#define RST  8
.section .iram1,"ax",@progbits
.option push
.option norvc
.option norelax

.macro skip n
    .rept \n
        nop
    .endr
.endm

/* Samples 3 to 10 and the grant. The first instruction is at slot 12. */
.macro address first
    csrwi OUT,5             /* preload WAIT while LAD is released */
    .if \first
        mv   t1,t3          /* the command */
    .else
        nop
    .endif
    skip 2
    csrr t3,PINS            /* 16: A27..A24 */
    and  t5,t2,t3
    skip 3
    csrr t4,PINS            /* 21: A23..A20 */
    skip 3
    csrr t6,PINS            /* 25: A19..A16 */
    skip 4
    csrr s4,PINS            /* 30: A15..A12 */
    skip 4
    csrr s5,PINS            /* 35: A11..A8 */
    skip 4
    csrr s8,PINS            /* 40: A7..A4 */
    skip 4
    csrr s9,PINS            /* 45: A3..A0 */
    skip 3
    csrr a6,PINS            /* 49: host turnaround F */
    and  t5,t5,a6
    srli t5,t5,4
    bne  t5,a7,.Lreject     /* A31..A24 and turnaround must all be F */
    csrwi OE,31             /* 53: WAIT */
.endm

.balign 16
/* uint32_t consume(evidence_t *evidence, completed_t *records,
 *                  bus_ctl_t *ctl, uint32_t mode)
 * mode: launch the reply this many cycles early, 0 to 3.
 * evidence offsets match evidence_t in trace.h.
 */
/* Offsets in bus_ctl_t, see banks.h. */
#define C_MASK    0
#define C_BASE    4
#define C_READ    8         /* values read back from 0xEE and 0xEF */
#define C_EE      10
#define C_ACTIVE  11
#define C_EE_WR   12
#define C_EF_WR   16
#define C_READS   20
#define C_TABLE   24
#define C_INDEX   152       /* register that 0xEC selected */
#define C_PTR     156       /* page buffer bytes moved since then */
#define C_SUM     160       /* and their sum */
#define C_LED     164       /* counts LED register writes */
#define C_REGS    168       /* 64 registers */
#define C_PBUF    232       /* 256 bytes */
#define C_SIO     488       /* configuration mode, then index */
#define C_UART    490       /* 8 registers, [0] is the low divisor byte */
#define C_HEAD    500       /* transmit ring, 256 bytes */
#define C_TAIL    501
#define C_SENT    504
#define C_LOST    508
#define C_RING    512
#define C_STUCK   768       /* status reads in a row with a full ring and no USB frame */
#define C_FRAME   772
#define C_STAY    776       /* quiet periods to stay for, about 160 ms each */
#define STUCK_MAX 20000
/* USB Serial/JTAG registers. Its hardware runs USB, so interrupts can stay off. */
#define USB_PAGE  0x6000f
#define USB_FIFO  0x00
#define USB_CONF  0x04      /* [0] send now, [1] room to write, [2] byte received */
#define USB_FRAME 0x24      /* changes every millisecond while a PC is there */
#define USB_LINES 0x4c      /* [1] DTR: a program on the PC has the port open */
#define R_PBUF    4
#define R_GO      5
#define R_STATUS  6
#define R_RELOAD  13
#define R_LED     15        /* 15 to 18 */
#define R_COUNT   0x20
#define R_SUM     0x22
#define R_START   0x23      /* where page buffer traffic starts */
#define R_ACTIVE  0x37
#define E_EVENTS  0
#define E_REJECTS 4
#define E_SKIPS   8
#define E_JUMPS   12
#define E_NEXT    16
#define E_EVENT   20
#define E_REJECT  132
#define E_SKIP    168
#define E_JUMP    200
.global consume
.type consume,@function
consume:
    addi sp,sp,-64
    .set si,0
    .irp r,s0,s1,s2,s3,s4,s5,s6,s7,s8,s9,s10,s11
        sw \r,si(sp)
        .set si,si+4
    .endr
    sw ra,48(sp)
    csrwi OE,0
    csrwi OUT,5
    li ra,0x3f                  /* A15..A4 of the serial port */
    mv s0,a0
    andi s3,a3,3
    andi t6,a3,4
    li a3,-1                    /* next offset in sequence */
    li s1,16                    /* below this, LAD is 0 */
    li s2,4                     /* memory read command */
    li s6,0x50                  /* LAD 5, LCLK low, no reset */
    li s7,0x51                  /* LAD 5, LCLK high, no reset */
    li s10,0
    li s11,32768
    beqz t6,1f
    li s11,400                  /* 2 ms: serial data is waiting for USB */
1:
    li a4,0xfffff
    li a5,2048
    li a7,15
    li a0,0

.global consume_idle
consume_idle:
.Lidle:
    /* The first probe follows a jump, so START can already be old. */
    csrr t0,PINS
    bltu t0,s1,.Lfirst
    .rept 384
        csrr t0,PINS
        bltu t0,s1,.Lframe
    .endr
    andi t1,t0,RST
    csrr t0,PINS
    bltu t0,s1,.Lframe
    bnez t1,.Lreset
    csrr t0,PINS
    bltu t0,s1,.Lframe
    addi s11,s11,-1
    csrr t0,PINS
    bltu t0,s1,.Lframe
    beqz s11,.Lspent
    csrr t0,PINS
    bltu t0,s1,.Lframe
    j .Lidle

.global consume_frame
consume_frame:
.Lframe:
    nop                         /* 4 */
    andi t0,t0,RST
    csrr t1,PINS                /* 6: command */
    srli t5,t1,4
    bnez t0,.Lreset
    bne  t5,s2,.Ldiscard
    csrwi OE,16                 /* 10: LFRAME#. The command has been sampled. */
    csrr t2,PINS                /* 11: A31..A28 */
    address 0
    j .Lwait

    /* LCLK high means START is under half a clock old, as in .Lframe.
     * LCLK low means it is 2.4 to 5 slots old, so sample earlier.
     */
.Lfirst:
    csrr t1,PINS                /* 4: command if START is old */
    andi t5,t0,1
    csrr t3,PINS                /* 6: command if START is new */
    beqz t5,.Lold
    srli t5,t3,4                /* 8 */
    bne  t5,s2,.Ldiscard_first
    csrwi OE,16                 /* 10 */
    csrr t2,PINS                /* 11 */
    address 1
    j .Lwait
.Lold:
    srli t5,t1,4                /* 10 */
    bne  t5,s2,.Ldiscard_old
    csrwi OE,16                 /* 12 */
    csrr t3,PINS                /* 13: A27..A24 */
    mv   t2,t3
    csrwi OUT,5
    skip 2
    csrr t4,PINS                /* 18 */
    skip 4
    csrr t6,PINS                /* 23 */
    skip 3
    csrr s4,PINS                /* 27 */
    skip 4
    csrr s5,PINS                /* 32 */
    skip 4
    csrr s8,PINS                /* 37 */
    skip 4
    csrr s9,PINS                /* 42 */
    skip 4
    csrr a6,PINS                /* 47 */
    and  t5,t3,a6
    srli t5,t5,4
    bne  t5,a7,.Lreject
    csrwi OE,31                 /* 51 */

    /* The host now waits. Build A17..A0, fetch the byte, log the offset. */
.global consume_wait
consume_wait:
.Lwait:
    or   t0,t3,t4
    or   t0,t0,s9
    or   t0,t0,a6
    andi t0,t0,RST
    bnez t0,.Labort
    srli t6,t6,4
    andi t6,t6,15
    slli t6,t6,16
    andi s4,s4,0xf0
    slli s4,s4,8
    andi s5,s5,0xf0
    slli s5,s5,4
    andi s8,s8,0xf0
    srli s9,s9,4
    or   t6,t6,s4
    or   s5,s5,s8
    or   t6,t6,s5
    or   t6,t6,s9
    lw   t1,C_MASK(a2)          /* 256 KiB, 512 KiB or 1 MiB */
    and  t6,t6,t1
    bne  t6,a3,.Ljump           /* log anything out of sequence */
.Ljumped:
    addi a3,t6,1
    lw   t0,C_BASE(a2)          /* SRAM copy or mapped flash */
    add  t0,t6,t0
    lbu  t1,0(t0)               /* a flash miss only makes WAIT longer */
    sw   t6,0(a1)
    sw   zero,4(a1)
    andi t3,t1,15
    srli t4,t1,4
    li   s11,32768
    ori  a0,a0,19
    li   t2,32
    /* Pick the search copy for this launch setting. WAIT covers the time. */
    beqz s3,.Lphase_ma0
    addi t0,s3,-1
    beqz t0,.Lphase_ma1
    addi t0,t0,-1
    beqz t0,.Lphase_ma2
    j .Lphase_ma3

    /* Find LCLK low then high in adjacent samples while WAIT reads back.
     * A match falls straight into the reply. Retries use a period that
     * steps through the LCLK phase. Setting n launches n cycles earlier,
     * to make up for input and output pad delay.
     */
    .macro reply kind
        csrwi OUT,0
    .ifc \kind,m
        sltu t0,s10,a5
        slli t0,t0,3
        add a1,a1,t0
        sltu t1,s10,a4
        csrw OUT,t3
        add s10,s10,t1
        ori a0,a0,32
        nop
        nop
        csrw OUT,t4
        skip 4
    .endif
    .ifc \kind,r
        skip 4
        csrw OUT,t3
        skip 4
        csrw OUT,t4
        skip 4
    .endif
    .ifc \kind,w
        skip 4              /* a write has no data after READY */
    .endif
    .ifc \kind,g
        skip 4
    .endif
        csrwi OUT,15
        skip 4
        csrwi OE,0
    .ifc \kind,g
        j .Lquiet           /* return at once to run the command */
    .else
        j .Lidle
    .endif
    .endm
    .macro search kind,this,next,pad,early,abort,fault
.Lphase_\kind\this\early:
        csrr t0,PINS
        csrr t1,PINS
        xor t5,t0,s6
        xor t6,t1,s7
        or  t5,t5,t6
        bnez t5,.Lretry_\kind\this\early
        skip 3-\early
        reply \kind
.Lretry_\kind\this\early:
        skip \pad
        or t0,t0,t1
        addi t2,t2,-1
        andi t0,t0,RST
        bnez t0,\abort
        bnez t2,.Lphase_\kind\next\early
        j \fault
    .endm
    .macro dispatch kind
        beqz s3,.Lphase_\kind\()a0
        addi t0,s3,-1
        beqz t0,.Lphase_\kind\()a1
        addi t0,t0,-1
        beqz t0,.Lphase_\kind\()a2
        j .Lphase_\kind\()a3
    .endm
.global consume_ready
consume_ready:
    .irp early,0,1,2,3
        search m,a,b,2,\early,.Labort,.Lphase_fault
        search m,b,a,0,\early,.Labort,.Lphase_fault
    .endr

.Lphase_fault:
    csrwi OE,0
    ori a0,a0,4                 /* rose */
    j .Lrestart
.Labort:
    csrwi OE,0
    j .Lreset

    /* A memory read whose samples failed the F checks. Keep the evidence. */
.Lreject:
    csrwi OE,0
    ori a0,a0,64
    lw  t5,E_REJECTS(s0)
    addi t0,t5,1
    sw  t0,E_REJECTS(s0)
    li  t0,3
    bgeu t5,t0,.Lquiet_bus
    slli t0,t5,3
    slli t5,t5,2
    add t0,t0,t5
    add t0,t0,s0            /* 12 bytes per record */
    .set k,E_REJECT
    .irp r,t1,t2,t3,t4,t6,s4,s5,s8,s9,a6
        sb \r,k(t0)
        .set k,k+1
    .endr
    srli t1,s10,4
    sh t1,k(t0)
    j .Lquiet_bus

    /* The command is not a memory read. An I/O cycle has four port nibbles.
     * Answer 0x00EC to 0x00EF, log anything else, and never drive for it.
     * The copies differ only in when the first sample falls.
     */
    .macro io_new late
        csrr t2,PINS            /* 12: A15..A12 */
    .if \late
        mv   t1,t3
    .else
        nop
    .endif
        csrwi OUT,5
        andi s8,t2,0xf0
        csrr t3,PINS            /* 16 */
        or   t0,t2,t3
        srli t0,t0,4
        andi s9,t3,0xf0
        slli s8,s8,4
        csrr t4,PINS            /* 21 */
        srli a6,t4,4
        xori t5,a6,14
        or   t0,t0,t5
        csrr t6,PINS            /* 25: A3..A0 */
        srli t5,t6,6
        xori t5,t5,3
        or   t0,t0,t5           /* 0 if the port is 0x00EC to 0x00EF */
        or   s8,s8,s9
        csrr s4,PINS            /* 30: TAR, or D3..D0 */
        srli s9,t1,4            /* command */
        or   t5,t0,s9
        beqz t5,.Lio_read       /* grant at 36 */
        or   s8,s8,a6           /* A15..A4 */
        csrr s5,PINS            /* 35: D7..D4 */
        bnez t0,.Llog
        addi t5,t5,-2
        bnez t5,.Llog
        skip 5
        csrwi OE,15             /* 44 */
        j .Lio_write
    .endm
.global consume_discard
consume_discard:
.Ldiscard:
    io_new 0
.Ldiscard_first:
    io_new 1
.Ldiscard_old:
    csrr t3,PINS                /* 14: A11..A8. A15..A12 has gone. */
    li   t2,0
    srli t0,t3,4
    csrwi OUT,5
    csrr t4,PINS                /* 18 */
    srli a6,t4,4
    xori t5,a6,14
    or   t0,t0,t5
    andi s8,t3,0xf0
    csrr t6,PINS                /* 23 */
    srli t5,t6,6
    xori t5,t5,3
    or   t0,t0,t5
    csrr s4,PINS                /* 27 */
    srli s9,t1,4
    or   t5,t0,s9
    beqz t5,.Lio_read           /* grant at 33 */
    or   s8,s8,a6
    csrr s5,PINS                /* 32 */
    bnez t0,.Llog
    addi t5,t5,-2
    bnez t5,.Llog
    skip 6
    csrwi OE,15                 /* 42 */
    j .Lio_write

    /* Not a bank or command port. Try the serial ports. A read gets its first WAIT
     * one to two LCLKs late here. LPC allows three, and a 1.4 waits for 14.
     */
.Llog:
    bne  s8,ra,.Lnot_uart       /* 39. ra is 0x3F. */
    andi t5,t6,0x80             /* 0x3F8 to 0x3FF */
    beqz t5,.Lunclaimed
    bnez s9,.Luart_grant
    csrwi OE,15                 /* 43 */
    j .Luart_read
.Lnot_uart:
    addi t5,s8,-2               /* 42 */
    bnez t5,.Lunclaimed
    sltiu t5,t6,0xe0            /* 0x2E and 0x2F */
    bnez t5,.Lunclaimed
    bnez s9,.Lsuper_grant
    csrwi OE,15                 /* 47 */
    j .Lsuper_read

    /* Unclaimed. Stay quiet until any write data has passed. */
.Lunclaimed:
    lw   t5,E_EVENTS(s0)
    addi t0,t5,1
    sw   t0,E_EVENTS(s0)
    li   t0,14
    bgeu t5,t0,.Llogged
    slli t5,t5,3
    add  t5,t5,s0
    .irp r,t1,t2,t3,t4,t6,s4,s5
        srli \r,\r,4
    .endr
    slli t2,t2,4
    or   t2,t2,t3
    slli t4,t4,4
    or   t4,t4,t6
    slli s5,s5,4
    or   s4,s4,s5
    sb   t1,E_EVENT(t5)
    sb   s4,E_EVENT+1(t5)
    sb   t4,E_EVENT+2(t5)
    sb   t2,E_EVENT+3(t5)
    sw   s10,E_EVENT+4(t5)
    ori a0,a0,16
    j .Lsettle                  /* Already past slot 58, where write data ends. */
.Llogged:
    ori a0,a0,16
    li t4,1                     /* past slot 58 */
    j .Lblind

.Luart_grant:
    addi t5,s9,-2               /* 45 */
    bnez t5,.Lunclaimed
    csrwi OE,15                 /* 47 */
    j .Luart_write
.Lsuper_grant:
    addi t5,s9,-2               /* 49 */
    bnez t5,.Lunclaimed
    csrwi OE,15                 /* 51 */
    j .Lsuper_write

    /* Stay quiet for at least 14 LCLKs, which covers a whole write, then
     * require two F samples before scanning again.
     */
.Lquiet_bus:
    ori a0,a0,16
    li t4,9
.Lblind:
    csrr t0,PINS
    andi t0,t0,RST
    bnez t0,.Lreset
    addi t4,t4,-1
    bnez t4,.Lblind
.Lsettle:
    li t4,2
.Lhigh:
    csrr t0,PINS
    andi t1,t0,RST
    srli t0,t0,4
    bnez t1,.Lreset
    bne t0,a7,.Lbusy
    addi t4,t4,-1
    bnez t4,.Lhigh
    li s11,32768
    j .Lidle
.Lbusy:
    addi s11,s11,-1
    bnez s11,.Lsettle
    ori a0,a0,512               /* lime: LAD never returned to F */
    j .Lrestart
    /* A quiet period is over. While a loader starts, stay: its kernel can select a
     * bank and read at any time, and nobody answers while the C code runs. Keep
     * probing between the steps, as in .Lidle.
     */
.Lspent:
    csrr t0,PINS
    bltu t0,s1,.Lfirst
    lw   t1,C_STAY(a2)
    csrr t0,PINS
    bltu t0,s1,.Lframe
    li   s11,32768
    csrr t0,PINS
    bltu t0,s1,.Lframe
    beqz t1,.Lquiet
    csrr t0,PINS
    bltu t0,s1,.Lframe
    addi t1,t1,-1
    csrr t0,PINS
    bltu t0,s1,.Lframe
    sw   t1,C_STAY(a2)
    csrr t0,PINS
    bltu t0,s1,.Lframe
    j .Lidle
.Lquiet:
    li t0,0x40000000
    or a0,a0,t0
    j .Ldone
.Lreset:
.Lrestart:
    li t0,0x80000000
    or a0,a0,t0
.Ldone:
    csrwi OE,0
    beqz s10,1f
    sw a3,E_NEXT(s0)
1:
    csrwi OUT,5
    slli t0,s10,10
    or a0,a0,t0
    .set si,0
    .irp r,s0,s1,s2,s3,s4,s5,s6,s7,s8,s9,s10,s11
        lw \r,si(sp)
        .set si,si+4
    .endr
    lw ra,48(sp)
    addi sp,sp,64
    ret

    /* Cold code stays below here. Branches reach 4 KiB, and the assembler
     * replaces a longer one with two instructions, which shifts every sample.
     * review/replay.py checks the compiled spacing.
     */
    /* Out of sequence while WAIT is driven. One to seven offsets missing
     * suggests a lost read. Keep the first four of those, and the last 16
     * other jumps.
     */
.Ljump:
    sub  t0,t6,a3
    addi t0,t0,-1
    li   t1,7
    bltu t0,t1,.Lskip
    lw   t1,E_JUMPS(s0)
    addi t2,t1,1
    sw   t2,E_JUMPS(s0)
    andi t1,t1,15
    slli t1,t1,3
    add  t1,t1,s0
    sw   s10,E_JUMP(t1)
    sw   t6,E_JUMP+4(t1)
    j .Ljumped
.Lskip:
    lw   t1,E_SKIPS(s0)
    addi t2,t1,1
    sw   t2,E_SKIPS(s0)
    li   t2,4
    bgeu t1,t2,.Ljumped
    slli t1,t1,3
    add  t1,t1,s0
    addi t0,t0,1
    slli t0,t0,24
    or   t0,t0,t6
    sw   s10,E_SKIP(t1)
    sw   t0,E_SKIP+4(t1)
    j .Ljumped

.Lio_read:
    csrwi OE,15
    lw   t0,C_READS(a2)
    addi t0,t0,1
    sw   t0,C_READS(a2)
    li   s11,32768
    srli t6,t6,4
    andi t6,t6,3                /* 0 to 3: 0xEC to 0xEF */
    andi t0,t6,2
    bnez t0,2f
    lw   t1,C_INDEX(a2)
    beqz t6,3f                  /* 0xEC reads back the selection */
    li   t0,R_PBUF
    beq  t1,t0,1f
    andi t1,t1,63
    add  t1,t1,a2
    lbu  t1,C_REGS(t1)
    j    3f
1:  lw   t2,C_PTR(a2)           /* next page buffer byte */
    andi t0,t2,255
    add  t0,t0,a2
    lbu  t1,C_PBUF(t0)
    addi t2,t2,1
    mv   s4,t1
    jal  t0,.Lcount
    j    3f
2:  andi t6,t6,1
    add  t6,t6,a2
    lbu  t1,C_READ(t6)
3:  andi t3,t1,15
    srli t4,t1,4
    li   t2,32
    dispatch r

    /* t2 = new count, s4 = byte. Return through t0. */
.Lcount:
    sw   t2,C_PTR(a2)
    sb   t2,C_REGS+R_COUNT(a2)
    srli t2,t2,8
    sb   t2,C_REGS+R_COUNT+1(a2)
    lw   t2,C_SUM(a2)
    add  t2,t2,s4
    sw   t2,C_SUM(a2)
    sb   t2,C_REGS+R_SUM(a2)
    jr   t0

    /* The host waits here, so a new bank is in place before its next read. */
.Lio_write:
    srli s4,s4,4
    andi s5,s5,0xf0
    or   s4,s4,s5
    li   s11,400                /* return after 2 ms of quiet, for the LED */
    srli t6,t6,4
    andi t6,t6,3
    andi t0,t6,2
    beqz t0,.Lcommand
    andi t6,t6,1
    bnez t6,1f
    sb   s4,C_EE(a2)
    lw   t0,C_EE_WR(a2)
    addi t0,t0,1
    sw   t0,C_EE_WR(a2)
    j    .Lwrite_done
1:  sb   s4,C_READ+1(a2)
    lw   t0,C_EF_WR(a2)
    addi t0,t0,1
    sw   t0,C_EF_WR(a2)
    andi t0,s4,15
    slli t1,t0,3
    add  t1,t1,a2
    lw   t3,C_TABLE+4(t1)
    beqz t3,.Lwrite_done        /* empty: keep the bank that works */
    lw   t4,C_TABLE(t1)
    sw   t3,C_BASE(a2)
    sw   t4,C_MASK(a2)
    sb   t0,C_ACTIVE(a2)
    sb   t0,C_REGS+R_ACTIVE(a2)
    j    .Lwrite_done

.Lcommand:
    li   t3,R_PBUF
    bnez t6,1f
    sw   s4,C_INDEX(a2)         /* 0xEC: select a register */
    bne  s4,t3,.Lwrite_done
    lbu  t2,C_REGS+R_START(a2)
    sw   zero,C_SUM(a2)
    sw   t2,C_PTR(a2)
    sb   t2,C_REGS+R_COUNT(a2)
    sb   zero,C_REGS+R_COUNT+1(a2)
    sb   zero,C_REGS+R_SUM(a2)
    j    .Lwrite_done
1:  lw   t1,C_INDEX(a2)         /* 0xED: write it */
    bne  t1,t3,2f
    lw   t2,C_PTR(a2)
    andi t0,t2,255
    add  t0,t0,a2
    sb   s4,C_PBUF(t0)
    addi t2,t2,1
    jal  t0,.Lcount
    j    .Lwrite_done
2:  andi t1,t1,63
    add  t0,t1,a2
    sb   s4,C_REGS(t0)
    addi t0,t1,-R_LED
    li   t2,4
    bgeu t0,t2,3f
    lw   t0,C_LED(a2)
    addi t0,t0,1
    sw   t0,C_LED(a2)
    sw   zero,C_STAY(a2)        /* the loader runs */
    j    .Lwrite_done
3:  li   t0,R_GO
    beq  t1,t0,4f
    li   t0,R_RELOAD
    bne  t1,t0,.Lwrite_done
4:  li   t0,1                   /* busy until the C code clears it */
    sb   t0,C_REGS+R_GO(a2)
    sb   t0,C_REGS+R_STATUS(a2)
    li   t2,32
    dispatch g

.Lwrite_done:
    li   t2,32
    dispatch w

    /* Serial ports. These follow ModXo's uart_16550.c and LPC47M152.c register by
     * register. While no program on the PC has the port open, line status reads
     * 0xFF so that a kernel doesn't wait for ever, and the others read 0. Only the
     * way to USB is different, because the C6 has no room for TinyUSB here.
     */
    .macro if_closed to
        lui  a6,USB_PAGE
        lw   t0,USB_LINES(a6)
        andi t0,t0,2
        beqz t0,\to
    .endm

.Luart_read:
    li   s11,32768
    srli t6,t6,4
    andi t6,t6,7
    addi t0,t6,-5               /* closed: 0xFF for line status, or 0 */
    seqz t1,t0
    neg  t1,t1
    andi t1,t1,0xff
    if_closed .Lvalue
    jal  t0,.Ldrain
    add  t2,t6,a2
    lbu  t1,C_UART(t2)          /* the last value written. Modem status stays 0. */
    beqz t6,1f
    addi t0,t6,-5
    beqz t0,4f
.Lvalue:
    andi t3,t1,15
    srli t4,t1,4
    li   t2,32
    dispatch r
1:  lw   t0,USB_CONF(a6)        /* received byte */
    andi t0,t0,4
    beqz t0,.Lvalue
    lw   t1,USB_FIFO(a6)
    andi t1,t1,0xff
    j    .Lvalue
4:  lbu  t2,C_HEAD(a2)          /* line status */
    lbu  t3,C_TAIL(a2)
    lw   t4,USB_CONF(a6)
    srli t1,t4,2
    andi t1,t1,1                /* byte received */
    addi t5,t2,1
    andi t5,t5,255
    beq  t5,t3,6f               /* ring full */
    sw   zero,C_STUCK(a2)
    ori  t1,t1,0x20
    bne  t2,t3,.Lvalue
    andi t4,t4,2
    slli t4,t4,5
    or   t1,t1,t4               /* 0x40: everything has gone */
    j    .Lvalue
    /* Full. Wait for the PC as ModXo does, unless the cable has gone. TinyUSB
     * reports that by itself. Here, the frame number stops for about 40 ms.
     */
6:  lw   t0,USB_FRAME(a6)
    lw   t4,C_FRAME(a2)
    beq  t0,t4,7f
    sw   t0,C_FRAME(a2)
    sw   zero,C_STUCK(a2)
    j    .Lvalue
7:  lw   t0,C_STUCK(a2)
    li   t4,STUCK_MAX
    bgeu t0,t4,8f
    addi t0,t0,1
    sw   t0,C_STUCK(a2)
    j    .Lvalue
8:  li   t1,0xff
    j    .Lvalue

.Luart_write:
    srli s4,s4,4
    andi s5,s5,0xf0
    or   s4,s4,s5
    li   s11,400                /* return after 2 ms of quiet, to send the rest */
    srli t6,t6,4
    andi t6,t6,7
    if_closed .Lwrite_done
    beqz t6,2f
    srli t0,t6,1                /* 5 and 6 can't be written */
    addi t0,t0,-2
    bnez t0,1f
    andi t0,t6,1
    bnez t0,.Lwrite_done
1:  addi t0,t6,-6
    beqz t0,.Lwrite_done
    add  t0,t6,a2
    sb   s4,C_UART(t0)
    j    .Lwrite_done
2:
    jal  t0,.Ldrain
    lbu  t2,C_HEAD(a2)
    lbu  t3,C_TAIL(a2)
    addi t4,t2,1
    andi t4,t4,255
    beq  t4,t3,3f
    add  t2,t2,a2
    sb   s4,C_RING(t2)
    sb   t4,C_HEAD(a2)
    lw   t2,C_SENT(a2)
    addi t2,t2,1
    sw   t2,C_SENT(a2)
    jal  t0,.Ldrain
    j    .Lwrite_done
3:  lw   t2,C_LOST(a2)
    addi t2,t2,1
    sw   t2,C_LOST(a2)
    j    .Lwrite_done

    /* Pass up to 8 bytes to USB if it has taken the last ones. Return through t0. */
.Ldrain:
    lbu  t2,C_HEAD(a2)
    lbu  t3,C_TAIL(a2)
    beq  t2,t3,9f
    lw   t4,USB_CONF(a6)
    andi t4,t4,2
    beqz t4,9f
    li   t5,8
1:  add  t4,t3,a2
    lbu  t4,C_RING(t4)
    sw   t4,USB_FIFO(a6)
    addi t3,t3,1
    andi t3,t3,255
    addi t5,t5,-1
    beq  t2,t3,2f
    bnez t5,1b
2:  sb   t3,C_TAIL(a2)
    li   t4,1
    sw   t4,USB_CONF(a6)
9:  jr   t0

    /* LPC47M152: 0x55 enters configuration mode, 0xAA leaves it and empties the
     * buffers, and registers 0x26 and 0x27 hold the address of this port. ModXo
     * leaves other reads undefined. Here they are 0xFF.
     */
.Lsuper_read:
    li   s11,32768
    li   t1,0xff
    lbu  t0,C_SIO(a2)
    beqz t0,.Lvalue
    lbu  t2,C_SIO+1(a2)
    andi t0,t6,0x10
    bnez t0,1f
    mv   t1,t2
    j    .Lvalue
1:  if_closed .Lvalue
    li   t1,0x2e
    addi t0,t2,-0x26
    beqz t0,.Lvalue
    li   t1,0
    addi t0,t2,-0x27
    beqz t0,.Lvalue
    li   t1,0xff
    j    .Lvalue
.Lsuper_write:
    srli s4,s4,4
    andi s5,s5,0xf0
    or   s4,s4,s5
    li   s11,400
    andi t0,t6,0x10
    bnez t0,.Lwrite_done        /* 0x2F: the serial port is always on */
    lbu  t0,C_SIO(a2)
    bnez t0,1f
    addi t0,s4,-0x55
    bnez t0,.Lwrite_done
    li   t0,1
    sb   t0,C_SIO(a2)
    j    .Lwrite_done
1:  li   t0,0xaa
    beq  s4,t0,2f
    sb   s4,C_SIO+1(a2)
    j    .Lwrite_done
2:  sb   zero,C_SIO(a2)
    if_closed .Lwrite_done
    lbu  t2,C_HEAD(a2)
    sb   t2,C_TAIL(a2)
    li   t5,8                   /* A few received bytes, so that WAIT stays short */
3:  lw   t0,USB_CONF(a6)
    andi t0,t0,4
    beqz t0,.Lwrite_done
    lw   t0,USB_FIFO(a6)
    addi t5,t5,-1
    bnez t5,3b
    j    .Lwrite_done
    .irp early,0,1,2,3
        search r,a,b,2,\early,.Lio_abort,.Lio_fault
        search r,b,a,0,\early,.Lio_abort,.Lio_fault
        search w,a,b,2,\early,.Lio_abort,.Lio_fault
        search w,b,a,0,\early,.Lio_abort,.Lio_fault
        search g,a,b,2,\early,.Lio_abort,.Lio_fault
        search g,b,a,0,\early,.Lio_abort,.Lio_fault
    .endr
.Lio_abort:
    j .Labort
.Lio_fault:
    j .Lphase_fault
.size consume,.-consume
.option pop
