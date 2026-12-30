#include "CH58x_common.h"
#include "CH58x_sys.h"
#include "sched.h"

#include "leddrv.h"
#include "button.h"
#include "bmlist.h"
#include "resource.h"
#include "animation.h"
#include "font.h"
#include "font3x5.h"
#if HW_KEY_COUNT == 4
#include "auxbtn.h"
#endif

#include "power.h"
#include "data.h"
#include "config.h"
#include "debug.h"

#include "usb/usb.h"
#include "legacyctrl.h"
#include "fx.h"

#define NEXT_STATE(v, min, max) \
				(v)++; \
				if ((v) >= (max)) \
					(v) = (min)

enum MODES {
	MENU = 0,
    NORMAL,
    DOWNLOAD,
    CLOCK,
	GAME,
	POWER_OFF,
    MODES_COUNT,
};

#define ANI_BASE_SPEED_T      (200000) // uS
#define ANI_MARQUE_SPEED_T    (100000) // uS
#define ANI_FLASH_SPEED_T     (500000) // uS
#define SCAN_BOOTLD_BTN_SPEED_T         (200000) // uS
#define ANI_SPEED_STRATEGY(speed_level) \
				(ANI_BASE_SPEED_T - ((speed_level) \
				* ANI_BASE_SPEED_T / 8))

#define ANI_NEXT_STEP       (1 << 0)
#define ANI_MARQUE          (1 << 1)
#define ANI_FLASH           (1 << 2)
#define SCAN_BOOTLD_BTN     (1 << 3)
#define BLE_NEXT_STEP       (1 << 4)
#define CLOCK_TICK          (1 << 5)
#define STOPWATCH_TICK  	(1 << 6)
#define BLE_OFF_DONE 		(1 << 7)
#define GREY_NEXT           (1 << 8) // next picture of the stored grey animation

/* Stored grey animation, in the data flash between the legacy pictures
 * (offset 0, at most 8192 + 64 bytes) and the settings (near the end):
 *   8 bytes: "xgr1", number of pictures (16 bit, low byte first), 2 x zero
 *   then per picture GREY_PIC_SIZE bytes: time on display in units of 20 ms
 *   (1 .. 255), then 242 bytes of levels packed as in stream_grey(). */
#define GREY_STORE_OFFS     (0x2400)
#define GREY_STORE_END      (0x7000) // the update bookkeeping of the two-slot layout sits at 0x7000
#define GREY_PIC_SIZE       (1 + LED_COLS * LED_ROWS / 2)
#define GREY_PIC_MAX        ((GREY_STORE_END - GREY_STORE_OFFS - 8) / GREY_PIC_SIZE)
/* The big store: the upper half of the code flash, which the firmware
 * (about 190 KiB, from address 0) does not reach. tools/build-fw.sh refuses
 * an image that grows into it. Same layout as in the data flash. */
#define GREY_ROM_BLOCK      (4096)
/* A new firmware image waits here, behind the scene, until it has been
 * checked; then fw_apply() copies it over the running one. (Until
 * 2026-12-29 this was a store for 943 grey pictures.) */
#define UPD_OFFS            (0x38000)
#define UPD_END             (0x70000)
/* Below it, the scene for the effects engine (fx.c): "xfx1", length (16 bit),
 * two zero bytes, then the scene. tools/build-fw.sh keeps the firmware below. */
#define FX_OFFS             (0x34000)
#define FX_END              (0x38000)
#define FX_FRAME_TICKS      (40) // 25 ms: 40 pictures a second



static tmosTaskID common_taskid = INVALID_TASK_ID ;

volatile uint16_t fb[LED_COLS] = {0};

/* Grey picture: two buffers of GREY_PLANES bit planes. The display shows
 * grey_fb[grey_front] while grey_on is set; the other one is filled by
 * stream_grey() and swapped in on commit, so a half-received picture never
 * shows. While grey_on is 0 the display works exactly as before, from fb[]. */
/* The third buffer is for the effects engine only: one on show, one waiting
 * for the display's next sweep, one to draw the next picture into. */
volatile uint16_t grey_fb[3][GREY_PLANES][LED_COLS];
volatile uint8_t grey_front, grey_on;
static uint8_t grey_playing; // the stored animation is running
static uint16_t grey_n, grey_i;
static uint8_t grey_fx;  // what is playing is drawn by the effects engine
static uint8_t fx_ticks;  // time per picture of the scene playing, in system ticks
/* The engine's finished picture waits here (buffer number + 1) until the
 * display starts its next sweep, so no sweep shows half of two pictures. */
volatile uint8_t grey_swap;
/* How long each bit plane is lit, in timer counts. In RAM so that the USB
 * command "xgrs" 0x40 can change them while the LEDs are being measured. */
volatile uint32_t grey_t[GREY_PLANES] = { GREY_UNIT, GREY_UNIT * 2, GREY_UNIT * 4, GREY_UNIT * 8 };
/* How fast the engine draws, shown on the display while fx_stats is set
 * (KEY1 switches it): pictures in the last full second, and the longest
 * drawing time of that second in ms. */
static uint8_t fx_stats, fx_fps, fx_ms_max;
/* The same for the probe over USB, counted from one probe to the next:
 * pictures drawn, their slowest and their summed time (1/32768 s). */
static volatile uint32_t pr_frames, pr_worst, pr_sum, pr_t0;
volatile int mode, is_play_sequentially = 1;

__HIGH_CODE

static void mode_setup_normal();

