// main.cpp -- EOS Lite Updater. An Xbox app that updates the EOS Lite Loader, and
// manages and backs up the BIOS banks.
//
// An update writes only the loader's own 1 MiB. BIOS banks, names, and settings
// stay as they are, so nothing has to be backed up and put back.
//
// RXDK / MSVC2003 / C89: declarations before statements, no CRT.
#include <xtl.h>
#include "eos_gfx.h"
#include "eos_font.h"
#include "eos_ui.h"
#include "eos_splash.h"
#include "eos_theme.h"
#include "eos_config.h"
#include "eos_bank.h"
#include "eos_descriptor.h"
#include "eos_flash.h"
#include "eos_file.h"
#include "eos_led.h"
#include "eos_osk.h"
#include "eos_net.h"
#include "input.h"
#include "dd_mount.h"
#include "dd_net.h"
#include "upd_image.h"
#include "upd_backup.h"

enum {
    PH_SPLASH = 0, PH_MENU, PH_UPDATE, PH_READY, PH_BANKS, PH_BROWSE, PH_CONFIRM, PH_RENAME, PH_LED,
    PH_BACKUPS, PH_RESTORE, PH_TOOLS, PH_PICKBANK, PH_STATUS, PH_RESULT
};
enum { ASK_FLASH = 0, ASK_DELETE, ASK_RESTORE, ASK_DELBACKUP, ASK_SETTINGS, ASK_NAMES };

static int  s_phase = PH_SPLASH;
static WORD s_was = 0;
static DWORD s_start = 0;
static int  s_menuSel = 0, s_updSel = 0, s_bankSel = 0, s_toolSel = 0, s_bkpSel = 0, s_pickSel = 0;
static int  s_partSel = 0, s_noBackup = 0;     // what to restore. Install without a backup.

static UpdVersion s_new;                // loader in g_image
static int        s_fromNet = 0;

static EosFileEntry s_files[EOS_FILE_MAX_ENTRIES];
static char s_dir[EOS_FILE_PATH_MAX] = "";      // "" = list of drives
static int  s_fileCount = 0, s_fileSel = 0, s_forLoader = 0;
static char s_file[EOS_FILE_PATH_MAX] = "";
static int  s_fileLen = 0;

static int  s_ask = 0, s_askBack = PH_MENU;
static int  s_backups[BKP_MAX], s_backupBanks[BKP_MAX], s_backupCount = 0, s_backupSlots = 0;

static char s_result[160] = "";
static int  s_resultOk = 0, s_resultBack = PH_MENU, s_offerRestart = 0;

static int        s_installed = UPD_NONE;       // read when a screen opens, not every frame
static UpdVersion s_have;
static int        s_haveRecovery = 0;
static const char* s_server = "Not checked. Press Y.";
static char       s_serverText[48];

// ---- text -------------------------------------------------------------------------
static int len(const char* s) { int n = 0; while (s[n]) ++n; return n; }
static int add(char* d, int cap, int p, const char* s)
{
    while (*s && p < cap - 1) d[p++] = *s++;
    d[p] = 0;
    return p;
}
static int addNum(char* d, int cap, int p, int v)
{
    char t[12], u[2];
    int n = 0;
    u[1] = 0;
    do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (n) { u[0] = t[--n]; p = add(d, cap, p, u); }
    return p;
}
static const char* fileName(const char* path)
{
    const char* last = path;
    for (; *path; ++path) if (*path == '\\') last = path + 1;
    return last;
}
static const char* sizeText(int code) { return code == EOS_BANK_SIZE_1MB ? "1 MB" : code == EOS_BANK_SIZE_512K ? "512 KB" : "256 KB"; }

// "5. Cerbios", or "Bank 5" if it is empty.
static int addBank(char* d, int cap, int p, int idx)
{
    if (Bank_Occupied(idx) && !Bank_IsBoot(idx) && !Bank_IsRecovery(idx)) p = add(d, cap, addNum(d, cap, p, idx), ". ");
    return add(d, cap, p, Bank_Name(idx));
}

static void go(int phase) { s_phase = phase; }

static void showResult(int ok, const char* text, int back)
{
    add(s_result, sizeof(s_result), 0, text);
    s_resultOk = ok;
    s_resultBack = back;
    s_offerRestart = 0;
    go(PH_RESULT);
}

// ---- progress ------------------------------------------------------------------------
static const char* s_working = "";
static const char* s_warning = "";

static void drawProgress(const char* title, int permille)
{
    static DWORD last = 0;
    DWORD now = GetTickCount();
    int w = g_scrW * 3 / 5, x = (g_scrW - w) / 2, y = g_scrH / 2 + 10;
    if (permille && permille < 1000 && now - last < 100) return;
    last = now;
    Gfx_Begin(EOS_BG);
    Ui_Backdrop();
    Ui_TitleBar(s_working);
    Ui_TextCenteredFit(0, g_scrW, y - 60, title, EOS_WHITE);
    Gfx_FillRounded(x - 2, y - 2, w + 4, 32, 8, EOS_DIM);
    if (permille >= 40) Gfx_FillRounded(x, y, w * permille / 1000, 28, 6, EOS_PURPLE);
    Ui_TextCenteredFit(0, g_scrW, y + 48, s_warning, EOS_WHITE);
    Gfx_End();
}
static void onFlash(int permille) { drawProgress("Writing to the board", permille); }
static void onDownload(int done, int total)
{
    drawProgress("Downloading", total > 0 ? (int)((unsigned int)done * 1000u / (unsigned int)total) : 0);
}
static void working(const char* title, const char* warning)
{
    s_working = title;
    s_warning = warning;
    drawProgress("One moment", 0);
}
#define DONT_TURN_OFF "Do not turn off the console"

