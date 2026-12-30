#include "CH58x_common.h"
#include "sched.h"
#include "button.h"
#include <stdbool.h>

void grey_off(void); // main.c
int grey_key1(void);
int grey_key2(void);

#define DEBOUNCE_HIGH_THRES (200) // 0-255
#define DEBOUNCE_LOW_THRES  (55)  // 0-255
#define LONGPRESS_THRES     (25)  // Hz
#define BUTTON_SCAN_FREQ    (50)  // Hz

static volatile void (*onePressHandler[KEY_INDEX])(void) = { NULL };
static volatile void (*longPressHandler[KEY_INDEX])(void) = { NULL };

static volatile bool onePressPending[KEY_INDEX] = { false };
static volatile bool longPressPending[KEY_INDEX] = { false };

static tmosTaskID button_task_id = INVALID_TASK_ID;
#define BTN_PRESS (1 << 0)
static uint16_t btn_task(tmosTaskID, uint16_t);

void btn_init()
{
	GPIOA_ModeCfg(KEY1_PIN, GPIO_ModeIN_PD);
	GPIOB_ModeCfg(KEY2_PIN, GPIO_ModeIN_PU);

	TMR3_TimerInit(FREQ_SYS/BUTTON_SCAN_FREQ);
	TMR3_ITCfg(ENABLE, TMR0_3_IT_CYC_END);
	PFIC_EnableIRQ(TMR3_IRQn);
}

void btn_init_task(void)
{
	/* presses from before the task existed (during the start) are dropped:
	 * nothing would act on them until some later, unrelated press */
	for (int i = 0; i < KEY_INDEX; i++)
		onePressPending[i] = longPressPending[i] = false;
	button_task_id = TMOS_ProcessEventRegister(btn_task);
}

void btn_onOnePress(int key, void (*handler)(void))
{
	if (key >= KEY_INDEX) return;
	onePressHandler[key] = handler;
}

void btn_onLongPress(int key, void (*handler)(void))
{
	if (key >= KEY_INDEX) return;
	longPressHandler[key] = handler;
}

void btn_tick(void)
{
	key1_remember(); // any key event: note what KEY1 turned out to be
	for (int i = 0; i < KEY_INDEX; i++) {
		if (onePressPending[i]) {
			onePressPending[i] = false;
			// a key that does something ends a grey picture or animation;
			// one without a function (KEY1 while playing) leaves it alone
			if (i == KEY1 && grey_key1())
				continue; // used for the engine's speed readout
			if (i == KEY2 && grey_key2())
				continue; // went on to the next stored animation
			if (onePressHandler[i]) grey_off();
			if (onePressHandler[i]) onePressHandler[i]();
		}
		if (longPressPending[i]) {
			longPressPending[i] = false;
			if (longPressHandler[i]) grey_off();
			if (longPressHandler[i]) longPressHandler[i]();
		}
	}
}

static uint16_t btn_task(tmosTaskID id, uint16_t events)
{

	if (events & BTN_PRESS) {
		btn_tick();
		return (events ^ BTN_PRESS);
	}

	return events;
}


__HIGH_CODE
static int debounce(int key, int is_press)
{
	static int y[KEY_INDEX], flag[KEY_INDEX];
	if (key >= KEY_INDEX) return 0;
	
	// RC filter
	y[key] -=  y[key] >> 2;
	y[key] += is_press ? 0x3F : 0;

	// Schmitt trigger
	if ((y[key] > DEBOUNCE_HIGH_THRES) && (flag[key] == 0))
		flag[key] = 1;
	if ((y[key] < DEBOUNCE_LOW_THRES) && (flag[key] == 1))
		flag[key] = 0;

	return flag[key];
}

volatile uint8_t key1_now, key1_line, key1_idle = 0xff, key1_kind;

/* Every other scan the pin is read with the pull-down, then with the
 * pull-up (registers written directly: this runs in the timer interrupt,
 * also while the flash is being written). High with the pull-down: something
 * holds it high. Low with the pull-up: something holds it low. Else loose.
 * The key is held when the pin is not in its idle state. Idle is "loose" as
 * soon as that was seen once; a board with a resistor on the pin never is
 * loose, there idle is what the pin showed at the start, or shows for 10 s
 * on end (a start with the key held). */
__HIGH_CODE
static void key1_scan(void)
{
	static uint8_t phase, high_pd;
	static uint16_t still;
	uint8_t v = (R32_PA_PIN & KEY1_PIN) ? 1 : 0;

	if (!phase) {
		high_pd = v;
		R32_PA_PD_DRV &= ~KEY1_PIN;
		R32_PA_PU |= KEY1_PIN;
		phase = 1;
		return;
	}
	R32_PA_PU &= ~KEY1_PIN;
	R32_PA_PD_DRV |= KEY1_PIN;
	phase = 0;

	uint8_t st = high_pd ? 2 : (v ? 0 : 1);
	key1_line = st;
	if (key1_idle == 0xff || st == 0)
		key1_idle = st;
	if (st == key1_idle) {
		still = 0;
		key1_now = 0;
		return;
	}
	if (key1_idle != 0 && ++still > 10 * BUTTON_SCAN_FREQ / 2) {
		key1_idle = st; // nobody holds a key that long: this is idle
		still = 0;
		key1_now = 0;
		return;
	}
	key1_kind = st;
	key1_now = 1;
}

/* the flash routines want buffers on a 4-byte boundary */
static uint8_t key1_mark(void)
{
	uint32_t w = 0xffffffff;
	EEPROM_READ(KEY1_KIND_ADDR, &w, 1);
	return (uint8_t)w;
}

int key1_pulls_low(void)
{
	if (key1_kind)
		return key1_kind == 1;
	return key1_mark() == KEY1_KIND_LOW;
}

/* A board whose key pulls low gets a mark in the data flash, so that the
 * wake-up from "off" is set up right before KEY1 was pressed in this run.
 * One byte, written once in the badge's life (bits only go from 1 to 0). */
void key1_remember(void)
{
	static uint8_t tries;
	uint32_t w = KEY1_KIND_LOW;
	if (key1_kind != 1 || tries >= 3 || key1_mark() != 0xff)
		return;
	tries++;
	EEPROM_WRITE(KEY1_KIND_ADDR, &w, 1);
}

__HIGH_CODE
static void check(int k)
{
	static int hold[KEY_INDEX], is_longpress[KEY_INDEX];
	if (k >= KEY_INDEX) return; // TODO: assert instead

	if (debounce(k, isPressed(k))) {
		hold[k]++;
		if (hold[k] >= LONGPRESS_THRES && is_longpress[k] == 0) {
			is_longpress[k] = 1;
			longPressPending[k] = true;
			if (button_task_id != INVALID_TASK_ID) {
				tmos_set_event(button_task_id, BTN_PRESS);
			}
		}
	} else {
		if (hold[k] > 0 && hold[k] < LONGPRESS_THRES) {
			onePressPending[k] = true;
			if (button_task_id != INVALID_TASK_ID) {
				tmos_set_event(button_task_id, BTN_PRESS);
			}
		}
		is_longpress[k] = 0;
		hold[k] = 0;
	}
}

__HIGH_CODE
static void check_keys()
{
	for (int k=0; k<KEY_INDEX; k++) {
		check(k);
	}
}

__INTERRUPT
__HIGH_CODE
void TMR3_IRQHandler(void)
{
	if (TMR3_GetITFlag(TMR0_3_IT_CYC_END)) {		
		key1_scan();
		check_keys();
		TMR3_ClearITFlag(TMR0_3_IT_CYC_END);
	}
}
