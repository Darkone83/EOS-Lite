// rec_install.cpp -- see rec_install.h.
//
// RXDK / MSVC2003 / C89: declarations before statements, no CRT.
#include <xtl.h>
#include "rec_install.h"
#include "eos_flash.h"
#include "xboxinternals.h"      // PIC registers

unsigned char g_image[REC_IMAGE_MAX];

static int  s_owner = REC_NOBODY;
static char s_message[96] = "";
static char s_title[48] = "";
static int  s_job = 0, s_jobOk = 0;
static int  s_startSlot = -1;           // bank to start once, or -1
static int  s_loaderOk = 0;             // installed since this program started

static int textLen(const char* s) { int n = 0; while (s[n]) ++n; return n; }
static void setText(char* d, int cap, const char* s)
{
    int i = 0;
    for (; s[i] && i < cap - 1; ++i) d[i] = s[i];
    d[i] = 0;
}
static void addText(char* d, int cap, const char* s)
{
    int n = textLen(d);
    setText(d + n, cap - n, s);
}

int Rec_Claim(int who)
{
    if (s_owner != REC_NOBODY && s_owner != who) return 0;
    s_owner = who;
    return 1;
}
void Rec_Release(int who) { if (s_owner == who) s_owner = REC_NOBODY; }

// ---- image checks -------------------------------------------------------------
#define LOADER_AT   0x100000        // the loader's half of a packed image
#define KERNEL_AT   0x180000
#define KERNEL_LEN  0x40000
#define KERNEL_1_5  0x882F9FE4u     // CRC-32 of the 1.5.0 kernel, which has no version text

static int s_status = 0;            // the firmware's recovery status
static const char* s_why = "";
static char s_warning[96] = "";
const char* Rec_Warning(void) { return s_warning; }
const char* Rec_Why(void) { return s_why; }

static unsigned int le32(const unsigned char* p)
{
    return p[0] | ((unsigned int)p[1] << 8) | ((unsigned int)p[2] << 16) | ((unsigned int)p[3] << 24);
}

// The Xbox starts with the X-codes at 0x80.
static int hasCode(const unsigned char* p)
{
    int i, any = 0, blank = 1;
    for (i = 0x80; i < 0x90; ++i) { if (p[i]) any = 1; if (p[i] != 0xFF) blank = 0; }
    return any && !blank;
}

// The packed XBE. The first 512 KiB is in front of the kernel, and the rest is
// behind it.
static unsigned char packed(int at)
{
    return at < 0x80000 ? g_image[LOADER_AT + at] : g_image[0x1E0000 + at - 0x80000];
}

// eos_pack_v2.py: each block starts with its packed and unpacked size.
static int lzxWhole(int big, int small)
{
    int at = 8, total = 0, in, out;
    while (at < 8 + small && total < big) {
        in = packed(at) | (packed(at + 1) << 8);
        out = packed(at + 2) | (packed(at + 3) << 8);
        if (!in || !out || out > 0x8000) return 0;
        at += 4 + in;
        total += out;
    }
    return at == 8 + small && total == big;
}

// eos_pack.py: one LZ4 block that unpacks to an XBE. Walk through it without
// unpacking.
static int lz4Whole(int big, int small)
{
    int at = 8, end = 8 + small, out = 0, n, b, back;
    if (end > 0x80000) return 0;
    for (;;) {
        if (at >= end) return 0;
        b = packed(at++);
        n = b >> 4;
        if (n == 15) for (;;) { if (at >= end) return 0; back = packed(at++); n += back; if (back != 255) break; }
        if (n > end - at || n > big - out) return 0;
        if (!out && (n < 4 || packed(at) != 'X' || packed(at + 1) != 'B' || packed(at + 2) != 'E' || packed(at + 3) != 'H')) return 0;
        at += n;
        out += n;
        if (at == end) return out == big;
        if (at + 2 > end) return 0;
        back = packed(at) | (packed(at + 1) << 8);
        at += 2;
        n = b & 15;
        if (n == 15) for (;;) { if (at >= end) return 0; b = packed(at++); n += b; if (b != 255) break; }
        n += 4;
        if (!back || back > out || n > big - out) return 0;
        out += n;
    }
}

