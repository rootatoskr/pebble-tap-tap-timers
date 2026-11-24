#include "runner.h"
#include "taps.h"

static void test_single_tap_arms(void) {
  Taps t;
  taps_reset(&t);
  CHECK(taps_on_tap(&t, 1000) == TAPS_FIRST);
  CHECK(t.armed);
}

static void test_two_taps_inside_window_dismiss(void) {
  Taps t;
  taps_reset(&t);
  CHECK(taps_on_tap(&t, 1000) == TAPS_FIRST);
  CHECK(taps_on_tap(&t, 1300) == TAPS_DISMISS);
  CHECK(!t.armed);
}

static void test_second_tap_at_window_edge(void) {
  Taps t;
  taps_reset(&t);
  CHECK(taps_on_tap(&t, 1000) == TAPS_FIRST);
  CHECK(taps_on_tap(&t, 1699) == TAPS_DISMISS);
  taps_reset(&t);
  CHECK(taps_on_tap(&t, 1000) == TAPS_FIRST);
  CHECK(taps_on_tap(&t, 1700) == TAPS_FIRST);
  CHECK(t.first_tap_ms == 1700);
}

static void test_second_tap_after_window_starts_new_pair(void) {
  Taps t;
  taps_reset(&t);
  CHECK(taps_on_tap(&t, 1000) == TAPS_FIRST);
  CHECK(taps_on_tap(&t, 2500) == TAPS_FIRST);
  CHECK(taps_on_tap(&t, 2900) == TAPS_DISMISS);
}

static void test_tap_during_vibration_ignored(void) {
  Taps t;
  taps_reset(&t);
  taps_vibe_started(&t, 1000, 200);
  CHECK(taps_on_tap(&t, 1100) == TAPS_IGNORED);
  CHECK(!t.armed);
}

static void test_tap_ignore_tail_after_vibration(void) {
  Taps t;
  taps_reset(&t);
  taps_vibe_started(&t, 1000, 200);
  CHECK(taps_on_tap(&t, 1349) == TAPS_IGNORED);
  CHECK(taps_on_tap(&t, 1350) == TAPS_FIRST);
}

static void test_ignored_tap_keeps_first_tap(void) {
  Taps t;
  taps_reset(&t);
  CHECK(taps_on_tap(&t, 1000) == TAPS_FIRST);
  taps_vibe_started(&t, 1100, 200);
  CHECK(taps_on_tap(&t, 1200) == TAPS_IGNORED);
  CHECK(t.armed);
  CHECK(t.first_tap_ms == 1000);
  CHECK(taps_on_tap(&t, 1500) == TAPS_DISMISS);
}

static void test_overlapping_vibes_extend_busy(void) {
  Taps t;
  taps_reset(&t);
  taps_vibe_started(&t, 1000, 500);
  taps_vibe_started(&t, 1100, 100);
  CHECK(t.vibe_busy_until_ms == 1500);
  CHECK(taps_on_tap(&t, 1600) == TAPS_IGNORED);
  CHECK(taps_on_tap(&t, 1650) == TAPS_FIRST);
}

static void test_expire_resumes_after_window(void) {
  Taps t;
  taps_reset(&t);
  CHECK(!taps_expire(&t, 5000));
  CHECK(taps_on_tap(&t, 1000) == TAPS_FIRST);
  CHECK(!taps_expire(&t, 1699));
  CHECK(t.armed);
  CHECK(taps_expire(&t, 1700));
  CHECK(!t.armed);
  CHECK(!taps_expire(&t, 1800));
  CHECK(taps_on_tap(&t, 1800) == TAPS_FIRST);
}

void run_taps_tests(void) {
  RUN(test_single_tap_arms);
  RUN(test_two_taps_inside_window_dismiss);
  RUN(test_second_tap_at_window_edge);
  RUN(test_second_tap_after_window_starts_new_pair);
  RUN(test_tap_during_vibration_ignored);
  RUN(test_tap_ignore_tail_after_vibration);
  RUN(test_ignored_tap_keeps_first_tap);
  RUN(test_overlapping_vibes_extend_busy);
  RUN(test_expire_resumes_after_window);
}
