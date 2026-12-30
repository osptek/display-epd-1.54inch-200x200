#include "epd_bus.h"
#include "bw154.h"

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "soc/soc.h"
#include "pin_map.h"
#include "soc/rtc_cntl_reg.h"
#include <string.h>

static const char *TAG = "bw154_bus";
static spi_device_handle_t spi;
enum { COMMAND_HZ = 2000000, PIXEL_HZ = 8000000 };

void epd_delay_ms(unsigned ms)
{
    vTaskDelay(pdMS_TO_TICKS(ms) + 1);
}

int epd_busy_level(void)
{
    return gpio_get_level(eink_busy);
}

/* GPIO11 is an RTC pad on ESP32-S3. Verify the same hold bit used by
 * gpio_hold_en() and the early bootloader hook. */
_Static_assert(screen_change_switch == GPIO_NUM_11, "update RTC pad hold mapping for CHANGE");
static bool change_is_held(void)
{
    return REG_GET_BIT(RTC_CNTL_PAD_HOLD_REG, RTC_CNTL_TOUCH_PAD11_HOLD_M) != 0;
}

esp_err_t epd_check_bw(void)
{
    ESP_RETURN_ON_FALSE(change_is_held() &&
                        gpio_get_level(screen_change_switch) == 0,
                        ESP_ERR_INVALID_STATE, TAG, "CHANGE must stay low for BW");
    return ESP_OK;
}

esp_err_t epd_supply(bool enable_bw)
{
    const int level = enable_bw ? 0 : 1;
    const gpio_config_t gate = {
        .pin_bit_mask = 1ULL << screen_change_switch,
        .mode = GPIO_MODE_INPUT_OUTPUT,
        .pull_up_en = level ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE,
    };
    ESP_RETURN_ON_ERROR(gpio_set_level(screen_change_switch, level), TAG, "gate latch");
    ESP_RETURN_ON_ERROR(gpio_config(&gate), TAG, "gate output");
    ESP_RETURN_ON_ERROR(gpio_sleep_sel_dis(screen_change_switch), TAG, "gate sleep");
    ESP_RETURN_ON_ERROR(gpio_hold_dis(screen_change_switch), TAG, "gate release");
    ESP_RETURN_ON_ERROR(gpio_hold_en(screen_change_switch), TAG, "gate hold");
    epd_delay_ms(20);
    ESP_RETURN_ON_FALSE(change_is_held() &&
                        gpio_get_level(screen_change_switch) == level,
                        ESP_ERR_INVALID_STATE, TAG, "gate check");
    ESP_LOGI(TAG, "CHANGE GPIO%d=%d held, BW supply=%s", screen_change_switch, level,
             enable_bw ? "on" : "off");
    return ESP_OK;
}

esp_err_t epd_bus_init(void)
{
    ESP_RETURN_ON_ERROR(epd_supply(false), TAG, "safe boot supply");
    const gpio_config_t outputs = {
        .pin_bit_mask = (1ULL << eink_dc) | (1ULL << eink_rst),
        .mode = GPIO_MODE_OUTPUT,
    };
    const gpio_config_t busy = {
        .pin_bit_mask = 1ULL << eink_busy, .mode = GPIO_MODE_INPUT,
    };
    ESP_RETURN_ON_ERROR(gpio_set_level(eink_rst, 1), TAG, "reset latch");
    ESP_RETURN_ON_ERROR(gpio_set_level(eink_dc, 1), TAG, "DC latch");
    ESP_RETURN_ON_ERROR(gpio_config(&outputs), TAG, "reset/DC");
    ESP_RETURN_ON_ERROR(gpio_config(&busy), TAG, "BUSY");
    const spi_bus_config_t bus = {
        .mosi_io_num = eink_sda, .miso_io_num = -1, .sclk_io_num = eink_clk,
        .quadwp_io_num = -1, .quadhd_io_num = -1, .max_transfer_sz = BW154_STRIPE_BYTES,
    };
    const spi_device_interface_config_t device = {
        .clock_speed_hz = COMMAND_HZ, .spics_io_num = eink_cs, .queue_size = 1,
        .cs_ena_pretrans = 1, .cs_ena_posttrans = 1,
        .flags = SPI_DEVICE_HALFDUPLEX | SPI_DEVICE_3WIRE | SPI_DEVICE_NO_DUMMY,
    };
    ESP_RETURN_ON_ERROR(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO), TAG, "SPI2");
    esp_err_t err = spi_bus_add_device(SPI2_HOST, &device, &spi);
    if (err != ESP_OK) {
        esp_err_t cleanup = spi_bus_free(SPI2_HOST);
        ESP_LOGE(TAG, "SPI device: %s, free bus: %s", esp_err_to_name(err), esp_err_to_name(cleanup));
        return err;
    }
    ESP_LOGI(TAG, "CS=%d CLK=%d SDA=%d DC=%d RST=%d BUSY=%d",
             eink_cs, eink_clk, eink_sda, eink_dc, eink_rst, eink_busy);
    return ESP_OK;
}