// 105 for 1.5, 106 for 1.6, and so on. 0 = unknown.
static int kernelVersion(void)
{
    const unsigned char* p = g_image + KERNEL_AT + KERNEL_LEN - 256;
    int i, k, major, minor;
    if (Flash_Crc(g_image + KERNEL_AT, KERNEL_LEN) == KERNEL_1_5) return 105;
    for (i = 0; i < 240; ++i) {
        if (p[i] != '_' || p[i + 1] != '_' || p[i + 2] != ' ') continue;
        major = minor = 0;
        for (k = i + 3; k < 250 && p[k] >= '0' && p[k] <= '9'; ++k) major = major * 10 + p[k] - '0';
        if (k == i + 3 || p[k] != '.') continue;
        for (++k; k < 250 && p[k] >= '0' && p[k] <= '9'; ++k) minor = minor * 10 + p[k] - '0';
        if (p[k] == '.') return major * 100 + minor;
    }
    return 0;
}

// The product tag, 16 bytes: "EOSP", 1, product, version, oldest firmware, CRC-32.
#define TAG_AT      0x1DF000

static int addVersion(char* d, int cap, int p, const unsigned char* v)
{
    int i, n, k;
    char t[4];
    for (i = 0; i < 3; ++i) {
        n = 0;
        k = v[i];
        do { t[n++] = (char)('0' + k % 10); k /= 10; } while (k);
        if (i && p < cap - 1) d[p++] = '.';
        while (n && p < cap - 1) d[p++] = t[--n];
    }
    d[p] = 0;
    return p;
}

static void warnFirmware(const unsigned char* needs)
{
    const char* f = Flash_Version();
    int i, v, order = 0, p;
    for (i = 0; i < 3; ++i) {
        for (v = 0; *f >= '0' && *f <= '9'; ++f) v = v * 10 + *f - '0';
        if (*f == '.') ++f;
        if (!order) order = v - needs[i];
    }
    if (order >= 0) return;
    setText(s_warning, sizeof(s_warning), "This loader needs firmware ");
    p = addVersion(s_warning, sizeof(s_warning), textLen(s_warning), needs);
    setText(s_warning + p, sizeof(s_warning) - p, " or later. This board has ");
    addText(s_warning, sizeof(s_warning), Flash_Version());
}

static int checkTag(int kernel)
{
    static const unsigned char for16[3] = { 0, 14, 4 };     // the 1.6 kernel often fails before this
    unsigned char tag[16];
    const unsigned char* needs = tag + 9;
    unsigned int crc;
    int i, tagged;
    for (i = 0; i < 16; ++i) tag[i] = g_image[TAG_AT + i];
    tagged = tag[0] == 'E' && tag[1] == 'O' && tag[2] == 'S' && tag[3] == 'P' && tag[4] == 1;
    if (tagged) {
        for (i = 0; i < 16; ++i) g_image[TAG_AT + i] = 0xFF;
        crc = Flash_Crc(g_image + LOADER_AT, EOS_LOADER_BYTES);
        for (i = 0; i < 16; ++i) g_image[TAG_AT + i] = tag[i];
        if (crc != le32(tag + 12)) { s_why = "This image is damaged: its checksum doesn't match"; return 0; }
        if (tag[5] == 2) { s_why = "This is the recovery image, not the loader"; return 0; }
        if (tag[5] != 1) { s_why = "This image is not EOS Lite Loader"; return 0; }
        warnFirmware(needs);
    }
    if (kernel >= 106 && !s_warning[0]) warnFirmware(for16);
    return 1;
}

