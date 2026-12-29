#pragma once
#include <stdbool.h>

// Registers behind ports 0xEC (select) and 0xED (data). Numbers 0 to 18 match
// EOS. The rest belong to EOS Lite. stream.S handles the ones marked *.
enum {
    REG_OP=0, REG_BANK=1, REG_PAGE_LO=2, REG_PAGE_HI=3,
    REG_BUFFER=4,             // * next byte of the page buffer
    REG_GO=5,                 // * starts a command. Reads as STATUS.
    REG_STATUS=6,             // bit 0 busy, bit 1 done, bit 2 refused
    REG_STOCK=8,              // bit 0: boot the onboard BIOS at the next reset
    REG_RELOAD=13,            // * reads the bank table again
    REG_BLOCK=14,             // 1: an erase covers one 64 KiB block
    REG_LED_MODE=15,          // 0 off, 1 the color in 16 to 18
    REG_COUNT=0x20,           // * next page buffer position, 16 bits
    REG_SUM=0x22,             // * 8-bit sum of the bytes since REG_BUFFER was selected
    REG_START=0x23,           // * position that selecting REG_BUFFER goes to
    REG_ERROR=0x24,           // why the last command was refused, see below
    REG_CRC=0x28,             // CRC-32 of the page buffer, low byte first
    REG_CHECK=0x2c,           // 1: check REG_CRC before a page or a commit is used
    REG_ID=0x30,              // 'E', 'L', protocol, version (3 bytes)
    REG_ACTIVE=0x37,          // * bank ID that serves reads
    REG_TRANSFER=0x38,        // 2: OP_STAGE and later are available. 3: OP_CRC too.
                              // 4: ID_LOADER can be written, and the next two exist.
                              // 5: banks 5 to 12, and page 1 of ID_TABLE.
    REG_RESET=0x39,           // esp_reset_reason() of the board
    REG_RECOVERY=0x3a,        // recovery mode, see publish() in recovery.c
    REG_NEXT=0x3b,            // what the next reset starts, see NEXT_
    // Banks 5 to 12 share ID_MORE. REG_MORE says which one a command means: 0 for
    // bank 5 to 7 for bank 12. OP_SYNC also makes 0xEF value 0xE serve that bank.
    REG_MORE=0x3c,
    REG_MORE_SERVED=0x3d      // the one that 0xE serves
};
enum { NEXT_NORMAL=1, NEXT_RECOVERY=2 };
enum {
    OP_ERASE=0, OP_PROGRAM=1, OP_READ=2, OP_SYNC=3,
    // To write a bank: stage up to 256 KiB in SRAM, a page at a time, then commit
    // each 64 KiB block. A commit erases, writes, and compares without the host.
    OP_STAGE=4,               // page buffer to SRAM page (PAGE & 1023)
    OP_COMMIT=5,              // SRAM block to the bank, at the block that holds PAGE
    OP_LOAD=6,                // 256 KiB of the bank to SRAM, from PAGE
    OP_CRC=7,                 // REG_CRC = CRC-32 of BANK as the Xbox gets it
    OP_CRC_FLASH=8            // the same, read from flash past the cache
};
enum { ERR_NONE, ERR_ARGUMENT, ERR_CRC, ERR_ERASE, ERR_WRITE, ERR_VERIFY, ERR_READ, ERR_TABLE };
enum { STATUS_BUSY=1, STATUS_DONE=2, STATUS_REFUSED=4 };

void commands_start(void);
bool commands_pending(void);
void commands_run(void);      // the bus is not served until this returns
unsigned commands_led(void);  // 0xRRGGBB that the loader asked for
