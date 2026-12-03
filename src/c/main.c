#include <pebble.h>

#include "modules/idle.h"
#include "modules/launch.h"
#include "modules/settings.h"
#include "modules/storage.h"
#include "modules/timers.h"
#include "modules/vibes.h"
#include "windows/alarm_window.h"
#include "windows/editor_window.h"
#include "windows/main_window.h"

static TimerConfig prv_timer_config(void) {
  const Settings *s = settings_get();
  return (TimerConfig){.warn_lead_s = settings_warn_lead_s(s), .ring_limit_s = settings_ring_limit_s(s)};
}

// New settings from the phone apply at once: the engine gets the new lead and ring limit, the
// main window redraws with the new presets, and every loaded window takes the new theme.
static void prv_settings_changed(void) {
  timers_set_config(prv_timer_config());
  main_window_reload();
  main_window_apply_theme();
  editor_window_apply_theme();
  alarm_window_apply_theme();
  idle_update();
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
  launch_after_engine(tick);
}

static void prv_timers_changed(void) {
  main_window_reload();
  alarm_window_reload();
  idle_update();
}

static void prv_init(void) {
  launch_init();
  storage_init();
  settings_init();
  timers_init(prv_timer_config());
  settings_set_change_handler(prv_settings_changed);
  timers_set_event_handler(prv_timers_event);
  timers_set_change_handler(prv_timers_changed);
  main_window_push();
  // The first engine run of the launch: what is due now (a warning, an alarm) reaches vibes, the
  // alarm screen and, after a wakeup, the launch decision.
  timers_refresh();
  // Runs after every engine run too; here it starts the countdown for a launch without timers.
  idle_update();
  // A timer that was already ringing before this launch gets the alarm screen too. Silent overtime
  // stays on the main screen, where Select opens the alarm screen.
  if (timers_core_vibrating(timers_get(0), TIMERS_MAX)) {
    alarm_window_push();
  }
}

static void prv_deinit(void) {
  idle_deinit();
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
