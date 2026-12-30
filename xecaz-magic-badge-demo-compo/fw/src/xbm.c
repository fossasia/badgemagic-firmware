#include "xbm.h"
#include <stdlib.h>
#include <memory.h>
#include "debug.h"
#include "leddrv.h"

/**
 * Draw bitmap file to fb at (col, row)
 * if bitmap file larger than fb, it will be stripped out
 */
void xbm2fb(xbm_t *xbm, uint16_t *fb, int col, int row)
{
	int W = ALIGN_8BIT(xbm->w);
	uint16_t *tmpfb = calloc(W, sizeof(*tmpfb));
	if (!tmpfb) {
		printf("xbm2fb: out of memory\n");
		return;
	}
	if ((xbm->h + row) >= 0 && col >= 0) {

		for (int h = 0; h < xbm->h; h++) {
			for (int w = 0; w < W; w++) {
				tmpfb[w] |= ((xbm->bits[h*(W/8) + w/8] >> (w % 8)) & 0x01) 
					<< (h+row);
			}
		}
	}
	for (int i=0; i < xbm->w; i++) {
		if (col + i < 0 || col + i >= LED_COLS)
			continue; // a wider picture is cut off at the display's edge
		fb[col+i] = tmpfb[i];
	}
	free(tmpfb);
}

void xbm2fb_dirty(xbm_t *xbm, uint16_t *fb, int col, int row)
{
	// Byte align for xbm bytes
	int W = ALIGN_8BIT(xbm->w);

	for (int h = 0; h < xbm->h; h++) {
		for (int w = 0; w < W && w < LED_COLS; w++) {
			fb[w] |= ((xbm->bits[h*(W/8) + w/8] >> (w % 8)) & 0x01) << (h+row);
		}
	}
}

/**
 * Crop image horizontaly
 * TODO: vertical crop
 * 
 */
xbm_t *xbm_croph(xbm_t *xbm, xbm_t *frame, int from_row, int to_row)
{
	int rb = ALIGN_1BYTE(xbm->w); // Number of bytes in a row
	if (to_row > xbm->h)
		return NULL;

	frame->bits = &xbm->bits[rb * from_row];
	frame->w = xbm->w;
	frame->h = to_row - from_row;
	frame->fh = xbm->fh;

	return frame;
}

xbm_t *extract_frame(xbm_t *xbm, xbm_t *frame, int frame_index)
{
	int from = frame_index * xbm->fh;
	int to = from + xbm->fh;
	return xbm_croph(xbm, frame, from, to);
}