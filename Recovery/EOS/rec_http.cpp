// rec_http.cpp -- see rec_http.h. One connection at a time, polled once per frame.
//
//   GET  /              the page
//   GET  /logo.bmp
//   GET  /api/info      firmware, loader state, and banks
//   POST /api/loader    a packed 2 MiB image
//   POST /api/bios?b=1&p=0&n=NAME    bank, start at power-on, and name
//   POST /api/restart
//
// RXDK / MSVC2003 / C89: declarations before statements, no CRT.
#include <xtl.h>
#include <winsockx.h>
#include "rec_http.h"
#include "rec_install.h"
#include "rec_page.h"
#include "eos_flash.h"
#include "eos_logo_data.h"

#ifndef HTTP_PORT
#define HTTP_PORT      80
#endif
#define REQ_MAX        8192
#define FRAME_BYTES    (128 * 1024)     // most body bytes to take in one frame
#define SILENT_MS      300              // browsers open spare connections and leave them silent
#define STALL_MS       20000

enum { ST_IDLE = 0, ST_HEADER, ST_BODY, ST_SEND };
enum { R_NONE = 0, R_PAGE, R_LOGO, R_INFO, R_LOADER, R_BIOS, R_RESTART };

static SOCKET s_listen = INVALID_SOCKET, s_conn = INVALID_SOCKET;
static int    s_up = 0, s_state = ST_IDLE;
static char   s_req[REQ_MAX + 1];
static int    s_reqLen;
static int    s_route, s_post, s_trusted, s_bodyLen, s_got, s_slot, s_powerOn, s_restart;
static char   s_name[REC_NAME + 1];
static const char* s_refuse;            // the body is read, but not used
static DWORD  s_heard;

static char   s_head[256], s_text[1536];
static unsigned char s_logo[54 + EOS_LOGO_W * EOS_LOGO_H * 3];
static const char* s_part[2];
static int    s_partLen[2], s_partAt, s_sent;

// ---- text -------------------------------------------------------------------------
static int len(const char* s) { int n = 0; while (s[n]) ++n; return n; }
static int add(char* d, int p, const char* s) { while (*s) d[p++] = *s++; d[p] = 0; return p; }
static int addNum(char* d, int p, int v)
{
    char t[12];
    int n = 0;
    do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (n) d[p++] = t[--n];
    d[p] = 0;
    return p;
}
static int addJson(char* d, int p, const char* s)
{
    d[p++] = '"';
    for (; *s; ++s) {
        if (*s == '"' || *s == '\\') d[p++] = '\\';
        d[p++] = *s;
    }
    d[p++] = '"';
    d[p] = 0;
    return p;
}
static int same(const char* a, const char* b) { while (*a && *a == *b) { ++a; ++b; } return *a == *b; }
static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

// ---- answers ----------------------------------------------------------------------
static void answer(const char* status, const char* type, const char* body, int n)
{
    int p = add(s_head, 0, "HTTP/1.1 ");
    p = add(s_head, p, status);
    p = add(s_head, p, "\r\nContent-Type: ");
    p = add(s_head, p, type);
    p = add(s_head, p, "\r\nContent-Length: ");
    p = addNum(s_head, p, n);
    p = add(s_head, p, "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n");
    s_part[0] = s_head; s_partLen[0] = p;
    s_part[1] = body;   s_partLen[1] = n;
    s_partAt = s_sent = 0;
    s_heard = GetTickCount();       // an install can take longer than the stall limit
    s_state = ST_SEND;
}

static void result(int ok, const char* text)
{
    int p = add(s_text, 0, ok ? "{\"ok\":true,\"text\":" : "{\"ok\":false,\"text\":");
    p = addJson(s_text, p, text);
    p = add(s_text, p, "}");
    answer("200 OK", "application/json", s_text, p);
}

