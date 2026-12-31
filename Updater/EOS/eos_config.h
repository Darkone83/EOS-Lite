// eos_config.h -- loader settings, stored on the board in their own flash block.
// Bank names, sizes, and colors are in the bank table. See eos_descriptor.h.
#pragma once

#define EOS_SETTINGS_BANK 0x0C

// Read the bank list and settings. Returns 0 if the board has a bank table.
int Config_Load(void);
int Config_SaveSettings(void);
int Config_PageOk(const unsigned char* page256);   // 1 = a settings page with a correct checksum
int Config_ResetSettings(void);   // settings only. Banks are not touched.

// --- persisted loader settings ----------------------------------------------
#define EOS_THEME_SOURCE_BUILTIN 0
#define EOS_THEME_SOURCE_HDD     1
int  Config_GetThemeIdx(void);
void Config_SetThemeIdx(int idx);   // clamps, selects built-in, persists settings only

// Custom theme selection. The settings page stores source + a compact,
// case-insensitive identity of the folder name; the media stores the assets.
int  Config_GetCustomThemeSource(void);
int  Config_CustomThemeMatches(const char* folder);
int  Config_SetCustomTheme(int source, const char* folder);

// Background music (persisted in the settings block). Enable flag + one selected
// track path. Setters persist immediately (settings bank only).
#define EOS_BGM_PATH_MAX 224
int         Config_GetBgmOn(void);
void        Config_SetBgmOn(int on);
const char* Config_GetBgmPath(void);
void        Config_SetBgmPath(const char* path);

// Fan control (persisted in settings bank). Auto is the backward-compatible
// default. Manual percent is retained even while Auto is selected so returning
// to Manual restores the user's last requested duty.
int  Config_GetFanManual(void);
int  Config_GetFanPercent(void);
int  Config_SetFan(int manualMode, int percent);

// BIOS auto-boot countdown. The target itself is a per-bank flag in the bank
// table; only this timeout lives in the settings block. Range: 2..30 seconds.
int  Config_GetAutoBootTimeout(void);
int  Config_SetAutoBootTimeout(int seconds);

// System info card on the loader menus.
int  Config_GetSystemCardOn(void);
int  Config_SetSystemCardOn(int on);
// Reserved theme layout preference: 0 Classic, 1 Grid, 2 Bubbles 3D, 3 Orbit 3D.
int  Config_GetMenuLayout(void);
int  Config_SetMenuLayout(int layout);
// PrometheOS/Cerbios-compatible IDE topology preference. Stored only in the
// EOS settings bank; callers use the same numeric contract as PrometheOS:
// 0 HDD+DVD, 1 HDD/no-DVD legacy, 2 HDD/no-DVD modern, 3 Dual HDD.
#define EOS_DRIVE_HDD_DVD        0
#define EOS_DRIVE_NODVD_LEGACY   1
#define EOS_DRIVE_NODVD_MODERN   2
#define EOS_DRIVE_DUAL_HDD       3
int  Config_GetDriveSetup(void);
int  Config_SetDriveSetup(int driveSetup);

