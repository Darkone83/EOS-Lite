// eos_bank.cpp -- see eos_bank.h.
//
// To start a bank:
//     prepare it                 ; a 256 KiB bank is copied to the board's SRAM
//     out 0xEF, <bank>           ; select, which survives the warm reset
//     clear the PIC NO_ANIMATION bit and release the front LED
//     PIC power command RESET    ; hardware warm reset
//
// RXDK / MSVC2003: declarations before statements, no CRT string functions.
#include "eos_bank.h"
#include "eos_descriptor.h"
#include "eos_flash.h"
#include "xboxinternals.h"   // PIC scratch/LED/power registers

struct EosBank {
    unsigned char ef;
    char          name[EOS_BANK_NAMELEN];
    unsigned char occupied;
    unsigned char size_code;
    unsigned char auto_boot;
};

static const unsigned char k_ef[EOS_BANK_MAX] = { 0x1, 0x3, 0x4, 0x5, 0x6, EOS_EF_RECOVERY };
static const char* const k_name[EOS_BANK_MAX] = { "EOS Lite Loader", "Bank 1", "Bank 2", "Bank 3", "Bank 4", "Recovery" };
static EosBank s_banks[EOS_BANK_MAX];
static int     s_ready = 0;
static unsigned int s_crc[EOS_BANK_MAX];
static unsigned char s_crcOk[EOS_BANK_MAX];

static void forgetCrcs(void)
{
    int i;
    for (i = 0; i < EOS_BANK_MAX; ++i) s_crcOk[i] = 0;
}

static void copyName(char* dst, const char* src)
{
    int i = 0;
    for (; src[i] && i < EOS_BANK_NAMELEN - 1; ++i) dst[i] = src[i];
    dst[i] = 0;
}

void Bank_Refresh(void)
{
    EosLayout lay;
    int i, st;
    Desc_Load(&lay);
    for (i = 0; i < EOS_BANK_MAX; ++i) {
        s_banks[i].ef = k_ef[i];
        s_banks[i].occupied = 0;
        s_banks[i].size_code = EOS_BANK_SIZE_256K;
        s_banks[i].auto_boot = 0;
        copyName(s_banks[i].name, k_name[i]);
    }
    s_banks[0].occupied = 1;
    for (i = 0; i < EOS_DESC_SLOTS; ++i) {
        st = lay.slot[i].state;
        if (st != EOS_SLOT_NATIVE && st != EOS_SLOT_ANCHOR) continue;
        s_banks[i + 1].occupied = 1;
        s_banks[i + 1].size_code = lay.slot[i].sizeCode;
        s_banks[i + 1].auto_boot = (unsigned char)(lay.autoEf == k_ef[i + 1] ? 1 : 0);
        if (lay.name[i][0]) copyName(s_banks[i + 1].name, lay.name[i]);
    }
    if (lay.recUsed) {
        s_banks[5].occupied = 1;
        s_banks[5].size_code = (unsigned char)lay.recSize;
        if (lay.name[EOS_DESC_SLOTS][0]) copyName(s_banks[5].name, lay.name[EOS_DESC_SLOTS]);
    }
    s_ready = 1;
}

static int okIdx(int idx)
{
    if (!s_ready) Bank_Refresh();
    return idx >= 0 && idx < EOS_BANK_MAX;
}

int Bank_Save(void)
{
    EosLayout lay;
    int i, rc;
    if (!s_ready) Bank_Refresh();
    Desc_Load(&lay);
    lay.autoEf = 0;
    for (i = 1; i < EOS_BANK_MAX; ++i) {
        if (!s_banks[i].occupied) { lay.name[i - 1][0] = 0; continue; }
        copyName(lay.name[i - 1], s_banks[i].name);
        if (s_banks[i].auto_boot) lay.autoEf = s_banks[i].ef;
    }
    rc = Desc_Save(&lay);
    Bank_Refresh();                     // show what the board really holds
    return rc;
}

int Bank_Count(void) { return EOS_BANK_MAX; }

const char* Bank_Name(int idx) { return okIdx(idx) ? s_banks[idx].name : ""; }

int Bank_IndexForEf(unsigned char ef)
{
    int i;
    for (i = 0; i < EOS_BANK_MAX; ++i) if (k_ef[i] == ef) return i;
    return -1;
}

unsigned char Bank_Ef(int idx) { return (idx >= 0 && idx < EOS_BANK_MAX) ? k_ef[idx] : 0x1; }

void Bank_SetName(int idx, const char* name)
{
    if (okIdx(idx) && idx > 0) copyName(s_banks[idx].name, name);
}

