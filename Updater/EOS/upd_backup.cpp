// upd_backup.cpp -- see upd_backup.h.
//
// RXDK / MSVC2003 / C89: declarations before statements, no CRT.
#include <xtl.h>
#include "upd_backup.h"
#include "upd_image.h"
#include "eos_bank.h"
#include "eos_config.h"
#include "eos_descriptor.h"
#include "eos_flash.h"

#define BOARD_BYTES  2048
#define B_FIRST      0x100      // bank table, 2 pages
#define B_SECOND     0x200
#define B_SETTINGS   0x300      // 1 page
#define B_HASSET     0x08       // 1 = settings are saved
#define B_SLOTS      0x09       // 4 or 12
#define B_BANK       0x20       // per slot, and recovery last: length and CRC-32, 4 bytes each
#define B_CRC        (BOARD_BYTES - 4)

static unsigned char s_board[BOARD_BYTES];
static char s_text[128] = "";
static void (*s_step)(const char* title, int permille) = 0;
static const char* s_title = "";

void Backup_OnStep(void (*cb)(const char* title, int permille)) { s_step = cb; }
const char* Backup_Text(void) { return s_text; }

static int add(char* d, int cap, int p, const char* s)
{
    while (*s && p < cap - 1) d[p++] = *s++;
    d[p] = 0;
    return p;
}
static int two(char* d, int cap, int p, int v)
{
    char t[3];
    t[0] = (char)('0' + v / 10 % 10); t[1] = (char)('0' + v % 10); t[2] = 0;
    return add(d, cap, p, t);
}
static int result(int ok, const char* text, const char* more)
{
    add(s_text, sizeof(s_text), add(s_text, sizeof(s_text), 0, text), more);
    return ok;
}
static void put32(unsigned char* p, unsigned int v)
{
    int i;
    for (i = 0; i < 4; ++i) p[i] = (unsigned char)(v >> (8 * i));
}
static unsigned int get32(const unsigned char* p)
{
    return p[0] | ((unsigned int)p[1] << 8) | ((unsigned int)p[2] << 16) | ((unsigned int)p[3] << 24);
}
static void step(int done, int total)
{
    if (s_step) s_step(s_title, (int)((unsigned int)done * 1000u / (unsigned int)total));
}
static void flashStep(int permille) { if (s_step) s_step(s_title, permille); }

// ---- files ------------------------------------------------------------------------
static int folderPath(char* out, int cap, int number)
{
    return two(out, cap, add(out, cap, 0, BKP_ROOT "\\Backup "), number);
}

// FATX refuses some characters, and a name can have 42.
static int addClean(char* d, int cap, int p, const char* s)
{
    char c[2];
    int from = p;
    c[1] = 0;
    for (; *s; ++s) {
        c[0] = *s;
        if (*s <= 32 || *s > 126 || *s == '"' || *s == '*' || *s == '+' || *s == ',' || *s == '/' || *s == ':' ||
            *s == ';' || *s == '<' || *s == '=' || *s == '>' || *s == '?' || *s == '\\' || *s == '|') c[0] = ' ';
        p = add(d, cap, p, c);
    }
    while (p > from && d[p - 1] == ' ') d[--p] = 0;
    return p;
}

// Name of a slot's file. It comes from the bank table, so a restore finds it again.
static void bankFile(char* out, int cap, int p, int slot, const unsigned char* first, const unsigned char* second)
{
    char name[17];
    const unsigned char* n = slot == EOS_DESC_SLOTS ? 0 : slot < 4 ? first + 0x50 + slot * 16 : second + 0x4C + (slot - 4) * 16;
    int i;
    if (!n) { add(out, cap, p, "Recovery bank.bin"); return; }
    for (i = 0; i < 16 && n[i]; ++i) name[i] = (char)n[i];
    name[i] = 0;
    p = add(out, cap, p, "Bank ");
    p = two(out, cap, p, slot + 1);
    if (name[0]) p = addClean(out, cap, add(out, cap, p, " "), name);
    add(out, cap, p, ".bin");
}

static int writeFile(const char* path, const unsigned char* data, int len)
{
    HANDLE h = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD wrote;
    int at, n, ok = 1;
    if (h == INVALID_HANDLE_VALUE) return 0;
    for (at = 0; at < len && ok; at += n) {
        n = len - at > 65536 ? 65536 : len - at;
        wrote = 0;
        ok = WriteFile(h, data + at, (DWORD)n, &wrote, NULL) && wrote == (DWORD)n;
    }
    if (!CloseHandle(h)) ok = 0;
    if (!ok) DeleteFileA(path);
    return ok;
}

// The file must have exactly len bytes.
static int readFile(const char* path, unsigned char* data, int len)
{
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD got = 0;
    int ok;
    if (h == INVALID_HANDLE_VALUE) return 0;
    ok = GetFileSize(h, NULL) == (DWORD)len && ReadFile(h, data, (DWORD)len, &got, NULL) && got == (DWORD)len;
    CloseHandle(h);
    return ok;
}