static int checkLoader(void)
{
    unsigned int big = le32(g_image + LOADER_AT), small = le32(g_image + LOADER_AT + 4), crc;
    int lzx, lz4, kernel;
    // The same limits as in the firmware.
    if (big < 0x10000 || big > 0x400000 || small < 0x1000 || small > 0x98000 - 8 || small >= big) {
        s_why = "This image has no EOS Lite Loader in it";
        return REC_BAD;
    }
    lzx = lzxWhole((int)big, (int)small);
    lz4 = !lzx && lz4Whole((int)big, (int)small);
    if (!lzx && !lz4) { s_why = "The loader in this image is damaged"; return REC_BAD; }
    if (!hasCode(g_image + KERNEL_AT)) { s_why = "This image has no boot kernel"; return REC_BAD; }
    kernel = kernelVersion();
    if (kernel && lz4 && kernel >= 106) { s_why = "Can't start: this kernel needs eos_pack_v2.py"; return REC_BAD; }
    if (kernel && lzx && kernel < 106) { s_why = "Can't start: this kernel needs eos_pack.py"; return REC_BAD; }
    if (!checkTag(kernel)) return REC_BAD;
    // Recovery without a tag looks the same. It would work, but it isn't the loader.
    if ((s_status & 1) && Flash_BankCrc(0x2, 0, &crc) == EOS_FLASH_OK &&
        crc == Flash_Crc(g_image + LOADER_AT, 0x80000)) {
        s_why = "This is the recovery image, not the loader";
        return REC_BAD;
    }
    return REC_LOADER;
}

int Rec_Check(int* len)
{
    int i, half, n = *len;
    s_warning[0] = 0;
    if (n == REC_IMAGE_MAX) return checkLoader();
    if (n != 0x40000 && n != 0x80000 && n != 0x100000) {
        s_why = "Wrong size: a BIOS is 256 KB, 512 KB, or 1 MB";
        return REC_BAD;
    }
    while (n > 0x40000) {               // store repeated data once
        half = n / 2;
        for (i = 0; i < half && g_image[i] == g_image[half + i]; ++i) {}
        if (i < half) break;
        n = half;
    }
    if (!hasCode(g_image)) { s_why = "Not a BIOS: there is no startup code in it"; return REC_BAD; }
    *len = n;
    return REC_BIOS;
}

// ---- bank table -----------------------------------------------------------------
// The board's table has two 256-byte pages. The second is for banks 5 to 12, and
// comes after the first in memory here. The offsets match the firmware's banks.h,
// the loader, and EOS Lite Manager.
#define TABLE       0x0F
#define T_SLOT      0x08        // 4 x 8 bytes: state, size code, and offset
#define T_COLR      0x2C
#define T_RGB       0x30
#define T_LITE      0x40
#define T_BOOT      0x45        // 1 = loader, 3 to 6 = banks 1 to 4
#define T_BRIGHT    0x46
#define T_RECRGB    0x49
#define T_NAME      0x50
#define T_AUTO      0xA0        // bank that the loader starts after its countdown
#define T_HASMORE   0xA1        // set by the board
#define M_SEQ       0x108       // set by the board
#define M_SLOT      0x10C       // 8 x 8 bytes: state, size code, and color
#define M_NAME      0x14C
#define FIRST_SLOTS 4
#define PAGES       512
#define FREE        0
#define SINGLE      1           // 256 KiB
#define ANCHOR      2           // first slot of a larger BIOS
#define SHADOW      3
#define SLOT_BYTES  0x40000

static unsigned char s_table[PAGES];
static int s_slots = FIRST_SLOTS;
static int s_hasTable = 0;
static int s_read = 0;          // 1 = s_table matches the board, or the board has none

static void putTag(unsigned char* p, const char* s)
{
    int i;
    for (i = 0; i < 4; ++i) p[i] = (unsigned char)s[i];
}
static int hasTag(const unsigned char* p, const char* s)
{
    int i;
    for (i = 0; i < 4; ++i) if (p[i] != (unsigned char)s[i]) return 0;
    return 1;
}

static void emptyTable(void)
{
    int i;
    for (i = 0; i < 256; ++i) s_table[i] = 0;
    putTag(s_table, "EOSB");
    s_table[4] = 1;
    s_table[5] = FIRST_SLOTS;
    putTag(s_table + T_COLR, "COLR");
    for (i = 0; i < 12; ++i) s_table[T_RGB + i] = 0xFF;
    putTag(s_table + T_LITE, "LITE");
    s_table[T_LITE + 4] = 1;
    s_table[T_BOOT] = 1;
    s_table[T_BRIGHT] = 32;
    for (i = 0; i < 3; ++i) s_table[T_RECRGB + i] = 0xFF;
}

int Rec_Slots(void) { return s_slots; }

