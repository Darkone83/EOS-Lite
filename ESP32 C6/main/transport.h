#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "reads.h"

// Read only the retained prefix of the reported count before the next exchange.
const completed_t *completion_records(void);
unsigned transport_start(void);  // 0 on success, 3 or 5 on setup failure
bool transport_reset_asserted(void);
uint32_t exchange(void);
void transport_hold_d0(bool hold);
bool transport_stock(void);   // the onboard BIOS runs until the next power-down
bool transport_console_on(void);
