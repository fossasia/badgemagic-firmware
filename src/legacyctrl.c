#include "data.h"
#include "power.h"
#include "leddrv.h"
#include "config.h"
#include "debug.h"
#include "legacyctrl.h"
#include "CH58x_common.h"
#include "usb/usb.h"

static uint16_t auth_code = 0;
static uint8_t  auth_code_valid = 0; // no code matches before one is generated
static uint8_t  authorized = 0;

void legacy_set_auth_code(uint16_t code)
{
	auth_code  = code;
	auth_code_valid = 1;
	authorized = 0;
}

void legacy_clear_auth_code()
{
	auth_code_valid = 0;
}

/* Non-zero when BLE writes that change the badge may be accepted: security is
 * off, or this connection sent the right code or was let in with the button. */
int legacy_is_authorized()
{
	return !badge_cfg.ble_security || authorized;
}

void legacy_reset_auth()
{
	authorized = 0;
}

/* Header plus bitmap data in bytes. Kept in 32 bits: the sizes come from the
 * sender and their sum does not have to fit in 16 bits. */
static uint32_t legacy_total_len(data_legacy_t *d)
{
	return LEGACY_HEADER_SIZE + LED_ROWS * bigendian16_sum(d->sizes, 8);
}

int legacy_ble_rx(uint8_t *val, uint16_t len)
{
	_TRACE();
	static uint16_t c, data_len;
	static uint8_t *data;

	if (len != LEGACY_TRANSFER_WIDTH) {
		char buf[32];
		int blen = snprintf(buf, sizeof(buf), "BLE: width mismatch %d\n", len);
		cdc_tx_poll((uint8_t *)buf, blen, 10);
		return -1;
	}

	if (badge_cfg.ble_security && !authorized) {
		if (!memcmp(val, "wang", 4)) {
			char buf[32];
			int blen = snprintf(buf, sizeof(buf), "BLE: rejected - not authed\n");
			cdc_tx_poll((uint8_t *)buf, blen, 10);
			return -4;
		}

		if (len >= 4
			&& val[0] >= '0' && val[0] <= '9'
			&& val[1] >= '0' && val[1] <= '9'
			&& val[2] >= '0' && val[2] <= '9'
			&& val[3] >= '0' && val[3] <= '9')
		{
			uint16_t attempt = (val[0] - '0') * 1000
			                 + (val[1] - '0') * 100
			                 + (val[2] - '0') * 10
			                 + (val[3] - '0');

			if (auth_code_valid && attempt == auth_code) {
				authorized = 1;
				char buf[32];
				int blen = snprintf(buf, sizeof(buf), "BLE: auth OK\n");
				cdc_tx_poll((uint8_t *)buf, blen, 10);
				return 0;
			} else {
				char buf[48];
				int blen = snprintf(buf, sizeof(buf), "BLE: wrong code got=%04d exp=%04d\n", attempt, auth_code);
				cdc_tx_poll((uint8_t *)buf, blen, 10);
				return -5;
			}
		}

		char buf[32];
		int blen = snprintf(buf, sizeof(buf), "BLE: invalid code attempt\n");
		cdc_tx_poll((uint8_t *)buf, blen, 10);
		return -5;
	}

	// Authorized path — log transfer progress over CDC
	{
		char buf[48];
		int blen = snprintf(buf, sizeof(buf), "BLE: rx packet c=%d len=%d\n", c, len);
		cdc_tx_poll((uint8_t *)buf, blen, 10);
	}

	if (c == 0) {
		if (memcmp(val, "wang", 5)) {
			char buf[32];
			int blen = snprintf(buf, sizeof(buf), "BLE: not a header\n");
			cdc_tx_poll((uint8_t *)buf, blen, 10);
			return -2;
		} else {
			free(data);
			data = malloc(sizeof(data_legacy_t));
			if (!data) {
				char buf[32];
				int blen = snprintf(buf, sizeof(buf), "BLE: malloc failed\n");
				cdc_tx_poll((uint8_t *)buf, blen, 10);
				return -3;
			}
		}
	} else {
		if (!memcmp(val, "wang", 5)) {
			free(data);
			c = 0;
			data = malloc(sizeof(data_legacy_t));
			if (!data) {
				char buf[32];
				int blen = snprintf(buf, sizeof(buf), "BLE: malloc failed\n");
				cdc_tx_poll((uint8_t *)buf, blen, 10);
				return -3;
			}
		}
	}

	memcpy(data + c * len, val, len);

	if (c == 1) {
		data_legacy_t *d = (data_legacy_t *)data;
		uint32_t total = legacy_total_len(d);
		char buf[48];
		int blen = snprintf(buf, sizeof(buf), "BLE: data_len=%lu\n", (unsigned long)total);
		cdc_tx_poll((uint8_t *)buf, blen, 10);
		// Room for one more packet: the last one may reach past data_len
		uint8_t *grown = NULL;
		if (total <= UINT16_MAX - LEGACY_TRANSFER_WIDTH)
			grown = realloc(data, total + LEGACY_TRANSFER_WIDTH);
		if (!grown) {
			char buf2[32];
			int blen2 = snprintf(buf2, sizeof(buf2), "BLE: realloc failed\n");
			cdc_tx_poll((uint8_t *)buf2, blen2, 10);
			// Drop the transfer and wait for the next header
			free(data);
			data = NULL;
			c = 0;
			return -3;
		}
		data = grown;
		data_len = total;
	}

	if (c > 2 && ((c+1) * LEGACY_TRANSFER_WIDTH) >= data_len) {
		char buf[32];
		int blen = snprintf(buf, sizeof(buf), "BLE: transfer complete\n");
		cdc_tx_poll((uint8_t *)buf, blen, 10);
		data_legacy_t *d = (data_legacy_t *)data;
		RTC_InitTime(2000 + ((d->timestamp[0] - 208 + 256) % 256), d->timestamp[1], d->timestamp[2], d->timestamp[3], d->timestamp[4], d->timestamp[5]);
		data_flatSave(data, data_len);
		free(data);
		data = NULL;
		handle_after_rx();
		// Ready for the next transfer, which has to start with a header
		c = 0;
		return 0;
	}

	c++;
	return 0;
}

