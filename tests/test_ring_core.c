#include "ring_core.h"
#include "runner.h"
#include "settings_core.h"
#include "timer_core.h"

static bool step_is(RingStep s, uint32_t a, uint32_t b, uint32_t c, uint8_t count, uint32_t period) {
  return s.count == count && s.segments[0] == a && (count < 2 || s.segments[1] == b) &&
         (count < 3 || s.segments[2] == c) && s.period_ms == period;
}

static void test_ring_fixed_patterns(void) {
  CHECK(step_is(ring_step(ALARM_PATTERN_SHORT, 0), 200, 0, 0, 1, 1500));
  CHECK(step_is(ring_step(ALARM_PATTERN_LONG, 0), 800, 0, 0, 1, 2100));
  CHECK(step_is(ring_step(ALARM_PATTERN_DOUBLE, 0), 150, 150, 150, 3, 1750));
  CHECK(step_is(ring_step(ALARM_PATTERN_SHORT, 999999), 200, 0, 0, 1, 1500));
  CHECK(step_is(ring_step(ALARM_PATTERN_DOUBLE, 999999), 150, 150, 150, 3, 1750));
}

static void test_ring_unknown_pattern_is_double(void) {
  CHECK(step_is(ring_step(9, 0), 150, 150, 150, 3, 1750));
}

static void test_ring_escalating_by_elapsed_time(void) {
  CHECK(step_is(ring_step(ALARM_PATTERN_ESCALATING, 0), 100, 0, 0, 1, 1500));
  CHECK(step_is(ring_step(ALARM_PATTERN_ESCALATING, 9999), 100, 0, 0, 1, 1500));
  CHECK(step_is(ring_step(ALARM_PATTERN_ESCALATING, 10000), 250, 150, 250, 3, 1950));
  CHECK(step_is(ring_step(ALARM_PATTERN_ESCALATING, 19999), 250, 150, 250, 3, 1950));
  CHECK(step_is(ring_step(ALARM_PATTERN_ESCALATING, 20000), 600, 200, 600, 3, 2700));
  CHECK(step_is(ring_step(ALARM_PATTERN_ESCALATING, 600000), 600, 200, 600, 3, 2700));
}

static void test_ring_vibration_fits_in_period(void) {
  for (uint8_t p = 0; p < ALARM_PATTERN_COUNT; p++) {
    for (uint32_t t = 0; t <= 30000; t += 5000) {
      RingStep s = ring_step(p, t);
      CHECK(ring_step_length_ms(&s) < s.period_ms);
      for (int i = 0; i < s.count; i++) {
        CHECK(s.segments[i] > 0 && s.segments[i] <= 10000);
      }
    }
  }
  RingStep d = ring_step(ALARM_PATTERN_DOUBLE, 0);
  CHECK(ring_step_length_ms(&d) == 450);
}

// Every pattern and every escalating level keeps at least 800 ms per cycle in which a shake gets
// past the firmware holdoff (FIRMWARE_TAP_HOLDOFF_MS after the motor stops).
static void test_ring_every_cycle_open_for_taps(void) {
  CHECK(FIRMWARE_TAP_HOLDOFF_MS == 500);
  CHECK(RING_TAP_OPEN_MS == 800);
  for (uint8_t p = 0; p < ALARM_PATTERN_COUNT; p++) {
    for (uint32_t t = 0; t <= 60000; t += 2500) {
      RingStep s = ring_step(p, t);
      CHECK(ring_open_for_taps_ms(&s) >= RING_TAP_OPEN_MS);
    }
  }
  RingStep esc1 = ring_step(ALARM_PATTERN_ESCALATING, 0);
  RingStep esc3 = ring_step(ALARM_PATTERN_ESCALATING, 20000);
  RingStep lng = ring_step(ALARM_PATTERN_LONG, 0);
  CHECK(ring_open_for_taps_ms(&esc1) == 900);
  CHECK(ring_open_for_taps_ms(&esc3) == 800);
  CHECK(ring_open_for_taps_ms(&lng) == 800);
}

// Walks one cycle in 10 ms steps through the firmware filter model: a tap reaches the app only
// in the last ring_open_for_taps_ms of the cycle.
static void test_ring_tap_reaches_app_only_in_open_part(void) {
  for (uint8_t p = 0; p < ALARM_PATTERN_COUNT; p++) {
    RingStep s = ring_step(p, 25000);
    uint32_t motor_off_at = s.segments[0];
    for (int i = 1; i < s.count; i++) {
      motor_off_at += s.segments[i];
    }
    uint32_t open = 0;
    for (uint32_t t = 0; t < s.period_ms; t += 10) {
      bool on = false;
      uint32_t edge = 0;
      for (int i = 0; i < s.count; i++) {
        if (t >= edge && t < edge + s.segments[i] && i % 2 == 0) {
          on = true;
        }
        edge += s.segments[i];
      }
      if (ring_tap_reaches_app(on, t >= motor_off_at ? t - motor_off_at : 0) && t >= motor_off_at) {
        open += 10;
      }
    }
    CHECK(open == ring_open_for_taps_ms(&s));
  }
}