// Where a slot's data is in the two pages.
static unsigned char* slotAt(unsigned char* t, int slot)
{
    return slot < FIRST_SLOTS ? t + T_SLOT + slot * 8 : t + M_SLOT + (slot - FIRST_SLOTS) * 8;
}
static unsigned char* rgbAt(unsigned char* t, int slot)
{
    return slot < FIRST_SLOTS ? t + T_RGB + slot * 3 : slotAt(t, slot) + 2;
}
static unsigned char* nameAt(unsigned char* t, int slot)
{
    return slot < FIRST_SLOTS ? t + T_NAME + slot * 16 : t + M_NAME + (slot - FIRST_SLOTS) * 16;
}
// The number of a bank in the table's choices, and for the flash commands.
static int areaOf(int slot) { return slot < FIRST_SLOTS ? 3 + slot : EOS_AREA_MORE + slot - FIRST_SLOTS; }

int Rec_Refresh(void)
{
    int rc;
    s_read = Flash_ReadPage(TABLE, 0, s_table) == EOS_FLASH_OK;
    if (s_read) {
        // Boards with an old partition table refuse the second page.
        rc = Flash_CanMore() ? Flash_ReadPage(TABLE, 1, s_table + 256) : EOS_FLASH_REFUSED;
        if (rc == EOS_FLASH_OK && hasTag(s_table + 256, "EOSX") && s_table[260] == 1 && s_table[261] == REC_SLOTS - FIRST_SLOTS)
            s_slots = REC_SLOTS;
        else if (s_slots == REC_SLOTS || (rc != EOS_FLASH_OK && rc != EOS_FLASH_REFUSED)) s_read = 0;
    }
    s_status = Flash_RecoveryStatus();
    if (!s_read || !hasTag(s_table, "EOSB") || s_table[4] != 1 || s_table[5] != FIRST_SLOTS ||
        !hasTag(s_table + T_LITE, "LITE")) { emptyTable(); s_hasTable = 0; }
    else s_hasTable = 1;
    return s_read;
}

// 1 if a page differs in something that the board doesn't set itself.
static int differs(int page, const unsigned char* a, const unsigned char* b)
{
    int i, at = page * 256;
    for (i = at; i < at + 252; ++i) {
        if (a[i] == b[i] || (i >= 0x4C && i <= 0x4F) || i == T_HASMORE || (i >= M_SEQ && i < M_SEQ + 4)) continue;
        return 1;
    }
    return 0;
}

// The board stores the second page only after a first one. Each write replaces the
// whole table safely, so write only what changed.
static int saveTable(const unsigned char* t)
{
    int rc = EOS_FLASH_OK, second = s_slots > FIRST_SLOTS && differs(1, t, s_table);
    if (!s_hasTable || differs(0, t, s_table)) rc = Flash_ProgramPage(TABLE, 0, t);
    if (rc == EOS_FLASH_OK && second) rc = Flash_ProgramPage(TABLE, 1, t + 256);
    if (rc != EOS_FLASH_OK) { s_read = 0; return rc; }
    if (!Rec_Refresh()) return EOS_FLASH_TIMEOUT;
    return differs(0, t, s_table) || (s_slots > FIRST_SLOTS && differs(1, t, s_table)) ? EOS_FLASH_VERIFY : EOS_FLASH_OK;
}

static int spanOf(unsigned char* t, int slot)
{
    const unsigned char* e = slotAt(t, slot);
    return e[0] == ANCHOR ? 1 << (e[1] > 2 ? 2 : e[1]) : 1;
}
static int firstOf(unsigned char* t, int slot)
{
    while (slot > 0 && slotAt(t, slot)[0] == SHADOW) --slot;
    return slot;
}

void Rec_Bank(int slot, RecBank* out)
{
    int i;
    unsigned char c;
    out->used = slotAt(s_table, slot)[0] != FREE;
    out->first = firstOf(s_table, slot);
    out->bytes = out->used ? spanOf(s_table, out->first) * SLOT_BYTES : 0;
    for (i = 0; i < REC_NAME && out->used; ++i) {
        c = nameAt(s_table, out->first)[i];
        if (!c) break;
        out->name[i] = (char)(c < 32 || c > 126 ? '?' : c);
    }
    out->name[i] = 0;
    if (out->used && !i) setText(out->name, sizeof(out->name), "No name");
}