int Bank_Occupied(int idx) { return okIdx(idx) && s_banks[idx].occupied; }
int Bank_SizeCode(int idx) { return okIdx(idx) ? s_banks[idx].size_code : EOS_BANK_SIZE_256K; }
int Bank_Bytes(int sizeCode) { return (256 * 1024) << sizeCode; }

int Bank_IsAutoBoot(int idx) { return Bank_Occupied(idx) && s_banks[idx].auto_boot; }

void Bank_SetAutoBoot(int idx, int enabled)
{
    int i;
    if (!okIdx(idx)) return;
    if (enabled && (!s_banks[idx].occupied || idx < 1 || idx > EOS_DESC_SLOTS)) return;
    if (enabled) for (i = 0; i < EOS_BANK_MAX; ++i) s_banks[i].auto_boot = 0;
    s_banks[idx].auto_boot = (unsigned char)(enabled ? 1 : 0);
}

int Bank_AutoBootIndex(void)
{
    int i;
    for (i = 1; i <= EOS_DESC_SLOTS; ++i) if (Bank_IsAutoBoot(i)) return i;
    return -1;
}

int Bank_IsBoot(int idx) { return Bank_Ef(idx) == 0x1; }
int Bank_IsLocked(int idx) { return Bank_IsBoot(idx); }

int Bank_LaunchCount(void)
{
    int i, n = 0;
    for (i = 1; i < EOS_BANK_MAX; ++i) if (Bank_Occupied(i)) ++n;
    return n;
}

int Bank_LaunchIndex(int n)
{
    int i;
    for (i = 1; i < EOS_BANK_MAX; ++i) if (Bank_Occupied(i) && n-- == 0) return i;
    return -1;
}

// ---- flash and delete ---------------------------------------------------------
static void freeSlots(EosLayout* lay, int slot)
{
    int k, span = 1;
    if (lay->slot[slot].state == EOS_SLOT_ANCHOR) span = Desc_SlotsFor(lay->slot[slot].sizeCode);
    for (k = slot; k < slot + span && k < EOS_DESC_SLOTS; ++k) {
        lay->slot[k].state = EOS_SLOT_FREE;
        lay->slot[k].sizeCode = EOS_SZC_256K;
    }
    lay->name[slot][0] = 0;
    lay->color[slot] = 0xFFFFFFu;
    if (lay->autoEf == 0x3 + slot) lay->autoEf = 0;
}

static void useSlots(EosLayout* lay, int slot, int code)
{
    int k;
    lay->slot[slot].state = (unsigned char)(code ? EOS_SLOT_ANCHOR : EOS_SLOT_NATIVE);
    lay->slot[slot].sizeCode = (unsigned char)code;
    for (k = 1; k < Desc_SlotsFor(code); ++k) lay->slot[slot + k].state = EOS_SLOT_SHADOW;
}

// First free place for a 512 KiB or 1 MiB BIOS. If two free slots are not a
// pair, move the 256 KiB bank that is in the way. -1 = no room.
static int findRoom(EosLayout* lay, int code, int* rc)
{
    int need = Desc_SlotsFor(code), at, k, ok, a = -1, b = -1, from;
    unsigned int color;
    char name[EOS_BANK_NAMELEN];
    int autoOn;

    *rc = EOS_BANK_ERR_SPACE;
    for (at = 0; at < EOS_DESC_SLOTS; at += need) {
        ok = 1;
        for (k = at; k < at + need; ++k) if (lay->slot[k].state != EOS_SLOT_FREE) ok = 0;
        if (ok) { *rc = EOS_BANK_OK; return at; }
    }
    if (need != 2 || Desc_FreeSlots(lay) < 2) return -1;
    for (k = 0; k < EOS_DESC_SLOTS; ++k) {
        if (lay->slot[k].state != EOS_SLOT_FREE) continue;
        if (a < 0) a = k; else b = k;
    }
    from = a ^ 1;                       // the other half of the first free slot's pair
    *rc = Flash_CopyBank(0x3 + from, 0x3 + b);
    if (*rc != EOS_FLASH_OK) return -1;
    color = lay->color[from];
    copyName(name, lay->name[from]);
    autoOn = lay->autoEf == 0x3 + from;
    freeSlots(lay, from);
    useSlots(lay, b, EOS_SZC_256K);
    lay->color[b] = color;
    copyName(lay->name[b], name);
    if (autoOn) lay->autoEf = 0x3 + b;
    *rc = Desc_Save(lay);
    return *rc == EOS_FLASH_OK ? (a & 2) : -1;
}

static EosLayout s_unlisted;
static int unlist(void) { return Desc_Save(&s_unlisted); }

