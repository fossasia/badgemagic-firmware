#ifndef __LEDDRV_H__
#define __LEDDRV_H__

#include "CH58x_common.h"

#define LED_COLS 44
#define LED_ROWS 11

#define BRIGHTNESS_LEVELS   (4)

/* Per-pixel brightness: GREY_PLANES bit planes, a pixel's level is 0 .. 15.
 * Each column pair is lit once per plane, for 1, 2, 4 and 8 units of time. */
#define GREY_PLANES         (4)
#define GREY_LEVELS         (1 << GREY_PLANES)
/* timer counts (at FREQ_SYS) of the shortest plane: 40 us. One sweep is
 * 22 column pairs x 15 units = 13.2 ms, about 76 pictures a second. */
/* 39 us: one sweep of the display is 22 column pairs x 15 units = 12.9 ms,
 * nearly 78 sweeps a second, just above the 76 pictures a second the scenes
 * ask for, so that every picture is shown (40 us gave 75.8) */
#define GREY_UNIT           (FREQ_SYS / 1000000 * 39)

void led_init();
void leds_releaseall();
void led_write2dcol(int dcol, uint16_t col1_val, uint16_t col2_val);
void led_write2dcol_fast(int dcol, uint32_t col1_val, uint32_t col2_val);
void led_write2row_raw(int row, int which_half, uint32_t val);

#endif /* __LEDDRV_H__ */
