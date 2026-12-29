// eos_flash.cpp -- see eos_flash.h.
#include "eos_flash.h"
#include "eos_port.h"

#define PORT_INDEX   0x00EC
#define PORT_DATA    0x00ED
#define PORT_BANK    0x00EF

#define IDX_OP       0x00
#define IDX_BANK     0x01
#define IDX_PAGELO   0x02
#define IDX_PAGEHI   0x03
#define IDX_PBUF     0x04
#define IDX_GO       0x05
#define IDX_STATUS   0x06
#define IDX_STOCK    0x08       // bit 0: onboard BIOS at the next reset
#define IDX_ERASEBLK 0x0E
#define IDX_LEDMODE  0x0F
#define IDX_LEDR     0x10
#define IDX_LEDG     0x11
#define IDX_LEDB     0x12
#define IDX_COUNTLO  0x20       // page buffer bytes moved since it was selected
#define IDX_COUNTHI  0x21
#define IDX_SUM      0x22       // 8-bit sum of those bytes
#define IDX_START    0x23       // position that selecting the buffer goes to
#define IDX_ERROR    0x24
#define IDX_CRC      0x28       // CRC-32 of the page or block, 4 bytes
#define IDX_CHECK    0x2C
#define IDX_ID0      0x30       // 'E'
#define IDX_ID1      0x31       // 'L'
#define IDX_PROTO    0x32       // 1
#define IDX_VER      0x33       // major, minor, patch
#define IDX_ACTIVE   0x37       // bank that serves reads now

#define OP_ERASE     0
#define OP_PROGRAM   1
#define OP_READ      2
#define OP_SYNC      3
#define OP_STAGE     4          // page buffer to the board's SRAM
#define OP_COMMIT    5          // a 64 KiB SRAM block to flash
#define OP_LOAD      6          // 256 KiB of flash to SRAM
#define OP_CRC       7
#define OP_CRC_FLASH 8

#define IDX_TRANSFER 0x38       // 2: the last three are available. 5: banks 5 to 12
#define IDX_MORE     0x3C       // which of banks 5 to 12 area 0xE means, 0 to 7
#define ID_MORE      0x0E

#define IDX_MODE     0x3A       // recovery mode: bit 1 = its image is installed

#define ST_BUSY      0x01
#define ST_DONE      0x02
#define ST_REFUSED   0x04

// The first tries follow each other. After that, the board gets 100 us of quiet
// before each one, so the limit is about 2 seconds.
#define FAST_TRIES   16
#define TRY_LIMIT    20000
#define REG_TRIES    400
#define CHUNK        16         // a repeated transfer costs this much, not a page
#define CHUNK_TRIES  400
#define PAGE_TRIES   20

static int  s_present = -1;
static char s_version[12] = "not found";
static int  s_canStock = 0;
static int  s_canStage = 0;
static int  s_canCrc = 0;
static int  s_canMore = 0;
static int  s_canLoader = 0;
static void (*s_progress)(int permille) = 0;

static int         s_op = 0, s_area = 0, s_page = 0;    // last command
static const char* s_step = "";                         // where it stopped
static int         s_retries = 0;

static int addText(char* out, int p, const char* s)
{
    while (*s && p < 62) out[p++] = *s++;
    out[p] = 0;
    return p;
}
static int addNumber(char* out, int p, int v)
{
    char t[8];
    int n = 0;
    do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 7);
    while (n && p < 62) out[p++] = t[--n];
    out[p] = 0;
    return p;
}

const char* Flash_Explain(const char* what)
{
    static char text[64];
    static const char* const op[9] = { "erase ", "program ", "read ", "prepare ", "send ", "write ", "load ", "check ", "check " };
    int p = addText(text, 0, what);
    p = addText(text, p, op[s_op < 9 ? s_op : 0]);
    p = addNumber(text, p, s_area);
    p = addText(text, p, " page ");
    p = addNumber(text, p, s_page);
    p = addText(text, p, " (");
    p = addText(text, p, s_step);
    addText(text, p, ")");
    return text;
}

// Select a register and confirm it. A missed select would send the next data
// byte to the wrong register.
static int selectReg(unsigned char idx, long tries)
{
    long t;
    for (t = 0; t < tries; ++t) {
        if (t >= FAST_TRIES) io_wait_us(100);
        io_out8(PORT_INDEX, idx);
        if (io_in8(PORT_INDEX) == idx) return 1;
        ++s_retries;
    }
    return 0;
}

