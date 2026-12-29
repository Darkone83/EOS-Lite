// upd_image.h -- check a packed loader before it goes on the board, and read
// versions from images, from the board, and from the server.
//
// RXDK / MSVC2003 / C89: declarations before statements, no CRT.
#pragma once

#define UPD_VERSION    "0.1.0"
#define UPD_IMAGE_MAX  (2 * 1024 * 1024)
#define UPD_LOADER_AT  0x100000         // the loader's half of a packed image

extern unsigned char g_image[UPD_IMAGE_MAX];

typedef struct { int major, minor, patch; } UpdVersion;

int  Ver_Compare(const UpdVersion* a, const UpdVersion* b);   // < 0, 0, > 0
void Ver_Text(const UpdVersion* v, char* out);                // up to 12 bytes
int  Ver_Read(const char* text, UpdVersion* out);             // "0.4.0". 1 = OK

// Returns 1 if the update metadata contains a valid version and checksum.
int  Upd_ParseVer(const char* text, int len, UpdVersion* version, unsigned int* crc);

// Check the packed EOS Lite image in g_image. 1 = it can go on this board, and
// version is set. If not, Upd_Why says what is wrong.
int  Upd_CheckLoader(int len, UpdVersion* version);
const char* Upd_Why(void);

// The loader on the board.
enum { UPD_NONE = 0, UPD_UNTAGGED, UPD_TAGGED };
int  Upd_Installed(UpdVersion* version);        // UPD_ value. version is set if tagged
