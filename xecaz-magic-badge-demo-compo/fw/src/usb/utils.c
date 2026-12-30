#include "CH58x_common.h"

#include "utils.h"
#include "debug.h"

// A response a has been set, if not, that transaction is not handled
int res_sent;

static uint8_t *current_IN_buf;

static volatile uint8_t *len_regs[] = {
	&R8_UEP0_T_LEN,
	&R8_UEP1_T_LEN,
	&R8_UEP2_T_LEN,
	&R8_UEP3_T_LEN,
	&R8_UEP4_T_LEN,
	&R8_UEP5_T_LEN,
	&R8_UEP6_T_LEN,
	&R8_UEP7_T_LEN
};
static volatile uint8_t *ctrl_regs[] = {
	&R8_UEP0_CTRL,
	&R8_UEP1_CTRL,
	&R8_UEP2_CTRL,
	&R8_UEP3_CTRL,
	&R8_UEP4_CTRL,
	&R8_UEP5_CTRL,
	&R8_UEP6_CTRL,
	&R8_UEP7_CTRL
};

static void __handshake(uint8_t ep_num, int dir, int type, int tog, uint8_t len)
{
	_TRACE();
	if (ep_num > 7)
		return;

	char *type_mean[] = { "ACK", "NO_RESP", "NAK", "STALL"};
	PRINT("Loaded %d byte, DATA%d with an %s to EP%dIN.\n",
			len, tog != 0, type_mean[type], ep_num);

	/* only the half of the register that belongs to this direction is
	 * written: the other direction's answer and DATA0/1 state stay (they
	 * were overwritten before, and the toggle bit was picked by the value
	 * of tog instead of by the direction) */
	uint8_t ctrl = *ctrl_regs[ep_num];
	if (dir) {
		ctrl &= ~(MASK_UEP_T_RES | RB_UEP_T_TOG);
		ctrl |= type | (tog ? RB_UEP_T_TOG : 0);
		*len_regs[ep_num] = len;
	} else {
		ctrl &= ~(MASK_UEP_R_RES | RB_UEP_R_TOG);
		ctrl |= (type << 2) | (tog ? RB_UEP_R_TOG : 0);
	}

	res_sent = 1;
	*ctrl_regs[ep_num] = ctrl;
}

/* Is the OUT packet that just came in a new one? A packet with the wrong
 * DATA0/1 is a repeat (the host did not hear our ACK): the hardware has
 * acknowledged it again, and it must not be handed on a second time. */
int usb_out_is_new(void)
{
	res_sent = 1;
	return (R8_USB_INT_ST & RB_UIS_TOG_OK) != 0;
}

/* A new OUT packet was taken: the next one has the other DATA0/1 */
void usb_out_accept(uint8_t ep_num)
{
	if (ep_num > 7)
		return;
	*ctrl_regs[ep_num] ^= RB_UEP_R_TOG;
	res_sent = 1;
}

/* Put len bytes up for the host's next IN; the DATA0/1 state is kept in
 * the register and moves on in usb_in_done() */
void usb_in_load(uint8_t ep_num, uint8_t len)
{
	if (ep_num > 7)
		return;
	*len_regs[ep_num] = len;
	*ctrl_regs[ep_num] = (*ctrl_regs[ep_num] & ~MASK_UEP_T_RES) | UEP_T_RES_ACK;
}

/* The host has fetched the packet: the other DATA0/1 next time, and
 * nothing to send until something new is put up */
void usb_in_done(uint8_t ep_num)
{
	if (ep_num > 7)
		return;
	*ctrl_regs[ep_num] = ((*ctrl_regs[ep_num] ^ RB_UEP_T_TOG) & ~MASK_UEP_T_RES) | UEP_T_RES_NAK;
	res_sent = 1;
}

/* One direction of an endpoint back to DATA0 (CLEAR_FEATURE ENDPOINT_HALT) */
void usb_ep_restart(uint8_t ep_num, int in)
{
	if (ep_num > 7)
		return;
	if (in)
		*ctrl_regs[ep_num] = (*ctrl_regs[ep_num] & ~(RB_UEP_T_TOG | MASK_UEP_T_RES)) | UEP_T_RES_NAK;
	else
		*ctrl_regs[ep_num] = (*ctrl_regs[ep_num] & ~(RB_UEP_R_TOG | MASK_UEP_R_RES)) | UEP_R_RES_ACK;
}

/* Every data endpoint back to DATA0, nothing to send (bus reset,
 * SET_CONFIGURATION: the host starts at DATA0 then too) */
void usb_eps_restart(void)
{
	for (int i = 1; i < 8; i++)
		*ctrl_regs[i] = UEP_R_RES_ACK | UEP_T_RES_NAK;
}

void set_handshake(uint8_t ep_num, int type, int tog, uint8_t len)
{
	_TRACE();
	__handshake(ep_num, 1, type, tog, len);
}

void ctrl_ack()
{
	_TRACE();
	set_handshake(0, USB_ACK, 1, 0);
}

void clear_handshake_sent_flag()
{
	res_sent = 0;
}

int handshake_sent()
{
	return res_sent;
}

static uint8_t *p_buf;
static uint16_t remain_len, req_len, _tog;

static uint16_t 
load_chunk(void *ep_buf, void *block, uint16_t block_len, uint16_t req_len, 
				int tog)
{
	_TRACE();
	uint16_t remain_len = 0;

	if (req_len > MAX_PACKET_SIZE)
		req_len = MAX_PACKET_SIZE;

	if (block_len >= req_len) {
		remain_len = block_len - req_len;
		block_len = req_len;
	}
	p_buf = block;

	memcpy(ep_buf, p_buf, block_len);
	p_buf += block_len;

	set_handshake(0, USB_ACK, tog, block_len);

	PRINT("remain_len: %d\n", remain_len);
	return remain_len;
}

void usb_flush()
{
	_TRACE();
	remain_len = 0;
	_tog = 0;
}

int usb_load_next_chunk()
{
	_TRACE();
	if (remain_len) {
		remain_len = load_chunk(current_IN_buf, p_buf, remain_len, req_len,
				_tog);
		_tog = !_tog;
	} else {
		_tog = 0;
		return -1;
	}
	return remain_len;
}

uint16_t
usb_start_load_block(void *ep_IN_buf, void *buf, uint16_t len, int tog)
{
	_TRACE();
	req_len = len;
	current_IN_buf = ep_IN_buf;
	remain_len = load_chunk(ep_IN_buf, buf, len, len, tog);
	_tog = !tog;
	return remain_len;
}
