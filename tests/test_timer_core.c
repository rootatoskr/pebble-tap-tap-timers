#include <string.h>

#include "runner.h"
#include "timer_core.h"

#define T0 1700000000

static const TimerConfig CFG = {.warn_lead_s = 60, .ring_limit_s = 60};

static void test_timer_struct_is_16_bytes(void) {
  CHECK(sizeof(Timer) == 16);
  CHECK(sizeof(Timer) * TIMERS_MAX == 64);
}

static void test_start_from_idle(void) {
  Timer t = {0};
  CHECK(timer_start(&t, 300, T0, &CFG));
  CHECK(t.state == TIMER_RUNNING);
  CHECK(t.end_at == T0 + 300);
  CHECK(t.duration_s == 300);
  CHECK(!(t.flags & TIMER_FLAG_WARNED));
  CHECK(!timer_start(&t, 300, T0, &CFG));
  Timer z = {0};
  CHECK(!timer_start(&z, 0, T0, &CFG));
}

static void test_start_inside_lead_is_prewarned(void) {
  Timer t = {0};
  CHECK(timer_start(&t, 60, T0, &CFG));
  CHECK(t.flags & TIMER_FLAG_WARNED);
  Timer u = {0};
  CHECK(timer_start(&u, 61, T0, &CFG));
  CHECK(!(u.flags & TIMER_FLAG_WARNED));
}

static void test_pause_and_resume(void) {
  Timer t = {0};
  timer_start(&t, 300, T0, &CFG);
  CHECK(timer_toggle_pause(&t, T0 + 100, &CFG));
  CHECK(t.state == TIMER_PAUSED);
  CHECK(t.remaining_s == 200);
  CHECK(timer_toggle_pause(&t, T0 + 1000, &CFG));
  CHECK(t.state == TIMER_RUNNING);
  CHECK(t.end_at == T0 + 1200);
  CHECK(!(t.flags & TIMER_FLAG_WARNED));
}

static void test_pause_inside_lead_keeps_warned(void) {
  Timer t = {0};
  timer_start(&t, 300, T0, &CFG);
  timers_core_tick(&t, 1, T0 + 250, &CFG);
  CHECK(t.flags & TIMER_FLAG_WARNED);
  timer_toggle_pause(&t, T0 + 260, &CFG);
  timer_toggle_pause(&t, T0 + 500, &CFG);
  CHECK(t.flags & TIMER_FLAG_WARNED);
}

static void test_pause_refused_when_overdue(void) {
  Timer t = {0};
  timer_start(&t, 300, T0, &CFG);
  CHECK(!timer_toggle_pause(&t, T0 + 300, &CFG));
  CHECK(t.state == TIMER_RUNNING);
  Timer idle = {0};
  CHECK(!timer_toggle_pause(&idle, T0, &CFG));
}

static void test_reset_only_running_or_paused(void) {
  Timer t = {0};
  CHECK(!timer_reset(&t));
  timer_start(&t, 300, T0, &CFG);
  CHECK(timer_reset(&t));
  CHECK(t.state == TIMER_IDLE && t.duration_s == 0);
  timer_start(&t, 300, T0, &CFG);
  timer_toggle_pause(&t, T0 + 10, &CFG);
  CHECK(timer_reset(&t));
  timer_start(&t, 300, T0, &CFG);
  timers_core_tick(&t, 1, T0 + 300, &CFG);
  CHECK(!timer_reset(&t));
  CHECK(t.state == TIMER_RINGING);
}

static void test_tick_running_to_ringing_at_end(void) {
  Timer t = {0};
  timer_start(&t, 300, T0, &CFG);
  TimerTick a = timers_core_tick(&t, 1, T0 + 299, &CFG);
  CHECK(t.state == TIMER_RUNNING);
  CHECK(a.ring_started_mask == 0);
  TimerTick b = timers_core_tick(&t, 1, T0 + 300, &CFG);
  CHECK(t.state == TIMER_RINGING);
  CHECK(b.ring_started_mask == 1);
  CHECK(b.changed);
  CHECK(timers_core_vibrating(&t, 1));
}