static int writeReg(unsigned char idx, unsigned char val)
{
    int t;
    for (t = 0; t < REG_TRIES; ++t) {
        if (!selectReg(idx, TRY_LIMIT)) return 0;
        io_out8(PORT_DATA, val);
        if (io_in8(PORT_DATA) == val && io_in8(PORT_INDEX) == idx) return 1;
        ++s_retries;
    }
    return 0;
}

// Read twice. A read that the board misses returns 0xFF.
static int readReg(unsigned char idx, unsigned char* val)
{
    unsigned char a, b;
    int t;
    for (t = 0; t < REG_TRIES; ++t) {
        if (!selectReg(idx, TRY_LIMIT)) return 0;
        a = io_in8(PORT_DATA);
        b = io_in8(PORT_DATA);
        if (a == b && io_in8(PORT_INDEX) == idx) { *val = a; return 1; }
        ++s_retries;
    }
    return 0;
}

int Flash_Present(void)
{
    unsigned char v[3];
    unsigned char id0 = 0, id1 = 0, proto = 0;
    int i, p = 0;
    if (s_present >= 0) return s_present;
    s_present = 0;
    // Short limit here: another device, or none, must not hold up the loader.
    if (!selectReg(IDX_ID0, 500)) return 0;
    if (!readReg(IDX_ID0, &id0) || !readReg(IDX_ID1, &id1) || !readReg(IDX_PROTO, &proto)) return 0;
    if (id0 != 'E' || id1 != 'L' || proto != 1) return 0;
    for (i = 0; i < 3; ++i) if (!readReg((unsigned char)(IDX_VER + i), &v[i])) return 0;
    for (i = 0; i < 3; ++i) {
        if (i) s_version[p++] = '.';
        if (v[i] >= 10) s_version[p++] = (char)('0' + (v[i] / 10) % 10);
        s_version[p++] = (char)('0' + v[i] % 10);
    }
    s_version[p] = 0;
    s_canStock = v[0] > 0 || v[1] >= 10;
    s_canCrc = 0;
    s_canStage = readReg(IDX_TRANSFER, &proto) && proto >= 2;
    s_canCrc = s_canStage && proto >= 3;
    s_canMore = s_canStage && proto >= 5;
    s_canLoader = s_canStage && proto >= 4;
    s_present = 1;
    return 1;
}

const char* Flash_Version(void) { Flash_Present(); return s_version; }

// Banks 5 to 12 share one value of 0xEF.
static unsigned char portValue(int bankEf)
{
    return (unsigned char)(bankEf < EOS_AREA_MORE ? bankEf & 0x0F : ID_MORE);
}

static int setTarget(int op, int bankEf, int page)
{
    s_op = op;
    s_area = bankEf;
    s_page = page;
    s_step = "setup";
    if (s_present == 0) s_present = -1;     // a miss at startup is not final
    return Flash_Present() && s_canStage && (bankEf < EOS_AREA_MORE || s_canMore) &&
        writeReg(IDX_OP, (unsigned char)op) &&
        writeReg(IDX_BANK, portValue(bankEf)) &&
        (bankEf < EOS_AREA_MORE || writeReg(IDX_MORE, (unsigned char)(bankEf - EOS_AREA_MORE))) &&
        writeReg(IDX_PAGELO, (unsigned char)(page & 0xFF)) &&
        writeReg(IDX_PAGEHI, (unsigned char)((page >> 8) & 0x1F));
}

// Start the command, stay off the bus for pauseUs at a time, and ask for the
// result. STATUS is cleared first, so a later 0 means that the board missed the
// start, and it is safe to send it again.
static int run(int pauseUs, int seconds)
{
    long t, limit = (long)seconds * 1000000L / pauseUs;
    unsigned char st, op, err = 0;
    s_step = "start";
    if (!writeReg(IDX_STATUS, 0)) return EOS_FLASH_TIMEOUT;
    if (!selectReg(IDX_GO, TRY_LIMIT)) return EOS_FLASH_TIMEOUT;
    io_out8(PORT_DATA, 1);
    s_step = "wait";
    for (t = 0; t < limit; ++t) {
        io_wait_us(pauseUs);
        io_out8(PORT_INDEX, IDX_STATUS);
        if (io_in8(PORT_INDEX) != IDX_STATUS) continue;      // busy, not answering
        st = io_in8(PORT_DATA);
        if (st == 0xFF || (st & ST_BUSY)) continue;
        if (io_in8(PORT_DATA) != st) continue;
        if (st & ST_REFUSED) {
            if (!readReg(IDX_ERROR, &err)) return EOS_FLASH_TIMEOUT;
            s_step = err == 1 ? "not allowed" : err == 2 ? "checksum" : err == 3 ? "erase failed" :
                err == 4 ? "write failed" : err == 5 ? "compare failed" : err == 6 ? "read failed" :
                err == 7 ? "bad table" : "refused";
            return err == 5 ? EOS_FLASH_VERIFY : EOS_FLASH_REFUSED;
        }
        if (st & ST_DONE) return EOS_FLASH_OK;
        // If the board restarted, the command registers are gone. Set them again. A
        // commit then fails its checksum, because the SRAM data is gone too.
        if (!readReg(IDX_OP, &op)) return EOS_FLASH_TIMEOUT;
        if (op != (unsigned char)s_op) { s_step = "command lost"; return EOS_FLASH_TIMEOUT; }
        ++s_retries;
        if (!selectReg(IDX_GO, TRY_LIMIT)) return EOS_FLASH_TIMEOUT;
        io_out8(PORT_DATA, 1);
    }
    return EOS_FLASH_TIMEOUT;
}

