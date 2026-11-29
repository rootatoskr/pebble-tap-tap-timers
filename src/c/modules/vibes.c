#include "vibes.h"

#include "ring_core.h"
#include "settings.h"

static const uint32_t s_warn_single[] = {70};
static const uint32_t s_warn_double[] = {70, 150, 70};
static const uint32_t s_confirm[] = {40};
static const uint32_t s_refuse[] = {60, 100, 60};

static AppTimer *s_ring_timer;
// Runs while a vibration plays, so a pause knows whether it stops a running motor.
static AppTimer *s_motor_timer;
static VibesStartHandler s_start_handler;
static bool s_ringing;
static bool s_paused;
static bool s_light_on;
// Time since the ring started, summed from the cycle periods: app_timer measures it, time_ms() is
// not reliable for intervals (see AGENTS.md).
static uint32_t s_ring_elapsed_ms;
static uint32_t s_segments[RING_MAX_SEGMENTS];

static bool prv_allowed(void) {
  return ring_should_vibrate(true, quiet_time_is_active(), settings_get()->quiet_vibe);
}

static void prv_motor_done(void *data) {
  s_motor_timer = NULL;
}

static void prv_cancel_motor_timer(void) {
  if (s_motor_timer) {
    app_timer_cancel(s_motor_timer);
    s_motor_timer = NULL;
  }
}

// Every vibration is logged, since the emulator cannot be felt.
static void prv_play(const char *what, const uint32_t *segments, uint32_t count) {
  if (count == 3) {
    APP_LOG(APP_LOG_LEVEL_INFO, "vibes: %s {%d, %d, %d}", what, (int)segments[0], (int)segments[1],
            (int)segments[2]);
  } else {
    APP_LOG(APP_LOG_LEVEL_INFO, "vibes: %s {%d}", what, (int)segments[0]);
  }
  vibes_enqueue_custom_pattern((VibePattern){.durations = segments, .num_segments = count});
  uint32_t length = 0;
  for (uint32_t i = 0; i < count; i++) {
    length += segments[i];
  }
  prv_cancel_motor_timer();
  s_motor_timer = app_timer_register(length, prv_motor_done, NULL);
  if (s_start_handler) {
    s_start_handler(length);
  }
}

void vibes_set_start_handler(VibesStartHandler handler) {
  s_start_handler = handler;
}

// While a vibration runs, a new pattern has no effect (pebble.h, Vibes), so one-off pulses cancel first.
static void prv_pulse(const char *what, const uint32_t *segments, uint32_t count) {
  if (!prv_allowed()) {
    APP_LOG(APP_LOG_LEVEL_INFO, "vibes: %s skipped: Quiet Time", what);
    return;
  }
  vibes_cancel();
  prv_play(what, segments, count);
}

static void prv_set_light(bool on) {
  if (on == s_light_on) {
    return;
  }
  s_light_on = on;
  light_enable(on);
  APP_LOG(APP_LOG_LEVEL_INFO, "vibes: backlight %s", on ? "on" : "off");
}

static void prv_ring_cycle(void *data) {
  s_ring_timer = NULL;
  RingStep step = ring_step(settings_get()->alarm_pattern, s_ring_elapsed_ms);
  prv_set_light(ring_backlight_on(true, s_ring_elapsed_ms));
  for (int i = 0; i < step.count; i++) {
    s_segments[i] = step.segments[i];
  }
  prv_play("ring", s_segments, step.count);
  s_ring_elapsed_ms += step.period_ms;
  s_ring_timer = app_timer_register(step.period_ms, prv_ring_cycle, NULL);
}

static void prv_ring_stop(void) {
  if (s_ring_timer) {
    app_timer_cancel(s_ring_timer);
    s_ring_timer = NULL;
  }
  if (s_ringing) {
    vibes_cancel();
    prv_cancel_motor_timer();
    APP_LOG(APP_LOG_LEVEL_INFO, "vibes: ring stopped after %d ms", (int)s_ring_elapsed_ms);
  }
  s_ringing = false;
  s_paused = false;
  prv_set_light(false);
}

// Called after every engine run. ``new_ring`` restarts the escalation and the backlight minute.
void vibes_ring_update(bool any_ringing, bool new_ring) {
  bool vibrate = ring_should_vibrate(any_ringing, quiet_time_is_active(), settings_get()->quiet_vibe);
  if (!vibrate) {
    if (any_ringing && !s_ringing && new_ring) {
      APP_LOG(APP_LOG_LEVEL_INFO, "vibes: ring silent: Quiet Time");
      light_enable_interaction();
    }
    prv_ring_stop();
    return;
  }
  if (s_ringing && !new_ring) {
    return;
  }
  if (s_ring_timer) {
    app_timer_cancel(s_ring_timer);
    s_ring_timer = NULL;
  }
  vibes_cancel();
  s_ringing = true;
  s_paused = false;
  s_ring_elapsed_ms = 0;
  APP_LOG(APP_LOG_LEVEL_INFO, "vibes: ring started, pattern=%d", settings_get()->alarm_pattern);
  prv_ring_cycle(NULL);
}

// A first shake tap holds the cycle, so the motor is quiet while the second tap is awaited.
bool vibes_ring_pause(void) {
  if (!s_ringing || s_paused) {
    return false;
  }
  s_paused = true;
  if (s_ring_timer) {
    app_timer_cancel(s_ring_timer);
    s_ring_timer = NULL;
  }
  bool cut_pulse = s_motor_timer != NULL;
  prv_cancel_motor_timer();
  vibes_cancel();
  APP_LOG(APP_LOG_LEVEL_INFO, "vibes: ring paused%s", cut_pulse ? ", cut a playing pulse" : "");
  return cut_pulse;
}

void vibes_ring_resume(void) {
  if (!s_ringing || !s_paused) {
    return;
  }
  s_paused = false;
  APP_LOG(APP_LOG_LEVEL_INFO, "vibes: ring resumed");
  prv_ring_cycle(NULL);
}

void vibes_warning(void) {
  if (settings_get()->warn_pattern == WARN_PATTERN_DOUBLE) {
    prv_pulse("warning", s_warn_double, ARRAY_LENGTH(s_warn_double));
  } else {
    prv_pulse("warning", s_warn_single, ARRAY_LENGTH(s_warn_single));
  }
}

void vibes_confirm(void) {
  prv_pulse("confirm", s_confirm, ARRAY_LENGTH(s_confirm));
}

void vibes_refuse(void) {
  prv_pulse("refuse", s_refuse, ARRAY_LENGTH(s_refuse));
}

void vibes_deinit(void) {
  prv_ring_stop();
}
