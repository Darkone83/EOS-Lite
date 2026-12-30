#include "sdkconfig.h"
#include <stdio.h>
#include "driver/usb_serial_jtag.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "banks.h"
#include "commands.h"
#include "recovery.h"
#include "serial.h"
#include "driver/gpio.h"

#if defined(CONFIG_ESP_INT_WDT) || defined(CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU0)
#error Use a fresh r0.14.4 configuration. The boot stream has no interrupt service deadline.
#endif
#if !CONFIG_IDF_TARGET_ESP32C6 || CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ != 160 || defined(CONFIG_PM_ENABLE)
#error This implementation needs the ESP32-C6 at a fixed 160 MHz
#endif

#include "progress.h"
#include "esp_timer.h"
#include "transport.h"
#include "trace.h"
static portMUX_TYPE bus_lock = portMUX_INITIALIZER_UNLOCKED;

enum { BUTTON=9 };             // BOOT on the module
enum { PRESS_US=300000, RECOVERY_US=5000000, SHOW_US=2000000, WARN_US=10000000, SETTLED_US=300000 };

static unsigned scaled(uint32_t rgb)
{
    const unsigned k=banks_brightness();
    return (rgb>>16&255)*k/255<<16 | (rgb>>8&255)*k/255<<8 | (rgb&255)*k/255;
}
// Recovery mode: once round the color wheel in four seconds. The LED can only
// change when the scan pauses, so expect about six steps a second.
static unsigned rainbow(int64_t now)
{
    const unsigned at=(unsigned)(now/1000%4000)*1536/4000, part=at&255, up=part, down=255-part;
    switch(at>>8){
    case 0: return scaled(0xff0000 | up<<8);
    case 1: return scaled(down<<16 | 0xff00);
    case 2: return scaled(0xff00 | up);
    case 3: return scaled(down<<8 | 0xff);
    case 4: return scaled(up<<16 | 0xff);
    default: return scaled(0xff0000 | down);
    }
}
// 0xEE uses one bit per color.
static unsigned xbox_color(void)
{
    const unsigned v=bus_ctl.ee;
    return scaled((v&1 ? 0xff0000u : 0) | (v&2 ? 0xff00u : 0) | (v&4 ? 0xffu : 0));
}

static void startup_error(unsigned code)
{
    static const char *const why[]={
        "", "partitions", "no BIOS in any bank",
        "GPIO setup", "", "LAD mux readback"
    };
    transport_hold_d0(false);         // let the console boot its own BIOS
    indicate(START_ERROR);
    for (;;) {
        if (usb_serial_jtag_is_connected()) {
            printf("EOS Lite 0.14.4 STARTUP %u: %s\n",code,why[code]);
            fflush(stdout);
        }
        vTaskDelay(pdMS_TO_TICKS(1200));
    }
}

