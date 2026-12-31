// main.cpp -- EOS Lite Recovery.
//
// A small program that the board keeps in its own flash area. It installs EOS
// Lite or a BIOS from the hard drive, or from a web page without one.
//
// RXDK / MSVC2003 / C89: declarations before statements, no CRT.
#include <xtl.h>
#include "eos_gfx.h"
#include "eos_font.h"
#include "eos_splash.h"
#include "eos_file.h"
#include "eos_flash.h"
#include "input.h"
#include "dd_net.h"
#include "dd_ftp.h"
#include "rec_install.h"
#include "rec_http.h"

enum { SC_HOME = 0, SC_BROWSE, SC_BANK, SC_CONFIRM, SC_RESULT, SC_NOTE };

#define LEFT     48
#define RIGHT    592
#define ROW_H    26
#define ROWS     11

static int  s_screen = SC_HOME, s_sel = 0, s_video = 0;
static WORD s_was = 0;
static int  s_job = 0;                          // last install that the screen has shown
static const char* s_note = "";
static int  s_noteBack = SC_HOME;

static EosFileEntry s_files[EOS_FILE_MAX_ENTRIES];
static char s_path[EOS_FILE_PATH_MAX] = "";     // "" = list of drives
static int  s_count = 0, s_pick = 0, s_top = 0;

static char s_name[REC_NAME + 1];               // image in the buffer
static char s_file[EOS_FILE_NAME_MAX];
static int  s_type = REC_BAD, s_len = 0, s_slot = 0, s_powerOn = 0;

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
    char t[12];
    int n = 0;
    do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (n && p < cap - 1) d[p++] = t[--n];
    d[p] = 0;
    return p;
}
static int addSize(char* d, int cap, int p, int bytes)
{
    p = addNum(d, cap, p, bytes >= 0x100000 ? bytes >> 20 : bytes >> 10);
    return add(d, cap, p, bytes >= 0x100000 ? " MB" : " KB");
}

// Draw text that is at most width pixels wide. The end becomes "..." if needed.
static void draw(int x, int y, int width, const char* s, DWORD color)
{
    char t[128];
    int n = add(t, sizeof(t), 0, s);
    if (Font_TextWidth(t) > width) {
        do { if (n > 3) --n; t[n - 3] = t[n - 2] = t[n - 1] = '.'; t[n] = 0; } while (n > 3 && Font_TextWidth(t) > width);
    }
    Font_Draw(x, y, t, color);
}

static void row(int y, const char* s, int selected)
{
    if (selected) Gfx_FillRounded(LEFT - 12, y - 4, RIGHT - LEFT + 24, ROW_H, 6, EOS_PURPLE);
    draw(LEFT, y, RIGHT - LEFT, s, selected ? 0xFFFFFFFF : EOS_WHITE);
}

// Every screen: the logo on black, and the mode in the top right corner.
static void begin(int small)
{
    const char* t = "Recovery mode";
    Gfx_Begin(EOS_BG);
    if (small) Splash_Draw(LEFT + 20, 48, 56, 0xFFFFFFFF);
    else Splash_Draw(320, 142, 176, 0xFFFFFFFF);
    Font_Draw(RIGHT - Font_TextWidth(t), 36, t, EOS_WHITE);
}
static void hint(const char* s) { draw(LEFT, 428, RIGHT - LEFT, s, EOS_DIM); }

static void show(int screen)
{
    s_screen = screen;
    s_sel = 0;
}
static void note(const char* text, int back)
{
    s_note = text;
    s_noteBack = back;
    show(SC_NOTE);
}

// ---- install ------------------------------------------------------------------------
static void working(int permille)
{
    static DWORD last = 0;
    DWORD now = GetTickCount();
    if (!s_video || (permille && permille < 1000 && now - last < 100)) return;
    last = now;
    begin(0);
    Font_DrawCentered(0, 640, 262, Rec_JobTitle(), EOS_WHITE);
    Gfx_Fill(120, 304, 400, 12, EOS_PANEL);
    if (permille) Gfx_Fill(120, 304, (float)(permille * 2 / 5), 12, EOS_PURPLE);
    Font_DrawCentered(0, 640, 334, "Do not turn off the console", EOS_WHITE);
    Gfx_End();
}

