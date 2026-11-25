#pragma once

#include <pebble.h>

#include "timer_core.h"

// Called after every engine run with what changed and whether any timer is ringing.
typedef void (*TimersEventHandler)(const TimerTick *tick, bool any_ringing);
typedef void (*TimersChangeHandler)(void);

void timers_init(TimerConfig config);
void timers_deinit(void);
void timers_set_config(TimerConfig config);
void timers_set_event_handler(TimersEventHandler handler);
void timers_refresh(void);
const TimerConfig *timers_config(void);
void timers_set_change_handler(TimersChangeHandler handler);
void timers_set_second_ticks(bool enabled);
const Timer *timers_get(int index);
int timers_start(uint32_t duration_s);
bool timers_toggle_pause(int index);
bool timers_reset(int index);
int timers_dismiss_head(void);
bool timers_extend(int index, uint32_t seconds);
bool timers_restart(int index);
bool timers_take_missed_alarm(void);
void timers_log_state(const char *label);
