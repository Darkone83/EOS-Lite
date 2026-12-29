#include <stdio.h>
#include <string.h>
#include "banks.h"
#include "commands.h"
#include "recovery.h"
#include "esp_attr.h"
#include "esp_cpu.h"
#include "esp_partition.h"
#include "esp_rom_crc.h"
#include "freertos/FreeRTOS.h"

// bank0 holds the 2 MiB Xenium image: banks 1 to 4 first, then 0x100000 for a
// loader and 0x180000 for its kernel. Recovery has the first 1 MiB of stage.
enum { SLOT=0x40000, IMAGE=0x200000, RECOVERY_SPACE=0x100000,
       TABLE_A=0x1000, TABLE_B=0x2000, SETTINGS=0x3000,
       LOADER=0x100000, LOADER_BYTES=0x100000 };
bus_ctl_t bus_ctl;

// A 256 KiB power-on bank runs from SRAM. .noinit avoids clearing it first.
static uint8_t rom[SLOT] __attribute__((section(".noinit"),aligned(16)));
static bank_table_t table;
static bank_more_t more;
static uint8_t served;            // 0 to 7: the bank that ID_MORE serves
static uint8_t rom_served;        // and the one that rom holds, if rom_id is ID_MORE
static bool have_table, copy_b;
static uint8_t boot_id=ID_BOOT;
static uint8_t rom_id;            // bank that rom holds, 0 = none
static bool rom_rescue;           // and it came from the rescue partition
static uint32_t line_cycles;
static const uint8_t ids[BANKS]={3,4,5,6,ID_RECOVERY};
static const esp_partition_t *meta, *store, *stage, *rescue, *extra;
static const uint8_t *image, *spare, *safe, *wide;    // mapped bank0, recovery, rescue, and more

static int slot_of(uint8_t id)
{
    for(int i=0;i<BANKS;i++) if(ids[i]==id) return i;
    return -1;
}
static uint32_t crc_of(const bank_table_t *t)
{
    return esp_rom_crc32_le(0,(const uint8_t *)t,offsetof(bank_table_t,crc));
}
static bool valid(const bank_table_t *t)
{
    return !memcmp(t->magic,"EOSB",4) && t->version==1 && t->slots==4 &&
           !memcmp(t->lite,"LITE",4) && t->lite_version==1 && t->crc==crc_of(t);
}
static bool valid_more(const bank_more_t *m,uint32_t sequence)
{
    return !memcmp(m->magic,"EOSX",4) && m->version==1 && m->slots==MORE && m->sequence==sequence &&
           m->crc==esp_rom_crc32_le(0,(const uint8_t *)m,offsetof(bank_more_t,crc));
}
static void clear_more(void)
{
    memset(&more,0,sizeof more);
    memcpy(more.magic,"EOSX",4);
    more.version=1;
    more.slots=MORE;
    for(unsigned i=0;i<MORE;i++) memset(more.slot[i].rgb,255,3);
}
// The Xbox starts with the X-codes at 0x80, so a BIOS always has data there. The
// last 512 bytes can be blank, because the MCPX boot ROM hides them.
static bool filled(const uint8_t *image)
{
    uint8_t any=0, all=255;
    for(unsigned i=0x80;i<0x90;i++){ any|=image[i]; all&=image[i]; }
    return any && all!=255;
}
static void window(uint8_t id,const uint8_t *base,uint32_t bytes)
{
    bus_ctl.table[id]=(window_t){.mask=bytes-1,.base=base};
}
// One copy is two pages. If the first says that there is a second, a copy without
// it is a write that didn't finish.
static bool read_copy(uint32_t at,bank_table_t *t,bank_more_t *m)
{
    if(esp_partition_read(meta,at,t,sizeof *t)!=ESP_OK || !valid(t)) return false;
    if(esp_partition_read(meta,at+sizeof *t,m,sizeof *m)!=ESP_OK || !valid_more(m,t->sequence)){
        m->slots=0;
        return !t->has_more;
    }
    return true;
}
static void load_table(void)
{
    static bank_table_t b;
    static bank_more_t bm;
    const bool a_ok=read_copy(TABLE_A,&table,&more), b_ok=read_copy(TABLE_B,&b,&bm);
    if(b_ok && (!a_ok || (int32_t)(b.sequence-table.sequence)>0)){ table=b; more=bm; copy_b=true; }
    have_table=a_ok || b_ok;
    if(!have_table || more.slots!=MORE) clear_more();
    if(have_table && table.boot==ID_XENIUM_RECOVERY) table.boot=ID_RECOVERY;  // from r0.8.0
}
// Worst time to fetch a flash line that isn't cached, in CPU cycles.
static void IRAM_ATTR measure_line(void)
{
    portMUX_TYPE lock=portMUX_INITIALIZER_UNLOCKED;
    portENTER_CRITICAL(&lock);
    for(unsigned i=0;i<32;i++){
        const uint32_t t=esp_cpu_get_cycle_count();
        (void)*(const volatile uint8_t *)(image+i*0x2020);
        const uint32_t spent=esp_cpu_get_cycle_count()-t;
        if(spent>line_cycles) line_cycles=spent;
    }
    portEXIT_CRITICAL(&lock);
}