int Rec_SlotOk(int slot, int len)
{
    int span = len / SLOT_BYTES;
    return slot >= 0 && slot < s_slots && span >= 1 && slot % span == 0;
}

int Rec_Replaces(int slot, int len, char* out, int cap)
{
    RecBank b;
    int k, n = 0, last = -1;
    out[0] = 0;
    for (k = slot; k < slot + len / SLOT_BYTES && k < s_slots; ++k) {
        Rec_Bank(k, &b);
        if (!b.used || b.first == last) continue;
        last = b.first;
        if (n++) addText(out, cap, ", ");
        addText(out, cap, b.name);
    }
    return n;
}

int Rec_Reason(void) { return s_loaderOk ? 0 : (s_status >> 4) & 7; }

int Rec_LoaderBroken(void)
{
    return Rec_Reason() == EOS_WHY_FAILED || Rec_Reason() == EOS_WHY_NO_LOADER;
}

// ---- write ------------------------------------------------------------------------
const char* Rec_Message(void) { return s_message; }
const char* Rec_JobTitle(void) { return s_title; }
int Rec_Job(void) { return s_job; }
int Rec_JobWorked(void) { return s_jobOk; }

static int finish(int rc, const char* good)
{
    ++s_job;
    s_jobOk = rc == EOS_FLASH_OK;
    if (s_jobOk) setText(s_message, sizeof(s_message), good);
    else if (rc == EOS_FLASH_OLD) setText(s_message, sizeof(s_message), "Update the board firmware to r0.13.0 or later");
    else if (!Flash_Present()) setText(s_message, sizeof(s_message), "The EOS Lite board does not answer");
    else setText(s_message, sizeof(s_message),
        Flash_Explain(rc == EOS_FLASH_VERIFY ? "Data differs: " : rc == EOS_FLASH_TIMEOUT ? "Board not answering: " : "Board refused: "));
    return s_jobOk;
}

int Rec_InstallLoader(void)
{
    unsigned char next[PAGES];
    int i, rc;
    setText(s_title, sizeof(s_title), "Installing EOS Lite");
    s_startSlot = -1;
    rc = Flash_WriteLoader(g_image + LOADER_AT);
    if (rc != EOS_FLASH_OK) return finish(rc, "");
    s_loaderOk = 1;
    if (!s_read) Rec_Refresh();
    // A BIOS can be set to start at power-on. The new loader must start instead.
    if (s_read && s_table[T_BOOT] != 1) {
        for (i = 0; i < PAGES; ++i) next[i] = s_table[i];
        next[T_BOOT] = 1;
        rc = saveTable(next);
    }
    return finish(rc, "EOS Lite is installed");
}

static unsigned char s_unlisted[PAGES];
static int unlist(void) { return saveTable(s_unlisted); }

