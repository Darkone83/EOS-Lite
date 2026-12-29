// eos_theme.h -- the colors that eos_gfx.h uses. Recovery has one theme.
#pragma once
#include <xtl.h>

typedef struct EosTheme {
    const char* name;
    DWORD bg, bg2, panel, accent, glow, white, dim;
} EosTheme;

extern EosTheme g_theme;