esp_err_t epd_reset(void)
{
    ESP_RETURN_ON_ERROR(gpio_set_level(eink_rst, 1), TAG, "reset precharge");
    epd_delay_ms(10);
    ESP_RETURN_ON_ERROR(gpio_set_level(eink_rst, 0), TAG, "reset low");
    epd_delay_ms(20);
    const int held = epd_busy_level();
    ESP_RETURN_ON_ERROR(gpio_set_level(eink_rst, 1), TAG, "reset high");
    const int64_t start = esp_timer_get_time();
    /* Allow the reset pulse to settle, then require consecutive idle samples.
     * Retain the slow-panel timeout and the driver's two-pull ID check. */
    epd_delay_ms(10);
    unsigned ready = 0;
    while (ready < 3) {
        ESP_RETURN_ON_FALSE(esp_timer_get_time() - start < 300000, ESP_ERR_TIMEOUT, TAG, "reset BUSY");
        vTaskDelay(1);
        ready = epd_busy_level() ? ready + 1 : 0;
    }
    ESP_LOGI(TAG, "RESET BUSY held=%d idle=1 ready_us=%lld", held,
             (long long)(esp_timer_get_time() - start));
    return ESP_OK;
}

esp_err_t epd_command(uint8_t command)
{
    ESP_RETURN_ON_ERROR(gpio_set_level(eink_dc, 0), TAG, "command DC");
    /* ESP-IDF retains the last frequency override on the device. */
    spi_transaction_t tx = {.length = 8, .flags = SPI_TRANS_USE_TXDATA,
                            .tx_data = {command}, .override_freq_hz = COMMAND_HZ};
    return spi_device_polling_transmit(spi, &tx);
}

static esp_err_t write_at(const uint8_t *data, size_t count, int hz)
{
    ESP_RETURN_ON_FALSE(data && count && count <= BW154_STRIPE_BYTES, ESP_ERR_INVALID_ARG, TAG, "write size");
    ESP_RETURN_ON_ERROR(gpio_set_level(eink_dc, 1), TAG, "data DC");
    spi_transaction_t tx = {.length = count * 8, .override_freq_hz = hz};
    if (count <= sizeof(tx.tx_data)) {
        tx.flags = SPI_TRANS_USE_TXDATA;
        memcpy(tx.tx_data, data, count);
    } else {
        tx.tx_buffer = data;
    }
    /* Blocking DMA: wait for completion before reusing the stripe. */
    return spi_device_polling_transmit(spi, &tx);
}

esp_err_t epd_write(const uint8_t *data, size_t count)
{
    return write_at(data, count, COMMAND_HZ);
}

esp_err_t epd_write_pixels(const uint8_t *data, size_t count)
{
    return write_at(data, count, PIXEL_HZ);
}

esp_err_t epd_read(uint8_t *data, size_t count)
{
    ESP_RETURN_ON_FALSE(data && count && count <= 4, ESP_ERR_INVALID_ARG, TAG, "read size");
    ESP_RETURN_ON_ERROR(gpio_set_level(eink_dc, 1), TAG, "data DC");
    spi_transaction_t rx = {.rxlength = count * 8, .override_freq_hz = COMMAND_HZ,
                            .flags = SPI_TRANS_USE_RXDATA};
    ESP_RETURN_ON_ERROR(spi_device_polling_transmit(spi, &rx), TAG, "SPI read");
    memcpy(data, rx.rx_data, count);
    return ESP_OK;
}