// ---- loader update --------------------------------------------------------------------
static void readBoard(void)
{
    s_installed = Upd_Installed(&s_have);
    s_haveRecovery = (Flash_RecoveryStatus() >> 1) & 1;
}

static int fetchVersion(UpdVersion* v, unsigned int* crc)
{
    static unsigned char text[512];
    int got = 0, rc;
    if (!Net_IsUp()) { s_server = "The network is not ready."; return 0; }
    rc = Net_HttpGet("loader.ver", text, (int)sizeof(text), &got);
    if (rc != NET_OK) { s_server = Net_ErrStr(rc); return 0; }
    if (!Upd_ParseVer((const char*)text, got, v, crc)) { s_server = "The server's version file can't be read."; return 0; }
    Ver_Text(v, s_serverText + add(s_serverText, sizeof(s_serverText), 0, "EOS Lite Loader "));
    s_server = s_serverText;
    return 1;
}

static void download(void)
{
    UpdVersion v;
    unsigned int crc;
    int got = 0, rc;
    working("Update EOS Lite", "Nothing is written yet");
    if (!fetchVersion(&v, &crc)) { showResult(0, s_server, PH_UPDATE); return; }
    Net_OnProgress(onDownload);
    rc = Net_HttpGet("loader.bin", g_image, UPD_IMAGE_MAX, &got);
    Net_OnProgress(0);
    if (rc != NET_OK) { showResult(0, Net_ErrStr(rc), PH_UPDATE); return; }
    if (Flash_Crc(g_image, got) != crc) { showResult(0, "The download is damaged. Try again.", PH_UPDATE); return; }
    if (!Upd_CheckLoader(got, &s_new)) { showResult(0, Upd_Why(), PH_UPDATE); return; }
    if (Ver_Compare(&v, &s_new)) { showResult(0, "The server's version file doesn't match its loader.", PH_UPDATE); return; }
    s_fromNet = 1;
    go(PH_READY);
}

static void installLoader(void)
{
    int rc;
    if (!s_noBackup) {
        working("Back up the board", "The board is only read. This takes a few minutes.");
        if (!Backup_Create()) {
            char t[160];
            int p = add(t, sizeof(t), 0, Backup_Text());
            add(t, sizeof(t), p, " Nothing was installed.");
            showResult(0, t, PH_READY);
            return;
        }
    }
    working("Installing EOS Lite", DONT_TURN_OFF);
    Flash_OnProgress(onFlash);
    rc = Flash_WriteLoader(g_image + UPD_LOADER_AT);
    Flash_OnProgress(0);
    readBoard();
    if (rc != EOS_FLASH_OK) {
        char t[160];
        int p = add(t, sizeof(t), 0, "The update did not finish. Do not turn off the console. Try again. ");
        add(t, sizeof(t), p, Bank_Error(rc));
        showResult(0, t, PH_UPDATE);
        return;
    }
    showResult(1, Desc_PowerOn() == 1 ? "EOS Lite is updated. Your BIOS banks did not change." :
        "EOS Lite is updated. A BIOS bank is set to start at power-on, not the loader.", PH_MENU);
    s_offerRestart = 1;
}

static void updateScreen(WORD hit)
{
    static const char* const rows[2] = { "Download from the server", "Choose a file" };
    char t[96];
    int i;
    if (hit & (BTN_DPAD_UP | BTN_DPAD_DOWN)) s_updSel ^= 1;
    if (hit & BTN_B) { go(PH_MENU); return; }
    if (hit & BTN_A) {
        if (!s_updSel) { download(); return; }
        s_forLoader = 1;
        s_dir[0] = 0;
        s_fileSel = 0;
        s_fileCount = File_ListDrives(s_files, EOS_FILE_MAX_ENTRIES);
        go(PH_BROWSE);
        return;
    }
    Gfx_Begin(EOS_BG); Ui_Backdrop();
    Ui_TitleBar("UPDATE EOS LITE");
    i = add(t, sizeof(t), 0, "Installed: ");
    if (s_installed == UPD_TAGGED) Ver_Text(&s_have, t + i);
    else add(t, sizeof(t), i, s_installed == UPD_NONE ? "none" : "older than 0.4.0, or packed without a version");
    Ui_TextCenteredFit(0, g_scrW, 108, t, EOS_WHITE);
    for (i = 0; i < 2; ++i) Ui_PillLeft(100, 170 + i * 50, g_scrW - 200, 40, 20, i == s_updSel, rows[i]);
    Ui_TextCenteredFit(0, g_scrW, 300, "Your BIOS banks, names, and settings stay in place.", EOS_DIM);
    Ui_Footer("A Select   B Back");
    Gfx_End();
}

