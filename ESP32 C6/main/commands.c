#include <string.h>
#include "banks.h"
#include "commands.h"
#include "recovery.h"
#include "esp_partition.h"
#include "esp_rom_crc.h"
#include "esp_system.h"

enum { VERSION_MAJOR=0, VERSION_MINOR=14, VERSION_PATCH=3 };
enum { PAGE=256, BLOCK=65536, STAGE=4*BLOCK };

void commands_start(void)
{
    const uint8_t id[]={'E','L',1,VERSION_MAJOR,VERSION_MINOR,VERSION_PATCH};
    memcpy(bus_ctl.reg+REG_ID,id,sizeof id);
    bus_ctl.reg[REG_TRANSFER]=5;
    bus_ctl.reg[REG_RESET]=esp_reset_reason();
}
bool commands_pending(void) { return bus_ctl.reg[REG_STATUS]==STATUS_BUSY; }

unsigned commands_led(void)
{
    const uint8_t *r=bus_ctl.reg+REG_LED_MODE;
    switch(r[0]){
    case 0: return 0;
    case 1: return (unsigned)r[1]<<16 | r[2]<<8 | r[3];
    case 3: return 0x8000ff;      // the other modes are EOS presets
    case 4: return 0xff00ff;
    default: return 0xffffff;
    }
}

static uint32_t get_crc(void)
{
    const uint8_t *r=bus_ctl.reg+REG_CRC;
    return r[0] | r[1]<<8 | r[2]<<16 | (uint32_t)r[3]<<24;
}
static void put_crc(uint32_t v)
{
    for(unsigned i=0;i<4;i++) bus_ctl.reg[REG_CRC+i]=v>>8*i;
}

static bool same(const area_t *a,uint32_t at,const uint8_t *want,uint32_t bytes)
{
    static uint8_t got[1024];
    for(uint32_t k=0;k<bytes;k+=sizeof got)
        if(esp_partition_read(a->part,a->offset+at+k,got,sizeof got)!=ESP_OK ||
           memcmp(got,want+k,sizeof got)) return false;
    return true;
}

static uint8_t commit(const area_t *a,uint32_t at,const uint8_t *from)
{
    if(at%BLOCK || a->bytes-at<BLOCK) return ERR_ARGUMENT;
    if(same(a,at,from,BLOCK)) return ERR_NONE;       // a repeated command
    if(esp_partition_erase_range(a->part,a->offset+at,BLOCK)!=ESP_OK) return ERR_ERASE;
    if(esp_partition_write(a->part,a->offset+at,from,BLOCK)!=ESP_OK) return ERR_WRITE;
    return same(a,at,from,BLOCK) ? ERR_NONE : ERR_VERIFY;
}

static uint8_t flash_crc(unsigned id)
{
    static uint8_t part[1024];
    uint32_t bytes=bus_ctl.table[id].base ? bus_ctl.table[id].mask+1 : 0;
    uint32_t crc=0;
    area_t a;
    if(id==ID_LOADER) bytes=1<<20;
    if(id==ID_MORE) bytes=banks_more_bytes();
    if(!bytes || !banks_area(id,false,&a) || bytes>a.bytes) return ERR_ARGUMENT;
    for(uint32_t k=0;k<bytes;k+=sizeof part){
        if(esp_partition_read(a.part,a.offset+k,part,sizeof part)!=ESP_OK) return ERR_READ;
        crc=esp_rom_crc32_le(crc,part,sizeof part);
    }
    put_crc(crc);
    return ERR_NONE;
}

static uint8_t run(uint8_t *page)
{
    const unsigned op=bus_ctl.reg[REG_OP], id=bus_ctl.reg[REG_BANK]&15;
    const uint32_t at=(bus_ctl.reg[REG_PAGE_LO] | (bus_ctl.reg[REG_PAGE_HI]&31)<<8)*PAGE;
    if(op==OP_SYNC) return banks_prepare(id) ? ERR_NONE : ERR_ARGUMENT;
    if(op==OP_CRC){
        uint32_t crc;
        if(!banks_crc(id,&crc)) return ERR_ARGUMENT;
        put_crc(crc);
        return ERR_NONE;
    }
    if(op==OP_CRC_FLASH) return flash_crc(id);
    if((op==OP_PROGRAM || op==OP_STAGE) && bus_ctl.reg[REG_CHECK] &&
       esp_rom_crc32_le(0,page,PAGE)!=get_crc()) return ERR_CRC;
    if(op==OP_STAGE){
        memcpy(banks_stage()+at%STAGE,page,PAGE);
        return ERR_NONE;
    }
    if(id==ID_TABLE){
        if(at>PAGE) return ERR_ARGUMENT;
        if(op==OP_READ){
            if(!banks_table_read(at/PAGE,page)) return ERR_ARGUMENT;
            put_crc(esp_rom_crc32_le(0,page,PAGE));
            return ERR_NONE;
        }
        // A new table replaces the old one only after it is stored, so there is
        // nothing to erase first.
        if(op==OP_PROGRAM) return banks_table_write(at/PAGE,page) ? ERR_NONE : ERR_TABLE;
        return op==OP_ERASE ? ERR_NONE : ERR_ARGUMENT;
    }
    area_t a;
    if(!banks_area(id,op!=OP_READ && op!=OP_LOAD,&a) || at>=a.bytes) return ERR_ARGUMENT;
    switch(op){
    case OP_READ:
        if(esp_partition_read(a.part,a.offset+at,page,PAGE)!=ESP_OK) return ERR_READ;
        put_crc(esp_rom_crc32_le(0,page,PAGE));
        return ERR_NONE;
    case OP_PROGRAM:
        if(esp_partition_write(a.part,a.offset+at,page,PAGE)!=ESP_OK) return ERR_WRITE;
        return ERR_NONE;
    case OP_COMMIT: {
        const uint8_t *from=banks_stage()+at%STAGE/BLOCK*BLOCK;
        if(bus_ctl.reg[REG_CHECK] && esp_rom_crc32_le(0,from,BLOCK)!=get_crc()) return ERR_CRC;
        const uint8_t e=commit(&a,at,from);
        if(!e && id==ID_LOADER && !at && banks_loader_written()) recovery_repaired();
        return e;
    }
    case OP_LOAD:
        if(a.bytes-at<STAGE) return ERR_ARGUMENT;
        return esp_partition_read(a.part,a.offset+at,banks_stage(),STAGE)==ESP_OK ? ERR_NONE : ERR_READ;
    case OP_ERASE: {
        const uint32_t from=bus_ctl.reg[REG_BLOCK] ? at/BLOCK*BLOCK : 0;
        uint32_t bytes=bus_ctl.reg[REG_BLOCK] ? BLOCK : 4*BLOCK;
        if(bytes>a.bytes-from) bytes=a.bytes-from;
        const bool ok=esp_partition_erase_range(a.part,a.offset+from,bytes)==ESP_OK;
        if(id==ID_LOADER) banks_loader_written();
        return ok ? ERR_NONE : ERR_ERASE;
    }
    default: return ERR_ARGUMENT;
    }
}

void commands_run(void)
{
    recovery_alive();
    uint8_t error=ERR_NONE;
    if(bus_ctl.index==REG_RELOAD) banks_refresh();
    else error=run(bus_ctl.page);
    const uint8_t s=error ? STATUS_DONE|STATUS_REFUSED : STATUS_DONE;
    bus_ctl.reg[REG_ERROR]=error;
    bus_ctl.reg[REG_GO]=s;
    bus_ctl.reg[REG_STATUS]=s;
}
