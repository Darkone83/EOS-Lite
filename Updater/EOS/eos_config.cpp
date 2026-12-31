// eos_config.cpp -- loader settings, one 256-byte page on the board ("EOSS").
// The bank list lives in the bank table instead. See eos_descriptor.h.
// The page keeps the EOS layout. Bits for features that EOS Lite does not have
// are written as 0 and ignored.
//
// RXDK / MSVC2003 / C89: declarations before statements, no CRT.
#include "eos_config.h"
#include "eos_bank.h"
#include "eos_descriptor.h"
#include "eos_flash.h"

#define CFG_SUM_OFF 254           /* 16-bit additive checksum over [0..253] */
#define CFG_THEME_MAX 31
#define CFG_VERIFY_FAIL (-2)

#define SET_VER     7
#define SET_FAN_MODE_OFF 231       /* byte after BGM path [7..230] */
#define SET_FAN_PCT_OFF  232
#define SET_AUTOBOOT_TIMEOUT_OFF 233
#define SET_THEME_SOURCE_OFF     234
#define SET_THEME_NAMELEN_OFF    235
#define SET_THEME_HASH_OFF       236   /* 32-bit FNV-1a, bytes [236..239] */
#define SET_EOS_FLAGS_OFF        240   /* bit1 card, bits3-4 layout */
#define SET_EOS_SYSTEM_CARD      0x02
#define SET_EOS_LAYOUT_MASK      0x18
#define SET_EOS_LAYOUT_SHIFT     3
#define SET_DRIVE_SETUP_OFF      241   /* PrometheOS/Cerbios-compatible drive mode: 0..3 */

static int s_themeIdx = 0;        /* cached setting, loaded by Config_Load */
static int s_bgmOn = 0;        /* background music enabled */
static char s_bgmPath[EOS_BGM_PATH_MAX] = { 0 };  /* selected track path */
static int s_fanManual = 0;       /* 0=SMC Auto, 1=fixed manual duty */
static int s_fanPercent = 20;     /* last requested manual percentage */
static int s_autoBootTimeout = 5; /* seconds; target flag lives in bank table */
static int s_customThemeSource = EOS_THEME_SOURCE_BUILTIN;
static int s_customThemeNameLen = 0;
static unsigned int s_customThemeHash = 0;
static int s_systemCardOn = 1;    /* Loader system info card */
static int s_menuLayout = 0;     /* 0=Classic, 1=Grid, 2=Bubbles, 3=Orbit */
static int s_driveSetup = EOS_DRIVE_NODVD_LEGACY; /* PrometheOS-compatible drive topology */

int Config_GetThemeIdx(void) { return s_themeIdx; }
int Config_GetFanManual(void) { return s_fanManual ? 1 : 0; }
int Config_GetFanPercent(void) { return s_fanPercent; }
int Config_GetAutoBootTimeout(void) { return s_autoBootTimeout; }
int Config_GetCustomThemeSource(void) { return s_customThemeSource; }
int Config_GetSystemCardOn(void) { return s_systemCardOn ? 1 : 0; }
int Config_GetMenuLayout(void) { return s_menuLayout; }
int Config_GetDriveSetup(void) { return s_driveSetup; }

static unsigned int customThemeHash(const char* s, int* outLen)
{
    unsigned int h = 2166136261u;
    int n = 0;
    char c;
    if (!s) { if (outLen) *outLen = 0; return 0; }
    while ((c = s[n]) != 0) {
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        h ^= (unsigned char)c;
        h *= 16777619u;
        ++n;
    }
    if (outLen) *outLen = n;
    return h;
}

int Config_CustomThemeMatches(const char* folder)
{
    int n = 0;
    unsigned int h;
    if (s_customThemeSource == EOS_THEME_SOURCE_BUILTIN || !folder || !folder[0]) return 0;
    h = customThemeHash(folder, &n);
    return n == s_customThemeNameLen && h == s_customThemeHash;
}