#define QUICK 20, 2             // pause in us, and limit in seconds
#define SLOW  5000, 20

static unsigned int crcOf(const unsigned char* p, int len)
{
    static const unsigned int t[16] = {
        0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu, 0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
        0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu, 0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu
    };
    unsigned int c = 0xFFFFFFFFu;
    int i;
    for (i = 0; i < len; ++i) {
        c ^= p[i];
        c = (c >> 4) ^ t[c & 15];
        c = (c >> 4) ^ t[c & 15];
    }
    return ~c;
}

unsigned int Flash_Crc(const unsigned char* data, int len) { return crcOf(data, len); }

static int putCrc(unsigned int v)
{
    int i;
    for (i = 0; i < 4; ++i) if (!writeReg((unsigned char)(IDX_CRC + i), (unsigned char)(v >> (8 * i)))) return 0;
    return writeReg(IDX_CHECK, 1);
}
static int getCrc(unsigned int* v)
{
    unsigned char b;
    int i;
    *v = 0;
    for (i = 0; i < 4; ++i) {
        if (!readReg((unsigned char)(IDX_CRC + i), &b)) return 0;
        *v |= (unsigned int)b << (8 * i);
    }
    return 1;
}

// The board reports its position and an 8-bit sum, so a missed byte shows up.
static int chunkMatches(int end, unsigned char sum)
{
    unsigned char lo, hi, s;
    return readReg(IDX_COUNTLO, &lo) && readReg(IDX_COUNTHI, &hi) && readReg(IDX_SUM, &s) &&
        (lo | (hi << 8)) == end && s == sum;
}

// Move the page buffer in chunks, and repeat only a chunk that went wrong.
static int moveBuffer(const unsigned char* out, unsigned char* in)
{
    int at, i, n;
    unsigned char sum;
    for (at = 0; at < 256; at += CHUNK) {
        for (n = 0; ; ++n) {
            if (n == CHUNK_TRIES) return 0;
            if (!writeReg(IDX_START, (unsigned char)at) || !selectReg(IDX_PBUF, TRY_LIMIT)) return 0;
            sum = 0;
            for (i = at; i < at + CHUNK; ++i) {
                if (out) { io_out8(PORT_DATA, out[i]); sum = (unsigned char)(sum + out[i]); }
                else     { in[i] = io_in8(PORT_DATA);  sum = (unsigned char)(sum + in[i]); }
            }
            if (chunkMatches(at + CHUNK, sum)) break;
            ++s_retries;
        }
    }
    return 1;
}

// The step of a command that is worth sending again: "checksum" or "command lost".
static int again(int rc)
{
    if (rc == EOS_FLASH_OK || s_step[0] != 'c' || s_step[3] == 'p') return 0;   // not "compare failed"
    ++s_retries;
    return 1;
}

static int noTarget(void)
{
    if (s_present != 1) return EOS_FLASH_REFUSED;
    return s_canStage ? EOS_FLASH_TIMEOUT : EOS_FLASH_OLD;
}

// Send a page, then use it. The board checks its CRC-32 before it does.
static int sendPage(int op, int area, int page, const unsigned char* data256)
{
    int n, rc = EOS_FLASH_TIMEOUT;
    for (n = 0; n < PAGE_TRIES; ++n) {
        if (!setTarget(op, area, page)) return noTarget();
        s_step = "transfer";
        if (!moveBuffer(data256, 0) || !putCrc(crcOf(data256, 256))) return EOS_FLASH_TIMEOUT;
        rc = run(QUICK);
        if (!again(rc)) return rc;
    }
    return rc;
}

