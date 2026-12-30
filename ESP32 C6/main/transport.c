#include "sdkconfig.h"
#include <stddef.h>
#include "transport.h"
#include "progress.h"
#include "trace.h"
#include "banks.h"
#include "commands.h"
#include "recovery.h"
#include "serial.h"
#include "esp_timer.h"
#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_cpu.h"
#include "esp_rom_gpio.h"
#include "esp_rom_sys.h"
#include "hal/dedic_gpio_cpu_ll.h"
#include "soc/gpio_pins.h"
#include "soc/gpio_reg.h"
#include "soc/io_mux_reg.h"
#include "soc/gpio_sig_map.h"
#include "soc/soc.h"

enum { LFRAME=4, BRIDGE=22, D0=18 };
enum { RESET_ASSERTED=1u<<3, HELD_CYCLES=160000*20 };
#define RESTART (UINT32_C(1)<<31)

// The final element absorbs stores after the retained diagnostic prefix fills.
static completed_t records[PROBE_BUDGET+1] __attribute__((section(".noinit"),aligned(8)));
_Static_assert(sizeof(completed_t)==8 && offsetof(completed_t,offset)==0 &&
               PROBE_BUDGET==2048 && REPORT_SHIFT==10,"completion record ABI");
_Static_assert(CSR_GPIO_OEN_USER==0x803 && CSR_GPIO_IN_USER==0x804 &&
               CSR_GPIO_OUT_USER==0x805,"dedicated GPIO ABI");

const completed_t *IRAM_ATTR completion_records(void) { return records; }
bool IRAM_ATTR transport_reset_asserted(void)
{
    return (dedic_gpio_cpu_ll_read_in()&RESET_ASSERTED)!=0;
}

extern uint32_t consume(evidence_t *evidence,completed_t *records,
                        bus_ctl_t *ctl,uint32_t mode);
static uint32_t mode;
static uint8_t order[4];    // reply settings, best first
static bool proven;         // the first one has worked before
static bool was_held;
static int64_t held_since;
static bool powered_down;      // this reset is long, and the power-on bank is ready
static bool reset_handled;     // the warm part of this reset is done
static uint32_t served_before; // replies up to the last reset

enum { STAY=30 };              // quiet periods of 160 ms
enum { WORKED=50000 };         // replies that show that a setting works
// A power-down stops LCLK. EOS uses 150 ms alone to tell it from a warm reset.
enum { POWER_DOWN_US=150000, ANY_RESET_US=2000000 };

static bool stock;             // the onboard BIOS runs, so stay off the bus
static bool lframe_high;

// D0 low makes a 1.0 to 1.5 console boot from LPC. Drive it low or release it,
// never high. It does nothing if D0 is grounded or not wired. The bootloader
// already holds it low, see bootloader_components.
void transport_hold_d0(bool hold)
{
    REG_WRITE(GPIO_OUT_W1TC_REG,1u<<D0);
    REG_WRITE(hold ? GPIO_ENABLE_W1TS_REG : GPIO_ENABLE_W1TC_REG,1u<<D0);
}

// Recovery bridge: a solder bridge from GPIO 22 to ground. It isn't a strapping
// pin, so it can be grounded at power-on. GPIO 17 is serial RX on the carrier.
void transport_bridge_init(void)
{
    const gpio_config_t pin={.pin_bit_mask=1ull<<BRIDGE,.mode=GPIO_MODE_INPUT,.pull_up_en=GPIO_PULLUP_ENABLE};
    gpio_config(&pin);
    esp_rom_delay_us(100);            // the weak pull-up has to charge the trace
}
bool IRAM_ATTR transport_bridge(void)
{
    // Every sample must be low, so noise on an open pin can't start recovery.
    for(unsigned i=0;i<64;i++) if(REG_READ(GPIO_IN_REG)>>BRIDGE&1) return false;
    return true;
}

bool transport_stock(void) { return stock; }

// LCLK runs at 33 MHz while the console is on.
bool IRAM_ATTR transport_console_on(void)
{
    unsigned seen=0;
    for(unsigned i=0;i<64;i++) seen|=1u<<(dedic_gpio_cpu_ll_read_in()&1);
    return seen==3;
}

// The loader asks through a register. XeniumOS and others select bank 0.
static bool stock_wanted(void)
{
    return (bus_ctl.reg[REG_STOCK]&1) || !(bus_ctl.read[1]&15);
}