// The name in the bank table is the file name without its extension.
static void nameFromFile(void)
{
    int i, end = len(s_file);
    for (i = end - 1; i > 0; --i) if (s_file[i] == '.') { end = i; break; }
    for (i = 0; i < end && i < REC_NAME; ++i)
        s_name[i] = (char)(s_file[i] < 32 || s_file[i] > 126 ? '-' : s_file[i]);
    s_name[i] = 0;
}

static void openFile(void)
{
    char path[EOS_FILE_PATH_MAX];
    int p = add(path, sizeof(path), 0, s_path);
    if (p && path[p - 1] != '\\') p = add(path, sizeof(path), p, "\\");
    add(path, sizeof(path), p, s_files[s_pick].name);
    add(s_file, sizeof(s_file), 0, s_files[s_pick].name);
    if (!Rec_Claim(REC_CONSOLE)) { note("The web page is sending an image. Wait until it is done.", SC_BROWSE); return; }
    s_len = File_ReadInto(path, g_image, REC_IMAGE_MAX);
    if (s_len < 0) { note("Can't read this file, or it is larger than 2 MB.", SC_BROWSE); return; }
    s_type = Rec_Check(&s_len);
    if (s_type == REC_BAD) { note(Rec_Why(), SC_BROWSE); return; }
    if (s_type == REC_LOADER) { show(SC_CONFIRM); return; }
    nameFromFile();
    s_slot = 0;
    s_powerOn = Rec_LoaderBroken();
    show(SC_BANK);
}

static void install(void)
{
    if (s_type == REC_LOADER) Rec_InstallLoader();
    else Rec_InstallBios(s_slot, s_len, s_name, s_powerOn);
}

// ---- screens --------------------------------------------------------------------------
static void home(WORD hit)
{
    char t[96];
    int p, why = Rec_Reason();
    if (hit & (BTN_DPAD_UP | BTN_DPAD_DOWN)) s_sel ^= 1;
    if (hit & (BTN_A | BTN_START)) {
        if (s_sel) { Rec_Restart(); note(Rec_Message(), SC_HOME); return; }
        File_MountDrives();
        s_path[0] = 0;
        s_count = File_ListDrives(s_files, EOS_FILE_MAX_ENTRIES);
        s_pick = s_top = 0;
        show(SC_BROWSE);
        return;
    }
    if (!s_video) return;
    begin(0);
    Font_DrawCentered(0, 640, 240, !Flash_Present() ? "The EOS Lite board does not answer" :
        why == EOS_WHY_FAILED ? "EOS Lite did not start" : why == EOS_WHY_NO_LOADER ? "EOS Lite is not installed" : "", EOS_WHITE);
    row(274, "Install EOS Lite or a BIOS", s_sel == 0);
    row(274 + ROW_H + 4, "Restart", s_sel == 1);

    p = Http_Receiving();
    if (p >= 0) {
        p = addNum(t, sizeof(t), add(t, sizeof(t), 0, "Receiving an image from the web page: "), p);
        add(t, sizeof(t), p, "%");
        draw(LEFT, 356, RIGHT - LEFT, t, EOS_WHITE);
    }
    else if (Net_IsUp()) {
        add(t, sizeof(t), add(t, sizeof(t), 0, "Web page: http://"), Net_Ip());
        draw(LEFT, 356, RIGHT - LEFT, t, EOS_WHITE);
        p = add(t, sizeof(t), 0, "FTP: ");
        p = add(t, sizeof(t), p, Net_Ip());
        add(t, sizeof(t), p, "   User: xbox   Password: xbox");
        draw(LEFT, 382, RIGHT - LEFT, t, EOS_WHITE);
    }
    else draw(LEFT, 356, RIGHT - LEFT, Net_LinkUp() ? "Network: waiting for an address" : "Network: no cable", EOS_WHITE);
    p = add(t, sizeof(t), 0, "Recovery " REC_VERSION "   Firmware ");
    add(t, sizeof(t), p, Flash_Version());
    hint(t);
    Gfx_End();
}