int Flash_ProgramPage(int bankEf, int page, const unsigned char* data256)
{
    return sendPage(OP_PROGRAM, bankEf, page, data256);
}

int Flash_ReadPage(int bankEf, int page, unsigned char* out256)
{
    int n, rc;
    unsigned int want;
    for (n = 0; n < PAGE_TRIES; ++n) {
        if (!setTarget(OP_READ, bankEf, page)) return noTarget();
        rc = run(QUICK);
        if (again(rc)) continue;
        if (rc != EOS_FLASH_OK) return rc;
        s_step = "transfer";
        if (!moveBuffer(0, out256) || !getCrc(&want)) return EOS_FLASH_TIMEOUT;
        if (crcOf(out256, 256) == want) return EOS_FLASH_OK;
        ++s_retries;
    }
    s_step = "checksum";
    return EOS_FLASH_TIMEOUT;
}

int Flash_EraseBlock(int bankEf, int block)
{
    int rc;
    if (!setTarget(OP_ERASE, bankEf, block * 256)) return noTarget();
    if (!writeReg(IDX_ERASEBLK, 1)) return EOS_FLASH_TIMEOUT;
    rc = run(SLOW);
    writeReg(IDX_ERASEBLK, 0);
    return rc;
}

int Flash_EraseRange(int bankEf, int len)
{
    int b, rc;
    for (b = 0; b * 65536 < len; ++b) {
        rc = Flash_EraseBlock(bankEf, b);
        if (rc != EOS_FLASH_OK) return rc;
    }
    return EOS_FLASH_OK;
}

// crc 0 leaves the check out.
static int slow(int op, int bankEf, int page, unsigned int crc)
{
    int n, rc = EOS_FLASH_TIMEOUT;
    for (n = 0; n < 4; ++n) {
        if (!setTarget(op, bankEf, page)) return noTarget();
        if (!(crc ? putCrc(crc) : writeReg(IDX_CHECK, 0))) return EOS_FLASH_TIMEOUT;
        rc = run(SLOW);
        if (!again(rc)) break;
    }
    return rc;
}

int Flash_Retries(void) { return s_retries; }

void Flash_OnProgress(void (*cb)(int permille)) { s_progress = cb; }

static void progress(int done, int total)
{
    if (s_progress) s_progress((int)((unsigned int)done * 1000u / (unsigned int)total));
}

// Send count pages to the board's SRAM. SRAM holds 1024 pages.
static int stage(int bankEf, const unsigned char* data, int firstPage, int count, int donePages, int totalPages)
{
    int n, rc = EOS_FLASH_OK;
    for (n = 0; n < count && rc == EOS_FLASH_OK; ++n) {
        rc = sendPage(OP_STAGE, bankEf, firstPage + n, data + (firstPage + n) * 256);
        if ((n & 15) == 15) progress(donePages + n, totalPages);
    }
    return rc;
}

static int commitBlock(int bankEf, const unsigned char* data, int block)
{
    return slow(OP_COMMIT, bankEf, block * 256, crcOf(data + block * 65536, 65536));
}

int Flash_WriteImage(int bankEf, const unsigned char* data, int len, int (*beforeWrite)(void))
{
    int rc = EOS_FLASH_OK, page, block, pages = len / 256;
    s_retries = 0;
    for (page = 0; page < pages && rc == EOS_FLASH_OK; page += 1024) {
        rc = stage(bankEf, data, page, 1024, page, pages);
        if (rc == EOS_FLASH_OK && page == 0 && beforeWrite) rc = beforeWrite();
        for (block = page / 256; block < page / 256 + 4 && rc == EOS_FLASH_OK; ++block)
            rc = commitBlock(bankEf, data, block);
    }
    if (rc == EOS_FLASH_OK) progress(1, 1);
    return rc;
}

int Flash_CanWriteLoader(void) { return Flash_Present() && s_canLoader; }