// Do this while reset is still held, so that the scan starts in time.
static void IRAM_ATTR check_power_down(void)
{
    const int64_t held=esp_timer_get_time()-held_since;
    if(powered_down || !trace.releases || held<POWER_DOWN_US ||
       (held<ANY_RESET_US && transport_console_on())) return;
    powered_down=true;
    stock=false;
    bus_ctl.reg[REG_STOCK]=0;
    serial_powerup();
    if(reset_handled) recovery_undo_reset();
    banks_power_on();
    transport_hold_d0(!stock_wanted());
}

// Do this while reset is held too. It can copy a kernel, which takes up to 10 ms.
static void warm_reset(void)
{
    if(reset_handled || stock || (!trace.releases && !trace.served)) return;
    reset_handled=true;
    const uint8_t start=recovery_reset(trace.served-served_before);
    const uint8_t id=bus_ctl.active;
    // The boot kernel of a loader selects 2 and 10 to read its parts. If it
    // stopped there, go back to its start.
    if(start==START_CHOOSE) banks_select_boot();
    else if(start!=START_SAME) banks_restart(start);
    else if(id==ID_XBE || (id==ID_XENIUM_RECOVERY && bus_ctl.table[ID_XBE].base)) banks_restart(ID_BOOT);
}

static void IRAM_ATTR begin_attempt(void)
{
    // Keep a setting that worked, or that has not been tried yet.
    attempt_t *a=trace.attempt;
    if(trace.attempts){
        const uint32_t served=a[(trace.attempts-1)%TRACE_ATTEMPTS].served;
        if(!served || served>=WORKED) return;
    }
    // The console can give up after three attempts, and it can lose one for other
    // reasons than timing. So try a setting that has worked before twice, and
    // then again after each other one.
    const unsigned n=trace.attempts++;
    const unsigned at=!proven ? n%4 : n<2 || n%2 ? 0 : 1+(n/2-1)%3;
    trace.early=CONFIG_EOS_LAUNCH_EARLY<4 ? CONFIG_EOS_LAUNCH_EARLY : order[at];
    a[n%TRACE_ATTEMPTS]=(attempt_t){.early=trace.early};
    mode=trace.early;
}

static bool route_pins(void)
{
    // Each single write selects the CPU signal and its OE, not inverted. No
    // other component may allocate dedicated GPIO channels in this firmware.
    // Channel 4 is LFRAME#. Its output stays 0, so it is low or released.
    const unsigned mask=GPIO_FUNC0_OUT_SEL_M | GPIO_FUNC0_OUT_INV_SEL_M |
                        GPIO_FUNC0_OEN_SEL_M | GPIO_FUNC0_OEN_INV_SEL_M;
    for(unsigned i=0;i<5;i++){
        const uint32_t reg=GPIO_FUNC0_OUT_SEL_CFG_REG+4*i;
        const uint32_t mux=CPU_GPIO_OUT0_IDX+i;
        REG_WRITE(reg,mux);
        if((REG_READ(reg)&mask)!=mux) return false;
        // LAD uses CSR bits 7:4, so LAD 0 is always the smallest value.
        if(i<4) esp_rom_gpio_connect_in_signal(i,CPU_GPIO_IN4_IDX+i,false);
    }
    esp_rom_gpio_connect_in_signal(14,CPU_GPIO_IN0_IDX,false);
    esp_rom_gpio_connect_in_signal(GPIO_MATRIX_CONST_ZERO_INPUT,CPU_GPIO_IN1_IDX,false);
    esp_rom_gpio_connect_in_signal(GPIO_MATRIX_CONST_ZERO_INPUT,CPU_GPIO_IN2_IDX,false);
    esp_rom_gpio_connect_in_signal(5,CPU_GPIO_IN3_IDX,true);
    return true;
}

