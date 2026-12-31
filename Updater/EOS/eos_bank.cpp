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

static EosBank s_banks[EOS_BANK_MAX];
static int     s_ready = 0;
static int     s_listOk = 0;            // 1 = s_banks shows what the board holds
static unsigned int s_crc[EOS_BANK_MAX];
static unsigned char s_crcOk[EOS_BANK_MAX];

static void forgetCrcs(void)
{
    int i;
    for (i = 0; i < EOS_BANK_MAX; ++i) s_crcOk[i] = 0;
}

// The table's slot for a bank. Recovery is EOS_DESC_SLOTS.
static int slotOf(int idx) { return Desc_ColorSlot(idx); }
static int indexOf(int slot) { return slot == EOS_DESC_SLOTS ? Desc_Slots() + 1 : slot + 1; }

static void copyName(char* dst, const char* src)
{
    int i = 0;
    for (; src[i] && i < EOS_BANK_NAMELEN - 1; ++i) dst[i] = src[i];
    dst[i] = 0;
}

static void defaultName(char* dst, int idx)
{
    if (idx == 0) { copyName(dst, "EOS Lite Loader"); return; }
    if (Bank_IsRecovery(idx)) { copyName(dst, "Recovery"); return; }
    copyName(dst, "Bank ");
    if (idx > 9) { dst[5] = '1'; dst[6] = (char)('0' + idx - 10); dst[7] = 0; }
    else { dst[5] = (char)('0' + idx); dst[6] = 0; }
}

void Bank_Refresh(void)
{
    EosLayout lay;
    int i, st, slot;
    Desc_Load(&lay);
    s_listOk = Desc_Ready();
    for (i = 0; i < EOS_BANK_MAX; ++i) {
        s_banks[i].occupied = 0;
        s_banks[i].size_code = EOS_BANK_SIZE_256K;
        s_banks[i].auto_boot = 0;
        s_banks[i].name[0] = 0;
    }
    for (i = 0; i < Bank_Count(); ++i) {
        s_banks[i].ef = (unsigned char)(i ? Desc_AreaOf(slotOf(i)) : 0x1);
        defaultName(s_banks[i].name, i);
        if (i == 0) { s_banks[i].occupied = 1; continue; }
        slot = slotOf(i);
        if (slot == EOS_DESC_SLOTS) {
            if (!lay.recUsed) continue;
            s_banks[i].size_code = (unsigned char)lay.recSize;
        }
        else {
            st = lay.slot[slot].state;
            if (st != EOS_SLOT_NATIVE && st != EOS_SLOT_ANCHOR) continue;
            s_banks[i].size_code = lay.slot[slot].sizeCode;
            s_banks[i].auto_boot = (unsigned char)(lay.autoEf == s_banks[i].ef ? 1 : 0);
        }
        s_banks[i].occupied = 1;
        if (lay.name[slot][0]) copyName(s_banks[i].name, lay.name[slot]);
    }
    s_ready = 1;
}

static int okIdx(int idx)
{
    if (!s_ready) Bank_Refresh();
    return idx >= 0 && idx < Bank_Count();
}

int Bank_ListOk(void) { return s_listOk; }

// Every change starts here. If the table can't be read, each bank looks empty, and
// index 5 can be recovery instead of bank 5. So never write from such a list, even
// if the table can be read now: the user chose from the wrong one.
static int readList(EosLayout* lay)
{
    int shown = s_ready && s_listOk;
    Desc_Load(lay);
    if (shown && Desc_Ready()) return EOS_BANK_OK;
    Bank_Refresh();
    return EOS_BANK_ERR_LIST;
}