void app_main(void)
{
    transport_hold_d0(true);
    commands_start();
    transport_bridge_init();
    unsigned error=banks_start();
    if (!error) error=transport_start();
    if (error) { led_init(); startup_error(error); return; }
    bool led_ready=false;
    unsigned saves=0, saved_reads=0;
    uint32_t flags=0;
    read_peaks_t peaks={0};
    unsigned last=UINT32_MAX;
    int64_t quiet_since=esp_timer_get_time(), next_led=0, next_print=0;
    const int64_t led_start=quiet_since+100000;
    int64_t pressed_at=0, show_until=0;
    unsigned show=0;
    if(transport_bridge() && !recovery_active()){  // no image to start
        show=START_ERROR;
        show_until=quiet_since+WARN_US;    // the LED waits until the loader runs
    }
    bool handled=false;
    const gpio_config_t button={.pin_bit_mask=1ull<<BUTTON,.mode=GPIO_MODE_INPUT,.pull_up_en=GPIO_PULLUP_ENABLE};
    gpio_config(&button);
    trace.armed_us=(uint32_t)quiet_since;
    for (;;) {
        portENTER_CRITICAL(&bus_lock);
        const uint32_t report=exchange();
        portEXIT_CRITICAL(&bus_lock);
        if (commands_pending()) { bus_ctl.stay=0; commands_run(); quiet_since=esp_timer_get_time(); continue; }
        const unsigned count=report_count(report);
        // Go straight back to the scan after a fault or a reset.
        flags |= report & REPORT_MASK;
        if (count) {
            const completed_t *done=completion_records();
            const unsigned kept=retained_count(count);
            for (unsigned i=0; i<kept && trace.reads<TRACE_READS; i++)
                trace.offset[trace.reads++]=done[i].offset;
            trace.last=done[kept-1].offset;
            if (reply_class(peaks)<XCODE_READS) observe_group(&peaks,done,kept);
        }
        const int64_t now=esp_timer_get_time();
        const bool held=transport_reset_asserted();
        if (count || (report & (DRIVE_FAILED|MISSED_WINDOW|RX_SEEN))) quiet_since=now;
        // Only a held reset, a quiet scan or a stuck bus leaves time for this.
        if (!held && !(report & (QUIET_EXIT|RX_FIFO_FAILED))) continue;
        serial_poll();
        serial_console(transport_console_on());
        const unsigned served=trace.attempt[(trace.attempts-1)%TRACE_ATTEMPTS].served;

        // Press BOOT for 0.3 s to choose the bank for the next power-on. Hold it
        // for 5 s to ask for recovery mode, or to leave it.
        if(gpio_get_level(BUTTON)) {
            if(pressed_at && !handled && now-pressed_at>=PRESS_US && !recovery_active() && banks_next()) {
                show_until=now+SHOW_US;
                show=scaled(banks_color(banks_boot()));
            }
            pressed_at=0;
            handled=false;
        } else if(!pressed_at) pressed_at=now;
        else if(!handled && now-pressed_at>=RECOVERY_US) {
            handled=true;
            const bool ok=recovery_button();
            show_until=ok && (recovery_pending() || transport_bridge()) ? 0 : now+SHOW_US;
            show=ok ? REPLIED : START_ERROR;       // white: normal start. Red: no image.
        }
        if(!held) recovery_idle(now,transport_served(),now-quiet_since,transport_console_on());

        // The loader or other Xbox software owns the LED once it writes a color.
        // Otherwise show progress,
        // then the bank color when the BIOS has loaded.
        unsigned next=milestone(flags,reply_class(peaks),served);
        const uint32_t color=banks_color(bus_ctl.active);
        if(show_until>now) next=show;
        else if(recovery_active() || recovery_pending()) next=rainbow(now);
        else if(transport_stock()) next=0;
        else if(bus_ctl.led_writes) next=scaled(commands_led());
        else if(bus_ctl.ee_writes) next=xbox_color();
        else if(served>=BULK_REPLIES && now-quiet_since>=SETTLED_US && color!=COLOR_UNSET) next=scaled(color);
        if (now>=led_start && next!=last && now>=next_led) {
            if (!led_ready) { led_init(); led_ready=true; }
            next_led=now+1000;
            if (indicate(next)) last=next;
        }
        const bool usb=usb_serial_jtag_is_connected();
        // Writing takes milliseconds, so wait for a long silence outside reset. Save again
        // only if more reads were served since, up to four times.
        if (!held && now-quiet_since>=300000 && !usb && saves<4 && (saves==0 || trace.served!=saved_reads) &&
            (trace.served || trace.faults || trace.evidence.rejects || trace.evidence.events)) {
            trace_save();
            saves++;
            saved_reads=trace.served;
        }
        // Printing takes longer than a warm reset lasts, so never print while the
        // console is on.
        if (usb && now>1500000 && now>=next_print && !transport_console_on()) {
            next_print=now+5000000;
            printf("EOS Lite 0.14.4 ready\n");
            banks_print();
            trace_print();
        }
    }
}
