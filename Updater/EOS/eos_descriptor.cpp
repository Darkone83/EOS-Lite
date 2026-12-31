// eos_descriptor.cpp -- see eos_descriptor.h. The firmware's banks.h and
// EOS Lite Manager use the same offsets.
#include <xtl.h>
#include "eos_bank.h"
#include "eos_descriptor.h"
#include "eos_flash.h"

#define OFF_SLOT    0x08
#define OFF_COLR    0x2C
#define OFF_RGB     0x30
#define OFF_LITE    0x40
#define OFF_LITEVER 0x44
#define OFF_BOOT    0x45    // 0xEF value to start at power-on
#define OFF_BRIGHT  0x46
#define OFF_RECUSED 0x47
#define OFF_RECSIZE 0x48
#define OFF_RECRGB  0x49
#define OFF_NAME    0x50
#define OFF_AUTO    0xA0
#define OFF_HASMORE 0xA1    // set by the board
#define SLOTS_1     EOS_DESC_FIRST
#define SLOTS_2     (EOS_DESC_SLOTS - EOS_DESC_FIRST)

// Second page
#define MORE_SEQ    0x08    // set by the board, 4 bytes
#define MORE_SLOT   0x0C    // 8 x 8 bytes: state, size code, and color
#define MORE_NAME   0x4C
#define SLOT_BYTES  0x40000u

static unsigned char s_page[256];       // last table read, so unknown fields survive
static unsigned char s_more[256];       // the second page
static int s_cached = 0;                // 1 = both match the board
static int s_slots = 0;                 // 4 or 12. Decided once, because it numbers the banks.
static int s_newOk = 0;                 // 1 = a new table is fine

static int tag(const unsigned char* p, const char* s)
{
    return p[0] == (unsigned char)s[0] && p[1] == (unsigned char)s[1] &&
        p[2] == (unsigned char)s[2] && p[3] == (unsigned char)s[3];
}
static void putTag(unsigned char* p, const char* s)
{
    int i;
    for (i = 0; i < 4; ++i) p[i] = (unsigned char)s[i];
}
static unsigned int getRgb(const unsigned char* p)
{
    return ((unsigned int)p[0] << 16) | ((unsigned int)p[1] << 8) | p[2];
}
static void putRgb(unsigned char* p, unsigned int v)
{
    p[0] = (unsigned char)(v >> 16);
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)v;
}

int Desc_Slots(void) { return s_slots ? s_slots : SLOTS_1; }

int Desc_AreaOf(int slot)
{
    if (slot >= EOS_DESC_SLOTS) return EOS_EF_RECOVERY;
    return slot < SLOTS_1 ? 0x3 + slot : EOS_AREA_MORE + slot - SLOTS_1;
}

// Read both pages. Boards with an old partition table refuse the second one.
static int readPages(void)
{
    int rc;
    if (Flash_ReadPage(EOS_BANK_TABLE, 0, s_page) != EOS_FLASH_OK) return 0;
    if (s_slots == SLOTS_1) return 1;
    rc = Flash_CanMore() ? Flash_ReadPage(EOS_BANK_TABLE, 1, s_more) : EOS_FLASH_REFUSED;
    if (rc == EOS_FLASH_OK && tag(s_more, "EOSX") && s_more[4] == 1 && s_more[5] == SLOTS_2) {
        s_slots = EOS_DESC_SLOTS;
        return 1;
    }
    if (s_slots || (rc != EOS_FLASH_OK && rc != EOS_FLASH_REFUSED)) return 0;    // try again later
    s_slots = SLOTS_1;
    return 1;
}

void Desc_InitEmpty(EosLayout* lay)
{
    int i;
    lay->valid = 0;
    lay->recUsed = 0;
    lay->recSize = EOS_SZC_256K;
    lay->brightness = 32;
    lay->autoEf = 0;
    for (i = 0; i < EOS_DESC_SLOTS; ++i) {
        lay->slot[i].state = EOS_SLOT_FREE;
        lay->slot[i].sizeCode = EOS_SZC_256K;
        lay->slot[i].physBase = 0;
    }
    for (i = 0; i <= EOS_DESC_SLOTS; ++i) {
        lay->color[i] = 0xFFFFFFu;
        lay->name[i][0] = 0;
    }
}

