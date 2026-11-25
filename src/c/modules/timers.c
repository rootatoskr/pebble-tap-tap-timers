#include "timers.h"

#include "schedule.h"
#include "storage.h"

static Timer s_timers[TIMERS_MAX];
static TimerConfig s_config;
static AppTimer *s_event_timer;
static TimersEventHandler s_event_handler;
static TimersChangeHandler s_change_handler;
static bool s_second_ticks;
static bool s_missed_alarm;

static void prv_engine_run(void);

static void prv_event_timer_cb(void *data) {
  s_event_timer = NULL;
  prv_engine_run();
}

static void prv_arm_event_timer(int64_t now) {
  int64_t next = timers_core_next_change(s_timers, TIMERS_MAX, now, &s_config);
  if (next < 0) {
    if (s_event_timer) {
      app_timer_cancel(s_event_timer);
      s_event_timer = NULL;
    }
    return;
  }
  uint32_t delay = sched_wait_ms(now, next);
  if (s_event_timer && app_timer_reschedule(s_event_timer, delay)) {
    return;
  }
  s_event_timer = app_timer_register(delay, prv_event_timer_cb, NULL);
}

// Driven by the app_timer, the tick handler and the wakeup handler alike; every call re-reads the
// absolute time, so a system time change or a late app_timer is corrected on the next call.
static void prv_engine_run(void) {
  time_t now = time(NULL);
  TimerTick tick = timers_core_tick(s_timers, TIMERS_MAX, now, &s_config);
  if (tick.changed) {
    storage_save_timers(s_timers, TIMERS_MAX);
    timers_log_state("tick");
  }
  if (tick.warn_mask) {
    APP_LOG(APP_LOG_LEVEL_INFO, "timers: warning mask=0x%x", tick.warn_mask);
  }
  if (tick.ring_started_mask) {
    APP_LOG(APP_LOG_LEVEL_INFO, "timers: ring mask=0x%x", tick.ring_started_mask);
  }
  prv_arm_event_timer(now);
  if (s_event_handler) {
    s_event_handler(&tick, timers_core_vibrating(s_timers, TIMERS_MAX));
  }
  if (s_change_handler) {
    s_change_handler();
  }
}

static void prv_tick_handler(struct tm *tick_time, TimeUnits units_changed) {
  prv_engine_run();
}

void timers_set_second_ticks(bool enabled) {
  if (enabled == s_second_ticks) {
    return;
  }
  s_second_ticks = enabled;
  tick_timer_service_subscribe(enabled ? SECOND_UNIT : MINUTE_UNIT, prv_tick_handler);
  APP_LOG(APP_LOG_LEVEL_DEBUG, "timers: tick unit=%s", enabled ? "second" : "minute");
}

void timers_set_change_handler(TimersChangeHandler handler) {
  s_change_handler = handler;
}

static void prv_wakeup_handler(WakeupId wakeup_id, int32_t cookie) {
  APP_LOG(APP_LOG_LEVEL_INFO, "timers: wakeup while open id=%d cookie=%d", (int)wakeup_id, (int)cookie);
  prv_engine_run();
}

static int32_t prv_try_schedule(int64_t at, int32_t cookie, void *ctx) {
  return wakeup_schedule((time_t)at, cookie, true);
}

static void prv_cancel_all(void *ctx) {
  wakeup_cancel_all();
}

static int64_t prv_now(void *ctx) {
  return time(NULL);
}

static void prv_schedule_wakeup(void) {
  int64_t now = time(NULL);
  SchedTimer st[TIMERS_MAX];
  timers_core_to_sched(s_timers, TIMERS_MAX, st);
  SchedEvent events[SCHED_MAX_EVENTS];
  int n = sched_collect(st, TIMERS_MAX, s_config.warn_lead_s, now, events);
  SchedOps ops = {.try_schedule = prv_try_schedule, .cancel_all = prv_cancel_all, .now = prv_now};
  SchedResult r = sched_schedule(events, n, &ops);
  if (r.skipped_warning_mask) {
    timers_core_mark_warned(s_timers, TIMERS_MAX, r.skipped_warning_mask);
    storage_save_timers(s_timers, TIMERS_MAX);
    APP_LOG(APP_LOG_LEVEL_WARNING, "timers: skipped warnings mask=0x%x", r.skipped_warning_mask);
  }
  bool pending = sched_next(events, n, now) >= 0;
  if (pending && (r.wakeup_id < 0 || r.skipped_alarm_mask)) {
    const char *reason = r.wakeup_id < 0 ? "no wakeup scheduled" : "an alarm got no slot";
    APP_LOG(APP_LOG_LEVEL_ERROR, "timers: wakeup failed: %s, result=%d, skipped alarms=0x%x", reason, (int)r.wakeup_id,
            r.skipped_alarm_mask);
    storage_save_missed_alarm(true);
  }
  storage_save_wakeup_id(r.wakeup_id >= 0 ? r.wakeup_id : SCHED_NO_WAKEUP);
  APP_LOG(APP_LOG_LEVEL_INFO, "timers: wakeup id=%d wake_in=%ds event_in=%ds", (int)r.wakeup_id,
          r.wakeup_id >= 0 ? (int)(r.wake_at - now) : 0, r.wakeup_id >= 0 ? (int)(r.event_at - now) : 0);
}

