#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "ISP583.h"

#include "data.h"
#include "leddrv.h"

uint32_t bigendian16_sum(uint16_t *s, int len)
{
	uint32_t sum = 0;
	while (len-- > 0) {
		sum += bswap16(s[len]);
	}
	return sum;
}

uint32_t data_flatSave(uint8_t *data, uint32_t len)
{
	uint32_t r = EEPROM_ERASE(0, len);
	if (r) 
		return r;
	return EEPROM_WRITE(0, data, len);
}

void data_get_header(data_legacy_t *buf)
{
	EEPROM_READ(0, buf, LEGACY_HEADER_SIZE);
}

uint16_t data_flash2newmem(uint8_t **chunk, uint32_t n)
{
	data_legacy_t header;
	data_get_header(&header);

	if (memcmp(header.header, "wang", 5))
		return 0;

	uint16_t size = bswap16(header.sizes[n]) * LED_ROWS;
	if (size == 0)
		return 0;

	uint16_t offs = LEGACY_HEADER_SIZE
		+ bigendian16_sum(header.sizes, n) * LED_ROWS;

	*chunk = malloc(size);
	if (*chunk == NULL)
		return 0;
	EEPROM_READ(offs, *chunk, size);
	return size;
}

static void __chunk2buffer(uint16_t *bm, uint8_t *chunk, int col) 
{
	uint16_t tmpbm[8] = {0};
	for (int i=0; i<8; i++) {
		for (int j=0; j<11; j++) {
			tmpbm[i] |= ((chunk[j] >> (7-i)) & 0x01) << j;
		}
	}
	for (int i=0; i<8; i++) {
		bm[col+i] = tmpbm[i];
	}
}

void chunk2buffer(uint8_t *chunk, uint16_t size, uint16_t *buf)
{
	for (int i=0; i<size/11; i++) {
		__chunk2buffer(buf, &chunk[i*11], 8 * i);
	}
}

void chunk2bm(uint8_t *chunk, uint16_t size, bm_t *bm)
{
	chunk2buffer(chunk, size, bm->buf);
}

bm_t *chunk2newbm(uint8_t *chunk, uint16_t size)
{
	bm_t *bm = bm_new((size*8)/11);
	chunk2bm(chunk, size, bm);
	return bm;
}

bm_t *flash2newbm(uint32_t n)
{
	data_legacy_t header;
	data_get_header(&header);

	if (memcmp(header.header, "wang", 5))
		return NULL;

	// Each chunk is LED_ROWS bytes and holds 8 columns
	uint32_t chunks = bswap16(header.sizes[n]);
	if (chunks == 0 || chunks * 8 > UINT16_MAX)
		return NULL;

	uint32_t offs = LEGACY_HEADER_SIZE
		+ bigendian16_sum(header.sizes, n) * LED_ROWS;

	// NULL when the bitmap does not fit in RAM: skip it instead of crashing
	bm_t *bm = bm_new(chunks * 8);
	if (bm == NULL)
		return NULL;

	// Convert straight from flash, a few chunks at a time, so that no second
	// copy of the whole bitmap is needed in RAM.
	__attribute__((aligned(4))) uint8_t buf[8 * LED_ROWS];
	for (uint32_t i = 0; i < chunks; i += 8) {
		uint32_t cnt = (chunks - i < 8) ? chunks - i : 8;
		EEPROM_READ(offs + i * LED_ROWS, buf, cnt * LED_ROWS);
		for (uint32_t k = 0; k < cnt; k++)
			__chunk2buffer(bm->buf, &buf[k * LED_ROWS], 8 * (i + k));
	}

	bm->is_flash = (header.flash & (1 << n)) != 0;
	bm->is_marquee = (header.marquee & (1 << n)) != 0;
	bm->modes = header.modes[n];

	return bm;
}

uint16_t data_read_highscore(void)
{
    uint16_t magic, hs;
    EEPROM_READ(HIGHSCORE_EEPROM_OFFSET, &magic, sizeof(magic));
    EEPROM_READ(HIGHSCORE_EEPROM_OFFSET + 2, &hs, sizeof(hs));
    if (magic != HIGHSCORE_MAGIC)
        return 0;
    return hs;
}

void data_write_highscore(uint16_t score)
{
    uint16_t buf[2];
    buf[0] = HIGHSCORE_MAGIC;
    buf[1] = score;
    EEPROM_ERASE(HIGHSCORE_EEPROM_OFFSET, sizeof(buf));
    EEPROM_WRITE(HIGHSCORE_EEPROM_OFFSET, buf, sizeof(buf));
}
