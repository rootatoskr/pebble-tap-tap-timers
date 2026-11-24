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

static void test_tap_during_vibration_ignored(void) {
  Taps t;
  taps_reset(&t);
  taps_vibe_started(&t);
  CHECK(taps_on_tap(&t) == TAPS_IGNORED);
  CHECK(!t.armed);
  taps_vibe_quiet(&t);
  CHECK(taps_on_tap(&t) == TAPS_FIRST);
}

static void test_tap_before_quiet_keeps_first_tap(void) {
  Taps t;
  taps_reset(&t);
  CHECK(taps_on_tap(&t) == TAPS_FIRST);
  taps_vibe_started(&t);
  CHECK(taps_on_tap(&t) == TAPS_IGNORED);
  CHECK(t.armed);
  taps_vibe_quiet(&t);
  CHECK(taps_on_tap(&t) == TAPS_DISMISS);
}

static void test_window_can_expire_while_vibrating(void) {
  Taps t;
  taps_reset(&t);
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

void run_taps_tests(void) {
  RUN(test_single_tap_arms);
  RUN(test_tap_before_window_timer_dismisses);
  RUN(test_tap_after_window_timer_starts_new_pair);
  RUN(test_window_expired_without_first_tap);
  RUN(test_tap_during_vibration_ignored);
  RUN(test_tap_before_quiet_keeps_first_tap);
  RUN(test_window_can_expire_while_vibrating);
  RUN(test_reset_clears_everything);
}