// eos_pack_v2.py puts the unpacked and packed sizes at the start of the XBE area.
static bool loader_at(const uint8_t *at)
{
    uint32_t size[2];
    memcpy(size,at,sizeof size);
    return filled(at+0x80000) && size[0]>=0x10000 && size[0]<=0x400000 &&
           size[1]>=0x1000 && size[1]<=608*1024 && size[1]<size[0];
}
static bool loader_present(void) { return loader_at(image+LOADER); }

// Size of bank 5 + i, or 0 if it is empty.
static uint32_t more_size(unsigned i)
{
    if(!wide || i>=MORE || !have_table) return 0;
    const uint8_t state=more.slot[i].state, size=more.slot[i].size;
    if((state!=1 && state!=2) || size>2 || (i&((1u<<size)-1)) || !filled(wide+i*SLOT)) return 0;
    return SLOT<<size;
}
uint32_t banks_more_bytes(void) { return more_size(bus_ctl.reg[REG_MORE]); }

void banks_refresh(void)
{
    memset(bus_ctl.table,0,sizeof bus_ctl.table);
    const bool from_rescue=recovery_active();
    const uint8_t *own=from_rescue ? safe : image+LOADER;
    const bool loader=loader_at(own);
    if(filled(own+0x80000)) window(ID_BOOT,own+0x80000,SLOT);
    if(loader) window(ID_XBE,own,2*SLOT);
    if(rom_id==ID_BOOT && rom_rescue!=from_rescue) rom_id=0;
    if(rom_id==ID_MORE && rom_served!=served) rom_id=0;
    if(more_size(served)) window(ID_MORE,wide+served*SLOT,more_size(served));
    bus_ctl.reg[REG_MORE_SERVED]=served;
    if(have_table){
        window(7,image,2*SLOT);
        window(8,image+2*SLOT,2*SLOT);
        window(9,image,4*SLOT);
        for(unsigned i=0;i<4;i++){
            const uint32_t at=table.slot[i].base[0] | table.slot[i].base[1]<<8 | table.slot[i].base[2]<<16;
            const uint8_t state=table.slot[i].state, size=table.slot[i].size;
            if((state!=1 && state!=2) || size>2) continue;
            const uint32_t bytes=SLOT<<size;
            if((at&(bytes-1)) || at+bytes>4*SLOT || !filled(image+at)) continue;
            window(ids[i],image+at,bytes);
        }
        if(table.recovery_used && table.recovery_size<=2 && filled(spare))
            window(ID_RECOVERY,spare,SLOT<<table.recovery_size);
    }
    bus_ctl.table[ID_XENIUM_RECOVERY]=bus_ctl.table[ID_RECOVERY];
    if(loader) window(ID_XENIUM_RECOVERY,own+0xc0000,SLOT);

    window_t *w=&bus_ctl.table[rom_id];
    if(rom_id && w->base && w->mask==SLOT-1) w->base=rom;
    else rom_id=0;
    if(bus_ctl.table[bus_ctl.active].base) bus_ctl.now=bus_ctl.table[bus_ctl.active];
}

uint8_t *banks_stage(void)
{
    if(rom_id){
        rom_id=0;
        banks_refresh();              // serve that bank from flash for now
    }
    return rom;
}