int Config_SetCustomTheme(int source, const char* folder)
{
    int n = 0;
    unsigned int h;
    if (source != EOS_THEME_SOURCE_HDD || !folder || !folder[0]) return -1;
    h = customThemeHash(folder, &n);
    if (n <= 0 || n > 255) return -1;
    s_customThemeSource = source;
    s_customThemeNameLen = n;
    s_customThemeHash = h;
    return Config_SaveSettings();
}

int         Config_GetBgmOn(void) { return s_bgmOn ? 1 : 0; }
const char* Config_GetBgmPath(void) { return s_bgmPath; }
void Config_SetBgmOn(int on) { s_bgmOn = on ? 1 : 0; Config_SaveSettings(); }
void Config_SetBgmPath(const char* path)
{
    int i = 0;
    if (path) for (; path[i] && i < EOS_BGM_PATH_MAX - 1; ++i) s_bgmPath[i] = path[i];
    s_bgmPath[i] = 0;
    Config_SaveSettings();
}



int Config_SetAutoBootTimeout(int seconds)
{
    int old = s_autoBootTimeout;
    int rc;
    if (seconds < 2) seconds = 2;
    if (seconds > 30) seconds = 30;
    if (seconds == s_autoBootTimeout) return EOS_FLASH_OK;
    s_autoBootTimeout = seconds;
    rc = Config_SaveSettings();
    if (rc != EOS_FLASH_OK) s_autoBootTimeout = old;
    return rc;
}

int Config_SetSystemCardOn(int on)
{
    int old = s_systemCardOn;
    int rc;
    s_systemCardOn = on ? 1 : 0;
    if (s_systemCardOn == old) return EOS_FLASH_OK;
    rc = Config_SaveSettings();
    if (rc != EOS_FLASH_OK) s_systemCardOn = old;
    return rc;
}

int Config_SetMenuLayout(int layout)
{
    int old = s_menuLayout;
    int rc;
    if (layout < 0 || layout > 3) return -1;
    s_menuLayout = layout;
    if (s_menuLayout == old) return EOS_FLASH_OK;
    rc = Config_SaveSettings();
    if (rc != EOS_FLASH_OK) s_menuLayout = old;
    return rc;
}

int Config_SetDriveSetup(int driveSetup)
{
    int old = s_driveSetup;
    int rc;
    if (driveSetup < EOS_DRIVE_HDD_DVD || driveSetup > EOS_DRIVE_DUAL_HDD) return -1;
    s_driveSetup = driveSetup;
    if (s_driveSetup == old) return EOS_FLASH_OK;
    rc = Config_SaveSettings();
    if (rc != EOS_FLASH_OK) s_driveSetup = old;
    return rc;
}

int Config_SetFan(int manualMode, int percent)
{
    int snapped;
    if (percent < 20) percent = 20;
    if (percent > 100) percent = 100;
    snapped = ((percent + 2) / 5) * 5;
    if (snapped < 20) snapped = 20;
    if (snapped > 100) snapped = 100;
    s_fanManual = manualMode ? 1 : 0;
    s_fanPercent = snapped;
    return Config_SaveSettings();
}

// --- shared helpers ----------------------------------------------------------
static void putSum(unsigned char* buf)
{
    unsigned sum = 0; int i;
    for (i = 0; i < CFG_SUM_OFF; ++i) sum += buf[i];
    buf[CFG_SUM_OFF + 0] = (unsigned char)(sum & 0xFF);
    buf[CFG_SUM_OFF + 1] = (unsigned char)((sum >> 8) & 0xFF);
}

static int sumOk(const unsigned char* buf)
{
    unsigned sum = 0, stored; int i;
    for (i = 0; i < CFG_SUM_OFF; ++i) sum += buf[i];
    stored = (unsigned)buf[CFG_SUM_OFF] | ((unsigned)buf[CFG_SUM_OFF + 1] << 8);
    return (sum & 0xFFFF) == stored;
}