#define LED_TICK ((FREQ_SYS / 2000) / 2) // 4 kHz
// same three writes as TMR0_TimerInit(): new period, counting from 0
#define TMR0_RESTART(end) do { \
		R32_TMR0_CNT_END = (end); \
		R8_TMR0_CTRL_MOD = RB_TMR_ALL_CLEAR; \
		R8_TMR0_CTRL_MOD = RB_TMR_COUNT_EN; \
	} while (0)
static void grey_play_step();
static int grey_play_start();
static void back_to_normal();

__HIGH_CODE
static void bm_transition()
{
	if (is_play_sequentially) {
		is_play_sequentially = 0;
		bmlist_gohead();
		return;
	}

	bmlist_current()->anim_step = 0;
	bmlist_gonext();
	if (bmlist_current() == bmlist_head()) {
		is_play_sequentially = 1;
		return;
	}
}
void play_splash(xbm_t *xbm, int col, int row, int spT)
{
	while (ani_xbm_scrollup_pad(xbm, 11, 11, 11, fb, 0, 0) != 0) {
		DelayMs(spT);
	}
}

void load_bmlist()
{
	data_legacy_t header;
	data_get_header(&header);
	if (memcmp(header.header, "wang", 5))
		return; // There is no bitmap stored in flash

	bm_t *curr_bm = bmlist_current();
	int loaded = 0;

	for (int i=0; i<8; i++) {
		bm_t *bm = flash2newbm(i);
		if (bm == NULL)
			continue;
		bmlist_append(bm);
		loaded++;
	}
	if (!loaded) // nothing usable in the store: keep what is shown, the list must not run empty
		return;
	bmlist_gonext();

	bmlist_drop(curr_bm);
}

static uint16_t common_tasks(tmosTaskID task_id, uint16_t events)
{
	static int marque_step, flash_step;

	if (events & GREY_NEXT) {
		if (grey_playing)
			grey_play_step();
		return events ^ GREY_NEXT;
	}

	if(events & ANI_NEXT_STEP) {

		static int (*animations[])(bm_t *bm, uint16_t *fb) = {
			ani_scroll_left,
			ani_scroll_right,
			ani_scroll_up,
			ani_scroll_down,
			ani_fixed,
			ani_animation,
			ani_snowflake,
			ani_picture,
			ani_laser
		};

		bm_t *bm = bmlist_current();
		/* the mode byte comes from an upload as it is: an animation number
		 * beyond the table, or a speed above 8, must not be used */
		unsigned ani = LEGACY_GET_ANIMATION(bm->modes), spd = LEGACY_GET_SPEED(bm->modes);
		if (ani >= sizeof(animations) / sizeof(animations[0]))
			ani = 0;
		if (spd > 7)
			spd = 7;
		if (animations[ani])
			if (animations[ani](bm, fb) == 0
				&& is_play_sequentially) {
				bm->anim_step = 0;
				bmlist_gonext();
			}
		if (bm->is_flash) {
			ani_flash(bm, fb, flash_step);
		}
		if (bm->is_marquee) {
			ani_marque(bm, fb, marque_step);
		}

		uint32_t t = ANI_SPEED_STRATEGY(spd);
		tmos_start_task(common_taskid, ANI_NEXT_STEP, t / 625);

		return events ^ ANI_NEXT_STEP;
	}

	if (events & ANI_MARQUE) {
		bm_t *bm = bmlist_current();
		marque_step++;
		if (bm->is_marquee) {
			ani_marque(bm, fb, marque_step);
		}

		return events ^ ANI_MARQUE;
	}

	if (events & SCAN_BOOTLD_BTN) {
		static uint32_t hold;
		hold = isPressed(KEY2) ? hold + 1 : 0;
		/* upstream jumped to address 0 here ("bootloader button"). On this
		 * board that hangs the badge with a dark display until a reset
		 * (seen 2026-12-28), so holding KEY2 no longer does it. */
		(void)hold;

		return events ^ SCAN_BOOTLD_BTN;
	}

	if (events & ANI_FLASH) {
		bm_t *bm = bmlist_current();
		flash_step++;

		if (bm->is_flash) {
			ani_flash(bm, fb, flash_step);
		}
		if (bm->is_marquee) {
			ani_marque(bm, fb, marque_step);
		}

		return events ^ ANI_FLASH;
	}

	if (events & BLE_OFF_DONE) {
		back_to_normal();
		return events ^ BLE_OFF_DONE;
	}

	return 0;
}

static void spawn_tasks()
{
	common_taskid = TMOS_ProcessEventRegister(common_tasks);

	tmos_start_reload_task(common_taskid, ANI_MARQUE, ANI_MARQUE_SPEED_T / 625);
	tmos_start_reload_task(common_taskid, ANI_FLASH, ANI_FLASH_SPEED_T / 625);
	tmos_start_reload_task(common_taskid, SCAN_BOOTLD_BTN,
				SCAN_BOOTLD_BTN_SPEED_T / 625);
	tmos_start_task(common_taskid, ANI_NEXT_STEP, 500000 / 625);
}

static void start_normal_animation()
{
	tmos_start_reload_task(common_taskid, ANI_MARQUE, ANI_MARQUE_SPEED_T / 625);
	tmos_start_reload_task(common_taskid, ANI_FLASH, ANI_FLASH_SPEED_T / 625);
	tmos_start_task(common_taskid, ANI_NEXT_STEP, 500000 / 625);
}

static void resume_from_streaming()
{
	start_normal_animation();
}