// Put a 256 KiB bank in SRAM, the fastest place to serve it from.
static bool prepare(uint8_t id,bool fresh)
{
    banks_refresh();
    const window_t w=bus_ctl.table[id];
    if(!w.base) return false;
    if(w.mask!=SLOT-1 || (rom_id==id && !fresh)) return true;
    rom_id=0;
    banks_refresh();                  // stop using rom before it changes
    area_t a;
    if(!fresh) memcpy(rom,bus_ctl.table[id].base,SLOT);
    else if(!banks_area(id,false,&a) || (id==ID_MORE && bus_ctl.reg[REG_MORE]!=served) ||
            esp_partition_read(a.part,a.offset,rom,SLOT)!=ESP_OK) return false;
    rom_id=id;
    rom_rescue=recovery_active();
    rom_served=served;
    banks_refresh();
    return true;
}
// A command reads flash itself, past the cache, so that a bank that was just
// written can't come back with old data.
bool banks_prepare(uint8_t id)
{
    if(id==ID_MORE){
        if(!banks_more_bytes()) return false;
        served=bus_ctl.reg[REG_MORE];
    }
    return prepare(id,true);
}

// CRC-32 of what the Xbox gets from a bank.
bool banks_crc(uint8_t id,uint32_t *crc)
{
    banks_refresh();
    const window_t w=bus_ctl.table[id];
    if(!w.base || (id==ID_MORE && bus_ctl.reg[REG_MORE]!=served)) return false;
    *crc=esp_rom_crc32_le(0,w.base,w.mask+1);
    return true;
}

// The loader should start, but it isn't there. A power cut during an update
// leaves it like this.
static bool loader_missing(void)
{
    return have_table ? table.boot==ID_BOOT && !loader_present() : !filled(image+LOADER+0x80000);
}
static bool start(uint8_t id)
{
    boot_id=id;
    prepare(id,false);                // called with interrupts off, so no flash driver
    if(!bus_ctl.table[id].base) return false;
    bus_ctl.now=bus_ctl.table[id];
    bus_ctl.active=id;
    bus_ctl.reg[REG_ACTIVE]=id;
    bus_ctl.read[1]=id;
    return true;
}
bool banks_power_on(void)
{
    recovery_power_on(loader_missing());
    if(banks_select_boot()) return true;
    recovery_power_on(true);          // nothing else can start
    return recovery_active() && banks_select_boot();
}
void banks_restart(uint8_t id) { start(id); }
bool banks_loader_written(void)
{
    if(rom_id==ID_BOOT && !rom_rescue) rom_id=0;
    banks_refresh();
    return loader_present();
}

unsigned banks_start(void)
{
    meta=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,0x40,"bank_meta");
    store=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,0x41,"bank0");
    stage=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,0x42,"stage");
    const void *a, *b;
    esp_partition_mmap_handle_t h;
    // Without this partition, everything works except recovery mode.
    rescue=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,0x45,"rescue");
    if(rescue && (rescue->size<LOADER_BYTES ||
       esp_partition_mmap(rescue,0,LOADER_BYTES,ESP_PARTITION_MMAP_DATA,&a,&h)!=ESP_OK)) rescue=NULL;
    safe=rescue ? a : NULL;
    // The same goes for banks 5 to 12.
    extra=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,0x44,"more");
    if(extra && (extra->size<MORE*SLOT ||
       esp_partition_mmap(extra,0,MORE*SLOT,ESP_PARTITION_MMAP_DATA,&a,&h)!=ESP_OK)) extra=NULL;
    wide=extra ? a : NULL;
    if(!meta || !store || !stage || store->size!=IMAGE || stage->size<RECOVERY_SPACE ||
       esp_partition_mmap(store,0,IMAGE,ESP_PARTITION_MMAP_DATA,&a,&h)!=ESP_OK ||
       esp_partition_mmap(stage,0,RECOVERY_SPACE,ESP_PARTITION_MMAP_DATA,&b,&h)!=ESP_OK) return 1;
    image=a;
    spare=b;
    measure_line();
    load_table();
    recovery_load(meta,safe && loader_at(safe));
    bus_ctl.read[0]=0x55;
    return banks_power_on() ? 0 : 2;
}