static void test_tick_ringing_to_overtime_at_limit(void) {
  Timer t = {0};
  timer_start(&t, 300, T0, &CFG);
  timers_core_tick(&t, 1, T0 + 300, &CFG);
  timers_core_tick(&t, 1, T0 + 359, &CFG);
  CHECK(t.state == TIMER_RINGING);
  TimerTick b = timers_core_tick(&t, 1, T0 + 360, &CFG);
  CHECK(t.state == TIMER_OVERTIME);
  CHECK(b.overtime_mask == 1);
  CHECK(!timers_core_vibrating(&t, 1));
}

static void test_until_dismissed_capped_at_30_min(void) {
  TimerConfig cfg = {.warn_lead_s = 0, .ring_limit_s = TIMER_RING_UNTIL_DISMISSED};
  Timer t = {0};
  timer_start(&t, 300, T0, &cfg);
  timers_core_tick(&t, 1, T0 + 300, &cfg);
  timers_core_tick(&t, 1, T0 + 300 + 1799, &cfg);
  CHECK(t.state == TIMER_RINGING);
  CHECK(timers_core_next_change(&t, 1, T0 + 300 + 1799, &cfg) == T0 + 300 + 1800);
  timers_core_tick(&t, 1, T0 + 300 + 1800, &cfg);
  CHECK(t.state == TIMER_OVERTIME);
}

static void test_warning_fires_once_at_lead(void) {
  Timer t = {0};
  timer_start(&t, 300, T0, &CFG);
  TimerTick a = timers_core_tick(&t, 1, T0 + 239, &CFG);
  CHECK(a.warn_mask == 0);
  TimerTick b = timers_core_tick(&t, 1, T0 + 240, &CFG);
  CHECK(b.warn_mask == 1);
  CHECK(t.flags & TIMER_FLAG_WARNED);
  TimerTick c = timers_core_tick(&t, 1, T0 + 241, &CFG);
  CHECK(c.warn_mask == 0);
  CHECK(!c.changed);
}

static void test_warning_off_when_lead_zero(void) {
  TimerConfig cfg = {.warn_lead_s = 0, .ring_limit_s = 60};
  Timer t = {0};
  timer_start(&t, 300, T0, &cfg);
  TimerTick a = timers_core_tick(&t, 1, T0 + 299, &cfg);
  CHECK(a.warn_mask == 0);
  CHECK(timers_core_next_change(&t, 1, T0, &cfg) == T0 + 300);
}

static void test_warning_silent_while_other_rings(void) {
  Timer timers[2] = {{0}, {0}};
  timer_start(&timers[0], 100, T0, &CFG);
  timer_start(&timers[1], 200, T0, &CFG);
  timers_core_tick(timers, 2, T0 + 100, &CFG);
  CHECK(timers[0].state == TIMER_RINGING);
  TimerTick t = timers_core_tick(timers, 2, T0 + 145, &CFG);
  CHECK(t.warn_mask == 0);
  CHECK(timers[1].flags & TIMER_FLAG_WARNED);
  CHECK(t.changed);
}

static void test_warning_audible_while_other_in_overtime(void) {
  Timer timers[2] = {{0}, {0}};
  timer_start(&timers[0], 100, T0, &CFG);
  timer_start(&timers[1], 300, T0, &CFG);
  timers_core_tick(timers, 2, T0 + 100, &CFG);
  timers_core_tick(timers, 2, T0 + 160, &CFG);
  CHECK(timers[0].state == TIMER_OVERTIME);
  TimerTick t = timers_core_tick(timers, 2, T0 + 240, &CFG);
  CHECK(t.warn_mask == 2);
}

static void test_two_timers_end_same_second(void) {
  Timer timers[3] = {{0}, {0}, {0}};
  timer_start(&timers[0], 300, T0, &CFG);
  timer_start(&timers[2], 300, T0, &CFG);
  TimerTick t = timers_core_tick(timers, 3, T0 + 300, &CFG);
  CHECK(t.ring_started_mask == 5);
  uint8_t q[TIMERS_MAX];
  CHECK(timers_core_ring_queue(timers, 3, q) == 2);
  CHECK(q[0] == 0 && q[1] == 2);
}

