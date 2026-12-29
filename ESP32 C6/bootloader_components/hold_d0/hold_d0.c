#include "soc/gpio_reg.h"
#include "soc/gpio_sig_map.h"
#include "soc/io_mux_reg.h"
#include "soc/soc.h"

// Pull D0 low as early as possible. If the Xbox leaves reset before the
// application runs, it then finds no BIOS and tries again, as with a grounded
// D0, and doesn't start its onboard BIOS.
void bootloader_hooks_include(void) {}   // makes the linker keep this file

void bootloader_before_init(void)
{
    REG_WRITE(GPIO_OUT_W1TC_REG,1u<<18);
    REG_WRITE(GPIO_FUNC18_OUT_SEL_CFG_REG,SIG_GPIO_OUT_IDX);
    PIN_FUNC_SELECT(IO_MUX_GPIO18_REG,PIN_FUNC_GPIO);
    PIN_SET_DRV(IO_MUX_GPIO18_REG,3);
    REG_WRITE(GPIO_ENABLE_W1TS_REG,1u<<18);
}
