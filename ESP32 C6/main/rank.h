#pragma once
#include <stdint.h>

// Order the four reply settings by mean replies per attempt, best first.
// Untried settings follow the tried ones. Ties go 1, 2, 0, 3.
typedef struct { uint64_t served; uint32_t attempts; } score_t;
static inline void rank_settings(const score_t score[4],uint8_t order[4])
{
    static const uint8_t start[4]={1,2,0,3};
    for(unsigned i=0;i<4;i++){
        const uint8_t e=start[i];
        const uint64_t mean=score[e].attempts ? score[e].served/score[e].attempts+1 : 0;
        unsigned k=i;
        for(;k;k--){
            const score_t *p=&score[order[k-1]];
            if((p->attempts ? p->served/p->attempts+1 : 0)>=mean) break;
            order[k]=order[k-1];
        }
        order[k]=e;
    }
}
