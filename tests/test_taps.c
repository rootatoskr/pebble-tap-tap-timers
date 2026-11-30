#include "ring_core.h"
#include "runner.h"
#include "taps.h"

static void test_single_tap_arms(void) {
  Taps t;
  taps_reset(&t);
  CHECK(taps_on_tap(&t) == TAPS_FIRST);
  CHECK(t.armed);
}

static void test_tap_before_window_timer_dismisses(void) {
  Taps t;
  taps_reset(&t);
  CHECK(taps_on_tap(&t) == TAPS_FIRST);
  CHECK(taps_on_tap(&t) == TAPS_DISMISS);
  CHECK(!t.armed);
  CHECK(!taps_window_expired(&t));
}

static void test_tap_after_window_timer_starts_new_pair(void) {
  Taps t;
  taps_reset(&t);
  CHECK(taps_on_tap(&t) == TAPS_FIRST);
  CHECK(taps_window_expired(&t));
  CHECK(!t.armed);
  CHECK(taps_on_tap(&t) == TAPS_FIRST);
  CHECK(taps_on_tap(&t) == TAPS_DISMISS);
}

static void test_window_expired_without_first_tap(void) {
  Taps t;
  taps_reset(&t);
  CHECK(!taps_window_expired(&t));
  CHECK(taps_on_tap(&t) == TAPS_FIRST);
}

static void test_tap_during_vibration_ignored_when_ignoring(void) {
  Taps t;
  taps_reset(&t);
  t.ignore_during_vibe = true;
  taps_vibe_started(&t);
  CHECK(taps_on_tap(&t) == TAPS_IGNORED);
  CHECK(!t.armed);
  taps_vibe_quiet(&t);
  CHECK(taps_on_tap(&t) == TAPS_FIRST);
}

static void test_tap_before_quiet_keeps_first_tap_when_ignoring(void) {
  Taps t;
  taps_reset(&t);
  t.ignore_during_vibe = true;
  CHECK(taps_on_tap(&t) == TAPS_FIRST);
  taps_vibe_started(&t);
  CHECK(taps_on_tap(&t) == TAPS_IGNORED);
  CHECK(t.armed);
  taps_vibe_quiet(&t);
  CHECK(taps_on_tap(&t) == TAPS_DISMISS);
}

static void test_window_can_expire_while_vibrating_when_ignoring(void) {
  Taps t;
  taps_reset(&t);
  t.ignore_during_vibe = true;
  CHECK(taps_on_tap(&t) == TAPS_FIRST);
  taps_vibe_started(&t);
  CHECK(taps_window_expired(&t));
  CHECK(taps_on_tap(&t) == TAPS_IGNORED);
  taps_vibe_quiet(&t);
  CHECK(taps_on_tap(&t) == TAPS_FIRST);
}

static void test_reset_clears_everything(void) {
  Taps t;
  taps_reset(&t);
  taps_vibe_started(&t);
  t.armed = true;
  taps_reset(&t);
  CHECK(!t.vibe_busy && !t.armed);
}

static void test_default_follows_the_constant(void) {
  Taps t;
  taps_reset(&t);
  CHECK(t.ignore_during_vibe == TAPS_IGNORE_DURING_VIBE);
  CHECK(!t.ignore_during_vibe);
}

static void test_default_counts_taps_during_vibration(void) {
  Taps t;
  taps_reset(&t);
  taps_vibe_started(&t);
  CHECK(taps_on_tap(&t) == TAPS_FIRST);
  CHECK(taps_on_tap(&t) == TAPS_DISMISS);
}

static void test_default_single_tap_during_vibration_still_needs_a_second(void) {
  Taps t;
  taps_reset(&t);
  taps_vibe_started(&t);
  CHECK(taps_on_tap(&t) == TAPS_FIRST);
  CHECK(taps_window_expired(&t));
  CHECK(taps_on_tap(&t) == TAPS_FIRST);
}

static void test_pair_window_without_cut_pulse(void) {
  CHECK(taps_pair_window_ms(false) == TAPS_WINDOW_MS);
  CHECK(taps_pair_window_ms(false) == 700);
  CHECK(taps_in_pair_window(false, 0));
  CHECK(taps_in_pair_window(false, 699));
  CHECK(!taps_in_pair_window(false, 700));
}

static void test_pair_window_after_cut_pulse(void) {
  CHECK(taps_pair_window_ms(true) == FIRMWARE_TAP_HOLDOFF_MS + TAPS_WINDOW_MS);
  CHECK(taps_pair_window_ms(true) == 1200);
  CHECK(taps_in_pair_window(true, 699));
  CHECK(taps_in_pair_window(true, 700));
  CHECK(taps_in_pair_window(true, 1199));
  CHECK(!taps_in_pair_window(true, 1200));
}