int Rec_InstallBios(int slot, int len, const char* name, int powerOn)
{
    static const unsigned char color[4][3] = { { 0, 0x40, 0xFF }, { 0x30, 0xFF, 0 }, { 0xFF, 0xD0, 0 }, { 0xFF, 0, 0xE0 } };
    unsigned char next[PAGES];
    unsigned char* e;
    int i, j, k, at, rc, changed = 0, span = len / SLOT_BYTES, boot, autoEf, ef = areaOf(slot), keep = 0, n = slot + 1;

    setText(s_title, sizeof(s_title), "Installing a BIOS in bank ");
    i = textLen(s_title);
    if (n > 9) s_title[i++] = (char)('0' + n / 10);
    s_title[i++] = (char)('0' + n % 10);
    s_title[i] = 0;
    s_startSlot = -1;
    if (!Rec_SlotOk(slot, len)) return finish(EOS_FLASH_REFUSED, "");
    // Without the current table, a new one would lose the other banks.
    if (!s_read && !Rec_Refresh()) return finish(EOS_FLASH_TIMEOUT, "");
    for (i = 0; i < PAGES; ++i) next[i] = s_table[i];
    boot = next[T_BOOT];
    autoEf = next[T_AUTO];
    for (k = slot; k < slot + span; ++k) {
        at = firstOf(next, k);
        if (slotAt(next, at)[0] == FREE) continue;
        changed = 1;
        if (at == slot) keep = 1;
        for (i = spanOf(next, at) - 1; i >= 0; --i) {
            e = slotAt(next, at + i);
            e[0] = e[1] = 0;            // the color of banks 5 to 12 comes next
            if (at < FIRST_SLOTS) for (j = 2; j < 8; ++j) e[j] = 0;
            if (next[T_AUTO] == areaOf(at + i)) next[T_AUTO] = 0;
            if (next[T_BOOT] == areaOf(at + i)) next[T_BOOT] = 1;
        }
        for (i = 0; i < 16; ++i) nameAt(next, at)[i] = 0;
        if (at != slot) for (i = 0; i < 3; ++i) rgbAt(next, at)[i] = 0xFF;
    }
    // A half-written bank must never be in the table.
    for (i = 0; i < PAGES; ++i) s_unlisted[i] = next[i];
    rc = Flash_WriteImage(ef, g_image, len, changed ? unlist : 0);
    if (rc != EOS_FLASH_OK) return finish(rc, "");

    e = slotAt(next, slot);
    e[0] = (unsigned char)(span > 1 ? ANCHOR : SINGLE);
    e[1] = (unsigned char)(span >> 1);              // 1, 2, 4 become 0, 1, 2
    if (slot < FIRST_SLOTS) e[6] = (unsigned char)(slot * SLOT_BYTES >> 16);
    for (k = 1; k < span; ++k) e[k * 8] = SHADOW;
    for (i = 0; i < 16; ++i) nameAt(next, slot)[i] = 0;
    for (i = 0; i < REC_NAME && name[i]; ++i) nameAt(next, slot)[i] = (unsigned char)name[i];
    e = rgbAt(next, slot);
    if (e[0] == 0xFF && e[1] == 0xFF && e[2] == 0xFF) for (i = 0; i < 3; ++i) e[i] = color[slot & 3][i];
    // The new BIOS in the same place keeps its roles.
    if (keep && autoEf == ef) next[T_AUTO] = (unsigned char)ef;
    if (powerOn || (keep && boot == ef)) next[T_BOOT] = (unsigned char)ef;
    rc = saveTable(next);
    if (rc == EOS_FLASH_OK && next[T_BOOT] != ef) s_startSlot = slot;
    return finish(rc, powerOn ? "The BIOS is installed and starts at power-on" : "The BIOS is installed");
}

// ---- restart ------------------------------------------------------------------------
#ifdef EOS_HOST_TEST
extern "C" void host_reset(void);
static void resetConsole(void) { host_reset(); }
#else
// The same warm reset as in the loader: allow the boot animation, release the
// front LED, and reset through the PIC.
static void resetConsole(void)
{
    DWORD scratch = 0;
    if (HalReadSMBusByte(SMBDEV_PIC16L, PIC16L_CMD_SCRATCH_REGISTER, &scratch) == 0)
        HalWriteSMBusByte(SMBDEV_PIC16L, PIC16L_CMD_SCRATCH_REGISTER,
            scratch & ~((DWORD)SCRATCH_REGISTER_BITVALUE_NO_ANIMATION));
    HalWriteSMBusByte(SMBDEV_PIC16L, PIC16L_CMD_LED_MODE, 0x00);
    HalWriteSMBusByte(SMBDEV_PIC16L, PIC16L_CMD_POWER, POWER_SUBCMD_RESET);
    for (;;) {}
}
#endif

void Rec_Restart(void)
{
    unsigned int flash, served;
    int ef = areaOf(s_startSlot);
    if (s_startSlot >= 0) {
        // This BIOS doesn't start at power-on, so start it once. Compare what the
        // board is about to serve with what is in flash.
        if (Flash_Prepare(ef) != EOS_FLASH_OK || Flash_BankCrc(ef, 0, &flash) != EOS_FLASH_OK ||
            Flash_BankCrc(ef, 1, &served) != EOS_FLASH_OK || flash != served || !Flash_Select(ef)) {
            Flash_Select(1);
            finish(EOS_FLASH_TIMEOUT, "");
            return;
        }
    }
    else Flash_NextNormal();            // older firmware has no recovery mode to leave
    resetConsole();
}
