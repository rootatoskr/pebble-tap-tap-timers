#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "schedule.h"
#include "timer_core.h"

// An event closer than this cannot get its own wakeup in time: not within 30 s of now, and the
// alarm wakeup is set 10 s early. Such an event is handled by staying open.
#define LAUNCH_STAY_S (SCHED_MIN_LEAD_S + SCHED_ALARM_EARLY_S)

typedef enum {
  LAUNCH_SHOW_ALARM,
  LAUNCH_STAY_OPEN,
  LAUNCH_WARN_AND_EXIT,
  LAUNCH_EXIT_SILENT,
  LAUNCH_RESCHEDULE_AND_EXIT,
} LaunchAction;

LaunchAction launch_decide(const Timer *timers, int count, const TimerConfig *cfg, int64_t now, int64_t stay_until,
                           uint8_t warn_mask, uint8_t ring_started_mask, bool vibration_allowed);
const char *launch_action_name(LaunchAction action);