static char s_failed[80] = "";
static void copyText(char* dst, const char* src)
{
    int i = 0;
    for (; src[i] && i < (int)sizeof(s_failed) - 1; ++i) dst[i] = src[i];
    dst[i] = 0;
}

int Bank_Flash(int idx, const unsigned char* data, int len, const char* name, int* outIdx)
{
    static const unsigned int k_color[5] = { 0x0040FF, 0x30FF00, 0xFFD000, 0xFF00E0, 0xFF6000 };
    EosLayout lay;
    int code, slot, i, same, any, rc, wasUsed;
    unsigned int color;

    if (outIdx) *outIdx = idx;
    if (!okIdx(idx) || Bank_IsLocked(idx)) return EOS_BANK_ERR_LOCKED;
    if (len != Bank_Bytes(0) && len != Bank_Bytes(1) && len != Bank_Bytes(2)) return EOS_BANK_ERR_SIZE;
    while (len > Bank_Bytes(0)) {       // store repeated data once
        same = 1;
        for (i = 0; i < len / 2; ++i) if (data[i] != data[len / 2 + i]) { same = 0; break; }
        if (!same) break;
        len /= 2;
    }
    same = 1; any = 0;
    // The Xbox starts with the X-codes at 0x80. The last 512 bytes can be blank,
    // because the MCPX boot ROM hides them.
    for (i = 0x80; i < 0x90; ++i) { if (data[i] != 0xFF) same = 0; if (data[i]) any = 1; }
    if (same || !any) return EOS_BANK_ERR_BLANK;
    code = len == Bank_Bytes(0) ? 0 : len == Bank_Bytes(1) ? 1 : 2;

    Desc_Load(&lay);
    if (Bank_Ef(idx) == EOS_EF_RECOVERY) {
        slot = EOS_DESC_SLOTS;
        wasUsed = lay.recUsed;
        color = lay.color[slot];
        lay.recUsed = 0;
    }
    else {
        slot = idx - 1;
        if (code) {
            slot = findRoom(&lay, code, &rc);
            if (slot < 0) return rc;
        }
        else if (lay.slot[slot].state == EOS_SLOT_ANCHOR || lay.slot[slot].state == EOS_SLOT_SHADOW)
            return EOS_BANK_ERR_SHARED;
        wasUsed = lay.slot[slot].state != EOS_SLOT_FREE;
        color = lay.color[slot];
        i = lay.autoEf;
        if (wasUsed) freeSlots(&lay, slot);
        if (i == 0x3 + slot) lay.autoEf = i;        // replacing a bank keeps auto-boot
    }
    forgetCrcs();
    // Never leave a half-written bank in the list. The old one stays listed until
    // the new data has arrived.
    s_unlisted = lay;
    if (s_unlisted.autoEf == 0x3 + slot) s_unlisted.autoEf = 0;
    rc = Flash_WriteImage(slot == EOS_DESC_SLOTS ? EOS_EF_RECOVERY : 0x3 + slot, data, len, wasUsed ? unlist : 0);
    if (rc != EOS_FLASH_OK) {
        // Keep the message, because these commands replace it.
        copyText(s_failed, Bank_Error(rc));
        Flash_Prepare(0x1);
        Bank_Refresh();
        return EOS_BANK_ERR_FLASH;
    }

    if (slot == EOS_DESC_SLOTS) { lay.recUsed = 1; lay.recSize = code; }
    else useSlots(&lay, slot, code);
    lay.color[slot] = color == 0xFFFFFFu ? k_color[slot] : color;
    copyName(lay.name[slot], name ? name : "");
    rc = Desc_Save(&lay);
    Flash_Prepare(0x1);                 // the transfer used the loader's SRAM copy
    Bank_Refresh();
    if (outIdx) *outIdx = slot + 1;
    return rc;
}

int Bank_Delete(int idx)
{
    EosLayout lay;
    int slot, code, rc;
    forgetCrcs();
    if (!okIdx(idx) || Bank_IsLocked(idx)) return EOS_BANK_ERR_LOCKED;
    Desc_Load(&lay);
    slot = idx - 1;
    if (Bank_Ef(idx) == EOS_EF_RECOVERY) {
        if (!lay.recUsed) return EOS_BANK_ERR_EMPTY;
        code = lay.recSize;
        lay.recUsed = 0;
        lay.recSize = 0;
        lay.name[slot][0] = 0;
        lay.color[slot] = 0xFFFFFFu;
    }
    else {
        while (slot > 0 && lay.slot[slot].state == EOS_SLOT_SHADOW) --slot;
        if (lay.slot[slot].state == EOS_SLOT_FREE) return EOS_BANK_ERR_EMPTY;
        code = lay.slot[slot].sizeCode;
        freeSlots(&lay, slot);
    }
    rc = Desc_Save(&lay);
    Bank_Refresh();
    if (rc != EOS_FLASH_OK) return rc;
    return Flash_EraseRange(slot == EOS_DESC_SLOTS ? EOS_EF_RECOVERY : 0x3 + slot, Bank_Bytes(code));
}