static void stop_all_animation()
{
	tmos_stop_task(common_taskid, ANI_NEXT_STEP);
	tmos_stop_task(common_taskid, ANI_MARQUE);
	tmos_stop_task(common_taskid, ANI_FLASH);
	tmos_stop_task(common_taskid, GREY_NEXT);
	grey_playing = 0;
	grey_fx = 0;
	grey_swap = 0;
	grey_on = 0;
	memset(fb, 0, sizeof(fb));
}

int streaming_enabled;

uint8_t streaming_setting(uint8_t *params, uint16_t len)
{
	if (params[0] == 0x00) { // enter streaming mode
		stop_all_animation();
		streaming_enabled = 1;
	} else if (params[0] == 0x01) { // return to normal mode
		resume_from_streaming();
		streaming_enabled = 0;
	}
	return 0;
}

/* KEY1 pressed: while the effects engine draws, it switches the speed
 * readout on and off and the press is used up (1). */
int grey_key1()
{
	if (!grey_playing || !grey_fx)
		return 0;
	fx_stats = !fx_stats;
	return 1;
}

/* KEY2 pressed while a grey animation plays: go on to the next thing there
 * is to show, in a circle: scene, stored pictures, messages. Returns 0 only
 * when messages are next; the caller then leaves the grey display. */


/* Leave the grey display (streamed or stored) and show what the current
 * mode normally shows. Called on any button press and on "leave". */
void grey_off()
{
	if (!grey_on && !grey_playing)
		return;
	tmos_stop_task(common_taskid, GREY_NEXT);
	grey_playing = 0;
	grey_on = 0;
	streaming_enabled = 0;
	if (mode == NORMAL)
		start_normal_animation();
}

/* levels packed 4 bits each (high half of a byte first), column by column,
 * top to bottom -> bit planes of grey_fb[buf] */
static void grey_unpack(int buf, int col, int pairs, const uint8_t *d)
{
	for (int n = 0; n < pairs * 2 * LED_ROWS; n++) {
		int lvl = (n & 1) ? (d[n >> 1] & 0x0f) : (d[n >> 1] >> 4);
		int c = col + n / LED_ROWS, row = n % LED_ROWS;
		for (int p = 0; p < GREY_PLANES; p++) {
			uint16_t v = grey_fb[buf][p][c] & ~(1 << row);
			grey_fb[buf][p][c] = v | (((lvl >> p) & 1) << row);
		}
	}
}

/* number of pictures of a complete stored animation, or 0 */


/* KEY2 pressed: while a grey animation plays there is nothing to go on to,
 * and the press is used up (1) so that it does not end the animation. */
int grey_key2()
{
	return grey_playing && mode == NORMAL;
}

static int grey_store_count()
{
	uint8_t h[8];

	EEPROM_READ(GREY_STORE_OFFS, h, sizeof(h));
	if (memcmp(h, "xgr1", 4))
		return 0;
	int n = h[4] | (h[5] << 8);
	return (n > 0 && n <= GREY_PIC_MAX) ? n : 0;
}

/* start the stored animation; 0 if there is none */
static int grey_play_start()
{
	const uint8_t *h = (const uint8_t *)FX_OFFS;
	int n = 1;

	int fx = !memcmp(h, "xfx1", 4)
			&& !fx_init(h + 8, MIN(h[4] | (h[5] << 8), FX_END - FX_OFFS - 8));
	if (!fx)
		n = grey_store_count();
	if (!n)
		return 0;
	stop_all_animation();
	grey_fx = fx; // after stop_all_animation(), which clears it
	// 16 ticks = 10 ms is the shortest a scene may ask for
	fx_ticks = (fx && h[10] >= 16) ? h[10] : FX_FRAME_TICKS;
	grey_n = n;
	grey_i = 0;
	grey_playing = 1;
	tmos_set_event(common_taskid, GREY_NEXT);
	return 1;
}

/* Levels (row by row) into the bit planes the display interrupt shows.
 * From RAM: in the flash this loop took about as long as drawing a
 * picture (found 2026-12-29: 8 ms of drawing, but 16 ms from picture to
 * picture). */
/* The engine's level -> the bit planes shown for it. Level n is planes n:
 * since led_write2dcol_fast() (2026-12-29) the light measured with a webcam
 * as light meter rises evenly, within 4 %, from level 1 to 15
 * (notes/2026-12-29-led-level-calibration.md). Before that the pin write
 * took 83 us, longer than planes 0 and 1, the levels were out of order and
 * this table put them right. Kept for tuning over USB ("xgrs" 0x40).
 * Not const: it has to lie in RAM, grey_pack() reads it for every LED. */
static uint8_t grey_lut[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };

__HIGH_CODE
__attribute__((noinline, optimize("O2", "no-tree-loop-distribute-patterns")))
static void grey_pack(const uint8_t *lv, volatile uint16_t (*dst)[LED_COLS])
{
	for (int c = 0; c < LED_COLS; c++) {
		uint32_t p0 = 0, p1 = 0, p2 = 0, p3 = 0;
		const uint8_t *q = lv + c;
		for (int row = 0; row < LED_ROWS; row++) {
			uint32_t l = grey_lut[*q & 15];
			q += FX_W;
			p0 |= (l & 1) << row;
			p1 |= ((l >> 1) & 1) << row;
			p2 |= ((l >> 2) & 1) << row;
			p3 |= ((l >> 3) & 1) << row;
		}
		dst[0][c] = p0;
		dst[1][c] = p1;
		dst[2][c] = p2;
		dst[3][c] = p3;
	}
}

static volatile uint8_t grey_packing; // 1 + the buffer the scene is being packed into, or 0
static uint8_t stream_back = 0xff;    // the buffer a streamed picture is put together in

