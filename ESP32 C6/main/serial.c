#include "banks.h"
#include "serial.h"
#include "hal/usb_serial_jtag_ll.h"
#include "soc/soc.h"
#include "soc/usb_serial_jtag_reg.h"

static bool open(void) { return REG_READ(DR_REG_USB_SERIAL_JTAG_BASE+0x4c)&2; } // DTR

// ModXo does this when the 3.3 V supply rises. A warm reset changes nothing. With
// the port closed, ModXo also restarts itself at power-off, which clears the registers.
void serial_powerup(void)
{
    bus_ctl.sio[0]=bus_ctl.sio[1]=0;
    if(!open()) for(unsigned i=0;i<sizeof bus_ctl.uart;i++) bus_ctl.uart[i]=0;
    bus_ctl.tx_tail=bus_ctl.tx_head;
    uint8_t old[64];
    usb_serial_jtag_ll_read_rxfifo(old,sizeof old);
}

// Text for a closed port waits, so it is no reason to leave the scan early.
bool serial_pending(void) { return bus_ctl.tx_head!=bus_ctl.tx_tail && open(); }

void serial_poll(void)
{
    if(!serial_pending() || !usb_serial_jtag_ll_txfifo_writable()) return;
    for(unsigned n=0;n<63 && serial_pending();n++){
        const uint8_t c=bus_ctl.tx[bus_ctl.tx_tail];
        usb_serial_jtag_ll_write_txfifo(&c,1);
        bus_ctl.tx_tail=bus_ctl.tx_tail+1;
    }
    usb_serial_jtag_ll_txfifo_flush();
}

// A program that opens the port can toggle DTR and RTS, which restarts the C6. That
// is how esptool.py starts, so allow it only while the Xbox is off.
void serial_console(bool on)
{
    static bool was;
    if(on==was) return;
    was=on;
    if(on) REG_SET_BIT(USB_SERIAL_JTAG_CHIP_RST_REG,USB_SERIAL_JTAG_USB_UART_CHIP_RST_DIS);
    else REG_CLR_BIT(USB_SERIAL_JTAG_CHIP_RST_REG,USB_SERIAL_JTAG_USB_UART_CHIP_RST_DIS);
}