static void readyScreen(WORD hit)
{
    static const char* const rows[2] = { "Back up, then install", "Install without a backup" };
    char t[EOS_FILE_PATH_MAX + 32], v[16];
    int p, y = 84, order = s_installed == UPD_TAGGED ? Ver_Compare(&s_new, &s_have) : 1;
    if (hit & BTN_B) { go(PH_UPDATE); return; }
    if (hit & (BTN_DPAD_UP | BTN_DPAD_DOWN)) s_noBackup ^= 1;
    if (hit & BTN_START) { installLoader(); return; }
    Gfx_Begin(EOS_BG); Ui_Backdrop();
    Ui_TitleBar("READY TO INSTALL");
    Ver_Text(&s_new, v);
    add(t, sizeof(t), add(t, sizeof(t), 0, "EOS Lite Loader "), v);
    Ui_TextCenteredFit(0, g_scrW, y, t, EOS_WHITE);
    p = add(t, sizeof(t), 0, s_fromNet ? "From the server" : "From ");
    if (!s_fromNet) add(t, sizeof(t), p, fileName(s_file));
    Ui_TextCenteredFit(0, g_scrW, y + 28, t, EOS_DIM);
    if (s_installed == UPD_TAGGED) {
        p = add(t, sizeof(t), 0, order > 0 ? "Replaces " : order < 0 ? "This is OLDER than the installed " : "Installs the same version again: ");
        Ver_Text(&s_have, v);
        add(t, sizeof(t), p, v);
        Ui_TextCenteredFit(0, g_scrW, y + 62, t, order < 0 ? EOS_GLOW : EOS_WHITE);
    }
    Ui_TextCenteredFit(0, g_scrW, y + 88, "Your BIOS banks stay in place.", EOS_WHITE);
    for (p = 0; p < 2; ++p) Ui_PillLeft(130, y + 126 + p * 46, g_scrW - 260, 38, 19, p == s_noBackup, rows[p]);
    if (!s_noBackup) Ui_TextCenteredFit(0, g_scrW, y + 226, "The backup goes to " BKP_ROOT, EOS_DIM);
    if (!s_haveRecovery) {
        Ui_TextCenteredFit(0, g_scrW, y + 260, "Recovery mode is not installed on this board.", EOS_GLOW);
        Ui_TextCenteredFit(0, g_scrW, y + 284, "If the power fails now, you need a PC and USB to repair it.", EOS_GLOW);
    }
    Ui_Footer("START Install   B Cancel");
    Gfx_End();
}

// ---- file browser -----------------------------------------------------------------------
static void openFile(void)
{
    if (s_dir[0]) {
        int p = add(s_file, sizeof(s_file), 0, s_dir);
        if (s_file[p - 1] != '\\') p = add(s_file, sizeof(s_file), p, "\\");
        add(s_file, sizeof(s_file), p, s_files[s_fileSel].name);
    }
    s_fileLen = File_ReadInto(s_file, g_image, UPD_IMAGE_MAX);
    if (s_fileLen <= 0) { showResult(0, "Can't read this file, or it is larger than 2 MB.", PH_BROWSE); return; }
    if (s_forLoader) {
        if (!Upd_CheckLoader(s_fileLen, &s_new)) { showResult(0, Upd_Why(), PH_BROWSE); return; }
        s_fromNet = 0;
        go(PH_READY);
        return;
    }
    if (s_fileLen != Bank_Bytes(0) && s_fileLen != Bank_Bytes(1) && s_fileLen != Bank_Bytes(2)) {
        showResult(0, Bank_Error(EOS_BANK_ERR_SIZE), PH_BROWSE);
        return;
    }
    s_ask = ASK_FLASH;
    s_askBack = PH_BROWSE;
    go(PH_CONFIRM);
}

