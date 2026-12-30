#include <stdbool.h>
#include "bw154.h"
#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "test_card.h"
#include "pin_map.h"
#include "sdkconfig.h"

static const char *TAG = "bw154";

static void wait_key(int level)
{
    unsigned stable = 0;
    while (stable < 4) {
        vTaskDelay(pdMS_TO_TICKS(10) + 1);
        stable = gpio_get_level(boot_key) == level ? stable + 1U : 0U;
    }
}

void app_main(void)
{
    const gpio_config_t button = {
        .pin_bit_mask = 1ULL << boot_key,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    ESP_LOGI(TAG, CONFIG_IDF_TARGET " JD79660CA BW %dx%d 1bpp",
             BW154_WIDTH, BW154_HEIGHT);
    ESP_RETURN_VOID_ON_ERROR(gpio_config(&button), TAG, "BOOT GPIO%d", boot_key);
    ESP_RETURN_VOID_ON_ERROR(bw154_init(), TAG, "display init");

    bool show_card = true;
    for (;;) {
        const int64_t start = esp_timer_get_time();
        const esp_err_t err = show_card ? bw154_show(bw154_test_card) : bw154_clear_white();
        ESP_LOGI(TAG, "%s mode=%s image_bytes=%u elapsed_ms=%lld result=%s",
                 err == ESP_OK ? "BW154_DONE" : "BW154_ERROR", show_card ? "card" : "white",
                 BW154_FRAME_BYTES, (long long)((esp_timer_get_time() - start) / 1000),
                 esp_err_to_name(err));
        if (err != ESP_OK) return;

        /* A held button cannot clear the startup image or repeat a press. */
        wait_key(1);
        show_card = !show_card;
        ESP_LOGI(TAG, "BOOT GPIO%d ready, press for %s", boot_key, show_card ? "card" : "white");
        wait_key(0);
    }
}
