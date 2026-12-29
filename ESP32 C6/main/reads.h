#pragma once
#include <stdint.h>
#include "window.h"

typedef struct {
    uint32_t offset;  // A17..A0 within the resident Bank 0 window
    uint32_t tick;    // reserved ABI word, always zero
} completed_t;
_Static_assert(sizeof(completed_t)==8,"completion record ABI");
// The idle scan limit and the retained prefix are independent of burst length.
enum { INITIAL_IDLE_GROUPS=2048, PROBE_BUDGET=2048 };
static inline unsigned retained_count(unsigned committed)
{
    return committed<PROBE_BUDGET ? committed : PROBE_BUDGET;
}
enum { NO_REPLY, LOCAL_REPLY, CONFIG_READS, HEADER_READS, XCODE_READS };

// Only maxima survive a call. The parser's current position never does.
typedef struct {
    unsigned seen, config_run, header_run, xcode_run;
} read_peaks_t;

static inline unsigned reply_class(read_peaks_t peaks)
{
    if(peaks.xcode_run==4) return XCODE_READS;
    if(peaks.header_run==4) return HEADER_READS;
    if(peaks.config_run==8) return CONFIG_READS;
    return peaks.seen ? LOCAL_REPLY : NO_REPLY;
}

// Run after LAD release. The reference sequence comes from a v1.4 LPC log.
// Allow the transition from the header straight to Xcodes as well. Only
// consecutive committed records within this exchange can advance a match.
// No time threshold, address filter on service, or assumption about retries.
// These are 18-bit offsets. Aliases and unseen bus traffic remain possible.
static inline void observe_group(read_peaks_t *peaks,const completed_t *records,unsigned count)
{
    if(!count || count>PROBE_BUDGET || peaks->xcode_run==4 || !records) return;
    if(peaks->seen && (count==1 || count<=peaks->config_run)) return;

    uint32_t next=0x70;
    for(unsigned i=0;i<count;i++){
        const uint32_t off=records[i].offset;
        if(next==0x70 && off!=0x70){
            if(off<WINDOW_BYTES) peaks->seen=1;
            continue;
        }
        // A restart at 70 is valid even in the middle of a failed match.
        if(off==0x70) next=0x70;
        if(off!=next && !(next==8 && off==0x80)){
            next=0x70;
            continue;
        }
        next=off+1u;
        if(off>=0x80){
            unsigned n=next-0x80;
            if(n>peaks->xcode_run) peaks->xcode_run=n;
            if(n==4) return;
        }else if(off>=0x70){
            peaks->seen=1;
            unsigned n=next-0x70;
            if(n>peaks->config_run) peaks->config_run=n;
            if(n==8) next=0;
        }else if(off<4){
            if(next>peaks->header_run) peaks->header_run=next;
            if(next==4) next=8;
        }else if(off==0x33){
            next=0x80;
        }
    }
}
