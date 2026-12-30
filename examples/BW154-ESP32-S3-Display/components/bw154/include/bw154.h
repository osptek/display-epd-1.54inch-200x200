#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* JD79660CA, portrait addressing. Pixels run left to right, MSB first.
 * 1 = white, 0 = black. Each callback receives consecutive complete rows. */
enum {
    BW154_WIDTH = 200,
    BW154_HEIGHT = 200,
    BW154_ROW_BYTES = BW154_WIDTH / 8,
    BW154_FRAME_BYTES = BW154_ROW_BYTES * BW154_HEIGHT,
    BW154_STRIPE_ROWS = 8,
    BW154_WIRE_BYTES = BW154_FRAME_BYTES * 2,
    BW154_STRIPE_BYTES = BW154_ROW_BYTES * BW154_STRIPE_ROWS * 2,  // expanded 2bpp
};

typedef void (*bw154_rows_t)(unsigned first, unsigned count, uint8_t *dst);

/* Single task, synchronous use. The component owns SPI2. Initialize once,
 * and reinitialize before retrying a failed display operation. */
esp_err_t bw154_init(void);

/* Each call wakes the controller, applies the panel's full waveform and
 * puts it back to sleep. The producer fills count * BW154_ROW_BYTES bytes.
 * Its output pointer belongs to the driver and may not be retained.
 * Render directly into dst, without blocking or calling SPI2. */
esp_err_t bw154_show(bw154_rows_t produce);
esp_err_t bw154_clear_white(void);

#ifdef __cplusplus
}
#endif
