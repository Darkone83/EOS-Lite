#include "progress.h"
#include "driver/rmt_tx.h"
#include "soc/soc_caps.h"
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#else
#define DRAM_ATTR
#endif

static rmt_channel_handle_t tx;
static rmt_encoder_handle_t copy;
static bool available;

// The transfer reads a frame after rmt_transmit returns, so use two in turn.
// Each MSB-first symbol lasts 13 ticks at 10 MHz.
static DRAM_ATTR rmt_symbol_word_t frame[2][24];

void led_init(void)
{
    const rmt_tx_channel_config_t channel={
        .clk_src=RMT_CLK_SRC_DEFAULT,.gpio_num=8,.resolution_hz=10000000,
        .mem_block_symbols=SOC_RMT_MEM_WORDS_PER_CHANNEL,.trans_queue_depth=1
    };
    const rmt_copy_encoder_config_t options={};
    if(rmt_new_tx_channel(&channel,&tx)!=ESP_OK ||
       rmt_new_copy_encoder(&options,&copy)!=ESP_OK || rmt_enable(tx)!=ESP_OK) return;
    available=true;
}
bool indicate(unsigned rgb)
{
    static unsigned turn;
    if(!available) return false;
    rmt_symbol_word_t *const f=frame[turn^=1];
    for(unsigned i=0;i<24;i++){
        const bool one=rgb>>(23-i)&1;
        f[i]=(rmt_symbol_word_t){.level0=1,.duration0=one ? 8 : 4,.level1=0,.duration1=one ? 5 : 9};
    }
    const rmt_transmit_config_t once={.loop_count=0,.flags.queue_nonblocking=1};
    return rmt_transmit(tx,copy,f,sizeof frame[0],&once)==ESP_OK;
}