void timers_init(TimerConfig config) {
  s_config = config;
  storage_load_timers(s_timers, TIMERS_MAX);
  s_missed_alarm = storage_load_missed_alarm();
  APP_LOG(APP_LOG_LEVEL_INFO, "timers: previous wakeup id=%d, missed alarm=%d", (int)storage_load_wakeup_id(),
          s_missed_alarm);
  // While the app is open, app_timer drives all events; wakeups only cover the time it is closed.
  wakeup_cancel_all();
  storage_save_wakeup_id(SCHED_NO_WAKEUP);
  wakeup_service_subscribe(prv_wakeup_handler);
  tick_timer_service_subscribe(MINUTE_UNIT, prv_tick_handler);
  timers_log_state("restored");
  // No engine run here: main.c calls timers_refresh() once the callbacks and windows exist, so a
  // warning or an alarm that is due at launch reaches vibes and the alarm screen.
}

void timers_deinit(void) {
  tick_timer_service_unsubscribe();
  if (s_event_timer) {
    app_timer_cancel(s_event_timer);
    s_event_timer = NULL;
  }
  storage_save_timers(s_timers, TIMERS_MAX);
  timers_log_state("exit");
  prv_schedule_wakeup();
}

void timers_set_config(TimerConfig config) {
  s_config = config;
  if (timers_core_apply_lead(s_timers, TIMERS_MAX, time(NULL), &s_config)) {
    storage_save_timers(s_timers, TIMERS_MAX);
    timers_log_state("new lead");
  }
  APP_LOG(APP_LOG_LEVEL_INFO, "timers: config warn_lead=%ds ring_limit=%ds", (int)config.warn_lead_s,
          (int)config.ring_limit_s);
  prv_engine_run();
}

const TimerConfig *timers_config(void) {
  return &s_config;
}

void timers_set_event_handler(TimersEventHandler handler) {
  s_event_handler = handler;
}

// The first engine run of a launch, after main.c has set the callbacks; later also usable to
// re-check everything at once.
void timers_refresh(void) {
  prv_engine_run();
}

const Timer *timers_get(int index) {
  return &s_timers[index];
}

static bool prv_commit(bool ok) {
  if (ok) {
    storage_save_timers(s_timers, TIMERS_MAX);
    prv_engine_run();
  }
  return ok;
}

int timers_start(uint32_t duration_s) {
  int slot = timers_core_free_slot(s_timers, TIMERS_MAX);
  if (slot < 0) {
    return -1;
  }
  return prv_commit(timer_start(&s_timers[slot], duration_s, time(NULL), &s_config)) ? slot : -1;
}

bool timers_toggle_pause(int index) {
  return prv_commit(timer_toggle_pause(&s_timers[index], time(NULL), &s_config));
}

bool timers_reset(int index) {
  return prv_commit(timer_reset(&s_timers[index]));
}

int timers_dismiss_head(void) {
  int dismissed;
  int left = timers_core_dismiss_head(s_timers, TIMERS_MAX, &dismissed);
  if (dismissed >= 0) {
    APP_LOG(APP_LOG_LEVEL_INFO, "timers: dismissed timer %d, %d left in the queue", dismissed, left);
  }
  prv_commit(dismissed >= 0);
  return left;
}

bool timers_extend(int index, uint32_t seconds) {
  return prv_commit(timer_extend(&s_timers[index], seconds, time(NULL), &s_config));
}

bool timers_restart(int index) {
  return prv_commit(timer_restart(&s_timers[index], time(NULL), &s_config));
}

bool timers_take_missed_alarm(void) {
  bool missed = s_missed_alarm;
  if (missed) {
    s_missed_alarm = false;
    storage_save_missed_alarm(false);
  }
  return missed;
}

void timers_log_state(const char *label) {
  int64_t now = time(NULL);
  for (int i = 0; i < TIMERS_MAX; i++) {
    const Timer *t = &s_timers[i];
    int left = 0;
    if (t->state == TIMER_PAUSED) {
      left = (int)t->remaining_s;
    } else if (t->state != TIMER_IDLE) {
      left = (int)((int64_t)t->end_at - now);
    }
    APP_LOG(APP_LOG_LEVEL_INFO, "%s: timer %d %s dur=%d left=%d warned=%d", label, i, timer_state_name(t->state),
            (int)t->duration_s, left, (t->flags & TIMER_FLAG_WARNED) ? 1 : 0);
  }
}
