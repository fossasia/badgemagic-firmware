
#include "CH58x_common.h"

#include "utils.h"
#include "debug.h"

extern void (*if_handlers[])(USB_SETUP_REQ *request);
extern void (*ep_handlers[])();

void handle_devreq(USB_SETUP_REQ *request);

void legacy_usb_reset(void);

static uint8_t address;

/* The request being served. A copy: ep0buf is used again for the data that
 * follows, in both directions, so the request cannot be read from there
 * once the SETUP packet has been dealt with. */
static USB_SETUP_REQ setup;

/* Who takes the data stage of a host-to-device request, if anyone */
static void (*out_cb)(uint8_t *buf, uint16_t len);

void ctrl_expect_out(void (*cb)(uint8_t *buf, uint16_t len))
{
	out_cb = cb;
}

/* EP0 + EP4(IN + OUT) */
__attribute__((aligned(4))) uint8_t ep0buf[64 + 64 + 64];

void usb_set_address(uint8_t ad)
{
	address = ad;
}

/* Answer the current request with buf; never more than the host asked for */
void ctrl_start_load_block(void *buf, uint16_t len)
{
	if (len > setup.wLength)
		len = setup.wLength;
	usb_start_load_block(ep0buf, buf, len, 1);
}

/* Requests to an endpoint: its halt state. Endpoints here never halt, so
 * clearing it only puts the direction back to DATA0, as the host does. */
static void handle_epreq(USB_SETUP_REQ *request)
{
	static uint8_t status[2];
	uint8_t ep = request->wIndex & 0x0f;

	if (request->bRequestType & USB_REQ_TYP_MASK) // class or vendor: none
		return;
	switch (request->bRequest) {
	case USB_GET_STATUS:
		ctrl_start_load_block(status, 2);
		break;
	case USB_CLEAR_FEATURE:
		if (ep)
			usb_ep_restart(ep, request->wIndex & 0x80);
		ctrl_ack();
		break;
	default:
		break;
	}
}

static void route_interfaces(USB_SETUP_REQ *request)
{
	_TRACE();

	uint8_t ifn = request->wIndex & 0xff;
	PRINT("wInterfaceNumber: 0x%02x\n", ifn);

	if (if_handlers[ifn])
		if_handlers[ifn](request);
}

static void ep_handler()
{
	_TRACE();

	uint8_t token = R8_USB_INT_ST & MASK_UIS_TOKEN;
	switch(token) {

	case UIS_TOKEN_SETUP: {
		/* a new request ends whatever was left of the one before */
		memcpy(&setup, ep0buf, sizeof(setup));
		usb_flush();
		out_cb = NULL;
		/* the data and status stages begin with DATA1; nothing to send
		 * until a handler puts something up */
		R8_UEP0_CTRL = RB_UEP_R_TOG | RB_UEP_T_TOG | UEP_R_RES_ACK | UEP_T_RES_NAK;
		print_setuppk(&setup);

		/* Each interface will have their own request handler */
		uint8_t recip = setup.bRequestType & USB_REQ_RECIP_MASK;
		if (recip == USB_REQ_RECIP_INTERF)
			route_interfaces(&setup);
		else if (recip == USB_REQ_RECIP_DEVICE)
			handle_devreq(&setup);
		else if (recip == USB_REQ_RECIP_ENDP)
			handle_epreq(&setup);

		if (!handshake_sent()) { // nobody knows this request: say so, do not leave the host waiting
			R8_UEP0_CTRL = RB_UEP_R_TOG | RB_UEP_T_TOG | UEP_R_RES_STALL | UEP_T_RES_STALL;
			usb_out_is_new(); // (marks the transaction as handled)
		}
		break;
	}

	case UIS_TOKEN_OUT:
		if (out_cb) { // the data of a host-to-device request
			void (*cb)(uint8_t *buf, uint16_t len) = out_cb;
			out_cb = NULL;
			cb(ep0buf, R8_USB_RX_LEN);
		} else if (setup.bRequestType & 0x80) {
			/* the host ends a read, perhaps early: nothing more to send */
			usb_flush();
			R8_UEP0_CTRL = (R8_UEP0_CTRL & ~MASK_UEP_T_RES) | UEP_T_RES_NAK;
		}
		usb_out_is_new();
		break;

	case UIS_TOKEN_IN:
		R8_USB_DEV_AD = address; // a new address counts from the end of SET_ADDRESS
		if (usb_load_next_chunk() < 0) // all sent
			R8_UEP0_CTRL = (R8_UEP0_CTRL & ~MASK_UEP_T_RES) | UEP_T_RES_NAK;
		usb_out_is_new();
		break;
	
	default:
		break;
	}
}

void ctrl_init()
{
	ep_cb_register(0, ep_handler);
	dma_register(0, ep0buf);
}

static void route_enpoints()
{
	_TRACE();

	/* Workaround to solve a setup packet with EP 0x02 for unknown reason.
	This happens when return from the bootloader or after a sotfware reset. */
	uint8_t token = R8_USB_INT_ST & MASK_UIS_TOKEN;
	if (token == UIS_TOKEN_SETUP) {
		ep_handlers[0]();
		return; // (it ran a second time below when the endpoint number was 0)
	}

	uint8_t ep_num = R8_USB_INT_ST & MASK_UIS_ENDP;

	if (ep_num < 8 && ep_handlers[ep_num])
		ep_handlers[ep_num]();
}

static void handle_busReset()
{
	_TRACE();
	R8_USB_DEV_AD = 0;
	address = 0; // or the next IN on endpoint 0 would bring the old address back
	usb_flush();
	out_cb = NULL;
	legacy_usb_reset(); // a message transfer that was under way is over
	R8_UEP0_CTRL = UEP_R_RES_ACK | UEP_T_RES_NAK;
	R8_UEP1_CTRL = UEP_R_RES_ACK | UEP_T_RES_NAK;
	R8_UEP2_CTRL = UEP_R_RES_ACK | UEP_T_RES_NAK;
	R8_UEP3_CTRL = UEP_R_RES_ACK | UEP_T_RES_NAK;
	R8_UEP4_CTRL = UEP_R_RES_ACK | UEP_T_RES_NAK;
	R8_UEP5_CTRL = UEP_R_RES_ACK | UEP_T_RES_NAK;
	R8_UEP6_CTRL = UEP_R_RES_ACK | UEP_T_RES_NAK;
	R8_UEP7_CTRL = UEP_R_RES_ACK | UEP_T_RES_NAK;
}

static void handle_powerChange()
{
	_TRACE();
	if (R8_USB_MIS_ST & RB_UMS_SUSPEND) {
		;// suspend
	}
	else {
		;// resume
	}
}

__INTERRUPT
__HIGH_CODE
void USB_IRQHandler(void) {
	uint8_t intflag = R8_USB_INT_FG;
	clear_handshake_sent_flag();
	PRINT("\nusb: new interrupt\n");
	print_intflag_reg();

	if (intflag & RB_UIF_TRANSFER) {
		PRINT("usb: RX Length reg: %d\n", R8_USB_RX_LEN);
		print_status_reg();

		route_enpoints();
	}
	else if (intflag & RB_UIF_BUS_RST) {
		handle_busReset();
	}
	else if (intflag & RB_UIF_SUSPEND) {
		handle_powerChange();
	}

	if (handshake_sent() == 0) {
		PRINT("WARN: This transaction is being IGNORED!\n");
	}
	R8_USB_INT_FG = intflag; // clear interrupt flags
}