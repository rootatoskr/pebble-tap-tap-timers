#include <pebble.h>

#include "modules/settings.h"
#include "modules/storage.h"
#include "modules/timers.h"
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
  main_window_push();
}

static void prv_deinit(void) {
  main_window_deinit();
  timers_deinit();
  settings_deinit();
}

int main(void) {
  prv_init();
  app_event_loop();
  prv_deinit();
}