static void test_ring_queue_oldest_first_and_dismiss(void) {
  Timer timers[4] = {{0}, {0}, {0}, {0}};
  timer_start(&timers[0], 300, T0, &CFG);
  timer_start(&timers[1], 100, T0, &CFG);
  timer_start(&timers[2], 200, T0, &CFG);
  timer_start(&timers[3], 900, T0, &CFG);
  timers_core_tick(timers, 4, T0 + 300, &CFG);
  uint8_t q[TIMERS_MAX];
  int n = timers_core_ring_queue(timers, 4, q);
  CHECK(n == 3);
  CHECK(q[0] == 1 && q[1] == 2 && q[2] == 0);
  CHECK(timers[1].state == TIMER_OVERTIME);
  CHECK(timers[0].state == TIMER_RINGING);
  CHECK(timer_dismiss(&timers[q[0]]));
  n = timers_core_ring_queue(timers, 4, q);
  CHECK(n == 2 && q[0] == 2);
  CHECK(timers[3].state == TIMER_RUNNING);
  CHECK(!timer_dismiss(&timers[3]));
}

static void test_dismiss_head_walks_the_queue(void) {
  Timer timers[3] = {{0}, {0}, {0}};
  timer_start(&timers[0], 200, T0, &CFG);
  timer_start(&timers[1], 100, T0, &CFG);
  timer_start(&timers[2], 900, T0, &CFG);
  timers_core_tick(timers, 3, T0 + 230, &CFG);
  CHECK(timers[1].state == TIMER_OVERTIME);
  CHECK(timers[0].state == TIMER_RINGING);
  int dismissed;
  CHECK(timers_core_dismiss_head(timers, 3, &dismissed) == 1);
  CHECK(dismissed == 1);
  CHECK(timers[1].state == TIMER_IDLE);
  CHECK(timers[0].state == TIMER_RINGING);
  CHECK(timers_core_dismiss_head(timers, 3, &dismissed) == 0);
  CHECK(dismissed == 0);
  CHECK(timers[2].state == TIMER_RUNNING);
  CHECK(timers_core_dismiss_head(timers, 3, &dismissed) == 0);
  CHECK(dismissed == -1);
  CHECK(timers[2].state == TIMER_RUNNING);
}

static void test_extend_plus_1_and_plus_5(void) {
  Timer t = {0};
  timer_start(&t, 300, T0, &CFG);
  timers_core_tick(&t, 1, T0 + 300, &CFG);
  CHECK(timer_extend(&t, TIMER_EXTEND_SHORT_S, T0 + 310, &CFG));
  CHECK(t.state == TIMER_RUNNING);
  CHECK(t.end_at == T0 + 370);
  CHECK(t.duration_s == 300);
  CHECK(t.flags & TIMER_FLAG_WARNED);
  timers_core_tick(&t, 1, T0 + 370, &CFG);
  timers_core_tick(&t, 1, T0 + 430, &CFG);
  CHECK(t.state == TIMER_OVERTIME);
  CHECK(timer_extend(&t, TIMER_EXTEND_LONG_S, T0 + 500, &CFG));
  CHECK(t.end_at == T0 + 800);
  CHECK(!(t.flags & TIMER_FLAG_WARNED));
  CHECK(!timer_extend(&t, TIMER_EXTEND_SHORT_S, T0 + 500, &CFG));
}

static void test_restart_uses_original_duration(void) {
  Timer t = {0};
  timer_start(&t, 300, T0, &CFG);
  timers_core_tick(&t, 1, T0 + 300, &CFG);
  timer_extend(&t, 60, T0 + 300, &CFG);
  timers_core_tick(&t, 1, T0 + 360, &CFG);
  CHECK(timer_restart(&t, T0 + 400, &CFG));
  CHECK(t.state == TIMER_RUNNING);
  CHECK(t.end_at == T0 + 700);
  CHECK(!timer_restart(&t, T0 + 400, &CFG));
}