static void sendInfo(void)
{
    RecBank b;
    int i, p;
    p = add(s_text, 0, "{\"version\":\"" REC_VERSION "\",\"firmware\":");
    p = addJson(s_text, p, Flash_Version());
    p = add(s_text, p, Rec_LoaderBroken() ? ",\"broken\":true" : ",\"broken\":false");
    p = add(s_text, p, ",\"banks\":[");
    for (i = 0; i < Rec_Slots(); ++i) {
        Rec_Bank(i, &b);
        if (i) p = add(s_text, p, ",");
        p = add(s_text, p, "{\"name\":");
        p = addJson(s_text, p, b.name);
        p = add(s_text, p, ",\"first\":");
        p = addNum(s_text, p, b.first);
        p = add(s_text, p, ",\"kb\":");
        p = addNum(s_text, p, b.bytes / 1024);
        p = add(s_text, p, "}");
    }
    p = add(s_text, p, "]}");
    answer("200 OK", "application/json", s_text, p);
}

static void put32(unsigned char* p, unsigned int v)
{
    int i;
    for (i = 0; i < 4; ++i) p[i] = (unsigned char)(v >> (8 * i));
}
static void sendLogo(void)
{
    static int built = 0;
    int x, y, i, k;
    unsigned char* d;
    if (!built) {
        built = 1;
        s_logo[0] = 'B'; s_logo[1] = 'M';
        put32(s_logo + 2, sizeof(s_logo));
        put32(s_logo + 10, 54);
        put32(s_logo + 14, 40);
        put32(s_logo + 18, EOS_LOGO_W);
        put32(s_logo + 22, EOS_LOGO_H);
        s_logo[26] = 1; s_logo[28] = 24;
        for (y = 0; y < EOS_LOGO_H; ++y) for (x = 0; x < EOS_LOGO_W; ++x) {
            i = y * EOS_LOGO_W + x;
            k = (i & 1) ? (EOS_LOGO_4BPP[i >> 1] & 15) : (EOS_LOGO_4BPP[i >> 1] >> 4);
            d = s_logo + 54 + ((EOS_LOGO_H - 1 - y) * EOS_LOGO_W + x) * 3;
            for (i = 0; i < 3; ++i) d[i] = k ? EOS_LOGO_PAL[k - 1][2 - i] : 0;
        }
    }
    answer("200 OK", "image/bmp", (const char*)s_logo, sizeof(s_logo));
}

// ---- requests ---------------------------------------------------------------------
// Value of a header, or 0. name is in lowercase and ends with a colon.
static const char* header(const char* name)
{
    const char* p = s_req;
    int i;
    while (*p) {
        while (*p && *p != '\n') ++p;
        if (*p) ++p;
        for (i = 0; name[i] && lower(p[i]) == name[i]; ++i) {}
        if (name[i]) continue;
        for (p += i; *p == ' '; ++p) {}
        return p;
    }
    return 0;
}

static void parse(void)
{
    static const struct { const char* path; int route; int post; } route[] = {
        { "/", R_PAGE, 0 }, { "/logo.bmp", R_LOGO, 0 }, { "/api/info", R_INFO, 0 },
        { "/api/loader", R_LOADER, 1 }, { "/api/bios", R_BIOS, 1 }, { "/api/restart", R_RESTART, 1 }
    };
    char path[32];
    const char* p = s_req;
    const char* v;
    int i, n = 0;
    s_route = R_NONE;
    s_slot = -1;
    s_powerOn = 0;
    s_name[0] = 0;
    s_post = p[0] == 'P' && p[1] == 'O' && p[2] == 'S' && p[3] == 'T' && p[4] == ' ';
    while (*p && *p != ' ' && *p != '\r') ++p;
    if (*p == ' ') ++p;
    for (; *p && *p != ' ' && *p != '?' && *p != '\r' && n < 31; ++p) path[n++] = *p;
    path[n] = 0;
    for (i = 0; i < (int)(sizeof(route) / sizeof(route[0])); ++i)
        if (route[i].post == s_post && same(path, route[i].path)) s_route = route[i].route;
    while (*p == '?' || *p == '&') {
        ++p;
        if (p[0] && p[1] == '=') {
            v = p + 2;
            if (p[0] == 'b' && v[0] >= '1' && v[0] <= '9')      // 1 to 12
                s_slot = v[1] >= '0' && v[1] <= '9' ? (v[0] - '0') * 10 + v[1] - '1' : v[0] - '1';
            if (p[0] == 'p') s_powerOn = v[0] == '1';
            if (p[0] == 'n') {
                // The page sends only letters, digits, and "._-+". A plus is a space.
                for (n = 0; n < REC_NAME && v[n] > ' ' && v[n] != '&' && v[n] < 127; ++n) s_name[n] = v[n] == '+' ? ' ' : v[n];
                s_name[n] = 0;
            }
        }
        while (*p && *p != '&' && *p != ' ' && *p != '\r') ++p;
    }
    // Another website can't send this header, so it can't flash the board.
    s_trusted = header("x-eos:") != 0;
    s_bodyLen = 0;
    v = header("content-length:");
    if (v) for (n = 0; v[n] >= '0' && v[n] <= '9' && n < 9; ++n) s_bodyLen = s_bodyLen * 10 + v[n] - '0';
}

