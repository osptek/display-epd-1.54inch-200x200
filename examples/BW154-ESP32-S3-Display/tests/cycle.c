/* Host-only model of the JD79660CA full-waveform interface. No hardware access. */
#include "bw154.h"
#include "epd_bus.h"
#include "driver/gpio.h"
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>

void app_main(void);
static jmp_buf finish;
enum fault { NONE, WRONG_ID, WRITE_ERROR, MISSING_BUSY, STUCK_BUSY, SLEEP_ERROR };
static enum fault fault;
static int64_t now, busy_until;
static bool powered, enabled, checking_cycle;
static unsigned pages, sleeps, ticks, sent, ons, offs, resets;
static uint8_t cmd, temp, selector;
static uint32_t hash;
static const uint32_t white = 0x797c94f5u, card = 0x18843ba5u;

const char *esp_err_to_name(int e) { return e ? "error" : "ok"; }
int64_t esp_timer_get_time(void) { return now; }
void esp_rom_delay_us(unsigned us) { now += us; }
void epd_delay_ms(unsigned ms) { now += ms * 1000; }
int gpio_set_pull_mode(int pin, int pull) { (void)pull; assert(pin == 42); return 0; }
int gpio_config(const gpio_config_t *cfg)
{
    assert(cfg->pin_bit_mask == (1ULL << 0) && cfg->pull_up_en && cfg->mode == GPIO_MODE_INPUT);
    return 0;
}
int gpio_get_level(int pin)
{
    assert(pin == 0 && enabled && !powered);
    /* Initially held, released, then bounce before pressing again. */
    return (ticks >= 7 && ticks < 14) || (ticks >= 17 && ticks < 23);
}
void vTaskDelay(unsigned ms)
{
    assert(ms == 11 && ticks < 30);
    now += ms * 1000;
    if (++ticks == 14 && sleeps == 3) longjmp(finish, 1);
}
esp_err_t epd_bus_init(void) { return ESP_OK; }
esp_err_t epd_supply(bool on) { enabled = on; return ESP_OK; }
esp_err_t epd_check_bw(void) { return enabled ? ESP_OK : ESP_FAIL; }
esp_err_t epd_reset(void)
{
    ++resets;
    busy_until = now;
    powered = false;
    sent = 0;
    return ESP_OK;
}
int epd_busy_level(void) { return now >= busy_until; }
esp_err_t epd_command(uint8_t c)
{
    assert(epd_busy_level() && enabled);
    cmd = c;
    switch (c) {
    case 0x70: case 0xe9: case 0xe0: case 0xe6: case 7: case 0x12: case 2: break;
    case 0x40: busy_until = now + 60000; break;
    case 0xa5: busy_until = now + 10000; break;
    case 0x10: assert(!powered); hash = 2166136261u; break;
    case 4:
        assert(!powered && sent == 10000);
        assert(hash == (checking_cycle && pages != 1 ? card : white));
        ++pages;
        ++ons;
        powered = true;
        busy_until = now + 110000;
        break;
    default: assert(0); /* No RAM waveform commands in the static demo. */
    }
    return ESP_OK;
}
esp_err_t epd_write(const uint8_t *p, size_t n)
{
    assert(n == 1);
    switch (cmd) {
    case 0xe9: assert(*p == 1); break;
    case 0xe0: assert(*p == 2); break;
    case 0xe6: assert(*p == selector); break;
    case 0x12:
        assert(powered && *p == 0);
        if (fault != MISSING_BUSY) busy_until = now + (fault == STUCK_BUSY ? 30000000 : 900000);
        break;
    case 2:
        assert(powered && *p == 0);
        ++offs;
        powered = false;
        busy_until = now + 90000;
        break;
    case 7:
        assert(*p == 0xa5 && !powered);
        if (fault == SLEEP_ERROR) return ESP_FAIL;
        ++sleeps;
        ticks = 0;
        break;
    default: assert(0);
    }
    return ESP_OK;
}
esp_err_t epd_write_pixels(const uint8_t *p, size_t n)
{
    assert(cmd == 0x10 && n == 400 && !((uintptr_t)p % 4));
    if (fault == WRITE_ERROR && sent == 400) return ESP_FAIL;
    for (size_t i = 0; i < n; ++i) {
        assert(((p[i] ^ (p[i] >> 1)) & 0x55u) == 0);
        hash = (hash ^ p[i]) * 16777619u;
    }
    sent += n;
    return ESP_OK;
}
esp_err_t epd_read(uint8_t *p, size_t n)
{
    assert(epd_busy_level());
    if (cmd == 0x70) {
        assert(n == 3);
        p[0] = fault == WRONG_ID ? 0xff : 0x88;
        p[1] = 2;
        p[2] = 1;
    } else {
        assert(cmd == 0x40 && n == 1);
        *p = temp;
    }
    return ESP_OK;
}
int main(void)
{
    static const uint8_t cases[][2] = {
        {0,232}, {1,235}, {10,235}, {11,238}, {20,238}, {21,241},
        {30,241}, {31,244}, {127,244}, {128,232}, {255,232}
    };
    assert(bw154_clear_white() == ESP_ERR_INVALID_STATE);
    assert(bw154_show(NULL) == ESP_ERR_INVALID_ARG);
    temp = 28;
    selector = 241;
    for (fault = WRONG_ID; fault <= SLEEP_ERROR; ++fault) {
        ons = offs = resets = 0;
        assert(bw154_init() == ESP_OK);
        assert(bw154_clear_white() != ESP_OK);
        assert(!enabled && !powered && resets == 2);
        if (fault <= WRITE_ERROR) assert(!ons && !offs);
        else assert(ons == 1 && offs == (fault != STUCK_BUSY));
    }
    for (unsigned i = 0; i < sizeof(cases)/sizeof(cases[0]); ++i) {
        temp = cases[i][0];
        selector = cases[i][1];
        fault = NONE;
        assert(bw154_init() == ESP_OK);
        assert(bw154_clear_white() == ESP_OK && enabled && !powered);
    }
    checking_cycle = true;
    temp = 28;
    selector = 241;
    pages = sleeps = ticks = ons = offs = 0;
    if (!setjmp(finish)) app_main();
    assert(pages == 3 && sleeps == 3 && enabled && !powered && ons == 3 && offs == 3);
    puts("PASS card/white/card, BOOT, 25 stripes, 11 temperature boundaries and 5 failure paths");
    return 0;
}
