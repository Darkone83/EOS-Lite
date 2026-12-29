// upd_image.cpp -- see upd_image.h. The checks are the same as in EOS Lite
// Recovery and EOS Lite Manager. The tag is described in Tools/eos_tag.py.
//
// RXDK / MSVC2003 / C89: declarations before statements, no CRT.
#include <xtl.h>
#include "upd_image.h"
#include "eos_flash.h"

#define KERNEL_AT   0x180000
#define KERNEL_LEN  0x40000
#define KERNEL_1_5  0x882F9FE4u     // CRC-32 of the 1.5.0 kernel, which has no version text
#define TAG_AT      0x1DF000
#define TAG_LEN     16

unsigned char g_image[UPD_IMAGE_MAX];

static const char* s_why = "";
const char* Upd_Why(void) { return s_why; }

// ---- versions -------------------------------------------------------------------
int Ver_Compare(const UpdVersion* a, const UpdVersion* b)
{
    if (a->major != b->major) return a->major - b->major;
    if (a->minor != b->minor) return a->minor - b->minor;
    return a->patch - b->patch;
}

void Ver_Text(const UpdVersion* v, char* out)
{
    int part[3], i, p = 0;
    part[0] = v->major; part[1] = v->minor; part[2] = v->patch;
    for (i = 0; i < 3; ++i) {
        if (i) out[p++] = '.';
        if (part[i] >= 100) out[p++] = (char)('0' + part[i] / 100);
        if (part[i] >= 10) out[p++] = (char)('0' + part[i] / 10 % 10);
        out[p++] = (char)('0' + part[i] % 10);
    }
    out[p] = 0;
}

int Ver_Read(const char* t, UpdVersion* out)
{
    int part[3], i, p = 0, from;
    for (i = 0; i < 3; ++i) {
        part[i] = 0;
        for (from = p; t[p] >= '0' && t[p] <= '9' && p - from < 3; ++p) part[i] = part[i] * 10 + t[p] - '0';
        if (p == from || part[i] > 255 || (i < 2 && t[p++] != '.')) return 0;
    }
    if (t[p] >= '0' && t[p] <= '9') return 0;
    out->major = part[0]; out->minor = part[1]; out->patch = part[2];
    return 1;
}

static int isSpace(char c) { return c == ' ' || c == '\t'; }

// Value of "key = value" if the line starts with key.
static const char* valueOf(const char* line, const char* key)
{
    char c;
    while (isSpace(*line)) ++line;
    for (; *key; ++key, ++line) {
        c = *line;
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        if (c != *key) return 0;
    }
    while (isSpace(*line)) ++line;
    if (*line++ != '=') return 0;
    while (isSpace(*line)) ++line;
    return line;
}

int Upd_ParseVer(const char* text, int len, UpdVersion* version, unsigned int* crc)
{
    char line[64];
    const char* v;
    int i = 0, n, digits, haveVersion = 0, haveCrc = 0;
    char c;
    while (i < len) {
        for (n = 0; i < len && text[i] != '\n' && text[i] != '\r'; ++i) if (n < 63) line[n++] = text[i];
        line[n] = 0;
        ++i;
        v = valueOf(line, "version");
        if (v) haveVersion = Ver_Read(v, version);
        v = valueOf(line, "crc32");
        if (!v) continue;
        if (v[0] == '0' && (v[1] == 'x' || v[1] == 'X')) v += 2;
        *crc = 0;
        for (digits = 0; digits < 9; ++digits) {
            c = v[digits];
            if (c >= '0' && c <= '9') *crc = (*crc << 4) | (unsigned int)(c - '0');
            else if (c >= 'a' && c <= 'f') *crc = (*crc << 4) | (unsigned int)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') *crc = (*crc << 4) | (unsigned int)(c - 'A' + 10);
            else break;
        }
        haveCrc = digits > 0 && digits < 9;
    }
    return haveVersion && haveCrc;
}

