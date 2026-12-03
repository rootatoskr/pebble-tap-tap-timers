#include "idle.h"

#include "idle_core.h"
#include "launch.h"
#include "settings.h"
#include "timers.h"

static AppTimer *s_timer;
static uint32_t s_ms;

static void prv_fire(void *data) {
  s_timer = NULL;
  s_ms = 0;
  APP_LOG(APP_LOG_LEVEL_INFO, "idle: no timers and no presses, leaving");
  launch_exit();
}

static void prv_start(uint32_t ms) {
  if (s_timer) {
    app_timer_cancel(s_timer);
  }
  s_timer = app_timer_register(ms, prv_fire, NULL);
  s_ms = ms;
  APP_LOG(APP_LOG_LEVEL_INFO, "idle: countdown %d ms", (int)ms);
}

static void prv_stop(void) {
  if (!s_timer) {
    return;
  }
  app_timer_cancel(s_timer);
  s_timer = NULL;
  s_ms = 0;
  APP_LOG(APP_LOG_LEVEL_INFO, "idle: countdown stopped");
}

// Called after every engine run and settings change. A countdown that is already running with the
// same length goes on: restarting it on every run would let the minute tick postpone it forever.
void idle_update(void) {
  uint32_t ms = idle_exit_ms(timers_get(0), TIMERS_MAX, settings_get()->idle_exit);
  if (ms == 0) {
    prv_stop();
  } else if (!s_timer || ms != s_ms) {
    prv_start(ms);
  }
}

void idle_user_active(void) {
  if (s_timer) {
    prv_start(s_ms);
  }
}

void idle_deinit(void) {
  prv_stop();
}