static void grey_play_step()
{
	static uint8_t pic[GREY_PIC_SIZE];
	int back = !grey_front;

	if (grey_fx) {
		static uint8_t lv[FX_W * FX_H];
		static uint32_t sec_start, frames, worst;
		uint32_t now = TMOS_GetSystemClock(); // ticks of 625 us

		/* draw into the buffer that is neither on show nor waiting. The
		 * waiting one is read first: if the display takes it over in
		 * between, both readings name the same buffer and all is well. */
		uint8_t waiting = grey_swap, shown = grey_front;
		back = 0;
		while (back == shown || back + 1 == waiting)
			back++;
		uint32_t c0 = R32_RTC_CNT_32K;        // 1/32768 s

		fx_frame(now / 8 * 5, lv);

		frames++;
		if (now - sec_start >= 1600) {
			fx_fps = frames > 99 ? 99 : frames;
			fx_ms_max = worst > 3200 ? 99 : (worst * 1000 + 16384) / 32768;
			frames = worst = 0;
			sec_start = now;
		}
		if (fx_stats) { // "FF MM" in the small font, on a dark strip
			char txt[5] = { '0' + fx_fps / 10, '0' + fx_fps % 10, ' ',
					'0' + fx_ms_max / 10, '0' + fx_ms_max % 10 };
			for (int row = 0; row < 7; row++)
				memset(lv + row * FX_W, 0, 21);
			for (int k = 0; k < 5; k++)
				for (int i = 0; i < 4; i++)
					for (int row = 0; row < 5; row++)
						if ((font3x5[txt[k] - ' '][i] >> row) & 1)
							lv[(row + 1) * FX_W + 1 + k * 4 + i] = 15;
		}
		/* USB (an interrupt) may have stopped the scene while this picture
		 * was drawn; grey_packing tells it which buffer not to use */
		grey_packing = back + 1;
		if (!grey_playing || !grey_fx) {
			grey_packing = 0;
			return;
		}
		grey_pack(lv, grey_fb[back]);
		// drawing and packing together: what one picture costs
		uint32_t took = (R32_RTC_CNT_32K - c0) & 0xffff;
		if (took > worst)
			worst = took;
		pr_frames++;
		pr_sum += took;
		if (took > pr_worst)
			pr_worst = took;
		uint32_t irq;
		SYS_DisableAllIrq(&irq);
		if (!grey_playing || !grey_fx) { // stopped meanwhile: this picture is not shown
			grey_packing = 0;
			SYS_RecoverIrq(irq);
			return;
		}
		if (grey_on) {
			grey_swap = back + 1; // taken over by the display interrupt
		} else {
			grey_swap = 0;
			grey_front = back;
			grey_on = 1;
		}
		grey_packing = 0;
		SYS_RecoverIrq(irq);
		/* the next picture is due fx_ticks after this one began, not
		 * after it was finished (measured 2026-12-29: 11 ms of drawing on
		 * top of the 25 ms gave 23 pictures a second) */
		uint32_t used = TMOS_GetSystemClock() - now;
		tmos_start_task(common_taskid, GREY_NEXT,
				used + 2 >= fx_ticks ? 2 : fx_ticks - used);
		return;
	}
	EEPROM_READ(GREY_STORE_OFFS + 8 + grey_i * GREY_PIC_SIZE, pic, sizeof(pic));
	grey_packing = back + 1; // as above: USB may stop the animation at any moment
	if (!grey_playing) {
		grey_packing = 0;
		return;
	}
	grey_unpack(back, 0, LED_COLS / 2, pic + 1);
	uint32_t irq;
	SYS_DisableAllIrq(&irq);
	if (!grey_playing) {
		grey_packing = 0;
		SYS_RecoverIrq(irq);
		return;
	}
	grey_front = back;
	grey_on = 1;
	grey_packing = 0;
	SYS_RecoverIrq(irq);
	if (++grey_i >= grey_n)
		grey_i = 0;
	// 20 ms = 32 system ticks of 625 us
	tmos_start_task(common_taskid, GREY_NEXT, (pic[0] ? pic[0] : 1) * 32);
}

#define GREY_S_BEGIN (0)
#define GREY_S_DATA  (1)
#define GREY_S_END   (2)
#define GREY_S_ERASE (3)
#define GREY_R_BEGIN (4)
#define GREY_R_DATA  (5)
#define GREY_R_END   (6)
#define GREY_R_ERASE (7)
#define FX_R_BEGIN   (8)  // the same four for the effects engine's scene;
#define FX_R_DATA    (9)  // its "end" carries the scene's length
#define FX_R_END     (10)
#define FX_R_ERASE   (11)

/* Copy a checked image from the waiting area over the running firmware and
 * restart. Runs from RAM with every interrupt off, and calls nothing that
 * lives in the flash. If the power fails in here the badge has no firmware
 * and needs the bootloader (KEY2 + short on C3) once more. */
__HIGH_CODE
__attribute__((noinline, noreturn, optimize("no-tree-loop-distribute-patterns",
		"no-delete-null-pointer-checks", "no-isolate-erroneous-paths-dereference")))
