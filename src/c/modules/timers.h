#pragma once

#include <pebble.h>

#include "timer_core.h"

typedef void (*TimersRingHandler)(void);
typedef void (*TimersChangeHandler)(void);

void timers_init(TimerConfig config);
void timers_deinit(void);
void timers_set_config(TimerConfig config);
void timers_set_ring_handler(TimersRingHandler handler);
void timers_set_change_handler(TimersChangeHandler handler);
void timers_set_second_ticks(bool enabled);
const Timer *timers_get(int index);
int timers_start(uint32_t duration_s);
bool timers_toggle_pause(int index);
bool timers_reset(int index);
bool timers_dismiss(int index);
bool timers_extend(int index, uint32_t seconds);
bool timers_restart(int index);
bool timers_take_missed_alarm(void);
void timers_log_state(const char *label);