// Power-on bank: the chosen one, recovery, any other bank, then the loader or
// the BIOS that older versions served. The loader can delete banks, so choose
// again each time.
bool banks_select_boot(void)
{
    uint8_t first=recovery_active() || !have_table ? ID_BOOT : table.boot;
    if(first>=BOOT_MORE && first<BOOT_MORE+MORE){
        served=first-BOOT_MORE;
        first=ID_MORE;
    }
    const uint8_t order[]={first&15,ID_RECOVERY,3,4,5,6,ID_BOOT};
    banks_refresh();
    for(unsigned k=0;k<sizeof order;k++) if(bus_ctl.table[order[k]].base) return start(order[k]);
    for(unsigned i=0;i<MORE;i++) if(more_size(i)){
        served=i;
        return start(ID_MORE);
    }
    return false;                     // keep serving what is there
}
uint8_t banks_boot(void) { return have_table ? table.boot : boot_id; }
uint8_t banks_brightness(void) { return have_table ? table.brightness : 32; }

uint32_t banks_color(uint8_t id)
{
    const int i=slot_of(id), m=id==ID_MORE ? served : id-BOOT_MORE;
    if(!have_table || (i<0 && (m<0 || m>=MORE))) return COLOR_UNSET;
    const uint8_t *c=i<0 ? more.slot[m].rgb : i==RECOVERY ? table.recovery_rgb : table.rgb[i];
    return (uint32_t)c[0]<<16 | c[1]<<8 | c[2];
}

// Store both pages in the older copy, so a power cut leaves one good table.
static bool store_pages(bank_table_t t,const bank_more_t *m)
{
    static struct { bank_table_t t; bank_more_t m; } out, check;
    t.sequence=have_table ? table.sequence+1 : 1;
    out.m=*m;
    out.m.sequence=t.sequence;
    out.m.crc=esp_rom_crc32_le(0,(const uint8_t *)&out.m,offsetof(bank_more_t,crc));
    t.has_more=0;
    for(unsigned i=0;i<MORE;i++) if(m->slot[i].state) t.has_more=1;
    t.crc=crc_of(&t);
    out.t=t;
    const size_t to=copy_b ? TABLE_A : TABLE_B;
    if(esp_partition_erase_range(meta,to,4096)!=ESP_OK ||
       esp_partition_write(meta,to,&out,sizeof out)!=ESP_OK ||
       esp_partition_read(meta,to,&check,sizeof check)!=ESP_OK || memcmp(&out,&check,sizeof out)) return false;
    table=out.t;
    more=out.m;
    copy_b=!copy_b;
    have_table=true;
    return true;
}
static bool store_table(bank_table_t t) { return store_pages(t,&more); }

bool banks_next(void)
{
    static const uint8_t cycle[]={ID_BOOT,3,4,5,6,16,17,18,19,20,21,22,23,ID_RECOVERY};
    if(!have_table) return false;
    unsigned at=0;
    while(at<sizeof cycle && cycle[at]!=table.boot) at++;
    for(unsigned n=0;n<sizeof cycle;n++){
        at=(at+1)%sizeof cycle;
        const uint8_t id=cycle[at];
        if(id>=BOOT_MORE ? !more_size(id-BOOT_MORE) : !bus_ctl.table[id].base || (id==ID_BOOT && !loader_present())) continue;
        if(id==table.boot) return true;
        bank_table_t t=table;
        t.boot=id;
        return store_table(t);
    }
    return false;
}

bool banks_area(uint8_t id,bool write,area_t *a)
{
    if(id>=ID_BANK1 && id<ID_BANK1+4) *a=(area_t){store,(id-ID_BANK1)*SLOT,(4-(id-ID_BANK1))*SLOT};
    else if(id==ID_RECOVERY) *a=(area_t){stage,0,RECOVERY_SPACE};
    else if(id==ID_MORE && wide && bus_ctl.reg[REG_MORE]<MORE)
        *a=(area_t){extra,bus_ctl.reg[REG_MORE]*SLOT,(MORE-bus_ctl.reg[REG_MORE])*SLOT};
    else if(id==ID_SETTINGS) *a=(area_t){meta,SETTINGS,4096};
    else if(id==ID_LOADER) *a=(area_t){store,LOADER,LOADER_BYTES};
    else if(id==ID_BOOT && !write) *a=recovery_active() ? (area_t){rescue,0x80000,SLOT} : (area_t){store,0x180000,SLOT};
    else if(id==ID_XBE && !write) *a=recovery_active() ? (area_t){rescue,0,2*SLOT} : (area_t){store,LOADER,2*SLOT};
    else return false;
    // The SRAM copy of a bank is out of date once its flash changes.
    if(write && id!=ID_SETTINGS && rom_id && (rom_id==ID_BOOT)==(id==ID_LOADER)){
        rom_id=0;
        banks_refresh();
    }
    return true;
}