int Config_PageOk(const unsigned char* p)
{
    return p[0] == 'E' && p[1] == 'O' && p[2] == 'S' && p[3] == 'S' && p[4] >= 1 && sumOk(p);
}

// Write one 256-byte page, then read it back.
static int writePage(int bank, const unsigned char* buf)
{
    unsigned char rb[256];
    int rc, j;
    rc = Flash_EraseBlock(bank, 0);
    if (rc != EOS_FLASH_OK) return rc;
    rc = Flash_ProgramPage(bank, 0, buf);
    if (rc != EOS_FLASH_OK) return rc;
    rc = Flash_ReadPage(bank, 0, rb);
    if (rc != EOS_FLASH_OK) return rc;
    for (j = 0; j < 256; ++j) if (rb[j] != buf[j]) return CFG_VERIFY_FAIL;
    return EOS_FLASH_OK;
}

// ===========================================================================
// SETTINGS  (bank 0xC, "EOSS")
// ===========================================================================
int Config_SaveSettings(void)
{
    unsigned char buf[256];
    int i;
    for (i = 0; i < 256; ++i) buf[i] = 0;
    buf[0] = 'E'; buf[1] = 'O'; buf[2] = 'S'; buf[3] = 'S';
    buf[4] = SET_VER;
    buf[5] = (unsigned char)s_themeIdx;
    buf[6] = (unsigned char)s_bgmOn;               /* background music on/off */
    {
        int i = 0;
        while (s_bgmPath[i] && i < EOS_BGM_PATH_MAX - 1) { buf[7 + i] = (unsigned char)s_bgmPath[i]; ++i; }
        buf[7 + i] = 0;                            /* NUL-terminated track path [7..230] */
    }
    buf[SET_FAN_MODE_OFF] = (unsigned char)(s_fanManual ? 1 : 0);
    buf[SET_FAN_PCT_OFF] = (unsigned char)s_fanPercent;
    buf[SET_AUTOBOOT_TIMEOUT_OFF] = (unsigned char)s_autoBootTimeout;
    buf[SET_THEME_SOURCE_OFF] = (unsigned char)s_customThemeSource;
    buf[SET_THEME_NAMELEN_OFF] = (unsigned char)s_customThemeNameLen;
    buf[SET_THEME_HASH_OFF + 0] = (unsigned char)(s_customThemeHash & 0xFF);
    buf[SET_THEME_HASH_OFF + 1] = (unsigned char)((s_customThemeHash >> 8) & 0xFF);
    buf[SET_THEME_HASH_OFF + 2] = (unsigned char)((s_customThemeHash >> 16) & 0xFF);
    buf[SET_THEME_HASH_OFF + 3] = (unsigned char)((s_customThemeHash >> 24) & 0xFF);
    buf[SET_EOS_FLAGS_OFF] = (unsigned char)((s_systemCardOn ? SET_EOS_SYSTEM_CARD : 0)
        | ((s_menuLayout << SET_EOS_LAYOUT_SHIFT) & SET_EOS_LAYOUT_MASK));
    buf[SET_DRIVE_SETUP_OFF] = (unsigned char)s_driveSetup;
    putSum(buf);
    return writePage(EOS_SETTINGS_BANK, buf);
}

// Reset ONLY the user settings (theme, background track, ...) to defaults and
// persist to the settings bank (0xC). The bank table is not
// touched, so a reset never disturbs flashed BIOSes.
int Config_ResetSettings(void)
{
    s_themeIdx = 0;
    s_bgmOn = 0;
    s_bgmPath[0] = 0;
    s_fanManual = 0;
    s_fanPercent = 20;
    s_autoBootTimeout = 5;
    s_customThemeSource = EOS_THEME_SOURCE_BUILTIN;
    s_customThemeNameLen = 0;
    s_customThemeHash = 0;
    s_systemCardOn = 1;
    s_menuLayout = 0;
    s_driveSetup = EOS_DRIVE_NODVD_LEGACY;
    return Config_SaveSettings();
}