static void test_restored_long_overdue_goes_to_overtime(void) {
  Timer t = {0};
  timer_start(&t, 300, T0, &CFG);
  TimerTick tick = timers_core_tick(&t, 1, T0 + 3600, &CFG);
  CHECK(t.state == TIMER_OVERTIME);
  CHECK(tick.ring_started_mask == 1);
  CHECK(tick.overtime_mask == 1);
  CHECK(tick.warn_mask == 0);
  CHECK(!timers_core_vibrating(&t, 1));
}

static void test_restored_within_limit_rings_the_rest(void) {
  Timer t = {0};
  timer_start(&t, 300, T0, &CFG);
  TimerTick tick = timers_core_tick(&t, 1, T0 + 340, &CFG);
  CHECK(t.state == TIMER_RINGING);
  CHECK(tick.ring_started_mask == 1);
  CHECK(tick.overtime_mask == 0);
  CHECK(timers_core_vibrating(&t, 1));
  CHECK(timers_core_next_change(&t, 1, T0 + 340, &CFG) == T0 + 360);
  timers_core_tick(&t, 1, T0 + 359, &CFG);
  CHECK(t.state == TIMER_RINGING);
  timers_core_tick(&t, 1, T0 + 360, &CFG);
  CHECK(t.state == TIMER_OVERTIME);
}

static void test_display_order(void) {
  Timer timers[TIMERS_MAX] = {{0}};
  uint8_t order[TIMERS_MAX];
  CHECK(timers_core_display_order(timers, TIMERS_MAX, order) == 0);
  timer_start(&timers[0], 900, T0, &CFG);
  timer_start(&timers[1], 300, T0, &CFG);
  timer_start(&timers[2], 600, T0, &CFG);
  timer_start(&timers[3], 400, T0, &CFG);
  timer_toggle_pause(&timers[2], T0 + 100, &CFG);
  timer_toggle_pause(&timers[0], T0 + 100, &CFG);
  CHECK(timers_core_display_order(timers, TIMERS_MAX, order) == 4);
  CHECK(order[0] == 1);
  CHECK(order[1] == 3);
  CHECK(order[2] == 2);
  CHECK(order[3] == 0);
  timers_core_tick(timers, TIMERS_MAX, T0 + 300, &CFG);
  CHECK(timers[1].state == TIMER_RINGING);
  CHECK(timers_core_display_order(timers, TIMERS_MAX, order) == 4);
  CHECK(order[0] == 1);
  timer_reset(&timers[3]);
  CHECK(timers_core_display_order(timers, TIMERS_MAX, order) == 3);
  CHECK(order[0] == 1 && order[1] == 2 && order[2] == 0);
}

static void test_display_order_ties_by_index(void) {
  Timer timers[3] = {{0}, {0}, {0}};
  timer_start(&timers[2], 300, T0, &CFG);
  timer_start(&timers[0], 300, T0, &CFG);
  uint8_t order[3];
  CHECK(timers_core_display_order(timers, 3, order) == 2);
  CHECK(order[0] == 0 && order[1] == 2);
}

// A new timer that ends later than an older one is listed below it, so its row is not its slot.
static void test_display_row_follows_the_order(void) {
  Timer timers[TIMERS_MAX] = {{0}};
  uint8_t order[TIMERS_MAX];
  timer_start(&timers[0], 60, T0, &CFG);
  timer_start(&timers[1], 300, T0, &CFG);
  int n = timers_core_display_order(timers, TIMERS_MAX, order);
  CHECK(timers_core_display_row(order, n, 1) == 1);
  CHECK(timers_core_display_row(order, n, 0) == 0);
  timer_start(&timers[2], 30, T0, &CFG);
  n = timers_core_display_order(timers, TIMERS_MAX, order);
  CHECK(timers_core_display_row(order, n, 2) == 0);
  CHECK(timers_core_display_row(order, n, 0) == 1);
  CHECK(timers_core_display_row(order, n, 1) == 2);
  timer_toggle_pause(&timers[2], T0 + 5, &CFG);
  n = timers_core_display_order(timers, TIMERS_MAX, order);
  CHECK(timers_core_display_row(order, n, 2) == 2);
  CHECK(timers_core_display_row(order, n, 3) == -1);
  CHECK(timers_core_display_row(order, 0, 0) == -1);
}

