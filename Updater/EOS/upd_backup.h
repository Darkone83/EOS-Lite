// upd_backup.h -- save the board to a folder on the hard drive, and put it back.
//
//   E:\EOS Lite Backups\Backup 01\
//       Bank 05 Cerbios.bin   one file per BIOS, as it was flashed
//       Recovery bank.bin
//       Loader.bin            a packed 2 MiB image that can be installed again
//       Board.eos             bank table, loader settings, and checksums
//
// Board.eos is written last, so a folder without it isn't complete.
//
// RXDK / MSVC2003 / C89: declarations before statements, no CRT.
#pragma once

#define BKP_ROOT  "E:\\EOS Lite Backups"
#define BKP_MAX   99

// title is what happens now, for the progress screen.
void Backup_OnStep(void (*cb)(const char* title, int permille));

int  Backup_List(int* numbers, int cap);        // complete backups, oldest first
int  Backup_BankCount(int number);              // BIOSes in it, or -1 if it can't be read

// Each returns 1 if it worked. Backup_Text then says what happened.
int  Backup_Create(void);
int  Backup_Check(int number);          // read and check every file. Changes nothing.
int  Backup_Restore(int number);        // replaces every bank. Not the loader.
int  Backup_Delete(int number);
int  Backup_OneBank(int bankIndex);     // to BKP_ROOT itself
const char* Backup_Text(void);