// The first tap stopped a playing pulse, so the firmware drops taps for 500 ms after it: the
// longer window still leaves the full TAPS_WINDOW_MS in which a second tap reaches the app and counts.
static void test_cut_pulse_keeps_full_window_after_holdoff(void) {
  uint32_t counted = 0;
  for (uint32_t gap = 0; gap < 2000; gap++) {
    if (ring_tap_reaches_app(false, gap) && taps_in_pair_window(true, gap)) {
      counted++;
    }
  }
  CHECK(counted == TAPS_WINDOW_MS);
  counted = 0;
  for (uint32_t gap = 0; gap < 2000; gap++) {
    if (ring_tap_reaches_app(false, gap) && taps_in_pair_window(false, gap)) {
      counted++;
    }
  }
  CHECK(counted == TAPS_WINDOW_MS - FIRMWARE_TAP_HOLDOFF_MS);
}

static void test_mode_defaults_to_two_shakes(void) {
  Taps t;
  taps_reset(&t);
  CHECK(t.mode == SHAKE_DISMISS_TWO);
  CHECK(SHAKE_DISMISS_OFF == 0 && SHAKE_DISMISS_TWO == 1 && SHAKE_DISMISS_ONE == 2);
}

static void test_mode_off_never_dismisses(void) {
  Taps t;
  taps_reset(&t);
  taps_set_mode(&t, SHAKE_DISMISS_OFF);
  for (int i = 0; i < 5; i++) {
    CHECK(taps_on_tap(&t) == TAPS_IGNORED);
  }
  CHECK(!taps_window_expired(&t));
}

static void test_mode_one_first_tap_dismisses(void) {
  Taps t;
  taps_reset(&t);
  taps_set_mode(&t, SHAKE_DISMISS_ONE);
  CHECK(taps_on_tap(&t) == TAPS_DISMISS);
  CHECK(!t.armed);
  CHECK(!taps_window_expired(&t));
  CHECK(taps_on_tap(&t) == TAPS_DISMISS);
}

static void test_mode_one_during_vibration(void) {
  Taps t;
  taps_reset(&t);
  taps_set_mode(&t, SHAKE_DISMISS_ONE);
  taps_vibe_started(&t);
  CHECK(taps_on_tap(&t) == TAPS_DISMISS);
  t.ignore_during_vibe = true;
  CHECK(taps_on_tap(&t) == TAPS_IGNORED);
  taps_vibe_quiet(&t);
  CHECK(taps_on_tap(&t) == TAPS_DISMISS);
}

static void test_mode_two_needs_a_pair(void) {
  Taps t;
  taps_reset(&t);
  taps_set_mode(&t, SHAKE_DISMISS_TWO);
  CHECK(taps_on_tap(&t) == TAPS_FIRST);
  CHECK(taps_on_tap(&t) == TAPS_DISMISS);
}

static void test_mode_change_drops_an_armed_tap(void) {
  Taps t;
  taps_reset(&t);
  CHECK(taps_on_tap(&t) == TAPS_FIRST);
  taps_set_mode(&t, SHAKE_DISMISS_TWO);
  CHECK(!t.armed);
  CHECK(taps_on_tap(&t) == TAPS_FIRST);
}

void run_taps_tests(void) {
  RUN(test_mode_defaults_to_two_shakes);
  RUN(test_mode_off_never_dismisses);
  RUN(test_mode_one_first_tap_dismisses);
  RUN(test_mode_one_during_vibration);
  RUN(test_mode_two_needs_a_pair);
  RUN(test_mode_change_drops_an_armed_tap);
  RUN(test_pair_window_without_cut_pulse);
  RUN(test_pair_window_after_cut_pulse);
  RUN(test_cut_pulse_keeps_full_window_after_holdoff);
  RUN(test_default_follows_the_constant);
  RUN(test_default_counts_taps_during_vibration);
  RUN(test_default_single_tap_during_vibration_still_needs_a_second);
  RUN(test_single_tap_arms);
  RUN(test_tap_before_window_timer_dismisses);
  RUN(test_tap_after_window_timer_starts_new_pair);
  RUN(test_window_expired_without_first_tap);
  RUN(test_tap_during_vibration_ignored_when_ignoring);
  RUN(test_tap_before_quiet_keeps_first_tap_when_ignoring);
  RUN(test_window_can_expire_while_vibrating_when_ignoring);
  RUN(test_reset_clears_everything);
}
