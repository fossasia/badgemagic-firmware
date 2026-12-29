#include "leddrv.h"

#define LED_PINCOUNT (23)

static uint32_t g_pindrive_strong;

typedef enum {
	FLOATING,
	LOW,
	HIGH,
} tristate_t;

typedef struct pinbank {
	volatile uint8_t *base;

	uint32_t bankpins_mask;

	uint32_t out_val;
	uint32_t dir_val;
	uint32_t drv_val;
} pinbank_t;

typedef struct pindesc {
	pinbank_t *bank;
	uint32_t pin_mask;
} pindesc_t;

static struct pinbanks {
	pinbank_t A;
	pinbank_t B;
} g_PinBanks;


static void gpio_pin_set(const pindesc_t *desc, tristate_t state)
{
	switch(state) {
	case FLOATING:
		desc->bank->dir_val &= ~desc->pin_mask;
		break;
	case HIGH:
		desc->bank->dir_val |= desc->pin_mask;
		desc->bank->out_val |= desc->pin_mask;
		break;
	default:
		desc->bank->dir_val |= desc->pin_mask;
		desc->bank->out_val &= ~desc->pin_mask;
	}
}

static void gpio_bank_tristate(pinbank_t *bank)
{
	volatile uint32_t *out = (volatile uint32_t *)(bank->base + GPIO_OUT);
	volatile uint32_t *drv = (volatile uint32_t *)(bank->base + GPIO_PD_DRV);
	volatile uint32_t *dir = (volatile uint32_t *)(bank->base + GPIO_DIR);
	uint32_t bankpins_mask;

	// Get state for pins we do NOT control
	bankpins_mask = bank->bankpins_mask;
	bank->out_val =
		(bank->out_val & bankpins_mask) | (*out & ~bankpins_mask);
	bank->dir_val =
		(bank->dir_val & bankpins_mask) | (*dir & ~bankpins_mask);
	bank->drv_val =
		(g_pindrive_strong & bank->dir_val & bankpins_mask) | (*drv & ~bankpins_mask);

	// ... and tristate pins, we DO control
	*dir = (bank->dir_val & ~bankpins_mask);
}

static void gpio_bank_apply(pinbank_t *bank)
{
	volatile uint32_t *out = (volatile uint32_t *)(bank->base + GPIO_OUT);
	volatile uint32_t *drv = (volatile uint32_t *)(bank->base + GPIO_PD_DRV);
	volatile uint32_t *dir = (volatile uint32_t *)(bank->base + GPIO_DIR);

	*out = bank->out_val;
	*drv = bank->drv_val;
	*dir = bank->dir_val;
}

#define GPIO_APPLY_ALL() do { \
	gpio_bank_tristate(&g_PinBanks.A); \
	gpio_bank_tristate(&g_PinBanks.B); \
	gpio_bank_apply(&g_PinBanks.A); \
	gpio_bank_apply(&g_PinBanks.B); \
} while (0)


#define PINDESC(bank_, pinnr_) { \
	&g_PinBanks.bank_ , \
	GPIO_Pin_##pinnr_ \
}

static const pindesc_t led_pins[LED_PINCOUNT] = {
	PINDESC(A, 15), // A
	PINDESC(B, 18), // B
	PINDESC(B, 0),  // C
	PINDESC(B, 7),  // D
	PINDESC(A, 12), // E
	PINDESC(A, 10), // F
	PINDESC(A, 11), // G
	PINDESC(B, 9),  // H
	PINDESC(B, 8),  // I
#ifdef HARDWARE_REV3
	PINDESC(B, 17), // J
#else
	PINDESC(B, 15), // J
#endif
#ifdef HARDWARE_REV3
	PINDESC(B, 16), // K
#else
	PINDESC(B, 14), // K
#endif
	PINDESC(B, 13), // L
	PINDESC(B, 12), // M
	PINDESC(B, 5),  // N
	PINDESC(A, 4),  // O
	PINDESC(B, 3),  // P
	PINDESC(B, 4),  // Q
	PINDESC(B, 2),  // R
	PINDESC(B, 1),  // S
#if defined(HARDWARE_REV3) || defined(LED_PIN_T_B6)
	PINDESC(B, 6), // T
#else
	PINDESC(B, 23), // T
#endif
	PINDESC(B, 21), // U
	PINDESC(B, 20), // V
	PINDESC(B, 19), // W
};