int legacy_usb_rx(uint8_t *buf, uint16_t len)
{
	static uint16_t rx_len, data_len;
	static uint8_t *data;

	PRINT("dump first 8 bytes: %02x %02x %02x %02x %02x %02x %02x %02x\n",
				buf[0], buf[1], buf[2], buf[3],
				buf[4], buf[5], buf[6], buf[7]);

	if (rx_len == 0) {
		if (memcmp(buf, "wang", 5))
			return -1;

		int init_len = len > LEGACY_HEADER_SIZE ? len : sizeof(data_legacy_t);
		init_len += MAX_PACKET_SIZE;
		data = malloc(init_len);
		if (data == NULL)
			return -3;
	}

	if (data == NULL)
		return -3; // this transfer was dropped, wait for the next header

	if (data_len && rx_len + len > data_len + MAX_PACKET_SIZE)
		len = data_len + MAX_PACKET_SIZE - rx_len;
	memcpy(data + rx_len, buf, len);
	rx_len += len;

	// The sizes are only there once the whole header has arrived
	if (!data_len && rx_len >= LEGACY_HEADER_SIZE) {
		data_legacy_t *d = (data_legacy_t *)data;
		uint32_t total = legacy_total_len(d);
		uint8_t *grown = NULL;
		if (total <= UINT16_MAX - MAX_PACKET_SIZE)
			grown = realloc(data, total + MAX_PACKET_SIZE);
		if (grown == NULL) {
			// Too long or does not fit in RAM: drop it and keep what is stored
			free(data);
			data = NULL;
			rx_len = 0;
			data_len = 0;
			return -3;
		}
		data = grown;
		data_len = total;
	}

	if ((rx_len > LEGACY_HEADER_SIZE) && rx_len >= data_len) {
		data_flatSave(data, data_len);
		free(data);
		// Ready for the next transfer
		data = NULL;
		rx_len = 0;
		data_len = 0;
		handle_after_rx();
	}
	return 0;
}

void legacy_bypass_auth()
{
    authorized = 1;   // skip auth entirely if KEY4 is pressed
}