static void list(void)
{
    s_count = s_path[0] ? File_ListDir(s_path, s_files, EOS_FILE_MAX_ENTRIES) : File_ListDrives(s_files, EOS_FILE_MAX_ENTRIES);
    s_pick = s_top = 0;
}

static void goUp(void)
{
    char from[EOS_FILE_NAME_MAX];
    int i, at = len(s_path);
    if (!at) { show(SC_HOME); return; }
    while (at > 0 && s_path[at - 1] != '\\') --at;      // "E:\Bios" or "E:"
    add(from, sizeof(from), 0, s_path + at);
    s_path[at ? at - 1 : 0] = 0;
    list();
    for (i = 0; i < s_count; ++i) {                     // stay on the folder that was open
        int k = 0;
        while (from[k] && from[k] == s_files[i].name[k]) ++k;
        if (from[k] == s_files[i].name[k]) s_pick = i;
    }
}

static void browse(WORD hit)
{
    char t[EOS_FILE_NAME_MAX + 4];
    int i, p;
    if (hit & BTN_DPAD_UP) s_pick = s_pick > 0 ? s_pick - 1 : s_count - 1;
    if (hit & BTN_DPAD_DOWN) s_pick = s_pick < s_count - 1 ? s_pick + 1 : 0;
    if (hit & BTN_DPAD_LEFT) s_pick -= ROWS;
    if (hit & BTN_DPAD_RIGHT) s_pick += ROWS;
    if (s_pick >= s_count) s_pick = s_count - 1;
    if (s_pick < 0) s_pick = 0;
    if (hit & BTN_B) { goUp(); return; }
    if ((hit & BTN_A) && s_count) {
        if (!s_files[s_pick].is_dir) { openFile(); return; }
        p = len(s_path);
        if (p + 1 + len(s_files[s_pick].name) < EOS_FILE_PATH_MAX - 4) {
            if (p) p = add(s_path, sizeof(s_path), p, "\\");
            add(s_path, sizeof(s_path), p, s_files[s_pick].name);
            list();
        }
    }
    if (s_pick < s_top) s_top = s_pick;
    if (s_pick >= s_top + ROWS) s_top = s_pick - ROWS + 1;
    if (!s_video) return;
    begin(1);
    draw(LEFT + 60, 64, RIGHT - LEFT - 60, s_path[0] ? s_path : "Hard drive", EOS_DIM);
    if (!s_count) draw(LEFT, 104, RIGHT - LEFT, s_path[0] ? "This folder is empty" : "No hard drive found. Use the web page instead.", EOS_WHITE);
    for (i = 0; i < ROWS && s_top + i < s_count; ++i) {
        p = add(t, sizeof(t), 0, s_files[s_top + i].name);
        if (s_files[s_top + i].is_dir && s_path[0]) add(t, sizeof(t), p, "\\");
        row(104 + i * ROW_H, t, s_top + i == s_pick);
    }
    if (s_top) draw(RIGHT - 60, 84, 60, "More", EOS_DIM);
    if (s_top + ROWS < s_count) draw(RIGHT - 60, 104 + ROWS * ROW_H, 60, "More", EOS_DIM);
    hint(s_path[0] ? "A: open   B: back" : "A: open   B: menu");
    Gfx_End();
}

