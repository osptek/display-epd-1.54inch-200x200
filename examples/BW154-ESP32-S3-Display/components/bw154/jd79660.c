#include "bw154.h"
#include "epd_bus.h"
#include "pin_map.h"
#include "esp_check.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include <string.h>

static const char *TAG = "jd79660";
static bool initialized, in_use;
static _Alignas(4) uint8_t stripe[BW154_STRIPE_BYTES];
_Static_assert(BW154_WIRE_BYTES == 10000 && BW154_STRIPE_BYTES == 400, "JD79660CA frame layout");
_Static_assert(BW154_HEIGHT % BW154_STRIPE_ROWS == 0, "whole stripes");

static esp_err_t wait_level(int level, unsigned timeout_ms)
{
    const int64_t deadline = esp_timer_get_time() + (int64_t)timeout_ms * 1000;
    while (epd_busy_level() != level) {
        if (esp_timer_get_time() >= deadline) return ESP_ERR_TIMEOUT;
        if (level) epd_delay_ms(1);
        else esp_rom_delay_us(40);
    }
    return ESP_OK;
}

static esp_err_t write_byte(uint8_t cmd, uint8_t value)
{
    ESP_RETURN_ON_ERROR(epd_command(cmd), TAG, "command %02X", cmd);
    return epd_write(&value, 1);
}

/* Only a stable module revision on both SDA pulls may enable the booster. */
static esp_err_t check_panel(void)
{
    static const uint8_t expected[] = {0x88, 0x02, 0x01};
    uint8_t rev[2][3];
    for (unsigned i = 0; i < 2; ++i) {
        ESP_RETURN_ON_ERROR(gpio_set_pull_mode(eink_sda, i ? GPIO_PULLDOWN_ONLY : GPIO_PULLUP_ONLY),
                            TAG, "SDA pull");
        ESP_RETURN_ON_ERROR(epd_command(0x70), TAG, "read revision");
        ESP_RETURN_ON_ERROR(epd_read(rev[i], sizeof(rev[i])), TAG, "revision data");
    }
    ESP_RETURN_ON_ERROR(gpio_set_pull_mode(eink_sda, GPIO_FLOATING), TAG, "restore SDA");
    ESP_LOGI(TAG, "REV=%02X%02X%02X/%02X%02X%02X",
             rev[0][0], rev[0][1], rev[0][2], rev[1][0], rev[1][1], rev[1][2]);
    ESP_RETURN_ON_FALSE(!memcmp(rev[0], expected, sizeof(expected)) &&
                        !memcmp(rev[1], expected, sizeof(expected)),
                        ESP_ERR_INVALID_RESPONSE, TAG, "expected 1.54 BW revision 880201");
    return ESP_OK;
}

/* 1D54_BW_JD79660_200x200_Code.c, supplier's full refresh sequence.
 * Use the module's MTP waveform, preserving factory panel and voltage registers. */
static esp_err_t load_waveform(void)
{
    ESP_RETURN_ON_ERROR(write_byte(0xe9, 0x01), TAG, "factory settings");
    epd_delay_ms(1);
    ESP_RETURN_ON_ERROR(wait_level(1, 1000), TAG, "factory busy");
    ESP_RETURN_ON_ERROR(epd_command(0x40), TAG, "measure temperature");
    epd_delay_ms(1);
    ESP_RETURN_ON_ERROR(wait_level(1, 1000), TAG, "temperature busy");
    uint8_t t;
    ESP_RETURN_ON_ERROR(epd_read(&t, 1), TAG, "temperature");
    uint8_t selector;
    if (!t || t > 127) selector = 232;
    else if (t <= 10) selector = 235;
    else if (t <= 20) selector = 238;
    else if (t <= 30) selector = 241;
    else selector = 244;
    ESP_RETURN_ON_ERROR(write_byte(0xe0, 0x02), TAG, "full mode");
    ESP_RETURN_ON_ERROR(write_byte(0xe6, selector), TAG, "temperature range");
    ESP_RETURN_ON_ERROR(epd_command(0xa5), TAG, "load waveform");
    epd_delay_ms(1);
    ESP_RETURN_ON_ERROR(wait_level(1, 1000), TAG, "waveform busy");
    epd_delay_ms(10);
    ESP_LOGI(TAG, "MTP full temp_raw=%02X selector=%02X", t, selector);
    return ESP_OK;
}

/* Expand 1bpp to 00 black / 11 white in place, starting at the end so
 * unread source bytes survive. One 400-byte DMA stripe covers eight rows. */