/* The same as led_write2dcol(), for the grey display's interrupt: it runs
 * from RAM, works out all pin words first and only then touches the port
 * registers, so the LEDs of the plane before stay lit until the new ones
 * come on. led_write2dcol() takes about 83 us (measured 2026-12-29 with a
 * webcam as light meter: bit planes shorter than that did not get their
 * time), most of it with the LEDs dark; this one takes a few us, and the
 * same time whatever the picture (no branches on the picture's bits).
 * The tables are filled by led_init() and lie in RAM. */
static uint32_t led_fast_a[LED_PINCOUNT], led_fast_b[LED_PINCOUNT];
static uint32_t led_fast_all_a, led_fast_all_b;

__HIGH_CODE
__attribute__((optimize("O2")))
void led_write2dcol_fast(int dcol, uint32_t col1_val, uint32_t col2_val)
{
	volatile uint32_t *dir_ra = (volatile uint32_t *)(BA_PA + GPIO_DIR);
	volatile uint32_t *out_ra = (volatile uint32_t *)(BA_PA + GPIO_OUT);
	volatile uint32_t *drv_ra = (volatile uint32_t *)(BA_PA + GPIO_PD_DRV);
	volatile uint32_t *dir_rb = (volatile uint32_t *)(BA_PB + GPIO_DIR);
	volatile uint32_t *out_rb = (volatile uint32_t *)(BA_PB + GPIO_OUT);
	volatile uint32_t *drv_rb = (volatile uint32_t *)(BA_PB + GPIO_PD_DRV);
	uint32_t dir_a = led_fast_a[dcol], dir_b = led_fast_b[dcol];
	uint32_t out_a = dir_a, out_b = dir_b;
	uint32_t on = 0;

	if (dcol == 0) { // first leds in first two columns are switched
		uint32_t d = (col1_val ^ col2_val) & 1;
		col1_val ^= d;
		col2_val ^= d;
	}
	for (int r = 0; r < LED_ROWS; r++) {
		// bit 2r of the pair is this row of the first column, bit 2r + 1 of the second;
		// bit j drives pin j, or pin j + 1 from the pair's own pin on
		int i1 = 2 * r + (2 * r >= dcol), i2 = 2 * r + 1 + (2 * r + 1 >= dcol);
		uint32_t m1 = -((col1_val >> r) & 1), m2 = -((col2_val >> r) & 1);
		dir_a |= (led_fast_a[i1] & m1) | (led_fast_a[i2] & m2);
		dir_b |= (led_fast_b[i1] & m1) | (led_fast_b[i2] & m2);
		on += (m1 & 1) + (m2 & 1);
	}
	uint32_t strong = on > 5 ? 0xffffffff : 0;
	uint32_t ka = ~led_fast_all_a, kb = ~led_fast_all_b; // pins that are not ours keep their state
	uint32_t da = *dir_ra & ka, db = *dir_rb & kb;
	uint32_t oa = (*out_ra & ka) | out_a, ob = (*out_rb & kb) | out_b;
	uint32_t va = (*drv_ra & ka) | (dir_a & strong), vb = (*drv_rb & kb) | (dir_b & strong);

	*dir_ra = da; // all our pins released
	*dir_rb = db;
	*out_ra = oa;
	*out_rb = ob;
	*drv_ra = va;
	*drv_rb = vb;
	*dir_ra = da | dir_a;
	*dir_rb = db | dir_b;
}

void led_init()
{
	int i;

	g_PinBanks.A.base = BA_PA;
	g_PinBanks.B.base = BA_PB;
	for (i = 0; i < LED_PINCOUNT; i++) {
		led_pins[i].bank->bankpins_mask |= led_pins[i].pin_mask;
		led_fast_a[i] = led_pins[i].bank == &g_PinBanks.A ? led_pins[i].pin_mask : 0;
		led_fast_b[i] = led_pins[i].bank == &g_PinBanks.B ? led_pins[i].pin_mask : 0;
		led_fast_all_a |= led_fast_a[i];
		led_fast_all_b |= led_fast_b[i];
	}
}

void leds_releaseall() {
	for (int i=0; i<LED_PINCOUNT; i++)
		gpio_pin_set(led_pins + i, FLOATING);
	g_pindrive_strong = 0x00000000;
	GPIO_APPLY_ALL();
}