// Load settings. If there are none, keep the defaults.
static void loadSettings(void)
{
    unsigned char buf[256];
    int rc;
    s_customThemeSource = EOS_THEME_SOURCE_BUILTIN;
    s_customThemeNameLen = 0;
    s_customThemeHash = 0;
    s_systemCardOn = 1;
    s_menuLayout = 0;
    s_driveSetup = EOS_DRIVE_NODVD_LEGACY;
    rc = Flash_ReadPage(EOS_SETTINGS_BANK, 0, buf);
    if (rc != EOS_FLASH_OK) return;
    if (!(buf[0] == 'E' && buf[1] == 'O' && buf[2] == 'S' && buf[3] == 'S')) return;
    if (buf[4] < 1 || !sumOk(buf)) return;
    s_themeIdx = buf[5];
    if (s_themeIdx < 0 || s_themeIdx > CFG_THEME_MAX) s_themeIdx = 0;
    if (buf[4] >= 2) {
        int i;
        s_bgmOn = buf[6] ? 1 : 0;
        for (i = 0; i < EOS_BGM_PATH_MAX - 1 && buf[7 + i]; ++i) s_bgmPath[i] = (char)buf[7 + i];
        s_bgmPath[i] = 0;
    }
    if (buf[4] >= 3) {
        int pct = (int)buf[SET_FAN_PCT_OFF];
        s_fanManual = buf[SET_FAN_MODE_OFF] ? 1 : 0;
        if (pct < 20 || pct > 100) pct = 20;
        pct = ((pct + 2) / 5) * 5;
        if (pct < 20) pct = 20;
        if (pct > 100) pct = 100;
        s_fanPercent = pct;
    }
    if (buf[4] >= 4) {
        int seconds = (int)buf[SET_AUTOBOOT_TIMEOUT_OFF];
        if (seconds < 2 || seconds > 30) seconds = 5;
        s_autoBootTimeout = seconds;
    }
    if (buf[4] >= 5) {
        int src = (int)buf[SET_THEME_SOURCE_OFF];
        int n = (int)buf[SET_THEME_NAMELEN_OFF];
        unsigned int h = (unsigned int)buf[SET_THEME_HASH_OFF + 0]
            | ((unsigned int)buf[SET_THEME_HASH_OFF + 1] << 8)
            | ((unsigned int)buf[SET_THEME_HASH_OFF + 2] << 16)
            | ((unsigned int)buf[SET_THEME_HASH_OFF + 3] << 24);
        if (src == EOS_THEME_SOURCE_HDD && n > 0) {
            s_customThemeSource = src;
            s_customThemeNameLen = n;
            s_customThemeHash = h;
        }
    }
    if (buf[4] >= 6) {
        unsigned char flags = buf[SET_EOS_FLAGS_OFF];
        s_systemCardOn = (flags & SET_EOS_SYSTEM_CARD) ? 1 : 0;
        s_menuLayout = (flags & SET_EOS_LAYOUT_MASK) >> SET_EOS_LAYOUT_SHIFT;
    }
    if (buf[4] >= 7) {
        int ds = (int)buf[SET_DRIVE_SETUP_OFF];
        if (ds >= EOS_DRIVE_HDD_DVD && ds <= EOS_DRIVE_DUAL_HDD) s_driveSetup = ds;
    }
}

void Config_SetThemeIdx(int idx)
{
    if (idx < 0) idx = 0;
    if (idx > CFG_THEME_MAX) idx = CFG_THEME_MAX;
    s_themeIdx = idx;
    s_customThemeSource = EOS_THEME_SOURCE_BUILTIN;
    s_customThemeNameLen = 0;
    s_customThemeHash = 0;
    Config_SaveSettings();         /* persists ONLY the settings block (bank 0xC) */
}

// Boot entry: bank list, then settings.
int Config_Load(void)
{
    EosLayout lay;
    int ok = Desc_Load(&lay);
    Bank_Refresh();
    loadSettings();
    return ok ? 0 : -1;
}
