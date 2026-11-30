#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "schedule.h"

#define TIMERS_MAX SCHED_MAX_TIMERS
#define TIMER_FLAG_WARNED 0x01
#define TIMER_RING_UNTIL_DISMISSED 0
#define TIMER_EXTEND_SHORT_S 60
#define TIMER_EXTEND_LONG_S 300

typedef enum {
  TIMER_IDLE = 0,
  TIMER_RUNNING,
  TIMER_PAUSED,
  TIMER_RINGING,
  TIMER_OVERTIME,
  TIMER_STATE_COUNT,
} TimerState;

typedef struct {
  uint8_t state;
  uint8_t flags;
  uint16_t reserved;
  uint32_t duration_s;
  uint32_t end_at;
  uint32_t remaining_s;
} Timer;

typedef struct {
  int32_t warn_lead_s;
  int32_t ring_limit_s;
} TimerConfig;

typedef struct {
  uint8_t warn_mask;
  uint8_t ring_started_mask;
  uint8_t overtime_mask;
  bool changed;
} TimerTick;

bool timer_start(Timer *t, uint32_t duration_s, int64_t now, const TimerConfig *cfg);
bool timer_toggle_pause(Timer *t, int64_t now, const TimerConfig *cfg);
bool timer_reset(Timer *t);
bool timer_dismiss(Timer *t);
bool timer_extend(Timer *t, uint32_t seconds, int64_t now, const TimerConfig *cfg);
bool timer_restart(Timer *t, int64_t now, const TimerConfig *cfg);

TimerTick timers_core_tick(Timer *timers, int count, int64_t now, const TimerConfig *cfg);
int64_t timers_core_next_change(const Timer *timers, int count, int64_t now, const TimerConfig *cfg);
int timers_core_ring_queue(const Timer *timers, int count, uint8_t *out);
int timers_core_display_order(const Timer *timers, int count, uint8_t *out);
int timers_core_display_row(const uint8_t *order, int count, int slot);
int timers_core_dismiss_head(Timer *timers, int count, int *dismissed);
bool timers_core_vibrating(const Timer *timers, int count);
int timers_core_free_slot(const Timer *timers, int count);
void timers_core_to_sched(const Timer *timers, int count, SchedTimer *out);
void timers_core_mark_warned(Timer *timers, int count, uint8_t mask);
bool timers_core_apply_lead(Timer *timers, int count, int64_t now, const TimerConfig *cfg);
void timers_core_restore(Timer *timers, int count, const void *blob, int len);
const char *timer_state_name(uint8_t state);
