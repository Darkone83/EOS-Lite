/*---------------------------------------------------------------------------
    dd_net.h -- Xbox network bringup + local IP, for the status scroller and
    (later) FTP / updater. Ported from XbDiag SysInfo: XNetStartup with
    BYPASS_SECURITY, then non-blocking XNetGetTitleXnAddr polling for DHCP.
---------------------------------------------------------------------------*/
#ifndef DD_NET_H
#define DD_NET_H

void        Net_Start(void);   /* XNetStartup + WSAStartup once; kicks DHCP   */
void        Net_Poll(void);    /* one non-blocking address check; updates IP  */
const char* Net_Ip(void);      /* cached "192.168.x.x", or "No Link"          */
const char* Net_Subnet(void);  /* subnet mask, or "--"                        */
const char* Net_Gateway(void); /* default gateway, or "--"                    */
const char* Net_Dns(void);     /* primary DNS, or "--"                        */
const char* Net_Dns2(void);    /* secondary DNS, or "--"                      */
int         Net_IsUp(void);    /* 1 once an address has resolved              */
int         Net_LinkUp(void);  /* 1 if the Ethernet link is active            */

void Net_Restart(void);        /* tear down + bring the stack back up         */

#endif /* DD_NET_H */