// ---- packed loader ----------------------------------------------------------------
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
    return at < 0x80000 ? g_image[UPD_LOADER_AT + at] : g_image[0x1E0000 + at - 0x80000];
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

// The limits are the same as in the firmware.
static int sizesOk(const unsigned char* p)
{
    unsigned int big = le32(p), small = le32(p + 4);
    return big >= 0x10000 && big <= 0x400000 && small >= 0x1000 && small <= 0x98000 - 8 && small < big;
}

// 1 = loader, 2 = recovery, 0 = no tag.
static int readTag(const unsigned char* t, UpdVersion* version, UpdVersion* firmware)
{
    if (t[0] != 'E' || t[1] != 'O' || t[2] != 'S' || t[3] != 'P' || t[4] != 1 || t[5] < 1 || t[5] > 2) return 0;
    version->major = t[6]; version->minor = t[7]; version->patch = t[8];
    firmware->major = t[9]; firmware->minor = t[10]; firmware->patch = t[11];
    return t[5];
}

int Upd_CheckLoader(int len, UpdVersion* version)
{
    unsigned char tag[TAG_LEN];
    UpdVersion needs, has;
    unsigned int crc;
    int i, kind, lzx, lz4, kernel;
    int big = (int)le32(g_image + UPD_LOADER_AT), small = (int)le32(g_image + UPD_LOADER_AT + 4);

    if (len != UPD_IMAGE_MAX) { s_why = "A packed EOS Lite image is exactly 2 MB."; return 0; }
    if (!sizesOk(g_image + UPD_LOADER_AT)) { s_why = "This file has no EOS Lite Loader in it."; return 0; }
    lzx = lzxWhole(big, small);
    lz4 = !lzx && lz4Whole(big, small);
    if (!lzx && !lz4) { s_why = "The loader in this file is damaged."; return 0; }
    if (!hasCode(g_image + KERNEL_AT)) { s_why = "This file has no boot kernel."; return 0; }
    kernel = kernelVersion();
    if (kernel && lz4 && kernel >= 106) { s_why = "This can't start. Its kernel needs eos_pack_v2.py."; return 0; }
    if (kernel && lzx && kernel < 106) { s_why = "This can't start. Its kernel needs eos_pack.py."; return 0; }

    // Other software is packed in the same way, so go by the tag.
    kind = readTag(g_image + TAG_AT, version, &needs);
    if (!kind) { s_why = "This file has no EOS Lite tag. Pack it again with: loader <version>"; return 0; }
    for (i = 0; i < TAG_LEN; ++i) { tag[i] = g_image[TAG_AT + i]; g_image[TAG_AT + i] = 0xFF; }
    crc = Flash_Crc(g_image + UPD_LOADER_AT, EOS_LOADER_BYTES);
    for (i = 0; i < TAG_LEN; ++i) g_image[TAG_AT + i] = tag[i];
    if (crc != le32(tag + 12)) { s_why = "This file is damaged. Its checksum doesn't match."; return 0; }
    if (kind != 1) { s_why = "This is EOS Lite Recovery, not the loader."; return 0; }
    if (!Ver_Read(Flash_Version(), &has) || Ver_Compare(&has, &needs) < 0) {
        s_why = "This loader needs newer board firmware. Update it with EOS Lite Manager.";
        return 0;
    }
    return 1;
}

int Upd_Installed(UpdVersion* version)
{
    unsigned char page[256];
    UpdVersion needs;
    if (!Flash_CanWriteLoader() || Flash_ReadPage(EOS_LOADER_AREA, 0, page) != EOS_FLASH_OK || !sizesOk(page)) return UPD_NONE;
    if (Flash_ReadPage(EOS_LOADER_AREA, (TAG_AT - UPD_LOADER_AT) / 256, page) != EOS_FLASH_OK) return UPD_UNTAGGED;
    return readTag(page, version, &needs) == 1 ? UPD_TAGGED : UPD_UNTAGGED;
}
