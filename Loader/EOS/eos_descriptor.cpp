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
#define SLOT_BYTES  0x40000u

static unsigned char s_page[256];       // last table read, so unknown fields survive
static int s_cached = 0;                // 1 = s_page matches the board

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

int Desc_Load(EosLayout* out)
{
    int i, k;
    const unsigned char* e;

    Desc_InitEmpty(out);
    // Only this loader changes the table while it runs, so one read is enough.
    if (!s_cached) {
        if (Flash_ReadPage(EOS_BANK_TABLE, 0, s_page) != EOS_FLASH_OK) return 0;
        s_cached = 1;
    }
    if (!tag(s_page, "EOSB") || s_page[4] != 1 || s_page[5] != EOS_DESC_SLOTS ||
        !tag(s_page + OFF_LITE, "LITE") || s_page[OFF_LITEVER] != 1) return 0;

    for (i = 0; i < EOS_DESC_SLOTS; ++i) {
        e = s_page + OFF_SLOT + i * 8;
        out->slot[i].state = (unsigned char)(e[0] & 3);
        out->slot[i].sizeCode = (unsigned char)(e[1] > 2 ? 0 : e[1]);
        out->slot[i].physBase = e[4] | ((unsigned int)e[5] << 8) | ((unsigned int)e[6] << 16);
        out->color[i] = getRgb(s_page + OFF_RGB + i * 3);
    }
    out->color[EOS_DESC_SLOTS] = getRgb(s_page + OFF_RECRGB);
    for (i = 0; i <= EOS_DESC_SLOTS; ++i) {
        for (k = 0; k < EOS_NAME_CHARS; ++k) out->name[i][k] = (char)s_page[OFF_NAME + i * 16 + k];
        out->name[i][EOS_NAME_CHARS] = 0;
    }
    out->recUsed = s_page[OFF_RECUSED] ? 1 : 0;
    out->recSize = s_page[OFF_RECSIZE] > 2 ? 0 : s_page[OFF_RECSIZE];
    out->brightness = s_page[OFF_BRIGHT];
    out->autoEf = s_page[OFF_AUTO];
    out->valid = 1;
    return 1;
}

int Desc_Save(const EosLayout* lay)
{
    unsigned char pg[256];
    unsigned char* e;
    int i, k, rc, keep;
    unsigned int base;

    // Keep fields that this version doesn't know about.
    keep = s_cached && tag(s_page, "EOSB") && tag(s_page + OFF_LITE, "LITE");
    for (i = 0; i < 256; ++i) pg[i] = keep ? s_page[i] : 0;
    putTag(pg, "EOSB");
    pg[4] = 1;
    pg[5] = EOS_DESC_SLOTS;
    for (i = 0; i < EOS_DESC_SLOTS; ++i) {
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
        for (k = 0; k < EOS_NAME_CHARS && lay->name[i][k]; ++k)
            pg[OFF_NAME + i * 16 + k] = (unsigned char)lay->name[i][k];
        for (; k < EOS_NAME_CHARS; ++k) pg[OFF_NAME + i * 16 + k] = 0;
    }

    s_cached = 0;                           // read it back next time
    rc = Flash_ProgramPage(EOS_BANK_TABLE, 0, pg);
    if (rc != EOS_FLASH_OK) return rc;
    rc = Flash_ReadPage(EOS_BANK_TABLE, 0, s_page);
    if (rc != EOS_FLASH_OK) return rc;
    // The board sets the sequence number and checksum itself.
    for (i = 0; i < 252; ++i)
        if (s_page[i] != pg[i] && (i < 0x4C || i > 0x4F)) return EOS_FLASH_VERIFY;
    s_cached = 1;
    return EOS_FLASH_OK;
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
    for (i = 0; i < EOS_DESC_SLOTS; ++i)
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
    unsigned char ef = Bank_Ef(idx);
    if (ef >= 0x3 && ef <= 0x6) return (int)(ef - 0x3);
    if (ef == EOS_EF_RECOVERY) return EOS_DESC_SLOTS;
    return -1;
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