static void closeConn(void)
{
    if (s_conn != INVALID_SOCKET) { closesocket(s_conn); s_conn = INVALID_SOCKET; }
    s_state = ST_IDLE;
    s_restart = 0;
    Rec_Release(REC_WEB);
}

static void beginBody(void)
{
    int upload = s_route == R_LOADER || s_route == R_BIOS;
    s_got = 0;
    s_refuse = 0;
    if (!upload) { s_refuse = ""; return; }
    if (!s_trusted) s_refuse = "Use the recovery page to send an image";
    else if (s_route == R_LOADER && s_bodyLen != REC_IMAGE_MAX) s_refuse = "A packed EOS Lite image is exactly 2 MB";
    else if (s_bodyLen > REC_IMAGE_MAX) s_refuse = "This file is too large";
    else if (!Rec_Claim(REC_WEB)) s_refuse = "Someone is using the menu on the console. Close it first, then try again";
}

static void takeBody(const char* p, int n)
{
    int i;
    if (!s_refuse) for (i = 0; i < n && s_got + i < s_bodyLen; ++i) g_image[s_got + i] = (unsigned char)p[i];
    s_got += n;
}

static void handle(void)
{
    int n = s_bodyLen, type, ok;
    switch (s_route) {
    case R_PAGE: answer("200 OK", "text/html; charset=utf-8", k_page, len(k_page)); return;
    case R_LOGO: sendLogo(); return;
    case R_INFO: sendInfo(); return;
    case R_RESTART:
        if (!s_trusted) { answer("403 Forbidden", "text/plain", "no", 2); return; }
        result(1, "The Xbox restarts now");
        s_restart = 1;
        return;
    case R_LOADER:
    case R_BIOS:
        if (s_refuse) { result(0, s_refuse); return; }
        type = Rec_Check(&n);
        if (type == REC_BAD) result(0, Rec_Why());
        else if (type != (s_route == R_LOADER ? REC_LOADER : REC_BIOS))
            result(0, "This is an EOS Lite image. Use Install EOS Lite instead");
        else if (type == REC_BIOS && !Rec_SlotOk(s_slot, n))
            result(0, n == 0x100000 ? "A 1 MB BIOS starts at bank 1, 5, or 9" : "A 512 KB BIOS starts at an odd bank");
        else {
            ok = type == REC_LOADER ? Rec_InstallLoader() : Rec_InstallBios(s_slot, n, s_name, s_powerOn);
            result(ok, Rec_Message());
        }
        Rec_Release(REC_WEB);
        return;
    }
    answer("404 Not Found", "text/plain", "Not found", 9);
}

// ---- once per frame -----------------------------------------------------------------
// Bytes received, 0 = nothing yet, or -1 = the connection is gone.
static int receive(char* to, int room)
{
    int r = recv(s_conn, to, room, 0);
    if (r > 0) { s_heard = GetTickCount(); return r; }
    if (r == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) return 0;
    closeConn();
    return -1;
}

