#pragma once
#include "banks.h"
#include "commands.h"
#include <stdbool.h>
#include <stdint.h>

// Recovery mode starts a separate loader image that the Xbox can't write.
// It serves IDs 1, 2, and 10 from the rescue partition instead of bank0.
enum { WHY_NONE, WHY_BUTTON, WHY_FAILED, WHY_NO_LOADER, WHY_SOFTWARE, WHY_BRIDGE };

// Points for one failed start of the loader, and the limit for recovery mode.
// A start that loaded the kernel but never sent a command counts eight. One
// that stopped sooner counts two: the reply timing can be the reason, so there
// are 12 tries, enough for every setting.
enum { FAIL_LOADED=8, FAIL_EARLY=2, FAIL_LIMIT=24 };
enum { LOADED_READS=50000 };                       // the kernel has loaded
enum { ALIVE_US=30000000, GAVE_UP_US=2000000 };

void recovery_load(const void *log,bool installed);// log: the bank_meta partition
// Inline, because the bus scan can't wait for flash.
static inline bool recovery_active(void) { return bus_ctl.reg[REG_RECOVERY]&1; }
bool recovery_pending(void);                       // starts at the next power-on
void recovery_power_on(bool loader_missing);       // choose the mode for a power-on
enum { START_SAME=0, START_CHOOSE=255 };
uint8_t recovery_reset(uint32_t served);           // a warm reset. START_ or an ID to start.
void recovery_undo_reset(void);                    // that reset was a power-off after all
void recovery_begin(bool loader,int64_t now);      // reset released. loader: ID 1 starts.
void recovery_alive(void);                         // the loader sent a command
void recovery_repaired(void);                      // a complete loader was written
bool recovery_button(void);                        // held for 5 s. False: not installed.
void recovery_idle(int64_t now,uint32_t served,int64_t quiet_us,bool console_on);
void recovery_print(void);