// Recovery's name is in the first page, after bank 4.
static unsigned char* nameAt(unsigned char* first, unsigned char* second, int slot, int k)
{
    if (slot == EOS_DESC_SLOTS) slot = SLOTS_1;
    else if (slot >= SLOTS_1) return second + MORE_NAME + (slot - SLOTS_1) * 16 + k;
    return first + OFF_NAME + slot * 16 + k;
}

int Desc_Ready(void) { return s_cached; }

static int hasTable(void) { return tag(s_page, "EOSB") && tag(s_page + OFF_LITE, "LITE"); }

int Desc_Lost(void)
{
    unsigned char pg[256];
    int slot, i, any, same;
    if (!s_cached || hasTable()) return 0;
    for (slot = 0; slot <= EOS_DESC_SLOTS; ++slot) {
        if (slot >= Desc_Slots() && slot < EOS_DESC_SLOTS) continue;
        // Unreadable counts as used.
        if (Flash_ReadPage(Desc_AreaOf(slot), 0, pg) != EOS_FLASH_OK) return 1;
        any = 0; same = 1;
        for (i = 0x80; i < 0x90; ++i) { if (pg[i] != 0xFF) same = 0; if (pg[i]) any = 1; }
        if (any && !same) return 1;
    }
    return 0;
}

int Desc_CheckNew(void)
{
    if (!s_cached) return EOS_FLASH_TIMEOUT;
    if (hasTable() || s_newOk) return EOS_FLASH_OK;
    s_newOk = 1;
    return Desc_Lost() ? EOS_FLASH_NOLIST : EOS_FLASH_OK;
}

int Desc_Load(EosLayout* out)
{
    int i, k;
    const unsigned char* e;

    Desc_InitEmpty(out);
    // Only this loader changes the table while it runs, so one read is enough.
    if (!s_cached) {
        if (!readPages()) return 0;
        s_cached = 1;
    }
    if (!tag(s_page, "EOSB") || s_page[4] != 1 || s_page[5] != SLOTS_1 ||
        !tag(s_page + OFF_LITE, "LITE") || s_page[OFF_LITEVER] != 1) return 0;

    for (i = 0; i < SLOTS_1; ++i) {
        e = s_page + OFF_SLOT + i * 8;
        out->slot[i].state = (unsigned char)(e[0] & 3);
        out->slot[i].sizeCode = (unsigned char)(e[1] > 2 ? 0 : e[1]);
        out->slot[i].physBase = e[4] | ((unsigned int)e[5] << 8) | ((unsigned int)e[6] << 16);
        out->color[i] = getRgb(s_page + OFF_RGB + i * 3);
    }
    for (; i < Desc_Slots(); ++i) {
        e = s_more + MORE_SLOT + (i - SLOTS_1) * 8;
        out->slot[i].state = (unsigned char)(e[0] & 3);
        out->slot[i].sizeCode = (unsigned char)(e[1] > 2 ? 0 : e[1]);
        out->slot[i].physBase = (unsigned int)(i - SLOTS_1) * SLOT_BYTES;
        out->color[i] = getRgb(e + 2);
    }
    out->color[EOS_DESC_SLOTS] = getRgb(s_page + OFF_RECRGB);
    for (i = 0; i <= EOS_DESC_SLOTS; ++i) {
        for (k = 0; k < EOS_NAME_CHARS; ++k) out->name[i][k] = (char)*nameAt(s_page, s_more, i, k);
        out->name[i][EOS_NAME_CHARS] = 0;
    }
    out->recUsed = s_page[OFF_RECUSED] ? 1 : 0;
    out->recSize = s_page[OFF_RECSIZE] > 2 ? 0 : s_page[OFF_RECSIZE];
    out->brightness = s_page[OFF_BRIGHT];
    out->autoEf = s_page[OFF_AUTO];
    out->valid = 1;
    return 1;
}

