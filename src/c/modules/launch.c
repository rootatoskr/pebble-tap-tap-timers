#include "launch.h"

#include "launch_core.h"
#include "ring_core.h"
#include "settings.h"
#include "timers.h"

// Long enough for the warning pulse ({70, 150, 70} at most) to finish before the app exits.
#define LAUNCH_EXIT_AFTER_PULSE_MS 400

// A wakeup launch is automatic until the user presses a button that is not a dismissal: then it
// behaves like a normal launch and never exits by itself.
static bool s_automatic;
static bool s_exiting;
static int64_t s_stay_until;
static int s_last_action = -1;

static void prv_exit_now(void *data) {
  APP_LOG(APP_LOG_LEVEL_INFO, "launch: leaving for the watchface");
  exit_reason_set(APP_EXIT_ACTION_PERFORMED_SUCCESSFULLY);
  window_stack_pop_all(false);
}

static void prv_exit(uint32_t delay_ms) {
  if (s_exiting) {
    return;
  }
  s_exiting = true;
  if (delay_ms > 0) {
    app_timer_register(delay_ms, prv_exit_now, NULL);
  } else {
    prv_exit_now(NULL);
  }
}

// Also used by the idle exit, so both ways out share one guard and the app leaves only once.
void launch_exit(void) {
  prv_exit(0);
}

void launch_init(void) {
  AppLaunchReason reason = launch_reason();
  APP_LOG(APP_LOG_LEVEL_INFO, "main: launch reason=%d", (int)reason);
  if (reason != APP_LAUNCH_WAKEUP) {
    return;
  }
  WakeupId id = -1;
  int32_t cookie = 0;
  wakeup_get_launch_event(&id, &cookie);
  s_automatic = true;
  s_stay_until = sched_stay_until(time(NULL), cookie);
  APP_LOG(APP_LOG_LEVEL_INFO, "main: launched by wakeup id=%d cookie=%d", (int)id, (int)cookie);
}

void launch_user_active(const char *what) {
  if (!s_automatic) {
    return;
  }
  s_automatic = false;
  APP_LOG(APP_LOG_LEVEL_INFO, "launch: %s pressed, now a normal launch", what);
}

// Called after every engine run; while the launch is automatic it decides whether to stay.
void launch_after_engine(const TimerTick *tick) {
  if (!s_automatic || s_exiting) {
    return;
  }
  bool vibration_allowed = ring_should_vibrate(true, quiet_time_is_active(), settings_get()->quiet_vibe);
  LaunchAction action = launch_decide(timers_get(0), TIMERS_MAX, timers_config(), time(NULL), s_stay_until,
                                      tick->warn_mask, tick->ring_started_mask, vibration_allowed);
  if ((int)action != s_last_action) {
    s_last_action = action;
    APP_LOG(APP_LOG_LEVEL_INFO, "launch: decision %s", launch_action_name(action));
  }
  switch (action) {
    case LAUNCH_SHOW_ALARM:
    case LAUNCH_STAY_OPEN:
      break;
    case LAUNCH_WARN_AND_EXIT:
      prv_exit(LAUNCH_EXIT_AFTER_PULSE_MS);
      break;
    case LAUNCH_EXIT_SILENT:
    case LAUNCH_RESCHEDULE_AND_EXIT:
      prv_exit(0);
      break;
  }
}