//applies the calculated output and direction states to both banks
static inline void led_apply_bank_states(uint32_t out_A, uint32_t dir_A, uint32_t out_B, uint32_t dir_B)
{
	gpio_bank_tristate(&g_PinBanks.A);
	gpio_bank_tristate(&g_PinBanks.B);

	g_PinBanks.A.out_val = (g_PinBanks.A.out_val & ~g_PinBanks.A.bankpins_mask) | out_A;
	g_PinBanks.A.dir_val = (g_PinBanks.A.dir_val & ~g_PinBanks.A.bankpins_mask) | dir_A;
	g_PinBanks.A.drv_val = (g_PinBanks.A.drv_val & ~g_PinBanks.A.bankpins_mask) | (g_pindrive_strong & dir_A);

	g_PinBanks.B.out_val = (g_PinBanks.B.out_val & ~g_PinBanks.B.bankpins_mask) | out_B;
	g_PinBanks.B.dir_val = (g_PinBanks.B.dir_val & ~g_PinBanks.B.bankpins_mask) | dir_B;
	g_PinBanks.B.drv_val = (g_PinBanks.B.drv_val & ~g_PinBanks.B.bankpins_mask) | (g_pindrive_strong & dir_B);

	gpio_bank_apply(&g_PinBanks.A);
	gpio_bank_apply(&g_PinBanks.B);
}

static void led_write2dcol_raw(int dcol, uint32_t val)
{
	int on_count;
	uint32_t out_A = 0, dir_A = 0;
	uint32_t out_B = 0, dir_B = 0;

	if (led_pins[dcol].bank == &g_PinBanks.A) {
		dir_A |= led_pins[dcol].pin_mask;
		out_A |= led_pins[dcol].pin_mask;
	} else {
		dir_B |= led_pins[dcol].pin_mask;
		out_B |= led_pins[dcol].pin_mask;
	}

	on_count = 0;
	for (int i=0; i<LED_PINCOUNT; i++) {
		if (i == dcol) continue;
		if (val & 0x01) {
			on_count++;
			if (led_pins[i].bank == &g_PinBanks.A) {
				dir_A |= led_pins[i].pin_mask;
			} else {
				dir_B |= led_pins[i].pin_mask;
			}
		}
		val >>= 1;
	}

	g_pindrive_strong = 0x00000000;
	if (on_count > 5)
		g_pindrive_strong = 0xFFFFFFFF;

	led_apply_bank_states(out_A, dir_A, out_B, dir_B);
}

static uint32_t combine_cols(uint16_t col1_val, uint16_t col2_val)
{
	uint32_t dval = 0;
	dval |= ((col1_val & 0x01) << (LED_ROWS*2));
	dval |= ((col2_val & 0x01) << (LED_ROWS*2+1));
	for (int i=0; i<LED_ROWS; i++) {
		col1_val >>= 1;
		col2_val >>= 1;

		dval >>= 2;
		dval |= ((col1_val & 0x01) << (LED_ROWS*2));
		dval |= ((col2_val & 0x01) << (LED_ROWS*2+1));
	}
	return dval;
}

void led_write2dcol(int dcol, uint16_t col1_val, uint16_t col2_val)
{
	// first leds in first two columns are switched
	if (dcol == 0) {
		uint16_t b1 = col1_val & 0x01;
		uint16_t b2 = col2_val & 0x01;
		col1_val = (col1_val & 0xFFFE) | b2;
		col2_val = (col2_val & 0xFFFE) | b1;
	}
	led_write2dcol_raw(dcol, combine_cols(col1_val, col2_val));
}

void led_write2row_raw(int row, int which_half, uint32_t val)
{
	int on_count;
	uint32_t out_A = 0, dir_A = 0;
	uint32_t out_B = 0, dir_B = 0;

	row = row*2 + (which_half != 0);

	if (led_pins[row].bank == &g_PinBanks.A) {
		dir_A |= led_pins[row].pin_mask;
	} else {
		dir_B |= led_pins[row].pin_mask;
	}

	on_count = 0;
	for (int i=0; i<LED_PINCOUNT; i++) {
		if (i == row) continue;
		if (val & 0x01) {
			on_count++;
			if (led_pins[i].bank == &g_PinBanks.A) {
				dir_A |= led_pins[i].pin_mask;
				out_A |= led_pins[i].pin_mask;
			} else {
				dir_B |= led_pins[i].pin_mask;
				out_B |= led_pins[i].pin_mask;
			}
		}
		val >>= 1;
	}

	g_pindrive_strong = 0x00000000;
	if (on_count > 5)
		g_pindrive_strong = 0xFFFFFFFF;

	led_apply_bank_states(out_A, dir_A, out_B, dir_B);
}