unsigned int Bank_Crc(int idx)
{
    if (!Bank_Occupied(idx) || !Flash_CanCrc()) return 0;
    if (!s_crcOk[idx]) {
        if (Flash_BankCrc(Bank_Ef(idx), 0, &s_crc[idx]) != EOS_FLASH_OK) return 0;
        s_crcOk[idx] = 1;
    }
    return s_crc[idx];
}

const char* Bank_Error(int rc)
{
    switch (rc) {
    case EOS_BANK_OK:          return "Done";
    case EOS_BANK_ERR_LOCKED:  return "The loader bank is protected";
    case EOS_BANK_ERR_SIZE:    return "BIOS must be 256 KB, 512 KB, or 1 MB";
    case EOS_BANK_ERR_BLANK:   return "No startup code at 0x80, so this is not a BIOS";
    case EOS_BANK_ERR_SHARED:  return "A larger BIOS uses this bank: delete it first";
    case EOS_BANK_ERR_SPACE:   return "Not enough free banks: delete one first";
    case EOS_BANK_ERR_COPY:    return "The board's copy of this bank is wrong. Try again";
    case EOS_BANK_ERR_FLASH:   return s_failed;
    case EOS_BANK_ERR_EMPTY:   return "This bank is empty";
    case EOS_FLASH_REFUSED:
        return Flash_Present() ? Flash_Explain("Board refused: ") : "EOS Lite firmware not found";
    case EOS_FLASH_TIMEOUT:    return Flash_Explain("Board not answering: ");
    case EOS_FLASH_OLD:        return "Update the board firmware to 0.11.0 or later";
    case EOS_FLASH_VERIFY:     return Flash_Explain("Data differs: ");
    }
    return "Unexpected error";
}

// --- clean BIOS reboot handoff -------------------------------------------------
// The PIC scratch register survives a warm reset. Bit 0x04 explicitly suppresses
// the boot animation, so preserve every other scratch flag but clear that one.
// Then release the LED override and issue the direct PIC/SMC warm reset.
static void reboot_to_firmware(void)
{
    DWORD scratch;

    scratch = 0;
    if (HalReadSMBusByte(SMBDEV_PIC16L, PIC16L_CMD_SCRATCH_REGISTER, &scratch) == 0) {
        HalWriteSMBusByte(SMBDEV_PIC16L, PIC16L_CMD_SCRATCH_REGISTER,
            scratch & ~((DWORD)SCRATCH_REGISTER_BITVALUE_NO_ANIMATION));
    }

    // Release any loader-requested front-panel LED override so the SMC / next
    // BIOS owns the Xbox LED state after the warm handoff.
    HalWriteSMBusByte(SMBDEV_PIC16L, PIC16L_CMD_LED_MODE, 0x00);

    // Direct hardware warm reset: PIC power command 0x02, subcommand 0x01.
    HalWriteSMBusByte(SMBDEV_PIC16L, PIC16L_CMD_POWER, POWER_SUBCMD_RESET);

    // The SMC should assert reset within milliseconds; never fall through.
    for (;;) {}
}

void Bank_SetResting(void)
{
    Flash_Select(0x01);
}

int Bank_LaunchStock(void)
{
    if (!Flash_CanBootStock()) return EOS_FLASH_REFUSED;
    if (!Flash_RequestStock(1)) { Flash_RequestStock(0); return EOS_FLASH_TIMEOUT; }
    reboot_to_firmware();               // no return
    return EOS_FLASH_OK;
}

int Bank_Launch(int idx)
{
    unsigned char ef = Bank_Ef(idx);
    unsigned int flash, served;
    int rc;
    if (!Bank_Occupied(idx)) return EOS_BANK_ERR_EMPTY;
    rc = Flash_Prepare(ef);
    if (rc != EOS_FLASH_OK) return rc;
    // Compare what the board is about to serve with what is in flash.
    if (Flash_CanCrc()) {
        rc = Flash_BankCrc(ef, 0, &flash);
        if (rc == EOS_FLASH_OK) rc = Flash_BankCrc(ef, 1, &served);
        if (rc != EOS_FLASH_OK) return rc;
        if (flash != served) return EOS_BANK_ERR_COPY;
    }
    if (!Flash_Select(ef)) { Bank_SetResting(); return EOS_FLASH_TIMEOUT; }
    reboot_to_firmware();               // no return
    return EOS_FLASH_OK;
}