int Bank_Save(void)
{
    EosLayout lay;
    int i, rc = readList(&lay);
    if (rc != EOS_BANK_OK) return rc;
    lay.autoEf = 0;
    for (i = 1; i < Bank_Count(); ++i) {
        if (!s_banks[i].occupied) { lay.name[slotOf(i)][0] = 0; continue; }
        copyName(lay.name[slotOf(i)], s_banks[i].name);
        if (s_banks[i].auto_boot) lay.autoEf = s_banks[i].ef;
    }
    rc = Desc_Save(&lay);
    Bank_Refresh();                     // show what the board really holds
    return rc;
}

int Bank_Count(void) { return Desc_Slots() + 2; }

// XBOX-RGB knows 1 to 4 for banks and 5 for recovery. Banks 5 to 12 follow.
int Bank_EventId(int idx) { return Bank_IsRecovery(idx) ? 5 : idx > 4 ? idx + 1 : idx; }

int Bank_IsRecovery(int idx) { return idx == Desc_Slots() + 1; }

const char* Bank_Name(int idx) { return okIdx(idx) ? s_banks[idx].name : ""; }

unsigned char Bank_Ef(int idx) { return okIdx(idx) ? s_banks[idx].ef : 0x1; }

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
    if (enabled && (!s_banks[idx].occupied || idx < 1 || Bank_IsRecovery(idx))) return;
    if (enabled) for (i = 0; i < EOS_BANK_MAX; ++i) s_banks[i].auto_boot = 0;
    s_banks[idx].auto_boot = (unsigned char)(enabled ? 1 : 0);
}

int Bank_AutoBootIndex(void)
{
    int i;
    for (i = 1; i <= Desc_Slots(); ++i) if (Bank_IsAutoBoot(i)) return i;
    return -1;
}

int Bank_IsBoot(int idx) { return Bank_Ef(idx) == 0x1; }
int Bank_IsLocked(int idx) { return Bank_IsBoot(idx); }

int Bank_LaunchCount(void)
{
    int i, n = 0;
    for (i = 1; i < Bank_Count(); ++i) if (Bank_Occupied(i)) ++n;
    return n;
}

int Bank_LaunchIndex(int n)
{
    int i;
    for (i = 1; i < Bank_Count(); ++i) if (Bank_Occupied(i) && n-- == 0) return i;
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
    if (lay->autoEf == Desc_AreaOf(slot)) lay->autoEf = 0;
}

static void useSlots(EosLayout* lay, int slot, int code)
{
    int k;
    lay->slot[slot].state = (unsigned char)(code ? EOS_SLOT_ANCHOR : EOS_SLOT_NATIVE);
    lay->slot[slot].sizeCode = (unsigned char)code;
    for (k = 1; k < Desc_SlotsFor(code); ++k) lay->slot[slot + k].state = EOS_SLOT_SHADOW;
}

static int isFree(const EosLayout* lay, int at, int count)
{
    int k;
    for (k = at; k < at + count; ++k) if (lay->slot[k].state != EOS_SLOT_FREE) return 0;
    return 1;
}