static int readBoardFile(int number)
{
    char path[96];
    int p = folderPath(path, sizeof(path), number);
    add(path, sizeof(path), p, "\\Board.eos");
    return readFile(path, s_board, BOARD_BYTES) && s_board[0] == 'E' && s_board[1] == 'O' && s_board[2] == 'S' &&
        s_board[3] == 'K' && s_board[4] == 1 && get32(s_board + B_CRC) == Flash_Crc(s_board, B_CRC);
}

// Read len bytes of a bank. The CRC of each page is checked on the way.
static int readArea(int area, unsigned char* to, int len)
{
    int page;
    for (page = 0; page < len / 256; ++page) {
        if (Flash_ReadPage(area, page, to + page * 256) != EOS_FLASH_OK) return 0;
        if ((page & 31) == 0) step(page, len / 256);
    }
    return 1;
}

// ---- list ---------------------------------------------------------------------------
int Backup_List(int* numbers, int cap)
{
    int i, n = 0;
    for (i = 1; i <= BKP_MAX && n < cap; ++i) if (readBoardFile(i)) numbers[n++] = i;
    return n;
}

int Backup_BankCount(int number)
{
    int i, n = 0;
    if (!readBoardFile(number)) return -1;
    for (i = 0; i <= EOS_DESC_SLOTS; ++i) if (get32(s_board + B_BANK + i * 8)) ++n;
    return n;
}

// Delete a backup's files and folder. 1 = nothing is left.
static int removeFolder(int number)
{
    char path[160];
    WIN32_FIND_DATA fd;
    HANDLE h;
    int base = folderPath(path, sizeof(path), number), more = 1;
    add(path, sizeof(path), base, "\\*");
    h = FindFirstFileA(path, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        for (; more; more = FindNextFileA(h, &fd)) {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            add(path, sizeof(path), add(path, sizeof(path), base, "\\"), fd.cFileName);
            DeleteFileA(path);
        }
        FindClose(h);
    }
    path[base] = 0;
    return RemoveDirectoryA(path);
}

int Backup_Delete(int number)
{
    char path[96];
    // Board.eos first. If something goes wrong, the rest is not a backup anymore.
    add(path, sizeof(path), folderPath(path, sizeof(path), number), "\\Board.eos");
    if (!DeleteFileA(path)) return result(0, "Can't delete this backup.", "");
    if (!removeFolder(number)) return result(0, "The backup is deleted, but some files are still there.", "");
    return result(1, "The backup is deleted.", "");
}

// ---- save -----------------------------------------------------------------------------
static int slotLength(const EosLayout* lay, int slot)
{
    if (slot == EOS_DESC_SLOTS) return lay->recUsed ? Bank_Bytes(lay->recSize) : 0;
    if (slot >= Desc_Slots()) return 0;
    if (lay->slot[slot].state != EOS_SLOT_NATIVE && lay->slot[slot].state != EOS_SLOT_ANCHOR) return 0;
    return Bank_Bytes(lay->slot[slot].sizeCode);
}

// Don't leave half a backup on the drive.
static int stopped(int number, const char* why)
{
    result(0, why, "");
    removeFolder(number);
    return 0;
}

int Backup_Create(void)
{
    char path[128];
    EosLayout lay;
    int number, base, slot, n, i;

    for (i = 0; i < BOARD_BYTES; ++i) s_board[i] = 0;
    if (!Desc_GetPages(s_board + B_FIRST, s_board + B_SECOND) || !Desc_Load(&lay))
        return result(0, "The board has no bank list to back up.", "");
    s_board[0] = 'E'; s_board[1] = 'O'; s_board[2] = 'S'; s_board[3] = 'K';
    s_board[4] = 1;
    s_board[B_SLOTS] = (unsigned char)Desc_Slots();
    s_board[B_HASSET] = (unsigned char)(Flash_ReadPage(EOS_SETTINGS_BANK, 0, s_board + B_SETTINGS) == EOS_FLASH_OK);

    CreateDirectoryA(BKP_ROOT, NULL);
    for (number = 1; number <= BKP_MAX; ++number) {
        base = folderPath(path, sizeof(path), number);
        if (CreateDirectoryA(path, NULL)) break;        // a new folder, never an old one
    }
    if (number > BKP_MAX) return result(0, "Can't create a folder on drive E.", "");
    path[base++] = '\\';

    for (slot = 0; slot <= EOS_DESC_SLOTS; ++slot) {
        n = slotLength(&lay, slot);
        if (!n) continue;
        s_title = lay.name[slot][0] ? lay.name[slot] : "BIOS";
        if (!readArea(Desc_AreaOf(slot), g_image, n)) return stopped(number, Flash_Explain("Backup stopped. "));
        bankFile(path, sizeof(path), base, slot, s_board + B_FIRST, s_board + B_SECOND);
        if (!writeFile(path, g_image, n)) return stopped(number, "Backup stopped. Drive E is full or can't be written.");
        put32(s_board + B_BANK + slot * 8, (unsigned int)n);
        put32(s_board + B_BANK + slot * 8 + 4, Flash_Crc(g_image, n));
    }
    if (Flash_CanWriteLoader()) {
        // The banks' half stays empty. Installing this file never touches banks.
        s_title = "EOS Lite Loader";
        for (i = 0; i < UPD_LOADER_AT; ++i) g_image[i] = 0xFF;
        if (!readArea(EOS_LOADER_AREA, g_image + UPD_LOADER_AT, EOS_LOADER_BYTES)) return stopped(number, Flash_Explain("Backup stopped. "));
        add(path, sizeof(path), base, "Loader.bin");
        if (!writeFile(path, g_image, UPD_IMAGE_MAX)) return stopped(number, "Backup stopped. Drive E is full or can't be written.");
    }
    put32(s_board + B_CRC, Flash_Crc(s_board, B_CRC));
    add(path, sizeof(path), base, "Board.eos");
    if (!writeFile(path, s_board, BOARD_BYTES)) return stopped(number, "Backup stopped. Drive E is full or can't be written.");
    if (!Backup_Check(number)) return 0;
    path[base - 1] = 0;
    return result(1, "Saved and checked: ", path);
}

