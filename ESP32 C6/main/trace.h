#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "rank.h"

enum { TRACE_MAGIC=0x32374c45, TRACE_MAGIC_071=0x31374c45, TRACE_ATTEMPTS=5, TRACE_READS=16 };
// Written by stream.S. Keep the offsets in step with the E_ values there.
typedef struct { uint32_t reply, offset; } step_t;
typedef struct {
    uint32_t events, rejects, skips, jumps, next;  // next: offset after the last reply
    struct { uint8_t type, data, port[2]; uint32_t reply; } event[14];
    uint8_t reject[3][12];    // nibbles 1 to 10, replies sent / 16
    step_t skip[4];           // first gaps of 1 to 7 offsets, gap in bits 31:24
    step_t jump[16];          // ring of the last other jumps
} evidence_t;
typedef struct { uint32_t early, served; } attempt_t;  // one per LRESET# release
// r0.7.1 traces have the same layout up to evidence.
typedef struct {
    uint32_t magic, bytes;
    uint16_t bench[8];        // CPU cycles for 16 operations, see trace.S
    uint32_t armed_us;        // app start to first scan
    uint32_t releases;        // LRESET# releases seen while waiting
    uint32_t flags, served, faults, fault_report;
    uint32_t reads, last;     // offsets kept below, and the last one retained
    uint32_t offset[TRACE_READS];
    uint32_t early, capture_at;  // reply setting and captured reply number
    evidence_t evidence;
    uint32_t attempts;
    attempt_t attempt[TRACE_ATTEMPTS];
    uint32_t bank;            // serving ID, last 0xEF, last 0xEE. Added in r0.8.0.
                              // Bit 24: LFRAME# was high at least once. Added in r0.10.0.
                              // Bit 25: recovery mode. Added in r0.13.0.
    uint32_t reset_ms;        // length of the last reset. Added in r0.11.1.
    uint32_t release_cycles;  // from the last reset release to the scan. Added in r0.13.1.
} trace_t;
_Static_assert(offsetof(evidence_t,event)==20 && offsetof(evidence_t,reject)==132 &&
               offsetof(evidence_t,skip)==168 && offsetof(evidence_t,jump)==200,"stream.S offsets");
_Static_assert(sizeof(trace_t)<=512 && sizeof(trace_t)%4==0,"one trace per 512-byte entry");

extern trace_t trace;
void trace_bench(uint16_t *cycles);
void trace_scores(score_t score[4]);  // from r0.7.1 and r0.7.2 traces
bool trace_save(void);    // append to the trace partition
void trace_print(void);
