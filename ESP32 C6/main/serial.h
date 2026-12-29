#pragma once
#include <stdbool.h>

// Xbox serial port 0x3F8 over USB. stream.S answers the ports and sends most
// bytes. These run between scans.
void serial_powerup(void);          // the Xbox was turned off
void serial_poll(void);             // send what is left
bool serial_pending(void);
void serial_console(bool on);       // the Xbox is on