static void browseScreen(WORD hit)
{
    const int rows = 8;
    char t[EOS_FILE_NAME_MAX + 4], from[EOS_FILE_NAME_MAX];
    int i, p, top;
    if (hit & BTN_DPAD_UP) s_fileSel = s_fileSel > 0 ? s_fileSel - 1 : s_fileCount - 1;
    if (hit & BTN_DPAD_DOWN) s_fileSel = s_fileSel < s_fileCount - 1 ? s_fileSel + 1 : 0;
    if (hit & BTN_DPAD_LEFT) s_fileSel -= rows;
    if (hit & BTN_DPAD_RIGHT) s_fileSel += rows;
    if (s_fileSel >= s_fileCount) s_fileSel = s_fileCount - 1;
    if (s_fileSel < 0) s_fileSel = 0;
    if (hit & BTN_B) {
        if (!s_dir[0]) { go(s_forLoader ? PH_UPDATE : PH_BANKS); return; }
        add(from, sizeof(from), 0, fileName(s_dir));
        p = (int)(fileName(s_dir) - s_dir);
        s_dir[p ? p - 1 : 0] = 0;
        s_fileCount = s_dir[0] ? File_ListDir(s_dir, s_files, EOS_FILE_MAX_ENTRIES) : File_ListDrives(s_files, EOS_FILE_MAX_ENTRIES);
        for (s_fileSel = s_fileCount - 1; s_fileSel > 0; --s_fileSel) {     // stay on that folder
            for (i = 0; from[i] && from[i] == s_files[s_fileSel].name[i]; ++i) {}
            if (from[i] == s_files[s_fileSel].name[i]) break;
        }
    }
    else if ((hit & BTN_A) && s_fileCount) {
        if (!s_files[s_fileSel].is_dir) { openFile(); return; }
        p = len(s_dir);
        if (p + len(s_files[s_fileSel].name) + 6 < (int)sizeof(s_dir)) {
            if (p) p = add(s_dir, sizeof(s_dir), p, "\\");
            add(s_dir, sizeof(s_dir), p, s_files[s_fileSel].name);
            s_fileCount = File_ListDir(s_dir, s_files, EOS_FILE_MAX_ENTRIES);
            s_fileSel = 0;
        }
    }
    top = s_fileSel - rows / 2;
    if (top > s_fileCount - rows) top = s_fileCount - rows;
    if (top < 0) top = 0;
    Gfx_Begin(EOS_BG); Ui_Backdrop();
    Ui_TitleBar(s_forLoader ? "CHOOSE A LOADER" : "CHOOSE A BIOS");
    Ui_TextPathTail(82, 76, g_scrW - 164, s_dir[0] ? s_dir : "Drives", EOS_DIM);
    if (!s_fileCount) Ui_TextCenteredFit(70, g_scrW - 140, 213, "This folder is empty", EOS_DIM);
    for (i = top; i < s_fileCount && i < top + rows; ++i) {
        p = add(t, sizeof(t), 0, s_files[i].name);
        if (s_files[i].is_dir && s_dir[0]) add(t, sizeof(t), p, "\\");
        Ui_PillFile(70, 104 + (i - top) * 35, g_scrW - 140, 30, 8, i == s_fileSel, t);
    }
    Ui_ScrollBar(g_scrW - 60, 104, rows * 35 - 5, top, rows, s_fileCount);
    Ui_Footer("A Open   B Back");
    Gfx_End();
}

// ---- banks -----------------------------------------------------------------------------
static void bankRow(char* out, int cap, int idx)
{
    EosLayout lay;
    int slot = Desc_ColorSlot(idx), p = addBank(out, cap, 0, idx);
    p = add(out, cap, p, "   ");
    if (Bank_IsBoot(idx)) { add(out, cap, p, "[LOADER]"); return; }
    if (Bank_Occupied(idx)) {
        p = add(out, cap, add(out, cap, p, "["), sizeText(Bank_SizeCode(idx)));
        add(out, cap, p, Bank_IsAutoBoot(idx) ? "] [AUTO]" : "]");
        return;
    }
    Desc_Load(&lay);
    add(out, cap, p, !Bank_ListOk() ? "[NOT READ]" : slot < EOS_DESC_SLOTS && lay.slot[slot].state == EOS_SLOT_SHADOW ? "[USED BY A LARGER BIOS]" : "[EMPTY]");
}

static void ask(int what, int back) { s_ask = what; s_askBack = back; go(PH_CONFIRM); }

static void banksScreen(WORD hit)
{
    static char rows[EOS_BANK_MAX][64];
    const char* ptr[EOS_BANK_MAX];
    char t[48];
    EosLayout lay;
    int i, p, n = Bank_Count(), used, on;
    const char* why = 0;
    if (hit & BTN_DPAD_UP) s_bankSel = s_bankSel ? s_bankSel - 1 : n - 1;
    if (hit & BTN_DPAD_DOWN) s_bankSel = s_bankSel < n - 1 ? s_bankSel + 1 : 0;
    if (s_bankSel >= n) s_bankSel = n - 1;
    if (hit & BTN_B) { go(PH_MENU); return; }
    used = Bank_Occupied(s_bankSel);
    if (hit & (BTN_A | BTN_X | BTN_Y | BTN_WHITE | BTN_BLACK)) {
        if (Bank_IsBoot(s_bankSel)) why = "The loader is not a BIOS bank. Use Update EOS Lite.";
        else if (hit & BTN_A) {
            s_forLoader = 0;
            s_dir[0] = 0;
            s_fileSel = 0;
            s_fileCount = File_ListDrives(s_files, EOS_FILE_MAX_ENTRIES);
            go(PH_BROWSE);
            return;
        }
        else if (!used) why = "This bank is empty.";
        else if (hit & BTN_X) { ask(ASK_DELETE, PH_BANKS); return; }
        else if (hit & BTN_Y) { Osk_Open(OSK_TEXT, Bank_Name(s_bankSel), EOS_BANK_NAMELEN - 1); go(PH_RENAME); return; }
        else if (hit & BTN_BLACK) { LedPick_Open(s_bankSel, PH_BANKS); go(PH_LED); return; }
        else if (Bank_IsRecovery(s_bankSel)) why = "The recovery bank can't start by itself.";
        else {
            on = !Bank_IsAutoBoot(s_bankSel);
            Bank_SetAutoBoot(s_bankSel, on);
            i = Bank_Save();
            if (i != EOS_FLASH_OK) why = Bank_Error(i);
        }
        if (why) { showResult(0, why, PH_BANKS); return; }
    }
    for (i = 0; i < n; ++i) { bankRow(rows[i], (int)sizeof(rows[i]), i); ptr[i] = rows[i]; }
    Desc_Load(&lay);
    Gfx_Begin(EOS_BG); Ui_Backdrop();
    Ui_TitleBar("BANK MANAGEMENT");
    p = add(t, sizeof(t), addNum(t, sizeof(t), 0, Desc_FreeSlots(&lay)), " of ");
    add(t, sizeof(t), addNum(t, sizeof(t), p, Desc_Slots()), " banks free (256 KB each)");
    Ui_TextCenteredFit(0, g_scrW, 78, t, EOS_DIM);
    Ui_Menu3D(ptr, n, s_bankSel);
    Ui_Footer("A Flash  X Delete  Y Rename  WHITE Auto  BLACK LED  B Back");
    Gfx_End();
}