static esp_err_t send_image(bw154_rows_t rows)
{
    static const uint8_t pack[16] = {
        0x00, 0x03, 0x0c, 0x0f, 0x30, 0x33, 0x3c, 0x3f,
        0xc0, 0xc3, 0xcc, 0xcf, 0xf0, 0xf3, 0xfc, 0xff,
    };
    ESP_RETURN_ON_ERROR(wait_level(1, 1000), TAG, "RAM idle");
    ESP_RETURN_ON_ERROR(epd_command(0x10), TAG, "DTM");
    uint32_t hash = 2166136261u;
    if (!rows) memset(stripe, 0xff, sizeof(stripe));
    for (unsigned first = 0; first < BW154_HEIGHT; first += BW154_STRIPE_ROWS) {
        if (rows) {
            rows(first, BW154_STRIPE_ROWS, stripe);
            for (size_t i = sizeof(stripe) / 2; i > 0; --i) {
                const uint8_t pixels = stripe[i-1];
                stripe[2*i-2] = pack[pixels >> 4];
                stripe[2*i-1] = pack[pixels & 0x0f];
            }
        }
        ESP_RETURN_ON_ERROR(epd_write_pixels(stripe, sizeof(stripe)), TAG, "DTM stripe");
        for (size_t i = 0; i < sizeof(stripe); ++i) hash = (hash ^ stripe[i]) * 16777619u;
    }
    ESP_LOGI(TAG, "DTM bytes=%u fnv=%08lx", BW154_WIRE_BYTES, (unsigned long)hash);
    return ESP_OK;
}

static esp_err_t cycle(uint8_t cmd, const char *stage, unsigned timeout_ms)
{
    ESP_RETURN_ON_ERROR(wait_level(1, 3000), TAG, "%s idle", stage);
    /* JD79660CA expects one zero parameter on DRF and POF. PON has none. */
    esp_err_t err = cmd == 0x04 ? epd_command(cmd) : write_byte(cmd, 0);
    ESP_RETURN_ON_ERROR(err, TAG, "%s command", stage);
    ESP_RETURN_ON_ERROR(wait_level(0, 300), TAG, "%s never asserted", stage);
    const int64_t start = esp_timer_get_time();
    ESP_RETURN_ON_ERROR(wait_level(1, timeout_ms), TAG, "%s never released", stage);
    ESP_LOGI(TAG, "%s BUSY=1->0->1 busy_us=%lld", stage, (long long)(esp_timer_get_time() - start));
    return ESP_OK;
}

static esp_err_t refresh(bw154_rows_t rows, bool *power_requested)
{
    ESP_RETURN_ON_ERROR(epd_check_bw(), TAG, "CHANGE");
    ESP_RETURN_ON_ERROR(epd_reset(), TAG, "reset");
    ESP_RETURN_ON_ERROR(check_panel(), TAG, "panel check");
    ESP_RETURN_ON_ERROR(load_waveform(), TAG, "waveform");
    ESP_RETURN_ON_ERROR(send_image(rows), TAG, "image");
    *power_requested = true;
    ESP_RETURN_ON_ERROR(cycle(0x04, "PON", 3000), TAG, "power on");
    epd_delay_ms(10);
    return cycle(0x12, "DRF", 20000);
}

static esp_err_t shutdown_panel(void)
{
    ESP_RETURN_ON_ERROR(cycle(0x02, "POF", 3000), TAG, "power off");
    epd_delay_ms(20);
    ESP_RETURN_ON_ERROR(write_byte(0x07, 0xa5), TAG, "deep sleep");
    epd_delay_ms(10);
    ESP_RETURN_ON_ERROR(epd_check_bw(), TAG, "CHANGE after sleep");
    ESP_LOGI(TAG, "asleep, CHANGE GPIO%d=0 held", screen_change_switch);
    return ESP_OK;
}

static void recover_panel(void)
{
    initialized = false;
    esp_err_t pull = gpio_set_pull_mode(eink_sda, GPIO_FLOATING);
    esp_err_t reset = epd_reset();
    esp_err_t gate = epd_supply(false);
    ESP_LOGE(TAG, "stopped: SDA=%s reset=%s BW off=%s", esp_err_to_name(pull),
             esp_err_to_name(reset), esp_err_to_name(gate));
}

esp_err_t bw154_init(void)
{
    static bool bus_ready;
    if (initialized) return ESP_OK;
    if (!bus_ready) {
        ESP_RETURN_ON_ERROR(epd_bus_init(), TAG, "SPI2 init");
        bus_ready = true;
    }
    esp_err_t err = epd_supply(true);
    if (err != ESP_OK) {
        (void)epd_supply(false);
        return err;
    }
    initialized = true;
    return ESP_OK;
}

static esp_err_t display(bw154_rows_t rows)
{
    ESP_RETURN_ON_FALSE(initialized && !in_use, ESP_ERR_INVALID_STATE, TAG, "panel not available");
    in_use = true;
    bool power_requested = false;
    const esp_err_t err = refresh(rows, &power_requested);
    const esp_err_t off = power_requested ? shutdown_panel() : ESP_OK;
    if (err != ESP_OK || off != ESP_OK) recover_panel();
    in_use = false;
    ESP_LOGI(TAG, "refresh=%s shutdown=%s", esp_err_to_name(err), esp_err_to_name(off));
    return err == ESP_OK ? off : err;
}

esp_err_t bw154_show(bw154_rows_t rows)
{
    ESP_RETURN_ON_FALSE(rows, ESP_ERR_INVALID_ARG, TAG, "missing producer");
    return display(rows);
}

esp_err_t bw154_clear_white(void)
{
    return display(NULL);
}
