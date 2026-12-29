/*---------------------------------------------------------------------------
    dd_net.cpp -- network bringup + IP, ported from XbDiag SysInfo.

    Net_Start() brings the stack up once (ref-counted XNetStartup, so it's safe
    regardless of what the dashboard left running) and kicks DHCP. Net_Poll()
    does a single non-blocking XNetGetTitleXnAddr -- no Sleep loop -- so it can
    be called from the main loop; the IP simply fills in once DHCP resolves.
---------------------------------------------------------------------------*/
#include <xtl.h>
#include <winsockx.h>
#include "xboxinternals.h"
#include "dd_net.h"

/* XNetConfigStatus / XNetConfigParams + their load/save/status externs now come
   from xboxinternals.h (winsockx.h included first for IN_ADDR). */


static char s_ip[24] = "No Link";
static char s_subnet[24] = "--";
static char s_gateway[24] = "--";
static char s_dns[24] = "--";
static char s_dns2[24] = "--";
static int  s_up = 0;
static int  s_link = 0;        /* Ethernet cable/link active */
static int  s_lastLink = -1;       /* prev link state for swap detection (-1 = unknown) */
static int  s_started = 0;

void Net_Restart(void);   /* fwd: full stack restart (used on cable reconnect) */

/* append 0..255 as decimal, advancing *p */
static void AppendByte(char** p, int v) {
    char t[4];
    int  n = 0;
    if (v <= 0) { *(*p)++ = '0'; return; }
    while (v > 0 && n < 3) { t[n++] = (char)('0' + (v % 10)); v /= 10; }
    while (n > 0) *(*p)++ = t[--n];
}

/* format a network-order IPv4 into "a.b.c.d" (param is NOT named s_addr --
   that's a winsock macro for S_un.S_addr and would expand inside the decl) */
static void FmtAddr(unsigned long addr, char* out) {
    BYTE* b = (BYTE*)&addr;
    char* p = out;
    if (addr == 0) { out[0] = '-'; out[1] = '-'; out[2] = 0; return; }
    AppendByte(&p, b[0]); *p++ = '.';
    AppendByte(&p, b[1]); *p++ = '.';
    AppendByte(&p, b[2]); *p++ = '.';
    AppendByte(&p, b[3]); *p = 0;
}

void Net_Start(void) {
    XNetStartupParams xnsp;
    WSADATA           wsa;
    if (s_started) return;

    /* Match XbDiag exactly: bare startup, cfgFlags only. Zeroed fields mean
       "system defaults", which are sufficient to host a listening server --
       XbDiag's FTP runs on this same config. */
    ZeroMemory(&xnsp, sizeof(xnsp));
    xnsp.cfgSizeOfStruct = sizeof(xnsp);
    xnsp.cfgFlags = XNET_STARTUP_BYPASS_SECURITY;
    XNetStartup(&xnsp);

    WSAStartup(MAKEWORD(2, 2), &wsa);
    s_started = 1;
}

void Net_Poll(void) {
    XNADDR xna;
    DWORD  st;
    if (!s_started) return;

    s_link = (XNetGetEthernetLinkStatus() & XNET_ETHERNET_LINK_ACTIVE) ? 1 : 0;

    /* React to cable swaps. The link bit above is a live hardware read, but the
       stack does NOT automatically re-run DHCP when the cable bounces, and it
       keeps handing back the old cached address -- which is wrong if the cable
       moved to a different network. So we watch for link transitions:
         up   -> down : clear the address now (UI shows "No Link", not a stale IP)
         down -> up   : force a fresh DHCP acquisition for whatever net we're on */
    if (s_lastLink != -1 && s_link != s_lastLink) {
        if (!s_link) {
            /* cable pulled: drop the stale address immediately */
            s_up = 0;
            s_ip[0] = 'N'; s_ip[1] = 'o'; s_ip[2] = ' ';
            s_ip[3] = 'L'; s_ip[4] = 'i'; s_ip[5] = 'n'; s_ip[6] = 'k'; s_ip[7] = 0;
            s_subnet[0] = s_gateway[0] = s_dns[0] = s_dns2[0] = '-';
            s_subnet[1] = s_gateway[1] = s_dns[1] = s_dns2[1] = '-';
            s_subnet[2] = s_gateway[2] = s_dns[2] = s_dns2[2] = 0;
        }
        else {
            /* cable (re)connected: force a clean re-lease. A bare re-poll can
               keep handing back the stale cached address from the old network;
               a full stack restart (XNetCleanup + XNetStartup) re-runs DHCP
               from scratch for whatever network we're now on. */
            s_up = 0;
            Net_Restart();
            s_lastLink = s_link;   /* Net_Restart cleared state; record + bail */
            return;                /* next poll resolves the fresh address */
        }
    }
    s_lastLink = s_link;

    if (!s_link) return;               /* no cable -> nothing to resolve */

    ZeroMemory(&xna, sizeof(xna));
    st = XNetGetTitleXnAddr(&xna);
    if (st == XNET_GET_XNADDR_PENDING) return;             /* DHCP not done yet */

    if (!(st & XNET_GET_XNADDR_NONE) && xna.ina.s_addr != 0) {
        BYTE* b = (BYTE*)&xna.ina.s_addr;
        char* p = s_ip;
        AppendByte(&p, b[0]); *p++ = '.';
        AppendByte(&p, b[1]); *p++ = '.';
        AppendByte(&p, b[2]); *p++ = '.';
        AppendByte(&p, b[3]); *p = 0;
        s_up = 1;

        /* full config (subnet / gateway / DNS1 / DNS2) once configured */
        {
            XNetConfigStatus cs;
            ZeroMemory(&cs, sizeof(cs));
            XNetGetConfigStatus(&cs);
            FmtAddr(cs.inaMask.S_un.S_addr, s_subnet);
            FmtAddr(cs.inaGateway.S_un.S_addr, s_gateway);
            FmtAddr(cs.inaDnsPrimary.S_un.S_addr, s_dns);
            FmtAddr(cs.inaDnsSecondary.S_un.S_addr, s_dns2);
        }
    }
    /* else: leave the previous value ("No Link" until first success) */
}

const char* Net_Ip(void) { return s_ip; }
const char* Net_Subnet(void) { return s_subnet; }
const char* Net_Gateway(void) { return s_gateway; }
const char* Net_Dns(void) { return s_dns; }
const char* Net_Dns2(void) { return s_dns2; }
int         Net_IsUp(void) { return s_up; }
int         Net_LinkUp(void) { return s_link; }

/* Recovery never writes the console's network settings. */
void Net_Restart(void) {
    /* Tear down then bring the stack back up so XNetStartup re-reads config and
       re-runs DHCP. The loader owns no other sockets here -- the HTTP listener
       is (re)bound by the main loop when Net_IsUp() transitions, so there's
       nothing to stop/restart in this layer. */
    if (s_started) {
        WSACleanup();
        XNetCleanup();
        s_started = 0;
    }
    s_ip[0] = 'N'; s_ip[1] = 'o'; s_ip[2] = ' '; s_ip[3] = 'L'; s_ip[4] = 'i';
    s_ip[5] = 'n'; s_ip[6] = 'k'; s_ip[7] = 0;
    s_up = 0;

    Net_Start();   /* XNetStartup + WSAStartup: reads the freshly-saved config */
}
