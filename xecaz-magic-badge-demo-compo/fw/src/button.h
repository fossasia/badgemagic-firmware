#ifndef __BUTTON_H__
#define __BUTTON_H__

#include "CH58x_common.h"

enum keys {
	KEY1 = 0,
	KEY2,
	KEY3,
	KEY4,
	KEY_INDEX,
};

#define KEY2_PIN (GPIO_Pin_22) // PB
#define KEY1_PIN (GPIO_Pin_1) // PA

/* KEY1 is wired in two ways on boards with the same print family: the key
 * pulls PA1 up to the supply (B1144C_250901 and older) or down to ground
 * (newer, FOSSASIA issue #213). The scan in button.c reads the pin with a
 * pull-down and with a pull-up in turn and works out which, so KEY1 here is
 * what that scan found. */
extern volatile uint8_t key1_now;   // 1 = KEY1 is held
extern volatile uint8_t key1_line;  // the pin now: 0 loose, 1 held low, 2 held high
extern volatile uint8_t key1_idle;  // what the pin does with no key held
extern volatile uint8_t key1_kind;  // seen this run: 0 nothing yet, 1 key pulls low, 2 high
#define KEY1_KIND_ADDR (EEPROM_MAX_SIZE - 1) // data flash, the one byte behind the settings
#define KEY1_KIND_LOW  ('L')
int key1_pulls_low(void);   // for the wake-up: from this run, else from the data flash
void key1_remember(void);   // note a newly seen kind in the data flash (not from an interrupt)

#define isPressed(key) 		((key) ? \
				!GPIOB_ReadPortPin(KEY2_PIN) : \
				key1_now)

void btn_onOnePress(int key, void (*handler)(void));
void btn_onLongPress(int key, void (*handler)(void));
void btn_init();
void btn_init_task(void);
void btn_tick(void);

#endif /* __BUTTON_H__ */