// 1 if two pages differ in something that the board doesn't set itself.
static int differs(int page, const unsigned char* a, const unsigned char* b)
{
    int i;
    for (i = 0; i < 252; ++i) {
        if (a[i] == b[i]) continue;
        if (page ? i >= MORE_SEQ && i < MORE_SEQ + 4 : (i >= 0x4C && i <= 0x4F) || i == OFF_HASMORE) continue;
        return 1;
    }
    return 0;
}

static int writePage(int page, const unsigned char* data, unsigned char* cache)
{
    int rc = Flash_ProgramPage(EOS_BANK_TABLE, page, data);
    if (rc == EOS_FLASH_OK) rc = Flash_ReadPage(EOS_BANK_TABLE, page, cache);
    if (rc != EOS_FLASH_OK) return rc;
    return differs(page, data, cache) ? EOS_FLASH_VERIFY : EOS_FLASH_OK;
}

int Desc_Save(const EosLayout* lay)
{
    unsigned char pg[256], more[256];
    unsigned char* e;
    int i, k, rc = EOS_FLASH_OK, keep, second;
    unsigned int base;

    // If the last read failed, lay doesn't have the board's banks in it. Saving it
    // would lose them.
    if (!s_cached) return EOS_FLASH_TIMEOUT;
    rc = Desc_CheckNew();
    if (rc != EOS_FLASH_OK) return rc;
    // Keep fields that this version doesn't know about.
    keep = hasTable();
    for (i = 0; i < 256; ++i) { pg[i] = keep ? s_page[i] : 0; more[i] = s_more[i]; }
    putTag(pg, "EOSB");
    pg[4] = 1;
    pg[5] = SLOTS_1;
    for (i = 0; i < SLOTS_1; ++i) {
        e = pg + OFF_SLOT + i * 8;
        for (k = 0; k < 8; ++k) e[k] = 0;
        e[0] = lay->slot[i].state;
        if (lay->slot[i].state == EOS_SLOT_NATIVE || lay->slot[i].state == EOS_SLOT_ANCHOR) {
            base = (unsigned int)i * SLOT_BYTES;
            e[1] = lay->slot[i].sizeCode;
            e[4] = (unsigned char)base;
            e[5] = (unsigned char)(base >> 8);
            e[6] = (unsigned char)(base >> 16);
        }
        putRgb(pg + OFF_RGB + i * 3, lay->color[i]);
    }
    second = Desc_Slots() > SLOTS_1;
    for (i = SLOTS_1; second && i < EOS_DESC_SLOTS; ++i) {
        e = more + MORE_SLOT + (i - SLOTS_1) * 8;
        e[0] = lay->slot[i].state;
        e[1] = (unsigned char)(lay->slot[i].state == EOS_SLOT_ANCHOR ? lay->slot[i].sizeCode : 0);
        putRgb(e + 2, lay->color[i]);
    }
    putTag(pg + OFF_COLR, "COLR");
    putTag(pg + OFF_LITE, "LITE");
    pg[OFF_LITEVER] = 1;
    if (!keep) pg[OFF_BOOT] = 0x01;         // this loader
    pg[OFF_BRIGHT] = (unsigned char)lay->brightness;
    pg[OFF_RECUSED] = (unsigned char)(lay->recUsed ? 1 : 0);
    pg[OFF_RECSIZE] = (unsigned char)lay->recSize;
    putRgb(pg + OFF_RECRGB, lay->color[EOS_DESC_SLOTS]);
    pg[OFF_AUTO] = (unsigned char)lay->autoEf;
    for (i = 0; i <= EOS_DESC_SLOTS; ++i) {
        for (k = 0; k < EOS_NAME_CHARS && lay->name[i][k]; ++k) *nameAt(pg, more, i, k) = (unsigned char)lay->name[i][k];
        for (; k < EOS_NAME_CHARS; ++k) *nameAt(pg, more, i, k) = 0;
    }

    // The board stores the second page only if it has a first one. Each write
    // replaces the whole table safely, so write only what changed.
    second = second && differs(1, more, s_more);
    s_cached = 0;                           // read it again if a write fails
    if (!keep || differs(0, pg, s_page)) rc = writePage(0, pg, s_page);
    if (rc == EOS_FLASH_OK && second) rc = writePage(1, more, s_more);
    if (rc == EOS_FLASH_OK) s_cached = 1;
    return rc;
}

