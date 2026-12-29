#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "reads.h"
enum { START_ERROR=0x200000, LISTEN=0x000020, ACTIVITY=0x171700,
       RX_FAULT=0x200500, RX_FIFO_FAULT=0x112600, WAIT_FAULT=0x240008,
       FIFO_FAULT=0x150025, EOF_FAULT=0x000b28, REPLIED=0x101010,
       MCPX_CONFIG=0x240024, ROM_HEADER=0x002020, XCODE=0x00200a,
       BULK=0x002000 };
enum { HEADER_SEEN=1, ADDRESS_SEEN=2, DRIVE_FAILED=4, DMA_FAILED=8, RX_SEEN=16,
       WAIT_SEEN=32, MISSED_WINDOW=64, FIFO_FAILED=128, EOF_FAILED=256,
       RX_FIFO_FAILED=512, REPORT_SHIFT=10, REPORT_MASK=(1u<<REPORT_SHIFT)-1 };
// Bit 31 is private to transport. Bit 30 authorizes idle service.
// RX_SEEN: LAD 0 seen. MISSED_WINDOW: a read failed its F checks.
// RX_FIFO_FAILED: LAD never returned to F. Other RX names are unused.
#define QUIET_EXIT (UINT32_C(1)<<30)
static inline unsigned report_count(uint32_t report)
{
    return (report>>REPORT_SHIFT)&0xfffffu;
}
// Progress outranks faults. The saved trace holds the fault details.
enum { BULK_REPLIES=100000 };  // the Xbox is unpacking its kernel by now
static inline unsigned milestone(unsigned flags,unsigned tx_class,unsigned served)
{
    if(served>=BULK_REPLIES) return BULK;
    if(tx_class==XCODE_READS) return XCODE;
    if(tx_class==HEADER_READS) return ROM_HEADER;
    if(tx_class==CONFIG_READS) return MCPX_CONFIG;
    if(tx_class==LOCAL_REPLY) return REPLIED;
    if(flags&DRIVE_FAILED) return WAIT_FAULT;
    if(flags&MISSED_WINDOW) return EOF_FAULT;
    if(flags&RX_FIFO_FAILED) return RX_FIFO_FAULT;
    return (flags&RX_SEEN)?ACTIVITY:LISTEN;
}
void led_init(void);
bool indicate(unsigned rgb);