int Backup_OneBank(int idx)
{
    char path[128];
    int p, base, n, i;
    if (idx < 1 || !Bank_Occupied(idx)) return result(0, "This bank is empty.", "");
    n = Bank_Bytes(Bank_SizeCode(idx));
    s_title = Bank_Name(idx);
    if (!readArea(Bank_Ef(idx), g_image, n)) return result(0, Flash_Explain("Backup stopped. "), "");
    CreateDirectoryA(BKP_ROOT, NULL);
    base = addClean(path, sizeof(path), add(path, sizeof(path), 0, BKP_ROOT "\\"), Bank_Name(idx));
    for (i = 1; i <= BKP_MAX; ++i) {
        p = base;
        if (i > 1) p = two(path, sizeof(path), add(path, sizeof(path), p, " "), i);
        add(path, sizeof(path), p, ".bin");
        if (GetFileAttributesA(path) == 0xFFFFFFFF) break;
    }
    if (i > BKP_MAX || !writeFile(path, g_image, n)) return result(0, "Can't write the file to drive E.", "");
    return result(1, "Saved: ", path);
}

// ---- check and restore -------------------------------------------------------------------
static int loadBank(int number, int slot)
{
    char path[128];
    int base = folderPath(path, sizeof(path), number), n = (int)get32(s_board + B_BANK + slot * 8);
    path[base++] = '\\';
    bankFile(path, sizeof(path), base, slot, s_board + B_FIRST, s_board + B_SECOND);
    if (readFile(path, g_image, n) && Flash_Crc(g_image, n) == get32(s_board + B_BANK + slot * 8 + 4)) return n;
    result(0, "Missing or damaged file: ", path + base);
    return 0;
}

int Backup_Check(int number)
{
    int slot, n;
    if (!readBoardFile(number)) return result(0, "This backup isn't complete.", "");
    s_title = "Checking the backup";
    for (slot = 0; slot <= EOS_DESC_SLOTS; ++slot) {
        step(slot, EOS_DESC_SLOTS + 1);
        n = (int)get32(s_board + B_BANK + slot * 8);
        if (!n) continue;
        if (n != 0x40000 && n != 0x80000 && n != 0x100000) return result(0, "This backup is damaged.", "");
        if (slot < EOS_DESC_SLOTS && slot >= Desc_Slots())
            return result(0, "This backup uses banks 5 to 12. Update the board firmware first.", "");
        if (!loadBank(number, slot)) return 0;
    }
    return result(1, "The backup is complete.", "");
}

int Backup_Restore(int number)
{
    EosLayout none;
    int slot, n, rc;
    // Check every file before anything changes.
    if (!Backup_Check(number)) return 0;
    // Banks that are being written must not be in the list.
    Desc_Load(&none);
    Desc_InitEmpty(&none);
    rc = Desc_Save(&none);
    Flash_OnProgress(flashStep);
    for (slot = 0; slot <= EOS_DESC_SLOTS && rc == EOS_FLASH_OK; ++slot) {
        if (!get32(s_board + B_BANK + slot * 8)) continue;
        n = loadBank(number, slot);
        s_title = slot == EOS_DESC_SLOTS ? "Restoring the recovery bank" : "Restoring the banks";
        rc = n ? Flash_WriteImage(Desc_AreaOf(slot), g_image, n, 0) : EOS_FLASH_VERIFY;
    }
    Flash_OnProgress(0);
    if (rc == EOS_FLASH_OK) rc = Desc_PutPages(s_board + B_FIRST, s_board + B_SECOND);
    if (rc == EOS_FLASH_OK && s_board[B_HASSET]) {
        rc = Flash_EraseBlock(EOS_SETTINGS_BANK, 0);
        if (rc == EOS_FLASH_OK) rc = Flash_ProgramPage(EOS_SETTINGS_BANK, 0, s_board + B_SETTINGS);
    }
    Flash_Prepare(0x1);
    Config_Load();                      // bank list and settings again
    if (rc != EOS_FLASH_OK) return result(0, "The restore did not finish. Restore the same backup again. ", Flash_Explain(""));
    return result(1, "The backup is restored.", "");
}
