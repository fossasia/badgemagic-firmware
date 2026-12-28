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

// KEY1 normally connects PA1 to VCC. On some 2-key USB-C boards it connects
// PA1 to GND instead (build with KEY1_ACTIVE_LOW=1).
#ifdef KEY1_ACTIVE_LOW
#define KEY1_PULL_MODE (GPIO_ModeIN_PU)
#define KEY1_WAKE_EDGE (GPIO_ITMode_FallEdge)
#define KEY1_IS_DOWN() (!GPIOA_ReadPortPin(KEY1_PIN))
#else
#define KEY1_PULL_MODE (GPIO_ModeIN_PD)
#define KEY1_WAKE_EDGE (GPIO_ITMode_RiseEdge)
#define KEY1_IS_DOWN() (GPIOA_ReadPortPin(KEY1_PIN))
#endif

// SWAP_KEYS=1 exchanges the roles of the two buttons: the PB22 button acts
// as KEY1 and the PA1 button as KEY2.
/* PB22 is also the boot pin of the chip: the long press that enters the
 * bootloader only works while that pin is held low. It is therefore read
 * directly and does not follow SWAP_KEYS. */
#define isBootKeyPressed() (!GPIOB_ReadPortPin(KEY2_PIN))

#ifdef SWAP_KEYS
#define isPressed(key) 		((key) ? \
				KEY1_IS_DOWN() : \
				!GPIOB_ReadPortPin(KEY2_PIN))
#else
#define isPressed(key) 		((key) ? \
				!GPIOB_ReadPortPin(KEY2_PIN) : \
				KEY1_IS_DOWN())
#endif

void btn_onOnePress(int key, void (*handler)(void));
void btn_onLongPress(int key, void (*handler)(void));
void btn_init();
void btn_init_task(void);
void btn_tick(void);

#endif /* __BUTTON_H__ */
