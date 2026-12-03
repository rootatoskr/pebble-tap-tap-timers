#pragma once

#include <stdint.h>

#include "timer_core.h"

#define IDLE_MINUTE_S 60

uint32_t idle_exit_ms(const Timer *timers, int count, uint8_t idle_exit);
