#pragma once

#ifdef BOOTLOADER_BUILD
#include "soc/gpio_num.h"
#else
#include "driver/gpio.h"
#endif

/* ESP32-S3 adapter, 1.54 inch BW (JD79660CA), bidirectional SPI2 SDA. */
#define eink_busy              GPIO_NUM_47
#define eink_rst               GPIO_NUM_38
#define eink_dc                GPIO_NUM_39
#define eink_cs                GPIO_NUM_40
#define eink_clk               GPIO_NUM_41
#define eink_sda               GPIO_NUM_42
/* Adapter CHANGE controls a PMOS: HIGH = E6 / extra VCI off, LOW = BW / on. */
#define screen_change_switch   GPIO_NUM_11
#define boot_key               GPIO_NUM_0