static void takeConnection(void)
{
    SOCKET c;
    unsigned long on = 1;
    // Keep a connection that has said something. Drop a silent one if another waits.
    if (s_conn != INVALID_SOCKET && (s_state != ST_HEADER || s_reqLen || GetTickCount() - s_heard < SILENT_MS)) return;
    c = accept(s_listen, NULL, NULL);
    if (c == INVALID_SOCKET) return;
    closeConn();
    ioctlsocket(c, FIONBIO, &on);
    s_conn = c;
    s_state = ST_HEADER;
    s_reqLen = 0;
    s_heard = GetTickCount();
}

static void readHeader(void)
{
    int i, end = 0, n = receive(s_req + s_reqLen, REQ_MAX - s_reqLen);
    if (n <= 0) return;
    s_reqLen += n;
    s_req[s_reqLen] = 0;
    for (i = 3; i < s_reqLen && !end; ++i)
        if (s_req[i] == '\n' && s_req[i - 1] == '\r' && s_req[i - 2] == '\n' && s_req[i - 3] == '\r') end = i + 1;
    if (!end) {
        if (s_reqLen == REQ_MAX) answer("400 Bad Request", "text/plain", "Too long", 8);
        return;
    }
    n = s_req[end];
    s_req[end] = 0;                 // the headers end here
    parse();
    s_req[end] = (char)n;
    beginBody();
    if (s_reqLen > end) takeBody(s_req + end, s_reqLen - end);
    if (s_got >= s_bodyLen) handle(); else s_state = ST_BODY;
}

static void readBody(void)
{
    static char part[8192];
    int n, moved = 0;
    while (moved < FRAME_BYTES) {
        n = receive(part, sizeof(part));
        if (n <= 0) return;
        takeBody(part, n);
        moved += n;
        if (s_got >= s_bodyLen) { handle(); return; }
    }
}

static void sendPart(void)
{
    int n;
    while (s_partAt < 2) {
        if (s_sent == s_partLen[s_partAt]) { ++s_partAt; s_sent = 0; continue; }
        n = send(s_conn, s_part[s_partAt] + s_sent, s_partLen[s_partAt] - s_sent, 0);
        if (n > 0) { s_sent += n; s_heard = GetTickCount(); continue; }
        if (n == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) return;
        closeConn();
        return;
    }
    n = s_restart;
    closeConn();
    if (n) { Sleep(250); Rec_Restart(); }       // let the answer leave first
}

void Http_Poll(void)
{
    if (!s_up) return;
    takeConnection();
    if (s_conn == INVALID_SOCKET) return;
    if (GetTickCount() - s_heard > STALL_MS) { closeConn(); return; }
    if (s_state == ST_HEADER) readHeader();
    if (s_state == ST_BODY) readBody();
    if (s_state == ST_SEND) sendPart();
}

int Http_Receiving(void)
{
    if (s_state != ST_BODY || s_refuse || !s_bodyLen) return -1;
    return (int)((unsigned int)s_got * 100u / (unsigned int)s_bodyLen);
}

void Http_Start(void)
{
    SOCKET s;
    struct sockaddr_in a;
    DWORD reuse = 1;
    unsigned long on = 1;
    if (s_up) return;
    s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return;
    ZeroMemory(&a, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons(HTTP_PORT);
    a.sin_addr.s_addr = INADDR_ANY;
    // After a cable is reconnected, the old port can still be closing.
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char*)&reuse, sizeof(reuse));
    if (bind(s, (struct sockaddr*)&a, sizeof(a)) != 0 || listen(s, 4) != 0) { closesocket(s); return; }
    ioctlsocket(s, FIONBIO, &on);
    s_listen = s;
    s_up = 1;
}

void Http_Stop(void)
{
    closeConn();
    if (s_listen != INVALID_SOCKET) { closesocket(s_listen); s_listen = INVALID_SOCKET; }
    s_up = 0;
}

int Http_IsUp(void) { return s_up; }
