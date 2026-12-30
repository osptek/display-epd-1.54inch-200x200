#include "pin_map.h"
#include "hal/gpio_ll.h"
#include "soc/gpio_struct.h"
#include "soc/io_mux_reg.h"
#include "soc/rtc_cntl_reg.h"
#include "soc/rtc_io_reg.h"
#include "esp_log.h"

void bootloader_hooks_include(void) {}

_Static_assert(screen_change_switch == GPIO_NUM_11, "update RTC pad hold mapping for CHANGE");

void bootloader_before_init(void)
{
    /* No heap or driver initialization is available yet. Select digital
     * output high while the PMOS is disabled, then retain RTC pad 11. */
    const unsigned pin = screen_change_switch;
    gpio_ll_set_level(&GPIO, pin, 1);
    gpio_ll_od_disable(&GPIO, pin);
    gpio_ll_matrix_out_default(&GPIO, pin);
    gpio_ll_set_output_enable_ctrl(&GPIO, pin, false, false);
    gpio_ll_func_sel(&GPIO, pin, PIN_FUNC_GPIO);
    gpio_ll_pullup_en(&GPIO, pin);
    gpio_ll_pulldown_dis(&GPIO, pin);
    gpio_ll_input_enable(&GPIO, pin);
    gpio_ll_sleep_sel_dis(&GPIO, pin);
    gpio_ll_output_enable(&GPIO, pin);
    REG_CLR_BIT(RTC_IO_TOUCH_PAD11_REG, RTC_IO_TOUCH_PAD11_MUX_SEL_M);
    REG_CLR_BIT(RTC_CNTL_PAD_HOLD_REG, RTC_CNTL_TOUCH_PAD11_HOLD_M);
    REG_SET_BIT(RTC_CNTL_PAD_HOLD_REG, RTC_CNTL_TOUCH_PAD11_HOLD_M);
}

void bootloader_after_init(void)
{
    ESP_LOGI("supply", "CHANGE GPIO%d high, BW supply disabled", screen_change_switch);
}
