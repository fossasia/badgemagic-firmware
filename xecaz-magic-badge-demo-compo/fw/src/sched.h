/* A small scheduler with the names of the one in WCH's Bluetooth library
 * (TMOS), which this firmware used until 2026-12-29: tasks with 16 event
 * bits each, and timers that set an event after a number of ticks of
 * 625 us. Time comes from the chip's 32768 Hz counter. */
#ifndef __SCHED_H__
#define __SCHED_H__

#include <stdint.h>
#include <string.h>

typedef uint8_t tmosTaskID;
typedef uint16_t tmosEvents;
typedef tmosEvents (*pTaskEventHandlerFn)(tmosTaskID id, tmosEvents events);

#define INVALID_TASK_ID (0xFF)
#define tmos_memcpy memcpy
#define tmos_memset memset
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#ifndef MAX
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif

void sched_init(void); // the 32 kHz clock and the tick counter
tmosTaskID TMOS_ProcessEventRegister(pTaskEventHandlerFn fn);
void TMOS_SystemProcess(void); // call for ever from main()
uint32_t TMOS_GetSystemClock(void); // ticks of 625 us since sched_init()
void tmos_set_event(tmosTaskID id, tmosEvents ev); // also from interrupts
void tmos_start_task(tmosTaskID id, tmosEvents ev, uint32_t ticks); // once
void tmos_start_reload_task(tmosTaskID id, tmosEvents ev, uint32_t ticks); // again and again
void tmos_stop_task(tmosTaskID id, tmosEvents ev);

#endif
