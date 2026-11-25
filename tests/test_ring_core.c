#include "ring_core.h"
#include "runner.h"
#include "settings_core.h"
#include "timer_core.h"

static bool step_is(RingStep s, uint32_t a, uint32_t b, uint32_t c, uint8_t count, uint32_t period) {
  return s.count == count && s.segments[0] == a && (count < 2 || s.segments[1] == b) &&
         (count < 3 || s.segments[2] == c) && s.period_ms == period;
}

static void test_ring_fixed_patterns(void) {
  CHECK(step_is(ring_step(ALARM_PATTERN_SHORT, 0), 200, 0, 0, 1, 1000));
  CHECK(step_is(ring_step(ALARM_PATTERN_LONG, 0), 800, 0, 0, 1, 1500));
  CHECK(step_is(ring_step(ALARM_PATTERN_DOUBLE, 0), 150, 150, 150, 3, 1200));
  CHECK(step_is(ring_step(ALARM_PATTERN_SHORT, 999999), 200, 0, 0, 1, 1000));
  CHECK(step_is(ring_step(ALARM_PATTERN_DOUBLE, 999999), 150, 150, 150, 3, 1200));
}

static void test_ring_unknown_pattern_is_double(void) {
  CHECK(step_is(ring_step(9, 0), 150, 150, 150, 3, 1200));
}

static void test_ring_escalating_by_elapsed_time(void) {
  CHECK(step_is(ring_step(ALARM_PATTERN_ESCALATING, 0), 100, 0, 0, 1, 1500));
  CHECK(step_is(ring_step(ALARM_PATTERN_ESCALATING, 9999), 100, 0, 0, 1, 1500));
  CHECK(step_is(ring_step(ALARM_PATTERN_ESCALATING, 10000), 250, 150, 250, 3, 1500));
  CHECK(step_is(ring_step(ALARM_PATTERN_ESCALATING, 19999), 250, 150, 250, 3, 1500));
  CHECK(step_is(ring_step(ALARM_PATTERN_ESCALATING, 20000), 600, 200, 600, 3, 2000));
  CHECK(step_is(ring_step(ALARM_PATTERN_ESCALATING, 600000), 600, 200, 600, 3, 2000));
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
  RUN(test_ring_effective_limit);
  RUN(test_ring_stops_at_limit_and_cap_through_timer_core);
  RUN(test_ring_quiet_time_rule);
  RUN(test_ring_backlight_only_while_vibrating_max_60s);
}