unsigned transport_start(void)
{
    REG_WRITE(GPIO_ENABLE_W1TC_REG,15);
    dedic_gpio_cpu_ll_enable_output(0);
    // GPIO 20 is reserved for SERIRQ, pin 16 of the LPC header, through a 22 ohm
    // resistor that is not fitted by default. It is for research: a way for the board
    // to signal the Xbox, for example that a later transport such as wireless
    // controllers has data waiting. Consoles 1.0 to 1.3 accept SERIRQ. 1.4 and 1.6
    // need a modification. The serial port doesn't use it, because it is polled.
    // Don't configure or drive this pin until that work starts: SERIRQ is shared.
    const gpio_config_t pins={.pin_bit_mask=0x2full|(1ull<<14),.mode=GPIO_MODE_INPUT};
    // The weak pull-down shows whether the console really drives LFRAME#.
    const gpio_config_t frame={.pin_bit_mask=1ull<<LFRAME,.mode=GPIO_MODE_INPUT,.pull_down_en=GPIO_PULLDOWN_ENABLE};
    if(gpio_config(&pins)!=ESP_OK || gpio_config(&frame)!=ESP_OK ||
       gpio_set_drive_capability(LFRAME,GPIO_DRIVE_CAP_3)!=ESP_OK) return 3;
    dedic_gpio_cpu_ll_write_all(5);
    if(RV_READ_CSR(CSR_GPIO_OEN_USER)!=0 || dedic_gpio_cpu_ll_read_out()!=5 ||
       !route_pins()) return 5;
    trace_bench(trace.bench);
    trace.capture_at=0xffffff;  // r0.7.1 only
    score_t score[4]={0};
    trace_scores(score);
    rank_settings(score,order);
    proven=rank_value(&score[order[0]])>NEVER_WORKED;
    begin_attempt();
    bus_ctl.stay=bus_ctl.active==ID_BOOT && bus_ctl.table[ID_XBE].base ? STAY : 0;
    recovery_begin(bus_ctl.active==ID_BOOT && bus_ctl.table[ID_XBE].base,esp_timer_get_time());
    return 0;
}

// The kernel of a loader reads the rest of the image long after its own start, once
// the hard drive has answered. Any work in between can lose its bank select, so
// stay on the bus for up to 5 s, or until the loader sends a command or a color.
static inline bool loader_starts(void) { return bus_ctl.active==ID_BOOT && bus_ctl.table[ID_XBE].base; }
static inline void stay_for_loader(void) { bus_ctl.stay=loader_starts() ? STAY : 0; }

uint32_t transport_served(void) { return trace.served-served_before; }

uint32_t IRAM_ATTR exchange(void)
{
    if(!lframe_high && (REG_READ(GPIO_IN_REG)>>LFRAME&1)){
        lframe_high=true;
        gpio_pulldown_dis(LFRAME);
    }
    // Follow every change, so that a corrected request takes effect too.
    const bool wanted=stock_wanted();
    transport_hold_d0(!wanted);
    // Reads begin soon after reset releases. Watch for that here, so the
    // scan starts within a few cycles instead of after a trip round app_main.
    if(transport_reset_asserted()){
        if(!was_held) held_since=esp_timer_get_time();
        was_held=true;
        if(wanted) stock=true;
        warm_reset();
        check_power_down();
        served_before=trace.served;
        recovery_begin(bus_ctl.active==ID_BOOT && bus_ctl.table[ID_XBE].base,esp_timer_get_time());
        const uint32_t begin=esp_cpu_get_cycle_count();
        while(transport_reset_asserted())
            if(esp_cpu_get_cycle_count()-begin>HELD_CYCLES) return 0;
    }
    // From here to consume(), run nothing from flash on a normal start. The cache
    // is cold after a kernel was copied, and a miss takes microseconds.
    // review/release_path.py checks this in the built file.
    const uint32_t released=esp_cpu_get_cycle_count();
    const bool was_reset=was_held;
    if(was_held){
        was_held=false;
        trace.reset_ms=(uint32_t)((esp_timer_get_time()-held_since)/1000);
        if(trace.releases++){
            // A warm reset keeps the bank that 0xEF chose.
            check_power_down();
            if(!stock) begin_attempt();
        }
        powered_down=reset_handled=false;
        bus_ctl.ee_writes=0;
        bus_ctl.led_writes=0;
        stay_for_loader();
    }
    if(stock) return QUIET_EXIT;
    const uint32_t scan=mode|(serial_pending() ? 4 : 0);
    if(was_reset) trace.release_cycles=esp_cpu_get_cycle_count()-released;
    const uint32_t report=consume(&trace.evidence,records,&bus_ctl,scan);
    if((report&DRIVE_FAILED) && !trace.faults++) trace.fault_report=report;
    trace.bank=bus_ctl.active | bus_ctl.read[1]<<8 | bus_ctl.ee<<16 | lframe_high<<24 | recovery_active()<<25;
    trace.flags|=report&REPORT_MASK;
    trace.served+=report_count(report);
    trace.attempt[(trace.attempts-1)%TRACE_ATTEMPTS].served+=report_count(report);
    if((report&RESTART) && transport_reset_asserted() && !was_held){
        was_held=true;
        held_since=esp_timer_get_time();
    }
    return report&~RESTART;
}
