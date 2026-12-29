// eos_firmware_io.h -- save banks to the HDD and list the saved files.
//
// Each bank goes to its own .bin under E:\Eos\Backups\Firmware, a page at a
// time. To restore one, read the file and pass it to Bank_Flash().
#pragma once

#define FW_OK          0
#define FW_ERR_FILE   -1   // file open/write failure
#define FW_ERR_FLASH  -2   // could not read the bank
#define FW_ERR_SIZE   -3   // the bank is empty

// Dump bank[bankIdx]'s flash to E:\Eos\Backups\Firmware\fw_<name>_<ef>_<sz>_NN.bin
// (NN auto-increments). outPath receives the chosen path. Returns FW_OK.
int Firmware_BackupBank(int bankIdx, char* outPath, int outLen);

// List *.bin firmware backups into names[][64]. Returns count.
int Firmware_ListBackups(char names[][64], int maxN);

// Full path of a file in the backup folder.
void Firmware_Path(const char* fileName, char out[160]);
