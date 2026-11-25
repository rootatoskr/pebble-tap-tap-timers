#include <pebble.h>

#include "modules/settings.h"
#include "modules/storage.h"
#include "modules/timers.h"
#include "modules/vibes.h"
#include "windows/alarm_window.h"
#include "windows/main_window.h"

static TimerConfig prv_timer_config(void) {
  const Settings *s = settings_get();
  return (TimerConfig){.warn_lead_s = settings_warn_lead_s(s), .ring_limit_s = settings_ring_limit_s(s)};
}

// New settings from the phone apply at once: the engine gets the new lead and ring limit, and the
// main window redraws with the new presets.
static void prv_settings_changed(void) {
  timers_set_config(prv_timer_config());
  main_window_reload();
}

// After every engine run: warnings and the ring cycle go to vibes, and a timer that starts ringing
// opens the alarm screen over whatever window is on top.
static void prv_timers_event(const TimerTick *tick, bool any_ringing) {
  if (tick->warn_mask) {
    vibes_warning();
  }
  vibes_ring_update(any_ringing, tick->ring_started_mask != 0);
  if (tick->ring_started_mask) {
    alarm_window_push();
  }
}

static void prv_timers_changed(void) {
  main_window_reload();
  alarm_window_reload();
}

static void prv_init(void) {
  AppLaunchReason reason = launch_reason();
  APP_LOG(APP_LOG_LEVEL_INFO, "main: launch reason=%d", (int)reason);
  if (reason == APP_LAUNCH_WAKEUP) {
    WakeupId id;
    int32_t cookie;
    if (wakeup_get_launch_event(&id, &cookie)) {
      APP_LOG(APP_LOG_LEVEL_INFO, "main: launched by wakeup id=%d cookie=%d", (int)id, (int)cookie);
    }
  }
  storage_init();
  settings_init();
  timers_init(prv_timer_config());
  settings_set_change_handler(prv_settings_changed);
  timers_set_event_handler(prv_timers_event);
  timers_set_change_handler(prv_timers_changed);
  main_window_push();
  // A timer that is already ringing at launch gets the alarm screen and the vibration. Silent
  // overtime stays on the main screen, where Select opens the alarm screen.
  if (timers_core_vibrating(timers_get(0), TIMERS_MAX)) {
    alarm_window_push();
  }
  timers_refresh();
}

static void prv_deinit(void) {
  vibes_deinit();
  alarm_window_deinit();
  main_window_deinit();
  timers_deinit();
  settings_deinit();
}

int main(void) {
  prv_init();
  app_event_loop();
  prv_deinit();
}
