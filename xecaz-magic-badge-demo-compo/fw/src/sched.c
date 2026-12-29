#include "CH58x_common.h"
#include "sched.h"

#define MAX_TASKS  (4)
#define MAX_TIMERS (12)
#define RTC_WRAP   (43200u << 16) // the counter starts again once a day

static pTaskEventHandlerFn handler[MAX_TASKS];
static volatile uint16_t pending[MAX_TASKS];
static uint8_t ntasks;

static struct {
	uint8_t used, task;
	uint16_t ev;
	uint32_t due, reload;
} tm[MAX_TIMERS];

/* Interrupts are switched off as rarely and as briefly as possible: the
 * display's interrupt times the light of each LED in steps of 39 us. */
static volatile uint32_t ticks;
static uint32_t last_cnt, frac;

static uint32_t rtc_count(void)
{
	uint32_t a, b;
	do { // the two halves do not change at the same instant
		a = R32_RTC_CNT_32K;
		b = R32_RTC_CNT_32K;
	} while (a != b);
	return a;
}

void sched_init(void)
{
	// internal 32 kHz oscillator, trimmed to 32768 Hz
	sys_safe_access_enable();
	R8_CK32K_CONFIG &= ~(RB_CLK_OSC32K_XT | RB_CLK_XT32K_PON);
	sys_safe_access_enable();
	R8_CK32K_CONFIG |= RB_CLK_INT32K_PON;
	sys_safe_access_disable();
	Calibration_LSI(Level_128);
	RTC_InitTime(2020, 1, 1, 0, 0, 0);
	last_cnt = rtc_count();
	ticks = 0;
	frac = 0;
}

/* Not from interrupts (they read "ticks", which is at most one round of the
 * main loop old). */
uint32_t TMOS_GetSystemClock(void)
{
	uint32_t c = rtc_count();
	uint32_t d = c >= last_cnt ? c - last_cnt : c + RTC_WRAP - last_cnt;
	last_cnt = c;
	if (d < 32768u * 60) { // more: the clock was set, not time gone by
		frac += d * 25; // 625 us = 20.48 counts = 512 / 25
		ticks += frac >> 9;
		frac &= 511;
	}
	return ticks;
}

tmosTaskID TMOS_ProcessEventRegister(pTaskEventHandlerFn fn)
{
	if (ntasks >= MAX_TASKS)
		return INVALID_TASK_ID;
	handler[ntasks] = fn;
	return ntasks++;
}

__HIGH_CODE
void tmos_set_event(tmosTaskID id, tmosEvents ev)
{
	if (id >= MAX_TASKS)
		return;
	// as SYS_DisableAllIrq() and SYS_RecoverIrq(), but here in RAM
	uint32_t irq = (PFIC->ISR[0] >> 8) | (PFIC->ISR[1] << 24);
	PFIC->IRER[0] = 0xffffffff;
	PFIC->IRER[1] = 0xffffffff;
	pending[id] |= ev;
	PFIC->IENR[0] = irq << 8;
	PFIC->IENR[1] = irq >> 24;
}

static void start(tmosTaskID id, tmosEvents ev, uint32_t t, uint32_t reload)
{
	if (id >= MAX_TASKS)
		return;
	uint32_t now = ticks, irq; // may be called from an interrupt
	int slot = -1;
	SYS_DisableAllIrq(&irq);
	for (int i = 0; i < MAX_TIMERS; i++) {
		if (tm[i].used && tm[i].task == id && tm[i].ev == ev) {
			slot = i; // already running: set it anew
			break;
		}
		if (!tm[i].used && slot < 0)
			slot = i;
	}
	if (slot >= 0) {
		tm[slot].task = id;
		tm[slot].ev = ev;
		tm[slot].due = now + (t ? t : 1);
		tm[slot].reload = reload;
		tm[slot].used = 1;
	}
	SYS_RecoverIrq(irq);
}

void tmos_start_task(tmosTaskID id, tmosEvents ev, uint32_t t)
{
	start(id, ev, t, 0);
}

void tmos_start_reload_task(tmosTaskID id, tmosEvents ev, uint32_t t)
{
	start(id, ev, t, t ? t : 1);
}

void tmos_stop_task(tmosTaskID id, tmosEvents ev)
{
	uint32_t irq;
	SYS_DisableAllIrq(&irq);
	for (int i = 0; i < MAX_TIMERS; i++)
		if (tm[i].used && tm[i].task == id && tm[i].ev == ev)
			tm[i].used = 0;
	SYS_RecoverIrq(irq);
}

void TMOS_SystemProcess(void)
{
	uint32_t now = TMOS_GetSystemClock(), irq;

	for (int i = 0; i < MAX_TIMERS; i++) {
		if (!tm[i].used || (int32_t)(now - tm[i].due) < 0)
			continue; // a look without the lock; checked again under it
		SYS_DisableAllIrq(&irq);
		if (tm[i].used && (int32_t)(now - tm[i].due) >= 0) {
			pending[tm[i].task] |= tm[i].ev;
			if (tm[i].reload) {
				tm[i].due += tm[i].reload;
				if ((int32_t)(now - tm[i].due) >= 0) // far behind: do not catch up
					tm[i].due = now + tm[i].reload;
			} else {
				tm[i].used = 0;
			}
		}
		SYS_RecoverIrq(irq);
	}

	for (int id = 0; id < ntasks; id++) {
		if (!pending[id])
			continue;
		SYS_DisableAllIrq(&irq);
		uint16_t ev = pending[id];
		pending[id] = 0;
		SYS_RecoverIrq(irq);
		if (!ev)
			continue;
		uint16_t left = handler[id](id, ev); // does one, hands back the rest
		if (left) {
			SYS_DisableAllIrq(&irq);
			pending[id] |= left;
			SYS_RecoverIrq(irq);
		}
	}
}