static void fw_apply(const volatile uint32_t *src, uint32_t len)
{
	static uint32_t page[64];

	for (uint32_t a = 0; a < len; a += GREY_ROM_BLOCK) {
		uint32_t n = len - a < GREY_ROM_BLOCK ? len - a : GREY_ROM_BLOCK;
		for (int try = 0; try < 4; try++) {
			FLASH_ROM_ERASE(a, GREY_ROM_BLOCK);
			for (uint32_t o = 0; o < n; o += sizeof(page)) {
				for (uint32_t i = 0; i < 64; i++)
					page[i] = src[(a + o) / 4 + i];
				FLASH_ROM_WRITE(a + o, page, sizeof(page));
			}
			uint32_t bad = 0;
			for (uint32_t i = 0; i < n / 4; i++)
				bad |= ((const volatile uint32_t *)a)[i] ^ src[a / 4 + i];
			if (!bad)
				break;
		}
	}
	SYS_ResetExecute();
	while (1)
		;
}

static uint32_t crc32_rom(const uint8_t *p, uint32_t n)
{
	uint32_t c = 0xffffffff;
	while (n--) {
		c ^= *p++;
		for (int k = 0; k < 8; k++)
			c = (c >> 1) ^ (0xedb88320 & -(c & 1));
	}
	return ~c;
}

/* Two areas of the code flash are written over USB or Bluetooth piece by
 * piece: the effects scene (store_grey ops 8..11) and, over USB only, a new
 * firmware image (magic "xupd", ops 0..3). op here: 0 begin, 1 data, 2 end,
 * 3 erase.
 *   begin
 *   data:  offset (24 bit), n, n bytes; offset and n are multiples of 4
 *   end:   scene: length (16 bit). Firmware: length (32 bit, a multiple of
 *          256), CRC-32 (32 bit); if both fit what was received, the image
 *          replaces the running firmware and the badge restarts.
 *   erase
 * Every address is checked against the area before the flash is touched.
 * Status: 0 done, 1 refused, 2 erase failed, 3 write failed, 4 read back
 * differs, 5 length or CRC of the image wrong, 6 not an image. */
static uint8_t rom_area_op(int upd, int op, uint8_t *params, uint16_t len)
{
	static uint32_t erased_upto; // 0: no upload in progress
	static uint32_t base, end;   // the area of that upload
	static uint32_t buf[14]; // the flash functions want an aligned source
	uint32_t my_base = upd ? UPD_OFFS : FX_OFFS;

	switch (op) {
	case 0:
	case 3:
		if (!upd && grey_playing)
			grey_off();
		base = my_base;
		end = upd ? UPD_END : FX_END;
		erased_upto = 0;
		if (FLASH_ROM_ERASE(base, GREY_ROM_BLOCK))
			return 2;
		if (op == 0)
			erased_upto = base + GREY_ROM_BLOCK;
		else if (!upd && mode == NORMAL) // show what is left
			grey_play_start();
		return 0;
	case 1: {
		if (len < 5 || !erased_upto || base != my_base)
			return 1;
		uint32_t addr = base + 8
				+ (params[1] | (params[2] << 8) | ((uint32_t)params[3] << 16));
		uint32_t n = params[4];
		if (5 + n > len || !n || n > sizeof(buf) || (n & 3) || (addr & 3)
				|| addr < base + 8 || addr + n > end
				|| addr + GREY_ROM_BLOCK < erased_upto)
			return 1;
		while (erased_upto < addr + n) {
			if (erased_upto + GREY_ROM_BLOCK > end
					|| FLASH_ROM_ERASE(erased_upto, GREY_ROM_BLOCK))
				return 2;
			erased_upto += GREY_ROM_BLOCK;
		}
		memcpy(buf, params + 5, n);
		if (FLASH_ROM_WRITE(addr, buf, n))
			return 3;
		return memcmp((const void *)addr, buf, n) ? 4 : 0;
	}
	case 2: {
		if (len < (upd ? 9 : 3) || !erased_upto || base != my_base)
			return 1;
		if (upd) {
			uint32_t n, crc;
			memcpy(&n, params + 1, 4);
			memcpy(&crc, params + 5, 4);
			if (n < 0x1000 || n > FX_OFFS || (n & 255)
					|| base + 8 + n > erased_upto
					|| crc32_rom((const uint8_t *)base + 8, n) != crc)
				return 5;
			// every image begins with a jump (jal) to its start code
			if ((*(const uint32_t *)(base + 8) & 0x7f) != 0x6f)
				return 6;
			erased_upto = 0;
			stop_all_animation();
			PFIC->IRER[0] = 0xffffffff;
			PFIC->IRER[1] = 0xffffffff;
			leds_releaseall();
			fw_apply((const volatile uint32_t *)(base + 8), n);
		}
		uint32_t n = params[1] | (params[2] << 8);
		if (!n || base + 8 + n > erased_upto)
			return 1;
		memcpy(buf, "xfx1", 4);
		buf[1] = n;
		erased_upto = 0;
		if (FLASH_ROM_WRITE(base, buf, 8))
			return 3;
		if (mode == NORMAL)
			grey_play_start();
		return 0;
	}
	}
	return 1;
}

/* A new firmware over USB (magic "xupd"; not reachable over Bluetooth,
 * where anybody in range could send it). The first byte is the op; with
 * bit 7 set the badge answers with a report "xupd", op, status. */