static void flashBank(void)
{
    char name[EOS_BANK_NAMELEN], t[96];
    const char* f = fileName(s_file);
    int i, end = len(f), rc, at = s_bankSel, p;
    for (i = end - 1; i > 0; --i) if (f[i] == '.') { end = i; break; }
    for (i = 0; i < end && i < EOS_BANK_NAMELEN - 1; ++i) name[i] = (char)(f[i] < 32 || f[i] > 126 ? '-' : f[i]);
    name[i] = 0;
    working("Installing a BIOS", DONT_TURN_OFF);
    Flash_OnProgress(onFlash);
    rc = Bank_Flash(s_bankSel, g_image, s_fileLen, name, &at);
    Flash_OnProgress(0);
    if (rc != EOS_BANK_OK) { showResult(0, Bank_Error(rc), PH_BANKS); return; }
    s_bankSel = at;                     // a larger BIOS can go to another bank
    p = add(t, sizeof(t), add(t, sizeof(t), 0, Bank_Name(at)), " is installed in ");
    if (Bank_IsRecovery(at)) add(t, sizeof(t), p, "the recovery bank.");
    else add(t, sizeof(t), addNum(t, sizeof(t), add(t, sizeof(t), p, "bank "), at), ".");
    showResult(1, t, PH_BANKS);
}

// ---- confirm ------------------------------------------------------------------------------
static void listBackups(void)
{
    int i;
    s_backupCount = Backup_List(s_backups, BKP_MAX);
    for (i = 0; i < s_backupCount; ++i) s_backupBanks[i] = Backup_BankCount(s_backups[i]);
    if (s_bkpSel > s_backupCount) s_bkpSel = s_backupCount;
}

static void confirmed(void)
{
    int i, rc;
    if (s_ask == ASK_FLASH) flashBank();
    else if (s_ask == ASK_DELETE) {
        rc = Bank_Delete(s_bankSel);
        showResult(rc == EOS_BANK_OK, rc == EOS_BANK_OK ? "The bank is empty now." : Bank_Error(rc), PH_BANKS);
    }
    else if (s_ask == ASK_RESTORE) {
        working("Restore a backup", DONT_TURN_OFF);
        i = Backup_Restore(s_backups[s_bkpSel - 1], s_partSel == 0 ? BKP_BANKS | BKP_SETTINGS : s_partSel == 1 ? BKP_BANKS : BKP_SETTINGS);
        Theme_Init();
        showResult(i, Backup_Text(), PH_BACKUPS);
    }
    else if (s_ask == ASK_DELBACKUP) {
        i = Backup_Delete(s_backups[s_bkpSel - 1]);
        listBackups();
        showResult(i, Backup_Text(), PH_BACKUPS);
    }
    else if (s_ask == ASK_SETTINGS) {
        rc = Config_ResetSettings();
        Theme_Init();
        showResult(rc == EOS_FLASH_OK, rc == EOS_FLASH_OK ? "The loader uses its default settings." : Bank_Error(rc), PH_TOOLS);
    }
    else {
        for (i = 1; i < Bank_Count(); ++i) Bank_SetName(i, "");
        rc = Bank_Save();
        showResult(rc == EOS_FLASH_OK, rc == EOS_FLASH_OK ? "Banks have their default names." : Bank_Error(rc), PH_TOOLS);
    }
}

