// eos_bank.h -- bank list, flash and delete, and launch.
//
// The list mirrors the bank table on the board (see eos_descriptor.h):
//
//   index 0        the loader
//   index 1 to 12  banks 1 to 12, or 1 to 4 with older firmware
//   last index     recovery
//
// The low nibble of I/O port 0xEF chooses what starts at a warm reset. A power
// cycle returns to the power-on bank.
#pragma once
#include <xtl.h>

#define EOS_BANK_MAX 14
#define EOS_BANK_NAMELEN 17             // 16 characters and a zero

#define EOS_BANK_SIZE_256K 0
#define EOS_BANK_SIZE_512K 1
#define EOS_BANK_SIZE_1MB  2

void          Bank_Refresh(void);       // read the list from the board's table
int           Bank_Save(void);          // store names and the auto-boot choice
int           Bank_ListOk(void);        // 0 = the table can't be read, so the list is empty

int           Bank_Count(void);
const char*   Bank_Name(int idx);
unsigned char Bank_Ef(int idx);         // number for the Flash_ functions
int           Bank_IsRecovery(int idx);
int           Bank_EventId(int idx);    // number for XBOX-RGB
void          Bank_SetName(int idx, const char* name);

int  Bank_Occupied(int idx);            // 1 = a BIOS starts at this bank
int  Bank_SizeCode(int idx);            // EOS_BANK_SIZE_*
int  Bank_Bytes(int sizeCode);

// One numbered bank can start after a countdown. Recovery can't.
int  Bank_IsAutoBoot(int idx);
void Bank_SetAutoBoot(int idx, int enabled);
int  Bank_AutoBootIndex(void);          // -1 if none

int  Bank_IsBoot(int idx);              // the loader itself
int  Bank_IsLocked(int idx);            // only the loader
int  Bank_LaunchCount(void);
int  Bank_LaunchIndex(int n);           // -1 if none

// ---- flash and delete -------------------------------------------------------
#define EOS_BANK_OK           0
#define EOS_BANK_ERR_LOCKED  -20
#define EOS_BANK_ERR_SIZE    -21        // not 256 KiB, 512 KiB, or 1 MiB
#define EOS_BANK_ERR_BLANK   -22        // no startup code at 0x80
#define EOS_BANK_ERR_SHARED  -23        // the slot belongs to a larger BIOS
#define EOS_BANK_ERR_SPACE   -24        // not enough free slots
#define EOS_BANK_ERR_EMPTY   -25
#define EOS_BANK_ERR_COPY    -26        // the board would serve something else
#define EOS_BANK_ERR_LIST    -27        // the table can't be read, so nothing was written
#define EOS_BANK_ERR_FLASH   -4096      // Bank_Error has the details

// Write a BIOS. 256 KiB goes to bank idx. Larger ones go there if there is room,
// or wherever they fit, and a 256 KiB bank moves if that makes room. Recovery takes any size. Repeated
// data is stored once. *outIdx receives the bank that was used.
int  Bank_Flash(int idx, const unsigned char* data, int len, const char* name, int* outIdx);
int  Bank_Delete(int idx);
const char* Bank_Error(int rc);
// CRC-32 of a bank in flash. 0 if the firmware can't tell. Read once, then cached.
unsigned int Bank_Crc(int idx);

// ---- launch -----------------------------------------------------------------
void Bank_SetResting(void);             // a crash then returns to this loader
int  Bank_Launch(int idx);              // returns only if it failed
// Start the onboard BIOS: the TSOP, or the Xyclops of a 1.6. On 1.0 to 1.5, this
// needs D0 wired to the board. If D0 is grounded, the console can't use its TSOP.
// The loader returns after a power-off.
int  Bank_LaunchStock(void);            // returns only if it failed
