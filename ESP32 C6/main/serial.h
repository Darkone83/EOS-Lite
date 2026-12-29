#pragma once
#include "banks.h"
#include <stdbool.h>

// Xbox serial port 0x3F8 over USB. stream.S answers the ports and sends most
// bytes. These run between scans.
void serial_powerup(void);          // the Xbox was turned off
void serial_poll(void);             // send what is left
static inline bool serial_pending(void)
{
    return bus_ctl.tx_head!=bus_ctl.tx_tail && (*(volatile uint32_t *)0x6000f04c&2);   // DTR
}
void serial_console(bool on);       // the Xbox is on
