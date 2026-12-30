#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

esp_err_t epd_bus_init(void);
esp_err_t epd_supply(bool enable_bw);
esp_err_t epd_reset(void);
esp_err_t epd_command(uint8_t command);
esp_err_t epd_write(const uint8_t *data, size_t count);
esp_err_t epd_write_pixels(const uint8_t *data, size_t count);
esp_err_t epd_check_bw(void);
esp_err_t epd_read(uint8_t *data, size_t count);
int epd_busy_level(void);
void epd_delay_ms(unsigned ms);