static void test_next_change(void) {
  Timer timers[3] = {{0}, {0}, {0}};
  CHECK(timers_core_next_change(timers, 3, T0, &CFG) == -1);
  timer_start(&timers[0], 300, T0, &CFG);
  CHECK(timers_core_next_change(timers, 3, T0, &CFG) == T0 + 240);
  timers_core_tick(timers, 3, T0 + 240, &CFG);
  CHECK(timers_core_next_change(timers, 3, T0 + 240, &CFG) == T0 + 300);
  timers_core_tick(timers, 3, T0 + 300, &CFG);
  CHECK(timers_core_next_change(timers, 3, T0 + 300, &CFG) == T0 + 360);
  timer_start(&timers[1], 30, T0 + 300, &CFG);
  CHECK(timers_core_next_change(timers, 3, T0 + 300, &CFG) == T0 + 330);
  timer_toggle_pause(&timers[1], T0 + 301, &CFG);
  CHECK(timers_core_next_change(timers, 3, T0 + 301, &CFG) == T0 + 360);
}

static void test_free_slot_and_mark_warned(void) {
  Timer timers[TIMERS_MAX] = {{0}};
  for (int i = 0; i < TIMERS_MAX; i++) {
    CHECK(timers_core_free_slot(timers, TIMERS_MAX) == i);
    timer_start(&timers[i], 600, T0, &CFG);
  }
  CHECK(timers_core_free_slot(timers, TIMERS_MAX) == -1);
  timers_core_mark_warned(timers, TIMERS_MAX, 0x5);
  CHECK(timers[0].flags & TIMER_FLAG_WARNED);
  CHECK(!(timers[1].flags & TIMER_FLAG_WARNED));
  CHECK(timers[2].flags & TIMER_FLAG_WARNED);
}

static void test_new_lead_marks_inside_timers_silently(void) {
  TimerConfig short_lead = {.warn_lead_s = 30, .ring_limit_s = 60};
  TimerConfig long_lead = {.warn_lead_s = 120, .ring_limit_s = 60};
  Timer timers[4] = {{0}, {0}, {0}, {0}};
  timer_start(&timers[0], 100, T0, &short_lead);
  timer_start(&timers[1], 120, T0, &short_lead);
  timer_start(&timers[2], 121, T0, &short_lead);
  timer_start(&timers[3], 100, T0, &short_lead);
  timer_toggle_pause(&timers[3], T0, &short_lead);
  CHECK(timers_core_apply_lead(timers, 4, T0, &long_lead));
  CHECK(timers[0].flags & TIMER_FLAG_WARNED);
  CHECK(timers[1].flags & TIMER_FLAG_WARNED);
  CHECK(!(timers[2].flags & TIMER_FLAG_WARNED));
  CHECK(!(timers[3].flags & TIMER_FLAG_WARNED));
  CHECK(!timers_core_apply_lead(timers, 4, T0, &long_lead));
  TimerTick tick = timers_core_tick(timers, 4, T0, &long_lead);
  CHECK(tick.warn_mask == 0);
  TimerTick later = timers_core_tick(timers, 4, T0 + 1, &long_lead);
  CHECK(later.warn_mask == (1u << 2));
  TimerConfig off = {.warn_lead_s = 0, .ring_limit_s = 60};
  CHECK(!timers_core_apply_lead(timers, 4, T0, &off));
}

static void test_to_sched(void) {
  Timer timers[2] = {{0}, {0}};
  timer_start(&timers[0], 600, T0, &CFG);
  timer_start(&timers[1], 600, T0, &CFG);
  timer_toggle_pause(&timers[1], T0 + 1, &CFG);
  timers[0].flags |= TIMER_FLAG_WARNED;
  SchedTimer s[2];
  timers_core_to_sched(timers, 2, s);
  CHECK(s[0].running && s[0].warned && s[0].end_at == T0 + 600);
  CHECK(!s[1].running);
}