static void bank(WORD hit)
{
    char t[96];
    RecBank b;
    int i, k, p, y, step = s_len / 0x40000, choices = Rec_Slots() / step, top;
    if (hit & BTN_DPAD_UP) s_sel = s_sel ? s_sel - 1 : choices;
    if (hit & BTN_DPAD_DOWN) s_sel = s_sel < choices ? s_sel + 1 : 0;
    if (hit & BTN_B) { Rec_Release(REC_CONSOLE); show(SC_BROWSE); return; }
    if ((hit & BTN_X) || ((hit & BTN_A) && s_sel == choices)) s_powerOn = !s_powerOn;
    else if (hit & BTN_A) { s_slot = s_sel * step; show(SC_CONFIRM); return; }
    if (!s_video) return;
    begin(1);
    p = add(t, sizeof(t), 0, "Choose a bank for ");
    p = add(t, sizeof(t), p, s_file);
    draw(LEFT, 104, RIGHT - LEFT, t, EOS_WHITE);
    p = add(t, sizeof(t), 0, "Size: ");
    addSize(t, sizeof(t), p, s_len);
    draw(LEFT, 104 + ROW_H, RIGHT - LEFT, t, EOS_DIM);
    // Seven fit above the power-on choice.
    top = s_sel >= choices ? choices - 7 : s_sel - 3;
    if (top > choices - 7) top = choices - 7;
    if (top < 0) top = 0;
    if (top) draw(RIGHT - 60, 156, 60, "More", EOS_DIM);
    for (i = top, y = 176; i < choices && i < top + 7; ++i, y += ROW_H + 2) {
        k = i * step;
        p = addNum(t, sizeof(t), add(t, sizeof(t), 0, step > 1 ? "Banks " : "Bank "), k + 1);
        if (step > 1) p = addNum(t, sizeof(t), add(t, sizeof(t), p, " to "), k + step);
        p = add(t, sizeof(t), p, ":  ");
        if (!Rec_Replaces(k, s_len, t + p, (int)sizeof(t) - p)) add(t, sizeof(t), p, "empty");
        else {
            Rec_Bank(k, &b);
            if (step == 1 && b.bytes > s_len) add(t, sizeof(t), addSize(t, sizeof(t), add(t, sizeof(t), len(t), " ("), b.bytes), ")");
        }
        row(y, t, s_sel == i);
    }
    if (top + 7 < choices) draw(RIGHT - 60, y - 4, 60, "More", EOS_DIM);
    row(y + 14, s_powerOn ? "Start this BIOS at power-on: Yes" : "Start this BIOS at power-on: No", s_sel == choices);
    hint("A: select   B: back");
    Gfx_End();
}

static void confirm(WORD hit)
{
    char t[128];
    int p;
    if (hit & BTN_B) {
        if (s_type == REC_LOADER) Rec_Release(REC_CONSOLE);
        show(s_type == REC_LOADER ? SC_BROWSE : SC_BANK);
        return;
    }
    if (hit & BTN_START) { install(); return; }         // the main loop shows the result
    if (!s_video) return;
    begin(1);
    draw(LEFT, 130, RIGHT - LEFT, s_type == REC_LOADER ? "Install EOS Lite from this file?" : "Install this BIOS?", EOS_WHITE);
    draw(LEFT, 164, RIGHT - LEFT, s_file, EOS_GLOW);
    if (s_type == REC_LOADER) {
        draw(LEFT, 212, RIGHT - LEFT, "Your BIOS banks stay as they are.", EOS_WHITE);
        if (Rec_Warning()[0]) {
            draw(LEFT, 262, RIGHT - LEFT, Rec_Warning(), EOS_GLOW);
            draw(LEFT, 262 + ROW_H, RIGHT - LEFT, "It may not start. Recovery mode stays available.", EOS_GLOW);
        }
    }
    else {
        p = addNum(t, sizeof(t), add(t, sizeof(t), 0, s_len > 0x40000 ? "Banks: " : "Bank: "), s_slot + 1);
        if (s_len > 0x40000) addNum(t, sizeof(t), add(t, sizeof(t), p, " to "), s_slot + s_len / 0x40000);
        draw(LEFT, 212, RIGHT - LEFT, t, EOS_WHITE);
        p = add(t, sizeof(t), 0, "Replaces: ");
        if (!Rec_Replaces(s_slot, s_len, t + p, (int)sizeof(t) - p)) add(t, sizeof(t), p, "nothing");
        draw(LEFT, 212 + ROW_H, RIGHT - LEFT, t, EOS_WHITE);
        draw(LEFT, 212 + 2 * ROW_H, RIGHT - LEFT, s_powerOn ? "Starts at power-on: Yes" : "Starts at power-on: No", EOS_WHITE);
    }
    hint("Start: install   B: back");
    Gfx_End();
}