static void confirmScreen(WORD hit)
{
    char t[EOS_FILE_PATH_MAX + 32];
    const char* a = "";
    const char* b = "";
    int p = 0;
    if (hit & BTN_B) { go(s_askBack); return; }
    if (hit & BTN_START) { confirmed(); return; }
    t[0] = 0;
    switch (s_ask) {
    case ASK_FLASH:
        p = add(t, sizeof(t), 0, fileName(s_file));
        p = add(t, sizeof(t), p, "  to  ");
        addBank(t, sizeof(t), p, s_bankSel);
        a = Bank_Occupied(s_bankSel) && s_fileLen == Bank_Bytes(0) ? "This replaces the BIOS in that bank." : "";
        if (s_fileLen > Bank_Bytes(0) && !Bank_IsRecovery(s_bankSel)) b = "If this BIOS doesn't fit there, it goes to free banks.";
        break;
    case ASK_DELETE:
        addBank(t, sizeof(t), add(t, sizeof(t), 0, "Delete "), s_bankSel);
        a = "This can't be undone.";
        break;
    case ASK_RESTORE:
        p = add(t, sizeof(t), 0, "Restore Backup ");
        addNum(t, sizeof(t), p, s_backups[s_bkpSel - 1]);
        a = s_partSel == 0 ? "This replaces your BIOS banks, their names and colors, and the loader settings." :
            s_partSel == 1 ? "This replaces your BIOS banks, and their names and colors." : "This replaces the loader settings.";
        b = s_partSel == 2 ? "Your BIOS banks stay in place." : s_backupSlots < Desc_Slots() ?
            "This backup is from a board with 4 banks. Your banks 5 to 12 stay in place." : "The loader itself stays as it is.";
        break;
    case ASK_DELBACKUP:
        p = add(t, sizeof(t), 0, "Delete Backup ");
        addNum(t, sizeof(t), p, s_backups[s_bkpSel - 1]);
        a = "This can't be undone.";
        break;
    case ASK_SETTINGS:
        add(t, sizeof(t), 0, "Reset the loader's settings");
        a = "BIOS banks and their names stay in place.";
        break;
    default:
        add(t, sizeof(t), 0, "Reset all bank names");
        a = "The BIOS files in the banks stay in place.";
    }
    Gfx_Begin(EOS_BG); Ui_Backdrop();
    Ui_TitleBar("CONFIRM");
    Ui_TextCenteredFit(20, g_scrW - 40, 180, t, EOS_WHITE);
    Ui_TextCenteredFit(20, g_scrW - 40, 222, a, EOS_WHITE);
    Ui_TextCenteredFit(20, g_scrW - 40, 250, b, EOS_DIM);
    Ui_Footer("START Continue   B Cancel");
    Gfx_End();
}

static void renameScreen(WORD hit)
{
    char name[EOS_BANK_NAMELEN];
    int rc, r = Osk_Update(hit);
    if (r == 1) {
        Osk_GetText(name, sizeof(name));
        if (name[0]) {
            Bank_SetName(s_bankSel, name);
            rc = Bank_Save();
            if (rc != EOS_FLASH_OK) { showResult(0, Bank_Error(rc), PH_BANKS); return; }
        }
    }
    if (r) { go(PH_BANKS); return; }
    Gfx_Begin(EOS_BG); Ui_Backdrop();
    Osk_Draw();
    Ui_TitleBar("RENAME BANK");
    Gfx_End();
}

// ---- backups and tools ------------------------------------------------------------------------
static void backupsScreen(WORD hit)
{
    const int rows = 7;
    char t[64];
    int i, p, n = s_backupCount + 1, top, ok;
    if (hit & BTN_DPAD_UP) s_bkpSel = s_bkpSel ? s_bkpSel - 1 : n - 1;
    if (hit & BTN_DPAD_DOWN) s_bkpSel = s_bkpSel < n - 1 ? s_bkpSel + 1 : 0;
    if (hit & BTN_B) { go(PH_MENU); return; }
    if ((hit & BTN_X) && s_bkpSel) { ask(ASK_DELBACKUP, PH_BACKUPS); return; }
    if (hit & BTN_A) {
        if (s_bkpSel) { s_partSel = 0; s_backupSlots = Backup_Slots(s_backups[s_bkpSel - 1]); go(PH_RESTORE); return; }
        working("Back up the board", "The board is only read. This takes a few minutes.");
        ok = Backup_Create();
        listBackups();
        showResult(ok, Backup_Text(), PH_BACKUPS);
        return;
    }
    top = s_bkpSel - rows / 2;
    if (top > n - rows) top = n - rows;
    if (top < 0) top = 0;
    Gfx_Begin(EOS_BG); Ui_Backdrop();
    Ui_TitleBar("BACKUPS");
    Ui_TextCenteredFit(0, g_scrW, 78, BKP_ROOT, EOS_DIM);
    for (i = top; i < n && i < top + rows; ++i) {
        if (!i) add(t, sizeof(t), 0, "Back up the board now");
        else {
            p = addNum(t, sizeof(t), add(t, sizeof(t), 0, "Backup "), s_backups[i - 1]);
            p = addNum(t, sizeof(t), add(t, sizeof(t), p, ":  "), s_backupBanks[i - 1]);
            add(t, sizeof(t), p, s_backupBanks[i - 1] == 1 ? " BIOS" : " BIOS files");
        }
        Ui_PillLeft(80, 108 + (i - top) * 40, g_scrW - 160, 34, 17, i == s_bkpSel, t);
    }
    Ui_ScrollBar(g_scrW - 68, 108, rows * 40 - 6, top, rows, n);
    Ui_Footer(s_bkpSel ? "A Restore   X Delete   B Back" : "A Start   B Back");
    Gfx_End();
}

