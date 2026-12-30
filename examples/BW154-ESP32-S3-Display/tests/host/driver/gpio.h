#pragma once
#include <stdint.h>
enum {GPIO_NUM_11=11, GPIO_NUM_0=0, GPIO_MODE_INPUT=1, GPIO_PULLUP_ENABLE=1};
typedef struct {uint64_t pin_bit_mask;int mode;int pull_up_en;} gpio_config_t;
int gpio_get_level(int pin);
int gpio_config(const gpio_config_t *cfg);
typedef int gpio_pull_mode_t;
enum {GPIO_NUM_42=42, GPIO_PULLUP_ONLY=1, GPIO_PULLDOWN_ONLY=2, GPIO_FLOATING=3};
int gpio_set_pull_mode(int,int);