int Flash_WriteLoader(const unsigned char* data)
{
    const int pages = EOS_LOADER_BYTES / 256, total = pages + 512;
    unsigned int crc;
    int rc = EOS_FLASH_OK, page, block;
    if (!Flash_CanWriteLoader()) return Flash_Present() ? EOS_FLASH_OLD : EOS_FLASH_REFUSED;
    s_retries = 0;
    for (page = 0; page < pages && rc == EOS_FLASH_OK; page += 1024) {
        rc = stage(EOS_LOADER_AREA, data, page, 1024, page, total);
        // The firmware looks for a loader in block 0. Without that block, a power
        // cut from here on starts recovery mode again, not half a loader.
        if (rc == EOS_FLASH_OK && page == 0) rc = Flash_EraseBlock(EOS_LOADER_AREA, 0);
        for (block = page / 256; block < page / 256 + 4 && rc == EOS_FLASH_OK; ++block)
            if (block) rc = commitBlock(EOS_LOADER_AREA, data, block);
    }
    // Block 0 goes in page by page, with page 0 last, because the firmware looks
    // there. A commit writes in one long step, so a power cut could leave the
    // start of the block without its end.
    for (page = 255; page >= 0 && rc == EOS_FLASH_OK; --page) {
        rc = Flash_ProgramPage(EOS_LOADER_AREA, page, data + page * 256);
        if ((page & 15) == 0) progress(pages + 255 - page, total);
    }
    // The block is already there, so this commit only compares it. It also tells
    // the firmware that the loader is complete, which clears the failure count.
    if (rc == EOS_FLASH_OK) rc = stage(EOS_LOADER_AREA, data, 0, 256, pages + 256, total);
    if (rc == EOS_FLASH_OK) rc = commitBlock(EOS_LOADER_AREA, data, 0);
    if (rc != EOS_FLASH_OK) return rc;
    progress(1, 1);
    rc = Flash_BankCrc(EOS_LOADER_AREA, 0, &crc);
    if (rc != EOS_FLASH_OK) return rc;
    if (crc == crcOf(data, EOS_LOADER_BYTES)) return EOS_FLASH_OK;
    s_step = "checksum of the whole loader";
    return EOS_FLASH_VERIFY;
}

int Flash_RecoveryStatus(void)
{
    unsigned char v = 0;
    if (!Flash_CanWriteLoader() || !readReg(IDX_MODE, &v)) return 0;
    return v;
}

int Flash_CopyBank(int fromEf, int toEf)
{
    int page, rc = slow(OP_LOAD, fromEf, 0, 0);
    // The data never crosses the bus, so there is no CRC to compare.
    for (page = 0; page < 1024 && rc == EOS_FLASH_OK; page += 256) rc = slow(OP_COMMIT, toEf, page, 0);
    return rc;
}

int Flash_Prepare(int bankEf)
{
    return slow(OP_SYNC, bankEf, 0, 0);
}

int Flash_CanMore(void) { return Flash_Present() && s_canMore; }

int Flash_CanCrc(void) { return Flash_Present() && s_canCrc; }

int Flash_BankCrc(int bankEf, int served, unsigned int* crc)
{
    int rc = slow(served ? OP_CRC : OP_CRC_FLASH, bankEf, 0, 0);
    if (rc != EOS_FLASH_OK) return rc;
    return getCrc(crc) ? EOS_FLASH_OK : EOS_FLASH_TIMEOUT;
}

int Flash_Select(int bankEf)
{
    int t;
    unsigned char active = 0;
    if (!Flash_Present()) { io_out8(PORT_BANK, portValue(bankEf)); return 0; }
    // A stray write must not start the onboard BIOS instead.
    if (!writeReg(IDX_STOCK, 0)) return 0;
    for (t = 0; t < 64; ++t) {
        io_out8(PORT_BANK, portValue(bankEf));
        if (readReg(IDX_ACTIVE, &active) && active == portValue(bankEf)) return 1;
    }
    return 0;
}

int Flash_CanBootStock(void) { return Flash_Present() && s_canStock; }

int Flash_RequestStock(int want)
{
    return Flash_CanBootStock() && writeReg(IDX_STOCK, (unsigned char)(want ? 1 : 0));
}

// Menus call this every frame, so it writes only changes.
void Led_Show(int mode, unsigned int rgb)
{
    static int lastMode = -1;
    static unsigned int lastRgb = 0;
    rgb &= 0xFFFFFFu;
    if (mode != EOS_LED_SOLID) rgb = 0;
    if (mode == lastMode && rgb == lastRgb) return;
    if (!Flash_Present()) return;
    lastMode = mode;
    lastRgb = rgb;
    if (mode == EOS_LED_SOLID) {
        writeReg(IDX_LEDR, (unsigned char)((rgb >> 16) & 0xFF));
        writeReg(IDX_LEDG, (unsigned char)((rgb >> 8) & 0xFF));
        writeReg(IDX_LEDB, (unsigned char)(rgb & 0xFF));
    }
    writeReg(IDX_LEDMODE, (unsigned char)(mode == EOS_LED_SOLID ? 1 : 0));
}
