#include <pebble.h>

#include "modules/storage.h"
#include "modules/timers.h"
#include "windows/main_window.h"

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
  timers_init();
  main_window_push();
}

static void prv_deinit(void) {
  main_window_deinit();
  timers_deinit();
}

int main(void) {
  prv_init();
  app_event_loop();
  prv_deinit();
}
