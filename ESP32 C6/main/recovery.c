#include <stdio.h>
#include "banks.h"
#include "commands.h"
#include "esp_partition.h"
#include "recovery.h"
#include "transport.h"

// The board loses power with the console, so the request and the failure score
// are in flash: a log of 32-bit entries in one sector. The last one counts. A
// loader that starts at the first try writes nothing.
enum { LOG=0x4000, LOG_BYTES=4096, MARK=0x5243 };
typedef struct { uint8_t score; bool wanted; } state_t;

static const esp_partition_t *part;
static unsigned next_entry;
static state_t now_, saved, before;
static bool installed, active, missing;
static bool bridge;                 // read at each power-on, so the bus scan never waits for it
static uint8_t why;
static bool loader_runs, alive, counted;
static int64_t began;

static void publish(void)
{
    // For Xbox software: bit 0 recovery mode runs, bit 1 its image is installed,
    // bit 2 it starts at the next power-on, bits 4 to 6 the reason.
    bus_ctl.reg[REG_RECOVERY]=active | installed<<1 | recovery_pending()<<2 | (active ? why<<4 : 0);
}

void recovery_load(const void *log,bool image)
{
    static uint32_t entry[LOG_BYTES/4];
    part=log;
    installed=image;
    if(esp_partition_read(part,LOG,entry,sizeof entry)!=ESP_OK) return;
    while(next_entry<LOG_BYTES/4 && entry[next_entry]!=UINT32_MAX) next_entry++;
    if(next_entry && entry[next_entry-1]>>16==MARK)
        now_=(state_t){.score=(uint8_t)entry[next_entry-1],.wanted=entry[next_entry-1]>>8&1};
    saved=now_;
}

static bool save(void)
{
    if(now_.score==saved.score && now_.wanted==saved.wanted) return true;
    const uint32_t v=(uint32_t)MARK<<16 | now_.wanted<<8 | now_.score;
    uint32_t check;
    if(next_entry>=LOG_BYTES/4){
        if(esp_partition_erase_range(part,LOG,LOG_BYTES)!=ESP_OK) return false;
        next_entry=0;
    }
    const uint32_t at=LOG+4*next_entry++;          // never write an entry twice
    if(esp_partition_write(part,at,&v,sizeof v)!=ESP_OK ||
       esp_partition_read(part,at,&check,sizeof check)!=ESP_OK || check!=v) return false;
    saved=now_;
    return true;
}

bool recovery_pending(void)
{
    return installed && !active && (now_.wanted || now_.score>=FAIL_LIMIT || bridge);
}

static void enter(uint8_t reason)
{
    active=true;
    why=reason;
}

void recovery_power_on(bool loader_missing)
{
    active=false;
    missing=loader_missing;
    bridge=transport_bridge();
    bus_ctl.reg[REG_NEXT]=0;
    if(installed){
        // The bridge comes first and needs nothing from flash but the image. A warm
        // reset can still leave recovery, to try a repair with the bridge closed.
        if(bridge) enter(WHY_BRIDGE);
        else if(now_.wanted) enter(WHY_BUTTON);
        else if(missing) enter(WHY_NO_LOADER);
        else if(now_.score>=FAIL_LIMIT) enter(WHY_FAILED);
    }
    publish();
}

static void fail(uint32_t served)
{
    if(!loader_runs || active || alive || counted || !served) return;
    counted=true;
    now_.score+=served>=LOADED_READS ? FAIL_LOADED : FAIL_EARLY;
    if(now_.score>FAIL_LIMIT) now_.score=FAIL_LIMIT;
}

// Runs while reset is held. Nobody can tell a power-off from a warm reset yet,
// so keep the old score.
uint8_t recovery_reset(uint32_t served)
{
    before=now_;
    uint8_t start=START_SAME;
    fail(served);
    const uint8_t id=bus_ctl.active, next=bus_ctl.reg[REG_NEXT];
    const bool own=id==ID_BOOT || id==ID_XBE || id==ID_XENIUM_RECOVERY;
    bus_ctl.reg[REG_NEXT]=0;
    if(next==NEXT_RECOVERY && installed){
        enter(WHY_SOFTWARE);
        start=START_CHOOSE;
    }else if(next==NEXT_NORMAL){
        now_=(state_t){0};
        active=false;
        start=START_CHOOSE;
    }else if(active && !own){                      // it started a BIOS
        active=false;
        start=id;
    }else if(!active && installed && now_.score>=FAIL_LIMIT && own){
        enter(WHY_FAILED);
        start=START_CHOOSE;
    }
    publish();
    return start;
}

void recovery_undo_reset(void) { now_=before; }

void recovery_begin(bool loader,int64_t now)
{
    loader_runs=loader;
    alive=counted=false;
    began=now;
}

void recovery_alive(void)
{
    if(!loader_runs || alive) return;
    alive=true;
    // Recovery mode was asked for once. After failures, it stays until a loader
    // is written, or until the user leaves it.
    if(active) now_.wanted=false;
    else now_=(state_t){.wanted=now_.wanted};
    publish();
}

void recovery_repaired(void)
{
    now_=(state_t){0};
    missing=false;
    save();
    publish();
}

bool recovery_button(void)
{
    if(!installed) return false;
    if(active || recovery_pending()) now_=(state_t){0};   // changed their mind
    else now_.wanted=true;
    save();
    publish();
    return true;
}

// Called when the bus is quiet and reset is released.
void recovery_idle(int64_t now,uint32_t served,int64_t quiet_us,bool console_on)
{
    if(console_on && served>=LOADED_READS ? now-began>=ALIVE_US : console_on && quiet_us>=GAVE_UP_US) fail(served);
    // A failed try that a good one follows isn't worth a write. A cleared score is:
    // recovery can start a BIOS instead of the loader, and a BIOS sends no command.
    const bool cleared=!now_.score && !now_.wanted;
    if(quiet_us>=300000 && (cleared || alive || (counted && now-began>=GAVE_UP_US))) save();
    publish();
}

void recovery_print(void)
{
    static const char *const words[]={"","button","failed starts","no loader","Xbox software","bridge"};
    printf("RECOVERY MODE image=%s active=%s%s%s score=%u/%u requested=%s\n",installed ? "yes" : "no",
           active ? "yes, " : "no",active ? words[why] : "",recovery_pending() ? ", starts next" : "",
           now_.score,FAIL_LIMIT,now_.wanted ? "yes" : "no");
}