static uint8_t boot_reset; // R8_RESET_STATUS as main() found it
uint8_t fw_update_cmd(uint8_t *params, uint16_t len)
{
	static uint8_t r[64];

	if (len < 1)
		return 1;
	uint8_t st = (params[0] & 0x7f) <= 3 ?
			rom_area_op(1, params[0] & 0x7f, params, len) : 1;
	if (params[0] & 0x80) {
		memset(r, 0, sizeof(r));
		memcpy(r, "xupd", 4);
		r[4] = params[0] & 0x7f;
		r[5] = st;
		if (r[4] == 8) { /* probe: why the chip last started, and the pins.
			 * and what the scan of KEY1's pin has found. */
			uint32_t v;
			r[5] = 0;
			r[6] = boot_reset;
			v = R32_PA_PIN;  memcpy(r + 8, &v, 4);
			v = R32_PB_PIN;  memcpy(r + 12, &v, 4);
			v = R32_PA_DIR;  memcpy(r + 16, &v, 4);
			v = R32_PB_DIR;  memcpy(r + 20, &v, 4);
			r[7] = key1_line;  // 0 loose, 1 held low, 2 held high
			r[24] = key1_idle;
			r[25] = key1_kind;
			r[26] = key1_now;
			v = 0xffffffff;
			EEPROM_READ(KEY1_KIND_ADDR, &v, 1);
			r[27] = (uint8_t)v;
			/* since the last probe: pictures, slowest, time gone, summed
			 * drawing time (all 1/32768 s), and the step now playing */
			v = pr_frames;  memcpy(r + 28, &v, 4);
			v = pr_worst;   memcpy(r + 32, &v, 4);
			v = R32_RTC_CNT_32K - pr_t0;  memcpy(r + 36, &v, 4);
			v = pr_sum;     memcpy(r + 40, &v, 4);
			r[44] = grey_fx ? fx_step() : 0xff;
			pr_frames = pr_worst = pr_sum = 0;
			pr_t0 = R32_RTC_CNT_32K;
		}
		hiddev_fill_IN(r, sizeof(r));
	}
	return st;
}

/* Store a grey animation (next-gen BLE command 0x0a, USB magic "xgrs"):
 *   0                          begin: the old animation becomes invalid
 *   1, offset (16 bit), n, n bytes   data for the picture area, in rising order
 *   2, pictures (16 bit)       end: writes the header, the animation is valid
 *   3                          erase
 * Flash pages are erased as the data reaches them, so nothing blocks long. */
uint8_t store_grey(uint8_t *params, uint16_t len)
{
	static uint32_t erased_upto; // 0: no upload in progress

	if (len < 1)
		return -1;
	if (params[0] == 0x40) {
		/* tuning, kept in RAM only: 4 plane times in microseconds (16 bit
		 * each, 10 .. 2000), then optionally the 16 bytes of grey_lut */
		if (len < 9)
			return -1;
		for (int i = 0; i < GREY_PLANES; i++) {
			uint32_t us = params[1 + 2 * i] | (params[2 + 2 * i] << 8);
			if (us < 10 || us > 2000)
				return -1;
		}
		for (int i = 0; i < GREY_PLANES; i++)
			grey_t[i] = (params[1 + 2 * i] | (params[2 + 2 * i] << 8)) * (FREQ_SYS / 1000000);
		if (len >= 25)
			for (int i = 0; i < 16; i++)
				grey_lut[i] = params[9 + i] & 15;
		return 0;
	}
	if (params[0] >= FX_R_BEGIN && params[0] <= FX_R_ERASE)
		return rom_area_op(0, params[0] - FX_R_BEGIN, params, len);
	if (params[0] >= GREY_R_BEGIN)
		return 1; // the big picture store is gone
	switch (params[0]) {
	case GREY_S_BEGIN:
	case GREY_S_ERASE:
		if (grey_playing)
			grey_off();
		if (EEPROM_ERASE(GREY_STORE_OFFS, EEPROM_PAGE_SIZE))
			return -2;
		erased_upto = params[0] == GREY_S_BEGIN ?
				GREY_STORE_OFFS + EEPROM_PAGE_SIZE : 0;
		return 0;
	case GREY_S_DATA: {
		if (len < 4 || !erased_upto)
			return -1;
		uint32_t addr = GREY_STORE_OFFS + 8 + (params[1] | (params[2] << 8));
		uint32_t n = params[3];
		if (4 + n > len || addr + n > GREY_STORE_END
				|| addr + EEPROM_PAGE_SIZE < erased_upto)
			return -1;
		while (erased_upto < addr + n) {
			if (EEPROM_ERASE(erased_upto, EEPROM_PAGE_SIZE))
				return -2;
			erased_upto += EEPROM_PAGE_SIZE;
		}
		return EEPROM_WRITE(addr, params + 4, n) ? -2 : 0;
	}
	case GREY_S_END: {
		if (len < 3 || !erased_upto)
			return -1;
		uint32_t n = params[1] | (params[2] << 8);
		if (!n || n > GREY_PIC_MAX
				|| GREY_STORE_OFFS + 8 + n * GREY_PIC_SIZE > erased_upto)
			return -1;
		uint8_t h[8] = { 'x', 'g', 'r', '1', n & 0xff, n >> 8, 0, 0 };
		erased_upto = 0;
		if (EEPROM_WRITE(GREY_STORE_OFFS, h, sizeof(h)))
			return -2;
		if (mode == NORMAL)
			grey_play_start();
		return 0;
	}
	}
	return -1;
}

#define GREY_F_COMMIT (0x01) // show the picture after this piece
#define GREY_F_LEAVE  (0x02) // back to normal operation
#define GREY_F_TEST   (0x04) // built-in gradient, dark (left) to full (right)
#define GREY_F_CLEAR  (0x08) // empty the picture before this piece

/* Grey picture, in pieces (same bytes over the next-gen BLE characteristic
 * and, behind the magic "xgry", over USB):
 *   params[0] flags, params[1] first column (even), params[2] number of
 *   column pairs, then 11 bytes per pair: 22 levels of 4 bits, high half of
 *   each byte first; column c top to bottom, then column c + 1.
 * Returns 0, or 0xff for a piece that does not fit. */
