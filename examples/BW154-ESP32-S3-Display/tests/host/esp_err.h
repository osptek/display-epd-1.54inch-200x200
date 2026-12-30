#pragma once
typedef int esp_err_t;
#define ESP_ERR_INVALID_ARG 5
enum {ESP_OK=0, ESP_FAIL=-1, ESP_ERR_INVALID_RESPONSE=2, ESP_ERR_TIMEOUT=3, ESP_ERR_INVALID_STATE=4};
const char *esp_err_to_name(int err);
