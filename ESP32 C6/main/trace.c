#include <stdio.h>
#include <stddef.h>
#include "esp_partition.h"
#include "trace.h"
#include "transport.h"

// Only blank entries are written, so nothing is ever erased or overwritten.
enum { ENTRY=512, ENTRIES=128 };
trace_t trace;

// r0.12.1 and earlier kept traces at the end of the stage partition, 0x5F0000.
// They are still read, because they show which reply timing works.
static bool area(bool old,const esp_partition_t **p,uint32_t *at)
{
    const esp_partition_t *t=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,0x43,"trace");
    const esp_partition_t *more=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,0x44,"more");
    const esp_partition_t *stage=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,0x42,"stage");
    const bool split=t && more;
    *p=!old && split ? t : split ? more : stage;
    *at=!old && split ? 0 : split ? 0xf0000 : 0x1f0000;
    return *p && (*p)->size>=*at+ENTRY*ENTRIES && (split || !old);
}
bool trace_save(void)
{
    const esp_partition_t *p;
    uint32_t at;
    if(!area(false,&p,&at)) return false;
    static uint32_t entry[ENTRY/4];
    for(unsigned i=0;i<ENTRIES;i++){
        if(esp_partition_read(p,at+i*ENTRY,entry,ENTRY)!=ESP_OK) return false;
        bool blank=true;
        for(unsigned k=0;k<ENTRY/4;k++) if(entry[k]!=UINT32_MAX) blank=false;
        if(!blank) continue;
        trace.magic=TRACE_MAGIC;
        trace.bytes=sizeof trace;
        return esp_partition_write(p,at+i*ENTRY,&trace,sizeof trace)==ESP_OK;
    }
    return false;
}
static void hex(const char *name,const uint8_t *b,unsigned n)
{
    printf("  %s",name);
    for(unsigned i=0;i<n;i++) printf(" %02x",b[i]);
    printf("\n");
}
// Printing can block for tens of milliseconds, so stop when the console starts.
#define STOP_IF_ON() do{ if(transport_console_on()) return; }while(0)

static void show(const char *title,const trace_t *t)
{
    const evidence_t *e=&t->evidence;
    STOP_IF_ON();
    printf("TRACE %s\n  bench",title);
    for(unsigned i=0;i<8;i++) printf(" %u",t->bench[i]);
    printf("\n  early=%lu capture_at=%ld served=%lu last=%05lx flags=%03lx faults=%lu armed_us=%lu releases=%lu\n",
           (unsigned long)t->early,t->capture_at==0xffffff ? -1L : (long)t->capture_at,(unsigned long)t->served,(unsigned long)t->last,
           (unsigned long)t->flags,(unsigned long)t->faults,(unsigned long)t->armed_us,(unsigned long)t->releases);
    STOP_IF_ON();
    printf("  reads");
    for(unsigned i=0;i<t->reads && i<TRACE_READS;i++) printf(" %05lx",(unsigned long)t->offset[i]);
    printf("\n");
    if(t->magic==TRACE_MAGIC_071) return;  // older evidence layout
    STOP_IF_ON();
    printf("  events=%lu rejects=%lu skips=%lu jumps=%lu next=%05lx\n",(unsigned long)e->events,
           (unsigned long)e->rejects,(unsigned long)e->skips,(unsigned long)e->jumps,(unsigned long)e->next);
    printf("  attempts=%lu (setting:replies)",(unsigned long)t->attempts);
    for(unsigned k=0;k<t->attempts && k<TRACE_ATTEMPTS;k++)
        printf(" %lu:%lu",(unsigned long)t->attempt[k].early,(unsigned long)t->attempt[k].served);
    printf("\n");
    if(t->bytes>offsetof(trace_t,bank) || t==&trace)
        printf("  bank=%lu EF=%02lx EE=%02lx LFRAME#=%s%s\n",(unsigned long)(t->bank&255),
               (unsigned long)(t->bank>>8&255),(unsigned long)(t->bank>>16&255),
               t->bank>>24&1 ? "connected" : "never high",t->bank>>25&1 ? " recovery mode" : "");
    if(t->bytes>offsetof(trace_t,reset_ms) || t==&trace) printf("  last reset %lu ms\n",(unsigned long)t->reset_ms);
    if(t->bytes>offsetof(trace_t,release_cycles) || t==&trace) printf("  release to scan %lu cycles\n",(unsigned long)t->release_cycles);
    STOP_IF_ON();
    for(unsigned i=0;i<e->events && i<14;i++)
        printf("  event type %x port %02x%02x data %02x at reply %lu\n",e->event[i].type,e->event[i].port[1],
               e->event[i].port[0],e->event[i].data,(unsigned long)e->event[i].reply);
    for(unsigned i=0;i<e->rejects && i<3;i++) hex("reject",e->reject[i],12);
    for(unsigned i=0;i<e->skips && i<4;i++)
        printf("  skipped %lu before %05lx at reply %lu\n",(unsigned long)(e->skip[i].offset>>24),
               (unsigned long)(e->skip[i].offset&0xfffff),(unsigned long)e->skip[i].reply);
    STOP_IF_ON();
    for(unsigned i=e->jumps>16 ? e->jumps-16 : 0;i<e->jumps;i++)
        printf("  jump to %05lx at reply %lu\n",(unsigned long)e->jump[i%16].offset,(unsigned long)e->jump[i%16].reply);
}
void trace_scores(score_t score[4])
{
    static trace_t t;
    for(unsigned old=0;old<2;old++){
    const esp_partition_t *p;
    uint32_t at;
    if((old && (score[0].attempts+score[1].attempts+score[2].attempts+score[3].attempts)) ||
       !area(old,&p,&at)) continue;
    for(unsigned i=0;i<ENTRIES;i++){
        if(esp_partition_read(p,at+i*ENTRY,&t,sizeof t)!=ESP_OK || t.magic==UINT32_MAX) break;
        if(t.magic==TRACE_MAGIC_071 && t.capture_at==0xffffff && t.early<4){
            // One total covers every reset in that power-on.
            score[t.early].served+=t.served;
            score[t.early].attempts+=t.releases ? t.releases : 1;
        }else if(t.magic==TRACE_MAGIC){
            for(unsigned k=0;k<t.attempts && k<TRACE_ATTEMPTS;k++) if(t.attempt[k].early<4){
                score[t.attempt[k].early].served+=t.attempt[k].served;
                score[t.attempt[k].early].attempts++;
            }
        }
    }
    }
}
void trace_print(void)
{
    show("current power-on",&trace);
    const esp_partition_t *p;
    uint32_t at;
    if(!area(false,&p,&at)) return;
    static trace_t old;
    for(unsigned i=0;i<ENTRIES;i++){
        STOP_IF_ON();
        if(esp_partition_read(p,at+i*ENTRY,&old,sizeof old)!=ESP_OK) return;
        if(old.magic==UINT32_MAX) break;
        if(old.magic!=TRACE_MAGIC && old.magic!=TRACE_MAGIC_071) continue;
        char title[24];
        snprintf(title,sizeof title,"saved %u",i+1);
        show(title,&old);
    }
    printf("TRACE end\n");
    fflush(stdout);
}