// After the first tap vibes_ring_pause() calls vibes_cancel(). The tap came through, so the motor
// was already off for at least FIRMWARE_TAP_HOLDOFF_MS; PebbleOS stamps the stop time only on an
// on -> off change, so the cancel does not restart the holdoff and any second tap within
// TAPS_WINDOW_MS (700 ms) reaches the app, the boundary case of exactly 500 ms included.
static void test_ring_second_tap_after_pause_reaches_app(void) {
  for (uint32_t first = FIRMWARE_TAP_HOLDOFF_MS; first <= 2000; first += 100) {
    CHECK(ring_tap_reaches_app(false, first));
    for (uint32_t gap = 1; gap <= 700; gap += 33) {
      CHECK(ring_tap_reaches_app(false, first + gap));
    }
  }
  CHECK(!ring_tap_reaches_app(false, FIRMWARE_TAP_HOLDOFF_MS - 1));
  CHECK(!ring_tap_reaches_app(true, 5000));
}

// Edge case: the tap passes the firmware filter at the very end of a cycle, and the next pulse
// starts before the app handles the tap event. vibes_cancel() then stops a running motor, which
// stamps a new stop time, so a second tap in the first FIRMWARE_TAP_HOLDOFF_MS after the cancel is
// dropped; the pair window grows to 1200 ms for this case (taps_pair_window_ms, test_taps.c).
static void test_ring_second_tap_after_cutting_a_pulse(void) {
  CHECK(!ring_tap_reaches_app(false, 0));
  CHECK(!ring_tap_reaches_app(false, 499));
  CHECK(ring_tap_reaches_app(false, 500));
  CHECK(ring_tap_reaches_app(false, 700));
}

static void test_ring_effective_limit(void) {
  CHECK(ring_effective_limit_s(15) == 15);
  CHECK(ring_effective_limit_s(30) == 30);
  CHECK(ring_effective_limit_s(60) == 60);
  CHECK(ring_effective_limit_s(TIMER_RING_UNTIL_DISMISSED) == 1800);
}

static void test_ring_stops_at_limit_and_cap_through_timer_core(void) {
  TimerConfig limit_15 = {.warn_lead_s = 0, .ring_limit_s = 15};
  Timer t = {0};
  timer_start(&t, 60, 1000, &limit_15);
  timers_core_tick(&t, 1, 1060, &limit_15);
  timers_core_tick(&t, 1, 1074, &limit_15);
  CHECK(t.state == TIMER_RINGING);
  timers_core_tick(&t, 1, 1075, &limit_15);
  CHECK(t.state == TIMER_OVERTIME);

  TimerConfig forever = {.warn_lead_s = 0, .ring_limit_s = TIMER_RING_UNTIL_DISMISSED};
  Timer u = {0};
  timer_start(&u, 60, 1000, &forever);
  timers_core_tick(&u, 1, 1060 + 1799, &forever);
  CHECK(u.state == TIMER_RINGING);
  timers_core_tick(&u, 1, 1060 + 1800, &forever);
  CHECK(u.state == TIMER_OVERTIME);
}

static void test_ring_quiet_time_rule(void) {
  CHECK(ring_should_vibrate(true, false, false));
  CHECK(!ring_should_vibrate(true, true, false));
  CHECK(ring_should_vibrate(true, true, true));
  CHECK(ring_should_vibrate(true, false, true));
  CHECK(!ring_should_vibrate(false, false, true));
  CHECK(!ring_should_vibrate(false, true, true));
}

static void test_ring_backlight_only_while_vibrating_max_60s(void) {
  CHECK(ring_backlight_on(true, 0));
  CHECK(ring_backlight_on(true, 59999));
  CHECK(!ring_backlight_on(true, 60000));
  CHECK(!ring_backlight_on(false, 0));
  CHECK(!ring_backlight_on(false, 30000));
}

void run_ring_core_tests(void) {
  RUN(test_ring_fixed_patterns);
  RUN(test_ring_unknown_pattern_is_double);
  RUN(test_ring_escalating_by_elapsed_time);
  RUN(test_ring_vibration_fits_in_period);
  RUN(test_ring_every_cycle_open_for_taps);
  RUN(test_ring_tap_reaches_app_only_in_open_part);
  RUN(test_ring_second_tap_after_pause_reaches_app);
  RUN(test_ring_second_tap_after_cutting_a_pulse);
  RUN(test_ring_effective_limit);
  RUN(test_ring_stops_at_limit_and_cap_through_timer_core);
  RUN(test_ring_quiet_time_rule);
  RUN(test_ring_backlight_only_while_vibrating_max_60s);
}
