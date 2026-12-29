// eos_port.h -- x86 port I/O for the EOS Lite registers (0xEC to 0xEF).
// The MCPX does not claim these ports, so it forwards them to the LPC bus.
#pragma once

#ifdef EOS_HOST_TEST
extern "C" void io_out8(unsigned short port, unsigned char val);
extern "C" unsigned char io_in8(unsigned short port);
extern "C" void io_wait_us(int us);
#else
static __inline void io_out8(unsigned short port, unsigned char val)
{
    __asm
    {
        mov dx, port
        mov al, val
        out dx, al
    }
}

static __inline unsigned char io_in8(unsigned short port)
{
    unsigned char v;
    __asm
    {
        mov dx, port
        in  al, dx
        mov v, al
    }
    return v;
}

// Wait without touching the LPC bus. 733 cycles are 1 us on a stock console, and
// less on a faster one, which is fine here.
static __inline unsigned int io_clock(void)
{
    unsigned int v;
    __asm
    {
        rdtsc
        mov v, eax
    }
    return v;
}
static __inline void io_wait_us(int us)
{
    unsigned int from = io_clock();
    while (io_clock() - from < (unsigned int)us * 733u) {}
}
#endif
