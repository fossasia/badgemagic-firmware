#include "CH58x_common.h"

#include "utils.h"
#include "debug.h"

extern uint8_t *cfg_desc;

void usb_set_address(uint8_t ad);

USB_DEV_DESCR dev_desc = {
	.bLength = sizeof(USB_DEV_DESCR),
	.bDescriptorType = 0x01,
	.bcdUSB = 0x0110,

	.bDeviceClass = 0x00,
	.bDeviceSubClass = 0x00,
	.bDeviceProtocol = 0x00,

	.bMaxPacketSize0 = MAX_PACKET_SIZE,

	.idVendor = 0x0416,
	.idProduct = 0x5020,
	.bcdDevice = 0x0000,
	.iManufacturer = 1,
	.iProduct = 2,
	.iSerialNumber = 3,
	.bNumConfigurations = 0x01
};

/* String Descriptor Zero, Specifying Languages Supported by the Device */
static uint8_t lang_desc[] = {
	0x04,       /* bLength */
	0x03,       /* bDescriptorType */
	0x09, 0x04  /* wLANGID - en-US */
};

static uint16_t vendor_info[] = {
	36 | /* bLength */
	0x03 << 8, /* bDescriptorType */

	/* bString */
	'F', 'O', 'S', 'S', 'A', 'S', 'I', 'A', ' ',
	'W', 'A', 'S', ' ', 'H', 'E', 'R', 'E'
};

static uint16_t product_info[] = {
	32 | /* bLength */
	0x03 << 8, /* bDescriptorType */

	/* bString */
	'L', 'E', 'D', ' ',
	'B', 'a', 'd', 'g', 'e', ' ',
	'M', 'a', 'g', 'i', 'c'
};

/* "BM1144-C fw: " and the version, put together when asked for, so that
 * the length in the descriptor always is the length of what follows (the
 * fixed table took nine letters of VERSION whatever its length, and worked
 * the length out from VERSION_ABBR) */
static uint16_t serial_number[1 + 40];

static void *serial_desc(void)
{
	static const char head[] = "BM1144"
#ifndef HARDWARE_REV1
		"-C"
#endif
		" fw: ";
	int n = 0;
	for (const char *p = head; *p; p++)
		serial_number[++n] = *p;
	for (const char *p = VERSION; *p && n < 40; p++)
		serial_number[++n] = *p;
	serial_number[0] = (2 + 2 * n) | 0x03 << 8; // bLength, bDescriptorType
	return serial_number;
}

static void desc_dev(USB_SETUP_REQ *request)
{
	ctrl_start_load_block(&dev_desc, dev_desc.bLength);
}

static void desc_config(USB_SETUP_REQ *request)
{
	/* all of it and no more; ctrl_start_load_block() cuts it down to what
	 * the host asked for */
	ctrl_start_load_block(cfg_desc, ((USB_CFG_DESCR *)cfg_desc)->wTotalLength);
}

static void desc_string(USB_SETUP_REQ *request)
{
	uint8_t *strings[] = {
		lang_desc,
		(uint8_t *)vendor_info,
		(uint8_t *)product_info,
		serial_desc()
	};
	uint8_t index = request->wValue & 0xff;
	if (index < sizeof(strings) / sizeof(strings[0])) // any other: no answer here, the request is stalled
		ctrl_start_load_block(strings[index], strings[index][0]);
}

static void dev_getDesc(USB_SETUP_REQ *request)
{
	_TRACE();
	uint8_t type = request->wValue >> 8;
	
	PRINT("Descriptor type: 0x%02x\n", type);

	static const void (*desc_type_handlers[4])(USB_SETUP_REQ *request) = {
		NULL,
		desc_dev,
		desc_config,
		desc_string
	};
	if (type <= 3 && desc_type_handlers[type])
		desc_type_handlers[type](request);
}

static void dev_getStatus(USB_SETUP_REQ *request)
{
	_TRACE();
	// Remote Wakeup disabled | Bus powered, hardcoded for now
	uint8_t buf[] = {0, 0};
	ctrl_start_load_block(buf, 2);
}

static void dev_clearFeature(USB_SETUP_REQ *request)
{
	_TRACE();
	// DEVICE_REMOTE_WAKEUP and TEST_MODE are not available, ignore.
}

static void dev_setFeature(USB_SETUP_REQ *request)
{
	_TRACE();
	// DEVICE_REMOTE_WAKEUP and TEST_MODE are not available, ignore.
}

static void dev_setAddress(USB_SETUP_REQ *request)
{
	_TRACE();
	/* new address will be loadled in the next IN poll,
	so here just sending a ACK */
	usb_set_address(request->wValue & 0xff);
	ctrl_ack();
}

// For now, multiple configuration is not supported
static uint8_t devcfg;

static void dev_getConfig(USB_SETUP_REQ *request)
{
	_TRACE();
	ctrl_start_load_block(&devcfg, 1);
}

static void dev_setConfig(USB_SETUP_REQ *request)
{
	_TRACE();
	devcfg = (request->wValue) & 0xff;
	usb_eps_restart(); // the host begins every endpoint at DATA0 again
	ctrl_ack();
}

void handle_devreq(USB_SETUP_REQ *request)
{
	_TRACE();

	static const void (*dev_req_handlers[13])(USB_SETUP_REQ *request) = {
		dev_getStatus,
		dev_clearFeature,
		NULL, // Reserved
		dev_setFeature,
		NULL, // Reserved
		dev_setAddress,
		dev_getDesc,
		NULL, // set desc
		dev_getConfig,
		dev_setConfig,
		NULL, // get interface
		NULL, // set interface
		NULL, // sync frame
	};

	uint8_t req = request->bRequest;
	if (req <= 12 && dev_req_handlers[req])
		dev_req_handlers[req](request);
}