bool banks_table_read(unsigned number,uint8_t page[256])
{
    if(number==1 && wide) memcpy(page,&more,sizeof more);   // empty banks if there is no table
    else if(number) return false;
    else if(have_table) memcpy(page,&table,sizeof table);
    else memset(page,0xff,sizeof table);
    return true;
}

static bool write_more(const uint8_t page[256])
{
    bank_more_t m;
    memcpy(&m,page,sizeof m);
    if(!wide || !have_table || memcmp(m.magic,"EOSX",4) || m.version!=1 || m.slots!=MORE) return false;
    for(unsigned i=0;i<MORE;){
        const unsigned state=m.slot[i].state, size=m.slot[i].size;
        if(state==0){ i++; continue; }
        if(state>2 || size>2 || (state==1)!=(size==0) || (i&((1u<<size)-1))) return false;
        for(unsigned k=1;k<1u<<size;k++) if(m.slot[i+k].state!=3) return false;
        i+=1u<<size;
    }
    if(!store_pages(table,&m)) return false;
    banks_refresh();
    return true;
}

bool banks_table_write(unsigned number,const uint8_t page[256])
{
    if(number) return number==1 && write_more(page);
    bank_table_t t;
    memcpy(&t,page,sizeof t);
    if(memcmp(t.magic,"EOSB",4) || t.version!=1 || t.slots!=4 || memcmp(t.lite,"LITE",4) ||
       t.lite_version!=1 || t.recovery_used>1 || t.recovery_size>2) return false;
    for(unsigned i=0;i<4;){
        const uint32_t base=t.slot[i].base[0] | t.slot[i].base[1]<<8 | t.slot[i].base[2]<<16;
        const unsigned state=t.slot[i].state, size=t.slot[i].size;
        if(state==0){ i++; continue; }
        if(state>2 || size>2 || (state==1)!=(size==0) || base!=i*SLOT || (i&((1u<<size)-1))) return false;
        for(unsigned k=1;k<1u<<size;k++) if(t.slot[i+k].state!=3) return false;
        i+=1u<<size;
    }
    if(!store_table(t)) return false;
    banks_refresh();
    return true;
}

void banks_print(void)
{
    printf("BANKS table=%s loader=%s power-on=%u serving=%u SRAM=%u flash line=%lu cycles EE=%02x/%lu EF=%02x/%lu reads=%lu\n",
           have_table ? "yes" : "no",loader_present() ? "yes" : "no",banks_boot(),bus_ctl.active,
           rom_id,(unsigned long)line_cycles,
           bus_ctl.ee,(unsigned long)bus_ctl.ee_writes,bus_ctl.read[1],
           (unsigned long)bus_ctl.ef_writes,(unsigned long)bus_ctl.reads);
    recovery_print();
    printf("SERIAL sent=%lu dropped=%lu\n",(unsigned long)bus_ctl.tx_sent,(unsigned long)bus_ctl.tx_lost);
    for(unsigned i=0;i<BANKS;i++){
        const window_t *w=&bus_ctl.table[ids[i]];
        printf("  %s%u ",i==RECOVERY ? "recovery ID " : "bank ID ",ids[i]);
        if(w->base) printf("%lu KiB color %06lx \"%.16s\"\n",(unsigned long)(w->mask+1)/1024,
                           (unsigned long)banks_color(ids[i]),table.name[i]);
        else printf("empty\n");
    }
    for(unsigned i=0;i<MORE;i++) if(more_size(i))
        printf("  bank %u%s %lu KiB color %06lx \"%.16s\"\n",i+5,i==served ? " (ID 14)" : "",(unsigned long)more_size(i)/1024,
               (unsigned long)banks_color(BOOT_MORE+i),more.name[i]);
}