uint8_t stream_grey(uint8_t *params, uint16_t len)
{
	if (len < 1)
		return -1;
	uint8_t flags = params[0];

	if (flags & GREY_F_LEAVE) {
		grey_off();
		return 0;
	}

	/* A scene or stored animation that is playing stops at the first piece,
	 * not at the commit: it would go on swapping buffers under the picture
	 * that is being put together. What it showed last stays until then. */
	if (grey_playing) {
		tmos_stop_task(common_taskid, GREY_NEXT);
		grey_playing = 0;
		grey_fx = 0;
		grey_swap = 0;
		streaming_enabled = 1;
		stream_back = 0xff;
	}
	/* a buffer that is neither on show nor being written by a picture of
	 * the scene that was still in the works */
	if (stream_back > 2 || stream_back == grey_front) {
		int b = 0;
		while (b == grey_front || b + 1 == grey_packing)
			b++;
		stream_back = b;
		if (grey_on) // it starts as what is on show, so a part may be sent
			memcpy((void *)grey_fb[b], (void *)grey_fb[grey_front], sizeof(grey_fb[b]));
	}
	int back = stream_back;

	if (flags & GREY_F_CLEAR)
		memset((void *)grey_fb[back], 0, sizeof(grey_fb[back]));

	if (flags & GREY_F_TEST) {
		for (int c = 0; c < LED_COLS; c++) {
			int lvl = c * GREY_LEVELS / LED_COLS;
			for (int p = 0; p < GREY_PLANES; p++)
				grey_fb[back][p][c] = ((lvl >> p) & 1) ? 0x7ff : 0;
		}
	} else if (len >= 3) {
		int col = params[1], pairs = params[2];
		if ((col & 1) || col + pairs * 2 > LED_COLS || 3 + pairs * 11 > len)
			return -1;
		grey_unpack(back, col, pairs, params + 3);
	}

	if (flags & GREY_F_COMMIT) {
		if (!grey_on || grey_playing) {
			stop_all_animation();
			streaming_enabled = 1;
		}
		grey_front = back;
		grey_on = 1;
		/* the next piece picks a new buffer, which starts as a copy of this
		 * one, so a sender may update only part of the picture */
		stream_back = 0xff;
	}
	return 0;
}

uint8_t stream_bitmap(uint8_t *params, uint16_t len)
{
	if (! streaming_enabled) {
		return -1;
	}

	tmos_memcpy(fb, params, min(LED_COLS * 2, len));
	return 0;
}

static void debug_init()
{
	GPIOA_SetBits(GPIO_Pin_9);
	GPIOA_ModeCfg(GPIO_Pin_8, GPIO_ModeIN_PU);
	GPIOA_ModeCfg(GPIO_Pin_9, GPIO_ModeOut_PP_5mA);
	UART1_DefInit();
	UART1_BaudRateCfg(921600);
}

static void disp_bat_stt(int bat_percent, int col, int row)
{
	if (bat_percent < 0) {
		xbm2fb(&batwarn_xbm, fb, col, row);
		return;
	}

	xbm2fb(&bat_xbm, fb, col, row);
	bat_percent /= 10;
	for (int i=1; i <= bat_percent; i++) {
		fb[col + i] = fb[col];
	}
}

static void fb_putchar(char c, int col, int row)
{
	for (int i=0; i < 6; i++) {
		if (col + i >= LED_COLS) break;
		fb[col + i] = (fb[col + i] & ~(0x7f << row))
				| (font5x7[c - ' '][i] << row);
	}
}

static void fb_puts(char *s, int len, int col, int row)
{
	while (*s && len--) {
		fb_putchar(*s, col, row);
		col += 6;
		s++;
	}
}

static void fb_putchar_small(char c, int col, int row)
{
    for (int i = 0; i < 4; i++) {
        if (col + i >= LED_COLS) break;
        fb[col + i] = (fb[col + i] & ~(0x1f << row)) | (font3x5[c - ' '][i] << row);
    }
}

static void fb_puts_small(char *s, int len, int col, int row)
{
    while (*s && len--) {
        fb_putchar_small(*s, col, row);
        col += 4;
        s++;
    }
}

static void disp_auth_code(uint16_t code)
{
	memset(fb, 0, sizeof(fb));
	char buf[5];
	buf[0] = '0' + (code / 1000) % 10;
	buf[1] = '0' + (code / 100)  % 10;
	buf[2] = '0' + (code / 10)   % 10;
	buf[3] = '0' + (code)        % 10;
	buf[4] = '\0';
	fb_puts(buf, 4, 8, 2);   // centered on 44-col display, row 2
}


// Clock submenu: 0 = Time, 1 = Stopwatch





// Games submenu: 0 = Snake, 1 = Flappy, 2 = Pong


static void disp_charging()
{
	int blink = 0;
	int rounds = 0;
	while (1) {
		btn_tick();
		/* upstream stays here for as long as the cell charges; we show it
		 * for 3 seconds, or until a key is down, and then start normally */
		if (++rounds > 6 || isPressed(KEY1) || isPressed(KEY2))
			return;
		int percent = batt_raw2percent(batt_raw());

		if (charging_status()) {
			disp_bat_stt(blink ? percent : 0, 2, 2);
			if (ani_xbm_next_frame(&fabm_xbm, fb, 16, 0) == 0) {
				fb_puts(VERSION_ABBR, sizeof(VERSION_ABBR), 16, 2);
				fb_putchar(' ', 40, 2);
			}
			blink = !blink;
			DelayMs(500);
		} else {
			disp_bat_stt(percent, 7, 2);
			DelayMs(500);
			return;
		}
	}
}

