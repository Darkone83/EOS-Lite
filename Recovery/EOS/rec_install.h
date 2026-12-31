// rec_install.h -- check an image, and write it to the board.
//
// The console menu and the web page share one 2 MiB buffer in RAM, so an image
// from the web page never needs a hard drive.
//
// RXDK / MSVC2003 / C89: declarations before statements, no CRT.
#pragma once

#define REC_VERSION    "0.2.0"
#define REC_IMAGE_MAX  (2 * 1024 * 1024)
#define REC_SLOTS      12       // most banks that a board can have. See Rec_Slots.
#define REC_NAME       16

extern unsigned char g_image[REC_IMAGE_MAX];

// Only one side can use the buffer at a time. Returns 1 if it is yours now.
enum { REC_NOBODY = 0, REC_CONSOLE, REC_WEB };
int  Rec_Claim(int who);
void Rec_Release(int who);

// ---- images -----------------------------------------------------------------
// A packed loader is always 2 MiB. A BIOS is 256 KiB, 512 KiB, or 1 MiB.
enum { REC_BAD = 0, REC_LOADER, REC_BIOS };
// Check the image in the buffer. A BIOS that repeats itself is stored once, so
// *len can get smaller. If the result is REC_BAD, Rec_Why says what is wrong.
int         Rec_Check(int* len);
const char* Rec_Why(void);
// Something that the user has to know before a loader goes on this board, or "".
// The install is still possible.
const char* Rec_Warning(void);

// ---- banks 1 to 12 ----------------------------------------------------------
typedef struct {
    int  used;                  // 1 = holds a BIOS, or part of one
    int  first;                 // slot where that BIOS starts
    int  bytes;                 // its size
    char name[REC_NAME + 1];
} RecBank;

// Read the bank table. This is also the command that tells the firmware that
// recovery runs, so call it early.
int  Rec_Refresh(void);         // 1 = the board answers
int  Rec_Slots(void);           // 12, or 4 with older firmware or partitions
void Rec_Bank(int slot, RecBank* out);
int  Rec_SlotOk(int slot, int len);         // 512 KiB needs an even slot, and 1 MiB slot 0, 4, or 8
int  Rec_Replaces(int slot, int len, char* out, int cap);  // names of the BIOSes it overwrites
int  Rec_Reason(void);          // EOS_WHY_ value, or 0 after a loader was installed
int  Rec_LoaderBroken(void);    // 1 = the loader is missing or didn't start

// ---- write ------------------------------------------------------------------
// Each returns 1 if it worked. Rec_Message then says what happened.
int  Rec_InstallLoader(void);
// powerOn = 1: this bank starts when the console turns on, instead of the loader.
int  Rec_InstallBios(int slot, int len, const char* name, int powerOn);

const char* Rec_Message(void);
int  Rec_Job(void);             // counts installs, so the screen notices one from the web page
int  Rec_JobWorked(void);
const char* Rec_JobTitle(void);

// Start what the last install wrote, or, if there was none, the power-on bank.
void Rec_Restart(void);         // returns only if it failed