static void test_restore_roundtrip(void) {
  Timer src[TIMERS_MAX] = {{0}};
  timer_start(&src[0], 600, T0, &CFG);
  timer_start(&src[1], 300, T0, &CFG);
  timer_toggle_pause(&src[1], T0 + 100, &CFG);
  uint8_t blob[sizeof(src)];
  memcpy(blob, src, sizeof(src));
  Timer dst[TIMERS_MAX];
  timers_core_restore(dst, TIMERS_MAX, blob, (int)sizeof(blob));
  CHECK(memcmp(dst, src, sizeof(src)) == 0);
  CHECK(dst[1].state == TIMER_PAUSED && dst[1].remaining_s == 200);
}

static void test_restore_wrong_length_is_idle(void) {
  Timer src[TIMERS_MAX] = {{0}};
  timer_start(&src[0], 600, T0, &CFG);
  Timer dst[TIMERS_MAX];
  timers_core_restore(dst, TIMERS_MAX, src, (int)sizeof(src) - 1);
  CHECK(dst[0].state == TIMER_IDLE);
  timers_core_restore(dst, TIMERS_MAX, NULL, 0);
  CHECK(dst[0].state == TIMER_IDLE);
}

static void test_restore_invalid_records_become_idle(void) {
  Timer src[TIMERS_MAX] = {{0}};
  src[0] = (Timer){.state = 99, .duration_s = 10, .end_at = T0};
  src[1] = (Timer){.state = TIMER_RUNNING, .duration_s = 0, .end_at = T0};
  src[2] = (Timer){.state = TIMER_PAUSED, .duration_s = 10, .remaining_s = 0};
  src[3] = (Timer){.state = TIMER_RINGING, .duration_s = 10, .end_at = T0};
  Timer dst[TIMERS_MAX];
  timers_core_restore(dst, TIMERS_MAX, src, (int)sizeof(src));
  CHECK(dst[0].state == TIMER_IDLE);
  CHECK(dst[1].state == TIMER_IDLE);
  CHECK(dst[2].state == TIMER_IDLE);
  CHECK(dst[3].state == TIMER_RINGING);
}

static void test_state_names(void) {
  CHECK(strcmp(timer_state_name(TIMER_OVERTIME), "overtime") == 0);
  CHECK(strcmp(timer_state_name(42), "invalid") == 0);
}

void run_timer_core_tests(void) {
  RUN(test_timer_struct_is_16_bytes);
  RUN(test_start_from_idle);
  RUN(test_start_inside_lead_is_prewarned);
  RUN(test_pause_and_resume);
  RUN(test_pause_inside_lead_keeps_warned);
  RUN(test_pause_refused_when_overdue);
  RUN(test_reset_only_running_or_paused);
  RUN(test_tick_running_to_ringing_at_end);
  RUN(test_tick_ringing_to_overtime_at_limit);
  RUN(test_until_dismissed_capped_at_30_min);
  RUN(test_warning_fires_once_at_lead);
  RUN(test_warning_off_when_lead_zero);
  RUN(test_warning_silent_while_other_rings);
  RUN(test_warning_audible_while_other_in_overtime);
  RUN(test_two_timers_end_same_second);
  RUN(test_ring_queue_oldest_first_and_dismiss);
  RUN(test_dismiss_head_walks_the_queue);
  RUN(test_extend_plus_1_and_plus_5);
  RUN(test_restart_uses_original_duration);
  RUN(test_restored_long_overdue_goes_to_overtime);
  RUN(test_restored_within_limit_rings_the_rest);
  RUN(test_display_order);
  RUN(test_display_order_ties_by_index);
  RUN(test_display_row_follows_the_order);
  RUN(test_next_change);
  RUN(test_free_slot_and_mark_warned);
  RUN(test_new_lead_marks_inside_timers_silently);
  RUN(test_to_sched);
  RUN(test_restore_roundtrip);
  RUN(test_restore_wrong_length_is_idle);
  RUN(test_restore_invalid_records_become_idle);
  RUN(test_state_names);
}
