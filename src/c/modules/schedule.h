#pragma once

#include <stdbool.h>
#include <stdint.h>

#define SCHED_MAX_TIMERS 4
#define SCHED_MAX_EVENTS (SCHED_MAX_TIMERS * 2)

#define SCHED_MIN_LEAD_S 30
#define SCHED_MERGE_WINDOW_S 60
#define SCHED_ALARM_EARLY_S 10
#define SCHED_SLOT_STEP_S 15
#define SCHED_SLOT_BACK_S 180
#define SCHED_SLOT_LATE_S 60

#define SCHED_E_INTERNAL (-3)
#define SCHED_E_INVALID_ARGUMENT (-4)
#define SCHED_E_OUT_OF_RESOURCES (-7)
#define SCHED_E_RANGE (-8)
#define SCHED_NO_WAKEUP (-1)
#define SCHED_POLL_MS 100

typedef enum {
  SCHED_EVENT_ALARM = 0,
  SCHED_EVENT_WARNING = 1,
} SchedEventKind;

typedef struct {
  bool running;
  bool warned;
  int64_t end_at;
} SchedTimer;

typedef struct {
  int64_t at;
  uint8_t timer;
  uint8_t kind;
} SchedEvent;

typedef struct {
  int32_t (*try_schedule)(int64_t at, int32_t cookie, void *ctx);
  void (*cancel_all)(void *ctx);
  int64_t (*now)(void *ctx);
  void *ctx;
} SchedOps;

typedef struct {
  int32_t wakeup_id;
  int64_t wake_at;
  int64_t event_at;
  uint8_t skipped_warning_mask;  // bit i: the warning of timer i got no slot
  uint8_t skipped_alarm_mask;  // bit i: the alarm of timer i got no slot
} SchedResult;

int sched_collect(const SchedTimer *timers, int count, int32_t warn_lead_s, int64_t now, SchedEvent *out);
int sched_next(const SchedEvent *events, int count, int64_t now);
uint32_t sched_wait_ms(int64_t now, int64_t at);
int64_t sched_stay_until(int64_t launch_now, int32_t cookie);
bool sched_stay_open(const SchedEvent *events, int count, int64_t now, int64_t stay_until);
SchedResult sched_schedule(const SchedEvent *events, int count, const SchedOps *ops);
