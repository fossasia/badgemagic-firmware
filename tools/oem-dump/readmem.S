/* 64-byte command packet for WCH ISP bootloader 02.40 on CH582.
 * The bootloader copies each received packet to 0x2000605C. After the
 * DATA_READ overflow has pointed the handler of unused command 0xB0 at
 * 0x2000608C (packet offset 0x30), sending this packet makes the bootloader
 * read 56 bytes of flash at <addr> with its own raw flash reader and return
 * them like a normal reply. Nothing is written to flash.
 */
	.option norvc
	.section .text
	.globl pkt
pkt:	.byte 0xB0, 0, 0, 0
	.word 0                     /* +4: flash address, patched by the host */
code:	lui   a5, 0x20006
	lw    a0, 0x60(a5)          /* address from the packet (0x20006060) */
	lui   a1, 0x20006
	addi  a1, a1, -0x2a         /* reply buffer + 6 = 0x20005FD6 */
	li    a2, 56
	jal   ra, bl_read_flash       /* bootloader's read_flash(addr, buf, len) */
	li    a4, 62
	sb    a4, -0x5cf(gp)        /* reply length */
	j     bl_reply_ok            /* bootloader's "status = ok, send reply" */
	.org  0x30
entry:	j     code
	.org  0x40
