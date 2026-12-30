#include "data.h"
#include "power.h"
#include "leddrv.h"
#include "debug.h"
#include "legacyctrl.h"
#include "ngctrl.h"
#include "CH58x_common.h"
#include "usb/usb.h"

static uint16_t auth_code = 0;
static uint8_t  authorized = 0;

void legacy_set_auth_code(uint16_t code)
{
	auth_code  = code;
	authorized = 0;
}

void legacy_reset_auth()
{
	authorized = 0;
}

int legacy_ble_rx(uint8_t *val, uint16_t len)
{
	_TRACE();
	static uint16_t c, data_len, n;
	static uint8_t *data;

	if (len != LEGACY_TRANSFER_WIDTH) {
		char buf[32];
		int blen = snprintf(buf, sizeof(buf), "BLE: width mismatch %d\n", len);
		cdc_tx_poll((uint8_t *)buf, blen, 10);
		return -1;
	}

	if (!authorized) {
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

			if (attempt == auth_code) {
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
		n = bigendian16_sum(d->sizes, 8);
		data_len = LEGACY_HEADER_SIZE + LED_ROWS * n;
		char buf[48];
		int blen = snprintf(buf, sizeof(buf), "BLE: data_len=%d\n", data_len);
		cdc_tx_poll((uint8_t *)buf, blen, 10);
		data = realloc(data, data_len);
		if (!data) {
			char buf2[32];
			int blen2 = snprintf(buf2, sizeof(buf2), "BLE: realloc failed\n");
			cdc_tx_poll((uint8_t *)buf2, blen2, 10);
			return -3;
		}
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
	}

	c++;
	return 0;
}

/* State of a "wang" transfer over USB that is being put together */
static uint16_t usb_rx_len;
static uint32_t usb_data_len, usb_rx_last;
static uint8_t *usb_data;

/* Forget a transfer that was begun and not finished. Called on a USB bus
 * reset (the cable was pulled, or the host starts over), and from the
 * receiver when the transfer has stood still for two seconds: without it
 * everything sent afterwards, "wang" headers and commands alike, would be
 * taken for the rest of the old message. */
void legacy_usb_reset(void)
{
	free(usb_data);
	usb_data = NULL;
	usb_rx_len = 0;
	usb_data_len = 0;
}

int legacy_usb_rx(uint8_t *buf, uint16_t len)
{
	PRINT("dump first 8 bytes: %02x %02x %02x %02x %02x %02x %02x %02x\n",
				buf[0], buf[1], buf[2], buf[3],
				buf[4], buf[5], buf[6], buf[7]);

	/* this runs in the USB interrupt: the 32 kHz counter is read directly
	 * (it starts again once a day: 43200 << 16) */
	uint32_t now, again;
	do {
		now = R32_RTC_CNT_32K;
		again = R32_RTC_CNT_32K;
	} while (now != again);
	uint32_t gone = now >= usb_rx_last ? now - usb_rx_last : now + (43200u << 16) - usb_rx_last;
	if (usb_rx_len && gone > 2 * 32768u) // a transfer that stood still for 2 s is given up
		legacy_usb_reset();
	usb_rx_last = now;

	if (usb_rx_len == 0) {
		if (len > 4 && !memcmp(buf, "xgry", 4)) // one piece of a grey picture
			return stream_grey(buf + 4, len - 4) ? -1 : 0;
		if (len > 4 && !memcmp(buf, "xgrs", 4)) // store a grey animation
			return store_grey(buf + 4, len - 4) ? -1 : 0;
		if (len > 4 && !memcmp(buf, "xupd", 4)) // a new firmware
			return fw_update_cmd(buf + 4, len - 4) ? -1 : 0;
		if (len < 5 || memcmp(buf, "wang", 5))
			return -1;

		// room for the header however it is cut up, and one packet more
		usb_data = malloc(LEGACY_HEADER_SIZE + 2 * MAX_PACKET_SIZE);
		if (!usb_data)
			return -3;
		usb_data_len = 0;
	}

	/* never past the buffer: LEGACY_HEADER_SIZE + 2 packets until the
	 * length is known, the length + 1 packet after that */
	uint32_t room = usb_data_len ? usb_data_len + MAX_PACKET_SIZE
			: LEGACY_HEADER_SIZE + 2 * MAX_PACKET_SIZE;
	if (len > MAX_PACKET_SIZE || (uint32_t)usb_rx_len + len > room) {
		legacy_usb_reset();
		return -3;
	}
	memcpy(usb_data + usb_rx_len, buf, len);
	usb_rx_len += len;

	/* the sizes are in the header: read them only when all of it is here */
	if (!usb_data_len && usb_rx_len >= LEGACY_HEADER_SIZE) {
		data_legacy_t *d = (data_legacy_t *)usb_data;
		/* in 32 bits: 5953 columns * 11 would wrap to 11 in 16 */
		uint32_t total = LEGACY_HEADER_SIZE + (uint32_t)LED_ROWS * bigendian16_sum(d->sizes, 8);
		/* Reports come in whole packets: leave room for the padding of the
		 * last one (upstream allocated data_len exactly and wrote past it). */
		uint8_t *bigger = total <= LEGACY_STORE_MAX + LEGACY_HEADER_SIZE ?
				realloc(usb_data, total + MAX_PACKET_SIZE) : NULL;
		if (!bigger) { // too large or no memory: drop the transfer
			legacy_usb_reset();
			return -3;
		}
		usb_data = bigger;
		usb_data_len = total;
	}

	if (usb_data_len && (usb_rx_len > LEGACY_HEADER_SIZE) && usb_rx_len >= usb_data_len) {
		data_flatSave(usb_data, usb_data_len);
		/* ready for the next transfer (upstream kept the old counters and
		 * copied the next report into the freed buffer) */
		legacy_usb_reset();
		handle_after_rx();
	}
	return 0;
}

void legacy_bypass_auth()
{
    authorized = 1;   // skip auth entirely if KEY4 is pressed
}