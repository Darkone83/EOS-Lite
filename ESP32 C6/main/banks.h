#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Shared with stream.S, which holds the same offsets as C_ values.
typedef struct { uint32_t mask; const uint8_t *base; } window_t;
typedef struct {
    window_t now;             // window that serves memory reads
    uint8_t read[2];          // values read back from 0xEE and 0xEF
    uint8_t ee;               // last write to 0xEE: bit 0 red, 1 green, 2 blue
    uint8_t active;           // Xenium ID of the window in use
    volatile uint32_t ee_writes, ef_writes, reads;
    window_t table[16];       // by Xenium ID. No base: not available.
    uint32_t index;           // command register that 0xEC selected
    uint32_t moved, sum;      // page buffer traffic since it was selected
    volatile uint32_t led_writes;
    uint8_t reg[64];          // command registers, see commands.h
    uint8_t page[256];
    uint8_t sio[2];           // Super I/O: configuration mode, index
    uint8_t uart[8], pad1;    // serial port registers
    uint8_t pad;
    volatile uint8_t tx_head, tx_tail;
    uint8_t pad2[2];
    uint32_t tx_sent, tx_lost;
    uint8_t tx[256];          // on the way to USB
    uint32_t tx_stuck, tx_frame;
    uint32_t stay;            // quiet periods to spend on the bus before consume() returns
} bus_ctl_t;
_Static_assert(offsetof(bus_ctl_t,read)==8 && offsetof(bus_ctl_t,ee)==10 &&
               offsetof(bus_ctl_t,active)==11 && offsetof(bus_ctl_t,ee_writes)==12 &&
               offsetof(bus_ctl_t,ef_writes)==16 && offsetof(bus_ctl_t,reads)==20 &&
               offsetof(bus_ctl_t,table)==24 && offsetof(bus_ctl_t,index)==152 &&
               offsetof(bus_ctl_t,reg)==168 && offsetof(bus_ctl_t,page)==232 &&
               offsetof(bus_ctl_t,sio)==488 && offsetof(bus_ctl_t,uart)==490 &&
               offsetof(bus_ctl_t,tx_head)==500 &&
               offsetof(bus_ctl_t,tx_sent)==504 && offsetof(bus_ctl_t,tx)==512 &&
               offsetof(bus_ctl_t,tx_stuck)==768 && offsetof(bus_ctl_t,tx_frame)==772 &&
               offsetof(bus_ctl_t,stay)==776,"stream.S offsets");

// Values for 0xEF. Banks 1 to 4 are 3 to 6. The boot kernel of a loader image
// uses 1, 2, and 10 to reach its own parts, so recovery has 13. Without a loader
// image, 10 also selects recovery, as on Xenium.
// ID_LOADER is only for flash commands: the last 1 MiB of a packed loader. Erase
// its first block first and write it last, so that a loader that isn't complete
// has no header and starts recovery mode.
enum { ID_BOOT=1, ID_XBE=2, ID_BANK1=3, ID_XENIUM_RECOVERY=10, ID_LOADER=11, ID_RECOVERY=13,
       ID_SETTINGS=12, ID_MORE=14, ID_TABLE=15, RECOVERY=4, BANKS=5, MORE=8 };
// The power-on choice in the table is an ID, or BOOT_MORE + 0 to 7 for banks 5 to 12.
enum { BOOT_MORE=16 };
enum { COLOR_UNSET=0xffffff };

// Bank table. The first 64 bytes are the EOS descriptor, version 1. Bank
// offsets are relative to the bank0 partition. tools/eos_lite_manager.py writes the
// same layout.
typedef struct __attribute__((packed)) {
    char magic[4];            // EOSB
    uint8_t version, slots, spare[2];
    struct __attribute__((packed)) {
        uint8_t state;        // 0 free, 1 256 KiB, 2 larger, 3 part of the bank before
        uint8_t size;         // 256 KiB << size
        uint8_t spare[2], base[3], spare2;
    } slot[4];
    uint8_t spare3[4];
    char colr[4];             // COLR
    uint8_t rgb[4][3];
    uint8_t spare4[4];
    char lite[4];             // LITE. EOS Lite additions start here.
    uint8_t lite_version;
    uint8_t boot;             // ID to start after power-on. 1 is the loader.
    uint8_t brightness;
    uint8_t recovery_used, recovery_size, recovery_rgb[3];
    uint32_t sequence;        // the higher valid copy wins
    char name[BANKS][16];
    uint8_t auto_start;       // ID that the loader starts after a countdown
    uint8_t has_more;         // 1: the second page must be valid too
    uint8_t spare5[90];
    uint32_t crc;             // CRC-32 of everything before it
} bank_table_t;
_Static_assert(offsetof(bank_table_t,colr)==0x2c && offsetof(bank_table_t,lite)==0x40 &&
               offsetof(bank_table_t,sequence)==0x4c && offsetof(bank_table_t,name)==0x50 &&
               offsetof(bank_table_t,crc)==0xfc && sizeof(bank_table_t)==256,"bank table");

// The second page, 256 bytes after the first: banks 5 to 12, 256 KiB each in the
// "more" partition. Added in r0.14.0.
typedef struct __attribute__((packed)) {
    char magic[4];            // EOSX
    uint8_t version, slots, spare[2];
    uint32_t sequence;        // the same as in the first page
    struct __attribute__((packed)) {
        uint8_t state, size;  // as in the first page
        uint8_t rgb[3], spare[3];
    } slot[MORE];
    char name[MORE][16];
    uint8_t spare2[48];
    uint32_t crc;
} bank_more_t;
_Static_assert(offsetof(bank_more_t,slot)==12 && offsetof(bank_more_t,name)==76 &&
               offsetof(bank_more_t,crc)==252 && sizeof(bank_more_t)==256,"second page");

typedef struct { const void *part; uint32_t offset, bytes; } area_t;

extern bus_ctl_t bus_ctl;
unsigned banks_start(void);        // 0, 1 no partition, 2 no BIOS
bool banks_power_on(void);         // choose normal or recovery mode, then the bank
bool banks_loader_written(void);   // true if it is complete
void banks_restart(uint8_t id);    // a warm reset starts this ID
bool banks_select_boot(void);      // go back to the power-on bank. Takes up to 10 ms.
bool banks_next(void);             // make the next filled bank the power-on bank
uint32_t banks_color(uint8_t id);  // an ID or a power-on choice. COLOR_UNSET if none.
uint8_t banks_boot(void);
uint8_t banks_brightness(void);
void banks_print(void);

// For commands.c.
void banks_refresh(void);                          // rebuild the windows from the table
uint8_t *banks_stage(void);                        // take the SRAM bank as a work area
bool banks_crc(uint8_t id,uint32_t *crc);
bool banks_prepare(uint8_t id);                    // false if the bank is empty
bool banks_area(uint8_t id,bool write,area_t *a);  // flash that an ID may reach
uint32_t banks_more_bytes(void);                   // size of the bank in REG_MORE, or 0
bool banks_table_read(unsigned number,uint8_t page[256]);
bool banks_table_write(unsigned number,const uint8_t page[256]);   // checks it first