int Desc_GetPages(unsigned char* first, unsigned char* second)
{
    EosLayout lay;
    int i, ok;
    s_cached = 0;
    ok = Desc_Load(&lay);
    if (!s_cached) return 0;
    for (i = 0; i < 256; ++i) { first[i] = s_page[i]; second[i] = Desc_Slots() > SLOTS_1 ? s_more[i] : 0; }
    return ok ? 1 : 2;
}

int Desc_PutPages(const unsigned char* first, const unsigned char* second)
{
    int rc;
    s_cached = 0;
    rc = writePage(0, first, s_page);
    if (rc == EOS_FLASH_OK && second && Desc_Slots() > SLOTS_1) rc = writePage(1, second, s_more);
    if (rc == EOS_FLASH_OK) s_cached = 1;
    return rc;
}

int Desc_PowerOn(void)
{
    // Without a table, the firmware starts the loader.
    return s_cached && tag(s_page, "EOSB") ? s_page[OFF_BOOT] : 0x01;
}

int Desc_SlotsFor(int sizeCode)
{
    if (sizeCode == EOS_SZC_1MB)  return 4;
    if (sizeCode == EOS_SZC_512K) return 2;
    return 1;
}

int Desc_FreeSlots(const EosLayout* lay)
{
    int i, n = 0;
    for (i = 0; i < Desc_Slots(); ++i)
        if (lay->slot[i].state == EOS_SLOT_FREE) ++n;
    return n;
}

// ---- LED colors -------------------------------------------------------------
const unsigned int Eos_LedPalette[EOS_LED_PALETTE_N] = {
    0x000000,
    0xFF0000,
    0xFF6000,
    0xFFD000,
    0x30FF00,
    0x00FFC0,
    0x00C0FF,
    0x0040FF,
    0xA855F7,
    0xFF00E0,
    0xFF3080,
    0xFEFEFE
};

const char* const Eos_LedPaletteName[EOS_LED_PALETTE_N] = {
    "Off","Red","Orange","Amber","Green","Teal","Cyan","Blue",
    "Purple","Magenta","Pink","White"
};

int Desc_ColorSlot(int idx)
{
    if (idx < 1 || idx >= Bank_Count()) return -1;
    return idx <= Desc_Slots() ? idx - 1 : EOS_DESC_SLOTS;
}

unsigned int Desc_GetColor(int idx)
{
    EosLayout lay;
    int slot = Desc_ColorSlot(idx);
    if (slot < 0) return 0xFFFFFFu;
    Desc_Load(&lay);
    return lay.color[slot];
}

int Desc_SetColor(int idx, unsigned int rgb)
{
    EosLayout lay;
    int slot = Desc_ColorSlot(idx);
    if (slot < 0) return EOS_FLASH_REFUSED;
    // Without a table, idx can mean another bank.
    if (!s_cached) { Desc_Load(&lay); return EOS_FLASH_TIMEOUT; }
    Desc_Load(&lay);
    lay.color[slot] = rgb & 0xFFFFFFu;
    return Desc_Save(&lay);
}

int Desc_GetBrightness(void)
{
    EosLayout lay;
    Desc_Load(&lay);
    return lay.brightness;
}

int Desc_SetBrightness(int level)
{
    EosLayout lay;
    if (level < 0) level = 0;
    if (level > 255) level = 255;
    Desc_Load(&lay);
    if (lay.brightness == level && lay.valid) return EOS_FLASH_OK;
    lay.brightness = level;
    return Desc_Save(&lay);
}
