// eos_descriptor.h -- the EOS Lite bank table.
//
// The board keeps a table with everything about the banks: slots, sizes, LED
// colors, names, and the power-on choice. EOS Lite Manager on a PC writes the same
// table, so both always agree. The first 64 bytes are the EOS descriptor, version 1.
// Banks 5 to 12 are in a second 256-byte page. The board checks a new page, adds
// its checksum, and keeps the previous copy until the new one is safely stored.
//
// Slots 0 to 3 are banks 1 to 4, and share 1 MiB. Slots 4 to 11 are banks 5 to 12,
// and share 2 MiB. A 512 KiB BIOS starts at an even slot, and a 1 MiB BIOS at slot
// 0, 4, or 8. The recovery bank is separate and holds up to 1 MiB.
#pragma once

#define EOS_DESC_SLOTS      12      // most slots that a board can have. See Desc_Slots.
#define EOS_DESC_FIRST      4       // slots in the first group and page
#define EOS_BANK_TABLE      0x0F    // flash area that holds the table
#define EOS_EF_RECOVERY     0x0D    // 0xEF value for recovery

// Slot states
#define EOS_SLOT_FREE     0
#define EOS_SLOT_NATIVE   1         // 256 KiB
#define EOS_SLOT_ANCHOR   2         // first slot of a larger BIOS
#define EOS_SLOT_SHADOW   3         // used by the anchor before it

#define EOS_SZC_256K   0
#define EOS_SZC_512K   1
#define EOS_SZC_1MB    2

#define EOS_NAME_CHARS 16

typedef struct {
    unsigned char state;
    unsigned char sizeCode;
    unsigned int  physBase;         // offset in the 1 MiB or 2 MiB that it shares
} EosSlot;

typedef struct {
    int          valid;             // 1 = read from the board
    EosSlot      slot[EOS_DESC_SLOTS];
    // Index EOS_DESC_SLOTS is recovery. 0x00RRGGBB, 0 = off, 0xFFFFFF = never set.
    unsigned int color[EOS_DESC_SLOTS + 1];
    char         name[EOS_DESC_SLOTS + 1][EOS_NAME_CHARS + 1];
    int          recUsed, recSize;
    int          brightness;        // 0 to 255
    int          autoEf;            // area to start after the countdown, 0 = none
} EosLayout;

int  Desc_Load(EosLayout* out);         // 1 = the board has a valid table
int  Desc_Save(const EosLayout* lay);   // EOS_FLASH_*
void Desc_InitEmpty(EosLayout* lay);
int  Desc_Ready(void);                  // 1 = the last read worked, table or not
// 1 = the board has no table, but its banks hold data. So the table was lost, and
// this isn't a new board.
int  Desc_Lost(void);
// Call before the first write to the banks. If the table is lost, this returns
// EOS_FLASH_NOLIST once, so that the user decides. The next call allows it.
int  Desc_CheckNew(void);
// Both pages as they are on the board, for a backup. second is 0 if the board has
// only one. The board replaces sequence numbers and checksums when it stores them.
// Desc_GetPages returns 1, 2 if the board has no table, or 0 if it can't be read.
// Desc_PutPages with second = 0 leaves banks 5 to 12 as they are.
int  Desc_GetPages(unsigned char* first, unsigned char* second);
int  Desc_PutPages(const unsigned char* first, const unsigned char* second);
int  Desc_PowerOn(void);                // area that starts when the console turns on

int  Desc_Slots(void);                  // 12, or 4 with older firmware or partitions
int  Desc_AreaOf(int slot);             // number for the Flash_ functions
int  Desc_SlotsFor(int sizeCode);       // 1, 2, or 4
int  Desc_FreeSlots(const EosLayout* lay);

// ---- bank LED ---------------------------------------------------------------
#define EOS_LED_PALETTE_N  12
extern const unsigned int Eos_LedPalette[EOS_LED_PALETTE_N];   // [0] = off
extern const char* const  Eos_LedPaletteName[EOS_LED_PALETTE_N];

// idx is a bank table index. Recovery has a color too.
int          Desc_ColorSlot(int idx);   // slot, EOS_DESC_SLOTS for recovery, or -1
unsigned int Desc_GetColor(int idx);
int          Desc_SetColor(int idx, unsigned int rgb);
int          Desc_GetBrightness(void);
int          Desc_SetBrightness(int level);