static void restoreScreen(WORD hit)
{
    static const char* const rows[3] = { "Banks and loader settings", "Banks only", "Loader settings only" };
    char t[32];
    int i;
    if (hit & BTN_DPAD_UP) s_partSel = (s_partSel + 2) % 3;
    if (hit & BTN_DPAD_DOWN) s_partSel = (s_partSel + 1) % 3;
    if (hit & BTN_B) { go(PH_BACKUPS); return; }
    if (hit & BTN_A) { ask(ASK_RESTORE, PH_RESTORE); return; }
    Gfx_Begin(EOS_BG); Ui_Backdrop();
    Ui_TitleBar("RESTORE");
    addNum(t, sizeof(t), add(t, sizeof(t), 0, "Backup "), s_backups[s_bkpSel - 1]);
    Ui_TextCenteredFit(0, g_scrW, 108, t, EOS_WHITE);
    for (i = 0; i < 3; ++i) Ui_PillLeft(100, 150 + i * 50, g_scrW - 200, 40, 20, i == s_partSel, rows[i]);
    Ui_Footer("A Select   B Back");
    Gfx_End();
}

static void toolsScreen(WORD hit)
{
    static const char* const rows[3] = { "Save one BIOS to a file", "Reset the loader's settings", "Reset all bank names" };
    int i;
    if (hit & BTN_DPAD_UP) s_toolSel = (s_toolSel + 2) % 3;
    if (hit & BTN_DPAD_DOWN) s_toolSel = (s_toolSel + 1) % 3;
    if (hit & BTN_B) { go(PH_MENU); return; }
    if (hit & BTN_A) {
        if (s_toolSel == 0) { s_pickSel = 0; go(PH_PICKBANK); }
        else ask(s_toolSel == 1 ? ASK_SETTINGS : ASK_NAMES, PH_TOOLS);
        return;
    }
    Gfx_Begin(EOS_BG); Ui_Backdrop();
    Ui_TitleBar("UTILITIES");
    for (i = 0; i < 3; ++i) Ui_PillLeft(100, 150 + i * 50, g_scrW - 200, 40, 20, i == s_toolSel, rows[i]);
    Ui_Footer("A Select   B Back");
    Gfx_End();
}

static void pickScreen(WORD hit)
{
    const char* names[EOS_BANK_MAX];
    int i, n = Bank_LaunchCount();
    if (hit & BTN_B) { go(PH_TOOLS); return; }
    if (!n) { showResult(0, "There is no BIOS on the board.", PH_TOOLS); return; }
    if (hit & BTN_DPAD_UP) s_pickSel = s_pickSel ? s_pickSel - 1 : n - 1;
    if (hit & BTN_DPAD_DOWN) s_pickSel = s_pickSel < n - 1 ? s_pickSel + 1 : 0;
    if (hit & BTN_A) {
        working("Save one BIOS", "The board is only read");
        i = Backup_OneBank(Bank_LaunchIndex(s_pickSel));
        showResult(i, Backup_Text(), PH_TOOLS);
        return;
    }
    for (i = 0; i < n; ++i) names[i] = Bank_Name(Bank_LaunchIndex(i));
    Gfx_Begin(EOS_BG); Ui_Backdrop();
    Ui_TitleBar("SAVE ONE BIOS");
    Ui_Menu3D(names, n, s_pickSel);
    Ui_Footer("A Save   B Back");
    Gfx_End();
}

// ---- status ---------------------------------------------------------------------------------
static void statusRow(int* y, const char* label, const char* value)
{
    Ui_TextLeftFit(70, *y, 180, label, EOS_DIM);
    Ui_TextLeftFit(260, *y, g_scrW - 330, value, EOS_WHITE);
    *y += 32;
}

static void statusScreen(WORD hit)
{
    UpdVersion v;
    unsigned int crc;
    char t[64];
    int y = 96, p, on = Desc_PowerOn(), i;
    EosLayout lay;
    if (hit & BTN_B) { go(PH_MENU); return; }
    if (hit & BTN_Y) {
        working("Status", "Checking the server");
        fetchVersion(&v, &crc);
    }
    Desc_Load(&lay);
    Gfx_Begin(EOS_BG); Ui_Backdrop();
    Ui_TitleBar("STATUS");
    statusRow(&y, "Board firmware", Flash_Version());
    if (s_installed == UPD_TAGGED) Ver_Text(&s_have, t);
    statusRow(&y, "EOS Lite Loader", s_installed == UPD_TAGGED ? t : s_installed == UPD_NONE ? "Not installed" : "Installed, version unknown");
    statusRow(&y, "Recovery mode", s_haveRecovery ? "Installed" : "Not installed");
    add(t, sizeof(t), 0, on == 1 ? "EOS Lite Loader" : "Recovery bank");
    for (i = 1; i < Bank_Count(); ++i) if (on == Bank_Ef(i)) addBank(t, sizeof(t), 0, i);
    statusRow(&y, "Starts at power-on", t);
    p = add(t, sizeof(t), addNum(t, sizeof(t), 0, Desc_Slots() - Desc_FreeSlots(&lay)), " of ");
    addNum(t, sizeof(t), p, Desc_Slots());
    statusRow(&y, "Banks used", t);
    statusRow(&y, "Network", Net_IsUp() ? Net_Ip() : Net_LinkUp() ? "Waiting for an address" : "No cable");
    statusRow(&y, "On the server", s_server);
    statusRow(&y, "This program", "EOS Lite Updater " UPD_VERSION);
    Ui_Footer("Y Check the server   B Back");
    Gfx_End();
}