static void result(WORD hit)
{
    int ok = Rec_JobWorked();
    if (ok && (hit & BTN_A)) { Rec_Restart(); note(Rec_Message(), SC_HOME); return; }
    if (hit & BTN_B) { show(SC_HOME); return; }
    if (!s_video) return;
    begin(0);
    Font_DrawCentered(0, 640, 262, ok ? "Done" : "The install did not finish", ok ? EOS_GLOW : EOS_WHITE);
    draw((640 - (Font_TextWidth(Rec_Message()) < RIGHT - LEFT ? Font_TextWidth(Rec_Message()) : RIGHT - LEFT)) / 2, 296,
        RIGHT - LEFT, Rec_Message(), EOS_WHITE);
    if (!ok) Font_DrawCentered(0, 640, 330, "Recovery mode still works. Try again.", EOS_WHITE);
    hint(ok ? "A: restart   B: menu" : "B: menu");
    Gfx_End();
}

static void noteScreen(WORD hit)
{
    if (hit & (BTN_A | BTN_B | BTN_START)) {
        Rec_Release(REC_CONSOLE);
        show(s_noteBack);
        return;
    }
    if (!s_video) return;
    begin(1);
    draw(LEFT, 180, RIGHT - LEFT, s_note, EOS_WHITE);
    hint("A: continue");
    Gfx_End();
}

// ---- main loop ------------------------------------------------------------------------
// New presses. Up and down repeat while they are held.
static WORD pressed(WORD now)
{
    static DWORD next = 0;
    WORD hit = (WORD)(now & ~s_was), move = (WORD)(now & (BTN_DPAD_UP | BTN_DPAD_DOWN));
    DWORD t = GetTickCount();
    if (hit & move) next = t + 400;
    else if (move && (long)(t - next) >= 0) { hit |= move; next = t + 80; }
    s_was = now;
    return hit;
}

void App_Start(void)
{
    // First of all, talk to the board. The firmware then knows that recovery runs.
    Rec_Refresh();
    s_video = Gfx_Init() && Font_Init() && Splash_Init();   // the web page works without a picture
    InitInput();
    Flash_OnProgress(working);
    Net_Start();
    Ftp_Init();
    Ftp_Want(1);
}

void App_Frame(void)
{
    WORD hit;
    PumpInput();
    hit = pressed(GetButtons());
    Net_Poll();
    if (Net_IsUp() && !Http_IsUp()) Http_Start();
    if (!Net_IsUp()) {
        if (Http_IsUp()) Http_Stop();
        if (Ftp_IsRunning()) { Ftp_Want(0); Ftp_Want(1); }  // it starts again with the network
    }
    Http_Poll();
    Ftp_Tick();
    if (Rec_Job() != s_job) {           // an install ended, from here or from the web page
        s_job = Rec_Job();
        Rec_Release(REC_CONSOLE);
        show(SC_RESULT);
        hit = 0;
    }
    if (s_screen == SC_HOME) home(hit);
    else if (s_screen == SC_BROWSE) browse(hit);
    else if (s_screen == SC_BANK) bank(hit);
    else if (s_screen == SC_CONFIRM) confirm(hit);
    else if (s_screen == SC_RESULT) result(hit);
    else noteScreen(hit);
    if (!s_video) Sleep(16);
}

#ifndef EOS_HOST_TEST
void __cdecl main()
{
    App_Start();
    for (;;) App_Frame();
}
#endif
