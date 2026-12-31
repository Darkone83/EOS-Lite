// eos_flash.h -- EOS Lite flash commands, over ports 0xEC and 0xED.
//
// Write a register number to 0xEC, then read or write its value at 0xED. This is
// the EOS protocol. EOS Lite adds a few registers so that this driver can check
// every write, because one processor both answers the LPC bus and writes flash.
// While it erases or programs, it does not answer, and reads return 0xFF. The
// driver then stays off the bus and asks again after a pause.
//
// Areas, by bank number:
//   0x3-0x6  banks 1 to 4 (four 256 KiB slots that share 1 MiB)
//   0xB      the loader's 1 MiB
//   16-23    banks 5 to 12 (eight 256 KiB slots that share 2 MiB)
//   0xF      bank table
//   0x1,0x2  what runs now: in recovery mode, this program. Read only.
//
// RXDK / MSVC2003 / C89: declarations before statements, no CRT.
#pragma once

// First number for banks 5 to 12. The board's table uses the same numbers.
#define EOS_AREA_MORE      16
#define EOS_LOADER_AREA    0x0B
#define EOS_LOADER_BYTES   (1024 * 1024)

#define EOS_FLASH_OK        0
#define EOS_FLASH_REFUSED  -1   // not allowed, or no EOS Lite firmware
#define EOS_FLASH_TIMEOUT  -2   // the board stopped answering
#define EOS_FLASH_VERIFY   -3   // flash does not hold what was written
#define EOS_FLASH_OLD      -4   // the firmware is older than r0.11.0

// 1 if the board answers as EOS Lite. Checked once.
int Flash_Present(void);
// Firmware version as "x.y.z", or "not found".
const char* Flash_Version(void);

// what, then the last command, area, page, and the step that failed. For example:
// "Board not answering: program 3 page 12 (buffer)".
const char* Flash_Explain(const char* what);

int Flash_ReadPage(int bankEf, int page, unsigned char* out256);
// Program one page that is already erased. For the bank table and settings.
int Flash_ProgramPage(int bankEf, int page, const unsigned char* data256);
int Flash_EraseBlock(int bankEf, int block);          // one 64 KiB block

// Write a whole image of 256 KiB, 512 KiB, or 1 MiB. Each 256 KiB goes to the
// board's SRAM first, so a failed transfer leaves flash as it was. The board then
// erases, writes, and compares each 64 KiB block itself.
// beforeWrite, if not 0, runs once, after the first transfer and before flash changes.
int Flash_WriteImage(int bankEf, const unsigned char* data, int len, int (*beforeWrite)(void));

// Write the loader's 1 MiB: the second half of a packed 2 MiB image. The board
// can start it only after the last step, so an interrupted write leaves recovery
// mode in charge. Needs r0.13.0.
int Flash_CanWriteLoader(void);
int Flash_WriteLoader(const unsigned char* data);

// Called with 0 to 1000 while an image is sent.
void Flash_OnProgress(void (*cb)(int permille));

// CRC-32, as in ZIP files.
unsigned int Flash_Crc(const unsigned char* data, int len);
// Port transfers that had to be repeated since the last Flash_WriteImage began.
int Flash_Retries(void);

// Get a bank ready to start. A 256 KiB bank is copied to SRAM. Refused if the
// bank is empty.
int Flash_Prepare(int bankEf);
// CRC-32 of a bank, from flash or (served = 1) as the Xbox gets it. Needs r0.11.2.
int Flash_BankCrc(int bankEf, int served, unsigned int* crc);
int Flash_CanCrc(void);
// 1 if the firmware knows banks 5 to 12 (r0.14.0 or later).
int Flash_CanMore(void);
// Select a bank for the next warm reset. Returns 1 if the board accepted it. For
// banks 5 to 12, call Flash_Prepare first, because that chooses which one.
int Flash_Select(int bankEf);

// The firmware's recovery status. Bit 0: recovery mode runs. Bits 4 to 6: why.
#define EOS_WHY_BUTTON     1
#define EOS_WHY_FAILED     2
#define EOS_WHY_NO_LOADER  3
int Flash_RecoveryStatus(void);
// Leave recovery mode at the next reset. The power-on bank then starts.
int Flash_NextNormal(void);
