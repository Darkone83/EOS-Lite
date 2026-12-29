#pragma once
#include <stdint.h>

// Order the four reply settings by mean replies per attempt, best first.
// Untried settings follow the ones that worked at least now and then, but come
// before the ones that never did, so that every setting gets a turn even if the
// console gives up after three attempts. Ties go 1, 2, 0, 3.
typedef struct { uint64_t served; uint32_t attempts; } score_t;
enum { NEVER_WORKED=5000 };       // mean replies. Loading a kernel takes 262144.
static inline uint64_t rank_value(const score_t *s)
{
    const uint64_t mean=s->attempts ? s->served/s->attempts : 0;
    return !s->attempts ? NEVER_WORKED : mean<NEVER_WORKED ? mean : mean+1;
}
static inline void rank_settings(const score_t score[4],uint8_t order[4])
{
    static const uint8_t start[4]={1,2,0,3};
    for(unsigned i=0;i<4;i++){
        const uint8_t e=start[i];
        const uint64_t value=rank_value(&score[e]);
        unsigned k=i;
        for(;k;k--){
            if(rank_value(&score[order[k-1]])>=value) break;
            order[k]=order[k-1];
        }
        order[k]=e;
    }
}