// ---- menu, result, main loop ------------------------------------------------------------------
static void menuScreen(WORD hit)
{
    static const char* rows[5] = { "Update EOS Lite", "Bank Management", "Backups", "Utilities", "Status" };
    const char* problem = !Flash_Present() ? "EOS Lite board not found" :
        !Flash_CanWriteLoader() ? "Update the board firmware to r0.13.0 or later with EOS Lite Manager" : 0;
    if (hit & BTN_DPAD_UP) s_menuSel = (s_menuSel + 4) % 5;
    if (hit & BTN_DPAD_DOWN) s_menuSel = (s_menuSel + 1) % 5;
    if (hit & BTN_B) { XLaunchNewImage(NULL, NULL); return; }       // back to the dashboard
    if (hit & BTN_A) {
        if (problem) { showResult(0, problem, PH_MENU); return; }
        readBoard();
        if (s_menuSel == 1 && !Bank_ListOk()) Bank_Refresh();
        s_noBackup = 0;
        if (s_menuSel == 2) { s_bkpSel = 0; listBackups(); }
        go(s_menuSel == 0 ? PH_UPDATE : s_menuSel == 1 ? PH_BANKS : s_menuSel == 2 ? PH_BACKUPS : s_menuSel == 3 ? PH_TOOLS : PH_STATUS);
        return;
    }
    Gfx_Begin(EOS_BG); Ui_Backdrop();
    Ui_TitleBar("EOS LITE UPDATER");
    Ui_Menu3D(rows, 5, s_menuSel);
    if (problem) Ui_TextCenteredFit(20, g_scrW - 40, 84, problem, EOS_GLOW);
    Ui_Footer("A Select   B Exit");
    Gfx_End();
}

static void resultScreen(WORD hit)
{
    if (s_offerRestart && (hit & BTN_A)) {
        // Selects the loader, checks what the board is about to serve, and resets.
        int rc = Bank_Launch(0);
        showResult(0, Bank_Error(rc), PH_MENU);         // still here, so it failed
        return;
    }
    if (hit & (BTN_B | BTN_START) || (!s_offerRestart && (hit & BTN_A))) { go(s_resultBack); return; }
    Gfx_Begin(EOS_BG); Ui_Backdrop();
    Ui_TitleBar(s_resultOk ? "DONE" : "NOT DONE");
    Ui_ResultMessage(40, g_scrW - 80, 200, s_result, EOS_WHITE);
    Ui_Footer(s_offerRestart ? "A Restart into EOS Lite   B Menu" : "A Continue");
    Gfx_End();
}

static WORD pressed(WORD now)
{
    static DWORD next = 0;
    WORD hit = (WORD)(now & ~s_was), move = (WORD)(now & (BTN_DPAD_UP | BTN_DPAD_DOWN));
    DWORD t = GetTickCount();
    if (hit & move) next = t + 400;
    else if (move && (long)(t - next) >= 0) { hit |= move; next = t + 80; }
    return hit;
}

void App_Start(void)
{
    Gfx_Init();
    Font_Init();
    Splash_Init();
    InitInput();
    Config_Load();                      // bank list and settings
    Theme_Init();
    Mount_SelfToD();
    File_MountDrives();
    Net_Start();
    Backup_OnStep(drawProgress);
    s_start = GetTickCount();
}

void App_Frame(void)
{
    WORD b, hit;
    int next;
    PumpInput();
    b = GetButtons();
    hit = pressed(b);
    Net_Poll();
    switch (s_phase) {
    case PH_SPLASH:
        if (hit || GetTickCount() - s_start > 1500) { go(PH_MENU); break; }
        Gfx_Begin(EOS_BG); Ui_Backdrop();
        Splash_Draw(g_scrW / 2, g_scrH / 2 - 20, 256, EOS_WHITE);
        Ui_TextCenteredFit(0, g_scrW, g_scrH - 120, "EOS LITE UPDATER", EOS_PURPLE);
        Gfx_End();
        break;
    case PH_MENU:     menuScreen(hit); break;
    case PH_UPDATE:   updateScreen(hit); break;
    case PH_READY:    readyScreen(hit); break;
    case PH_BANKS:    banksScreen(hit); break;
    case PH_BROWSE:   browseScreen(hit); break;
    case PH_CONFIRM:  confirmScreen(hit); break;
    case PH_RENAME:   renameScreen(hit); break;
    case PH_BACKUPS:  backupsScreen(hit); break;
    case PH_RESTORE:  restoreScreen(hit); break;
    case PH_TOOLS:    toolsScreen(hit); break;
    case PH_PICKBANK: pickScreen(hit); break;
    case PH_STATUS:   statusScreen(hit); break;
    case PH_RESULT:   resultScreen(hit); break;
    case PH_LED:
        next = LedPick_Frame(b, s_was);
        if (next >= 0) go(next);
        break;
    }
    s_was = b;
}

#ifndef EOS_HOST_TEST
void __cdecl main()
{
    App_Start();
    for (;;) App_Frame();
}
#endif