void clean_bmlist()
{
	bm_t *curr_bm = bmlist_current();
	while (curr_bm->next != curr_bm)
		bmlist_drop(curr_bm->next);
}

void reload_bmlist()
{
	clean_bmlist();
	load_bmlist();
}


/* There is no menu any more (2026-12-29). The keys:
 *   KEY1 short  speed readout while a scene plays
 *   KEY1 long   nothing (Bluetooth was taken out 2026-12-29)
 *   KEY2 short  next message, when 1-bit messages play
 *   KEY2 long   off; KEY1 wakes the badge */
static void power_off()
{
	stop_all_animation();
	mode = POWER_OFF;
	poweroff();
}

static void mode_setup_normal()
{
	btn_onOnePress(KEY1, NULL);
	btn_onOnePress(KEY2, bm_transition);
	btn_onLongPress(KEY1, NULL);
	btn_onLongPress(KEY2, power_off);
	reload_bmlist();
	if (!grey_play_start()) // a scene or stored pictures come first
		start_normal_animation();
}

static void back_to_normal()
{
	stop_all_animation();
	mode = NORMAL;
	mode_setup_normal();
}

void handle_after_rx()
{
    if (badge_cfg.reset_rx) {
        SYS_ResetExecute();
    } else {
        stop_all_animation();
        tmos_start_task(common_taskid, BLE_OFF_DONE, 100000 / 625); // then show what came
    }
}

int main()
{
	boot_reset = R8_RESET_STATUS;
	SetSysClock(CLK_SOURCE_PLL_60MHz);
	
	debug_init();
	PRINT("\nDebug console is on UART%d\n", DEBUG);

	/* which build this is, readable on USB as the device's release number */
	static const char build_mark[] = "XBLD:" __DATE__ " " __TIME__;
	extern USB_DEV_DESCR dev_desc;
	dev_desc.bcdDevice = crc32_rom((const uint8_t *)build_mark,
			sizeof(build_mark) - 1) & 0xffff;

	cdc_onWrite(legacy_usb_rx);
	hiddev_onWrite(legacy_usb_rx);
	usb_start();

	led_init();
	TMR0_TimerInit(LED_TICK);
	TMR0_ITCfg(ENABLE, TMR0_3_IT_CYC_END);
	PFIC_EnableIRQ(TMR0_IRQn);

	bmlist_init(LED_COLS * 4);

	btn_init();

	power_init();
	disp_charging();
	cfg_init();
	xbm_t spl = {
		.bits = &(badge_cfg.splash_bm_bits),
		.w = badge_cfg.splash_bm_w,
		.h = badge_cfg.splash_bm_h,
		.fh = badge_cfg.splash_bm_fh,
	};
	play_splash(&spl, 0, 0, badge_cfg.splash_speedT);

	load_bmlist();

	sched_init();

	spawn_tasks();
	btn_init_task();
#if HW_KEY_COUNT == 4
	auxbtn_init_task();
#endif
	stop_all_animation();

	mode = NORMAL;
	mode_setup_normal();
	while (1) {
		TMOS_SystemProcess();
	}
}

__INTERRUPT
__HIGH_CODE
void TMR0_IRQHandler(void)
{
	static int i;
	static uint8_t grey_timer, gcol, gphase;
	int state;

	if (TMR0_GetITFlag(TMR0_3_IT_CYC_END)) {
		if (grey_on) {
			/* Bit planes: plane n is lit for GREY_UNIT << n. The timer is
			 * restarted just before each write, so every plane lasts from
			 * one write to the next. The shortest plane is waited out
			 * right here: an interrupt that came late would otherwise
			 * stretch it by a large part of its length. */
			const volatile uint16_t (*pl)[LED_COLS] = grey_fb[grey_front];
			int c = gcol * 2;

			grey_timer = 1;
			switch (gphase) {
			case 0:
				TMR0_RESTART(0x3ffffff);
				led_write2dcol_fast(gcol, pl[0][c], pl[0][c + 1]);
				while (R32_TMR0_COUNT < grey_t[0])
					;
				TMR0_RESTART(grey_t[1]);
				led_write2dcol_fast(gcol, pl[1][c], pl[1][c + 1]);
				gphase = 1;
				break;
			case 1:
				TMR0_RESTART(grey_t[2]);
				led_write2dcol_fast(gcol, pl[2][c], pl[2][c + 1]);
				gphase = 2;
				break;
			default:
				TMR0_RESTART(grey_t[3]);
				led_write2dcol_fast(gcol, pl[3][c], pl[3][c + 1]);
				gphase = 0;
				if (++gcol >= LED_COLS / 2) {
					gcol = 0;
					if (grey_swap) { // a new picture for the next sweep
						grey_front = grey_swap - 1;
						grey_swap = 0;
					}
				}
				break;
			}
			TMR0_ClearITFlag(TMR0_3_IT_CYC_END);
			return;
		}
		if (grey_timer) { // back from grey: the fixed 4 kHz tick again
			grey_timer = 0;
			gcol = gphase = 0;
			i = 0;
			TMR0_RESTART(LED_TICK);
		}

		i++;
		state = i&3;

		if (state == 0) {
			if ((i >> 1) >= LED_COLS)
				i = 0;
			led_write2dcol(i >> 2, fb[i >> 1], fb[(i >> 1) + 1]);
		}
		else if (state > (badge_cfg.led_brightness&3))
			leds_releaseall();

		TMR0_ClearITFlag(TMR0_3_IT_CYC_END);
	}
}