// Place for a 512 KiB or 1 MiB BIOS: at the chosen slot, or else the first free
// one. If the free slots are not a pair, move a 256 KiB bank that is in the way.
// It stays in its group, so one page of the table changes. -1 = no room.
static int findRoom(EosLayout* lay, int code, int wanted, int* rc)
{
    int need = Desc_SlotsFor(code), at, to, from, first, last;
    unsigned int color;
    char name[EOS_BANK_NAMELEN];
    int autoOn;

    *rc = EOS_BANK_OK;
    if (isFree(lay, wanted - wanted % need, need)) return wanted - wanted % need;
    for (at = 0; at < Desc_Slots(); at += need) if (isFree(lay, at, need)) return at;
    *rc = EOS_BANK_ERR_SPACE;
    if (need != 2) return -1;
    for (at = 0; at < Desc_Slots(); at += 2) {
        // Here, at most one half of any pair is free.
        if (lay->slot[at].state != EOS_SLOT_FREE && lay->slot[at + 1].state != EOS_SLOT_FREE) continue;
        from = lay->slot[at].state == EOS_SLOT_FREE ? at + 1 : at;
        first = at < EOS_DESC_FIRST ? 0 : EOS_DESC_FIRST;
        last = at < EOS_DESC_FIRST ? EOS_DESC_FIRST : EOS_DESC_SLOTS;
        for (to = first; to < last && (to / 2 == at / 2 || lay->slot[to].state != EOS_SLOT_FREE); ++to) {}
        if (to == last) continue;
        *rc = Flash_CopyBank(Desc_AreaOf(from), Desc_AreaOf(to));
        if (*rc != EOS_FLASH_OK) return -1;
        color = lay->color[from];
        copyName(name, lay->name[from]);
        autoOn = lay->autoEf == Desc_AreaOf(from);
        freeSlots(lay, from);
        useSlots(lay, to, EOS_SZC_256K);
        lay->color[to] = color;
        copyName(lay->name[to], name);
        if (autoOn) lay->autoEf = Desc_AreaOf(to);
        *rc = Desc_Save(lay);
        return *rc == EOS_FLASH_OK ? at : -1;
    }
    return -1;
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
    // Recovery is the last one.
    static const unsigned int k_color[EOS_DESC_SLOTS + 1] = { 0x0040FF, 0x30FF00, 0xFFD000, 0xFF00E0,
        0x00C0FF, 0xA855F7, 0x00FFC0, 0xFF3080, 0x0040FF, 0x30FF00, 0xFFD000, 0xFF00E0, 0xFF6000 };
    EosLayout lay;
    int code, slot, i, same, any, rc, wasUsed;
    unsigned int color;

    if (outIdx) *outIdx = idx;
    rc = readList(&lay);
    if (rc != EOS_BANK_OK) return rc;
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
    rc = Desc_CheckNew();
    if (rc != EOS_FLASH_OK) return rc;

    slot = slotOf(idx);
    if (slot == EOS_DESC_SLOTS) {
        wasUsed = lay.recUsed;
        color = lay.color[slot];
        lay.recUsed = 0;
    }
    else {
        if (code) {
            slot = findRoom(&lay, code, slot, &rc);
            if (slot < 0) return rc;
        }
        else if (lay.slot[slot].state == EOS_SLOT_ANCHOR || lay.slot[slot].state == EOS_SLOT_SHADOW)
            return EOS_BANK_ERR_SHARED;
        wasUsed = lay.slot[slot].state != EOS_SLOT_FREE;
        color = lay.color[slot];
        i = lay.autoEf;
        if (wasUsed) freeSlots(&lay, slot);
        if (i == Desc_AreaOf(slot)) lay.autoEf = i;        // replacing a bank keeps auto-boot
    }
    forgetCrcs();
    // Never leave a half-written bank in the list. The old one stays listed until
    // the new data has arrived.
    s_unlisted = lay;
    if (s_unlisted.autoEf == Desc_AreaOf(slot)) s_unlisted.autoEf = 0;
    rc = Flash_WriteImage(Desc_AreaOf(slot), data, len, wasUsed ? unlist : 0);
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
    if (outIdx) *outIdx = indexOf(slot);
    return rc;
}

int Bank_Delete(int idx)
{
    EosLayout lay;
    int slot, code, rc;
    forgetCrcs();
    rc = readList(&lay);
    if (rc != EOS_BANK_OK) return rc;
    if (!okIdx(idx) || Bank_IsLocked(idx)) return EOS_BANK_ERR_LOCKED;
    slot = slotOf(idx);
    if (slot == EOS_DESC_SLOTS) {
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
    return Flash_EraseRange(Desc_AreaOf(slot), Bank_Bytes(code));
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
    case EOS_BANK_ERR_LIST:    return "Can't read the bank list. Nothing was written. Try again";
    case EOS_FLASH_NOLIST:     return "Bank list lost, but banks hold data. Repeat to make a new list";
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
