#pragma once

#include <pebble.h>

#include "timer_core.h"

void launch_init(void);
void launch_user_active(const char *what);
void launch_after_engine(const TimerTick *tick);
void launch_exit(void);
