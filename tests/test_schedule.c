#include <string.h>

#include "runner.h"
#include "schedule.h"

#define T0 1700000000
#define MOCK_DEFAULT 1
#define MOCK_MAX_CALLS 64

typedef struct {
  int64_t now;
  int64_t busy[8];
  int busy_count;
  int32_t script[16];
  int script_len;
  int script_pos;
  int64_t jump_on_invalid;
  int calls;
  int64_t call_at[MOCK_MAX_CALLS];
  int32_t call_cookie[MOCK_MAX_CALLS];
  int cancel_calls;
  int lead_violations;
  int32_t next_id;
} Mock;

static int32_t mock_try(int64_t at, int32_t cookie, void *ctx) {
  Mock *m = ctx;
  if (m->calls < MOCK_MAX_CALLS) {
    m->call_at[m->calls] = at;
    m->call_cookie[m->calls] = cookie;
  }
  m->calls++;
  if (m->script_pos < m->script_len) {
    int32_t r = m->script[m->script_pos++];
    if (r != MOCK_DEFAULT) {
      if (r == SCHED_E_INVALID_ARGUMENT) {
        m->now += m->jump_on_invalid;
      }
      return r;
    }
  }
  if (at < m->now + SCHED_MIN_LEAD_S) {
    m->lead_violations++;
  }
  for (int i = 0; i < m->busy_count; i++) {
    int64_t d = at - m->busy[i];
    if (d > -60 && d < 60) {
      return SCHED_E_RANGE;
    }
  }
  return m->next_id++;
}

static void mock_cancel_all(void *ctx) {
  Mock *m = ctx;
  m->cancel_calls++;
}

static int64_t mock_now(void *ctx) {
  Mock *m = ctx;
  return m->now;
}

static void mock_init(Mock *m) {
  memset(m, 0, sizeof(*m));
  m->now = T0;
  m->next_id = 100;
}

static SchedOps mock_ops(Mock *m) {
  return (SchedOps){.try_schedule = mock_try, .cancel_all = mock_cancel_all, .now = mock_now, .ctx = m};
}

static SchedEvent ev(int64_t at, uint8_t timer, uint8_t kind) {
  return (SchedEvent){.at = at, .timer = timer, .kind = kind};
}

static void test_collect_empty(void) {
  SchedEvent out[SCHED_MAX_EVENTS];
  CHECK(sched_collect(NULL, 0, 60, T0, out) == 0);
}

static void test_collect_alarm_only_when_lead_off(void) {
  SchedTimer timers[] = {{.running = true, .end_at = T0 + 300}};
  SchedEvent out[SCHED_MAX_EVENTS];
  CHECK(sched_collect(timers, 1, 0, T0, out) == 1);
  CHECK(out[0].kind == SCHED_EVENT_ALARM);
  CHECK(out[0].at == T0 + 300);
}

static void test_collect_warning_and_alarm_sorted(void) {
  SchedTimer timers[] = {{.running = true, .end_at = T0 + 300}};
  SchedEvent out[SCHED_MAX_EVENTS];
  CHECK(sched_collect(timers, 1, 60, T0, out) == 2);
  CHECK(out[0].kind == SCHED_EVENT_WARNING);
  CHECK(out[0].at == T0 + 240);
  CHECK(out[1].kind == SCHED_EVENT_ALARM);
  CHECK(out[1].at == T0 + 300);
}

static void test_collect_skips_paused_and_warned(void) {
  SchedTimer timers[] = {
      {.running = false, .end_at = T0 + 100},
      {.running = true, .warned = true, .end_at = T0 + 200},
  };
  SchedEvent out[SCHED_MAX_EVENTS];
  CHECK(sched_collect(timers, 2, 60, T0, out) == 1);
  CHECK(out[0].timer == 1);
  CHECK(out[0].kind == SCHED_EVENT_ALARM);
}

static void test_collect_drops_stale_warning(void) {
  SchedTimer timers[] = {{.running = true, .end_at = T0}};
  SchedEvent out[SCHED_MAX_EVENTS];
  CHECK(sched_collect(timers, 1, 60, T0, out) == 1);
  CHECK(out[0].kind == SCHED_EVENT_ALARM);
}

static void test_collect_tie_alarm_before_warning(void) {
  SchedTimer timers[] = {
      {.running = true, .warned = true, .end_at = T0 + 300},
      {.running = true, .end_at = T0 + 360},
  };
  SchedEvent out[SCHED_MAX_EVENTS];
  CHECK(sched_collect(timers, 2, 60, T0, out) == 3);
  CHECK(out[0].at == T0 + 300 && out[0].kind == SCHED_EVENT_ALARM && out[0].timer == 0);
  CHECK(out[1].at == T0 + 300 && out[1].kind == SCHED_EVENT_WARNING && out[1].timer == 1);
  CHECK(out[2].at == T0 + 360);
}

static void test_collect_four_timers_sorted(void) {
  SchedTimer timers[] = {
      {.running = true, .end_at = T0 + 900},
      {.running = true, .end_at = T0 + 100},
      {.running = true, .end_at = T0 + 500},
      {.running = true, .end_at = T0 + 130},
  };
  SchedEvent out[SCHED_MAX_EVENTS];
  CHECK(sched_collect(timers, 4, 0, T0, out) == 4);
  CHECK(out[0].timer == 1);
  CHECK(out[1].timer == 3);
  CHECK(out[2].timer == 2);
  CHECK(out[3].timer == 0);
}

static void test_next_and_due_prefix(void) {
  SchedEvent events[] = {ev(T0 - 50, 0, 0), ev(T0, 1, 0), ev(T0 + 1, 2, 0)};
  CHECK(sched_next(events, 3, T0) == 2);
  CHECK(sched_next(events, 3, T0 + 1) == -1);
  CHECK(sched_next(events, 0, T0) == -1);
}

static void test_wait_ms(void) {
  CHECK(sched_wait_ms(T0, T0 + 25) == 24000);
  CHECK(sched_wait_ms(T0, T0 + 2) == 1000);
  CHECK(sched_wait_ms(T0, T0 + 1) == SCHED_POLL_MS);
  CHECK(sched_wait_ms(T0, T0) == 0);
  CHECK(sched_wait_ms(T0, T0 - 10) == 0);
}

// Real time runs in milliseconds, but the engine only sees time() == whole seconds. The loop arms
// sched_wait_ms() again on every wake until time() reaches the event, as the engine does.
static int64_t simulate_fire_ms(int64_t start_ms, int64_t at, int *wakes) {
  int64_t t = start_ms;
  *wakes = 0;
  for (;;) {
    int64_t now = t / 1000;
    if (now >= at) {
      return t;
    }
    t += sched_wait_ms(now, at);
    (*wakes)++;
  }
}

static void test_wait_fires_within_poll_after_event(void) {
  const int64_t starts[] = {0, 1, 450, 999};
  const int64_t distances[] = {1, 2, 40, 3600};
  int64_t worst_late = 0;
  int worst_wakes = 0;
  for (int i = 0; i < 4; i++) {
    for (int j = 0; j < 4; j++) {
      int64_t start = (int64_t)T0 * 1000 + starts[i];
      int64_t at = T0 + distances[j];
      int wakes;
      int64_t fired = simulate_fire_ms(start, at, &wakes);
      int64_t late = fired - at * 1000;
      CHECK(late >= 0);
      CHECK(late < SCHED_POLL_MS);
      CHECK(wakes <= 12);
      if (late > worst_late) {
        worst_late = late;
      }
      if (wakes > worst_wakes) {
        worst_wakes = wakes;
      }
    }
  }
  printf("  wait: worst lateness %lld ms, worst wakes %d\n", (long long)worst_late, worst_wakes);
}

static void test_stay_open_merge_window_59_60_61(void) {
  SchedEvent e59[] = {ev(T0 + 59, 0, SCHED_EVENT_ALARM)};
  SchedEvent e60[] = {ev(T0 + 60, 0, SCHED_EVENT_ALARM)};
  SchedEvent e61[] = {ev(T0 + 61, 0, SCHED_EVENT_ALARM)};
  CHECK(sched_stay_open(e59, 1, T0, T0));
  CHECK(sched_stay_open(e60, 1, T0, T0));
  CHECK(!sched_stay_open(e61, 1, T0, T0));
  CHECK(sched_stay_open(e61, 1, T0, T0 + 61));
  CHECK(!sched_stay_open(e59, 1, T0 + 59, T0));
}

static void test_schedule_no_events(void) {
  Mock m;
  mock_init(&m);
  SchedOps ops = mock_ops(&m);
  SchedResult r = sched_schedule(NULL, 0, &ops);
  CHECK(r.wakeup_id == SCHED_NO_WAKEUP);
  CHECK(m.calls == 0);
}

static void test_schedule_alarm_10s_early(void) {
  Mock m;
  mock_init(&m);
  SchedOps ops = mock_ops(&m);
  SchedEvent events[] = {ev(T0 + 600, 0, SCHED_EVENT_ALARM)};
  SchedResult r = sched_schedule(events, 1, &ops);
  CHECK(r.wakeup_id == 100);
  CHECK(r.wake_at == T0 + 590);
  CHECK(r.event_at == T0 + 600);
  CHECK(m.calls == 1);
  CHECK(m.call_cookie[0] == 10);
}

static void test_schedule_warning_no_shift(void) {
  Mock m;
  mock_init(&m);
  SchedOps ops = mock_ops(&m);
  SchedEvent events[] = {ev(T0 + 240, 0, SCHED_EVENT_WARNING), ev(T0 + 300, 0, SCHED_EVENT_ALARM)};
  SchedResult r = sched_schedule(events, 2, &ops);
  CHECK(r.wake_at == T0 + 240);
  CHECK(r.event_at == T0 + 240);
  CHECK(m.call_cookie[0] == 0);
}

static void check_alarm_boundary(int64_t offset, int64_t expected_wake, int32_t expected_cookie) {
  Mock m;
  mock_init(&m);
  SchedOps ops = mock_ops(&m);
  SchedEvent events[] = {ev(T0 + offset, 0, SCHED_EVENT_ALARM)};
  SchedResult r = sched_schedule(events, 1, &ops);
  CHECK(r.wakeup_id >= 0);
  CHECK(r.wake_at == T0 + expected_wake);
  CHECK(m.call_cookie[0] == expected_cookie);
  CHECK(m.lead_violations == 0);
}

static void test_schedule_alarm_boundaries_30s(void) {
  check_alarm_boundary(29, 30, -1);
  check_alarm_boundary(30, 30, 0);
  check_alarm_boundary(31, 30, 1);
  check_alarm_boundary(40, 30, 10);
  check_alarm_boundary(41, 31, 10);
}

static void test_schedule_warning_boundaries_30s(void) {
  Mock m;
  mock_init(&m);
  SchedOps ops = mock_ops(&m);
  SchedEvent w29[] = {ev(T0 + 29, 2, SCHED_EVENT_WARNING)};
  SchedResult r = sched_schedule(w29, 1, &ops);
  CHECK(r.wakeup_id == SCHED_NO_WAKEUP);
  CHECK(r.skipped_warning_mask == (1u << 2));
  CHECK(m.calls == 0);

  mock_init(&m);
  SchedEvent w30[] = {ev(T0 + 30, 0, SCHED_EVENT_WARNING)};
  r = sched_schedule(w30, 1, &ops);
  CHECK(r.wake_at == T0 + 30);

  mock_init(&m);
  SchedEvent w31[] = {ev(T0 + 31, 0, SCHED_EVENT_WARNING)};
  r = sched_schedule(w31, 1, &ops);
  CHECK(r.wake_at == T0 + 31);
  CHECK(m.lead_violations == 0);
}

static void test_schedule_skips_due_events(void) {
  Mock m;
  mock_init(&m);
  SchedOps ops = mock_ops(&m);
  SchedEvent events[] = {ev(T0 - 5, 0, 0), ev(T0, 1, 0), ev(T0 + 300, 2, 0)};
  SchedResult r = sched_schedule(events, 3, &ops);
  CHECK(r.event_at == T0 + 300);
  CHECK(m.calls == 1);
}

static void test_schedule_early_slot_and_exact_app_timer(void) {
  Mock m;
  mock_init(&m);
  m.busy[m.busy_count++] = T0 + 620;
  SchedOps ops = mock_ops(&m);
  SchedEvent events[] = {ev(T0 + 600, 0, SCHED_EVENT_ALARM)};
  SchedResult r = sched_schedule(events, 1, &ops);
  CHECK(r.wakeup_id >= 0);
  CHECK(m.calls == 3);
  CHECK(m.call_at[0] == T0 + 590);
  CHECK(m.call_at[1] == T0 + 575);
  CHECK(m.call_at[2] == T0 + 560);
  CHECK(r.wake_at == T0 + 560);
  int32_t cookie = m.call_cookie[2];
  CHECK(cookie == 40);

  int64_t launch = r.wake_at;
  int64_t stay_until = sched_stay_until(launch, cookie);
  CHECK(stay_until == T0 + 600);
  CHECK(sched_stay_open(events, 1, launch, stay_until));
  CHECK(sched_next(events, 1, launch) == 0);
  uint32_t delay = sched_wait_ms(launch, events[0].at);
  CHECK(delay == 39000);
  int wakes;
  int64_t fired = simulate_fire_ms(launch * 1000 + 300, events[0].at, &wakes);
  CHECK(fired >= events[0].at * 1000 && fired < events[0].at * 1000 + SCHED_POLL_MS);
  CHECK(sched_next(events, 1, events[0].at) == -1);
  CHECK(!sched_stay_open(events, 1, events[0].at, stay_until));

  printf("  early slot: event_at=T0+%lld, other app wakeup at T0+%lld\n", (long long)(events[0].at - T0), (long long)(m.busy[0] - T0));
  printf("  tried: T0+%lld (E_RANGE), T0+%lld (E_RANGE), T0+%lld (ok, id %d)\n", (long long)(m.call_at[0] - T0), (long long)(m.call_at[1] - T0), (long long)(m.call_at[2] - T0), (int)r.wakeup_id);
  printf("  launch at T0+%lld, cookie=%d, stay_until=T0+%lld, stay_open=%d\n", (long long)(launch - T0), (int)cookie, (long long)(stay_until - T0), (int)sched_stay_open(events, 1, launch, stay_until));
  printf("  app_timer: first wait %u ms; launched at T0+560.300 it fires at T0+%lld.%03lld after %d wakes\n", (unsigned)delay, (long long)(fired / 1000 - T0), (long long)(fired % 1000), wakes);
}

static void test_schedule_late_slot_when_no_early(void) {
  Mock m;
  mock_init(&m);
  m.busy[m.busy_count++] = T0 + 60;
  SchedOps ops = mock_ops(&m);
  SchedEvent events[] = {ev(T0 + 100, 0, SCHED_EVENT_ALARM)};
  SchedResult r = sched_schedule(events, 1, &ops);
  CHECK(m.calls == 7);
  CHECK(m.call_at[0] == T0 + 90);
  CHECK(m.call_at[4] == T0 + 30);
  CHECK(m.call_at[5] == T0 + 105);
  CHECK(r.wake_at == T0 + 120);
  CHECK(m.call_cookie[6] == -20);
  CHECK(m.lead_violations == 0);
}

static void test_schedule_warning_shifted_earlier(void) {
  Mock m;
  mock_init(&m);
  m.busy[m.busy_count++] = T0 + 300;
  SchedOps ops = mock_ops(&m);
  SchedEvent events[] = {ev(T0 + 300, 0, SCHED_EVENT_WARNING), ev(T0 + 320, 1, SCHED_EVENT_ALARM)};
  SchedResult r = sched_schedule(events, 2, &ops);
  CHECK(m.calls == 5);
  CHECK(r.wake_at == T0 + 240);
  CHECK(r.event_at == T0 + 300);
  CHECK(m.call_cookie[4] == 60);
  CHECK(r.skipped_warning_mask == 0);
}

static void test_schedule_warning_skipped_alarm_kept(void) {
  Mock m;
  mock_init(&m);
  m.busy[m.busy_count++] = T0 + 60;
  SchedOps ops = mock_ops(&m);
  SchedEvent events[] = {ev(T0 + 60, 0, SCHED_EVENT_WARNING), ev(T0 + 80, 1, SCHED_EVENT_ALARM)};
  SchedResult r = sched_schedule(events, 2, &ops);
  CHECK(r.skipped_warning_mask == 1);
  CHECK(r.event_at == T0 + 80);
  CHECK(r.wake_at == T0 + 130);
  CHECK(r.wakeup_id >= 0);
}

static void test_schedule_four_timers_two_in_same_minute(void) {
  Mock m;
  mock_init(&m);
  SchedOps ops = mock_ops(&m);
  SchedTimer timers[] = {
      {.running = true, .end_at = T0 + 900},
      {.running = true, .end_at = T0 + 630},
      {.running = true, .end_at = T0 + 600},
      {.running = true, .end_at = T0 + 1200},
  };
  SchedEvent events[SCHED_MAX_EVENTS];
  int n = sched_collect(timers, 4, 0, T0, events);
  SchedResult r = sched_schedule(events, n, &ops);
  CHECK(m.calls == 1);
  CHECK(r.wake_at == T0 + 590);

  int64_t stay_until = sched_stay_until(r.wake_at, m.call_cookie[0]);
  CHECK(sched_stay_open(events, n, T0 + 590, stay_until));
  CHECK(sched_stay_open(events, n, T0 + 600, stay_until));
  CHECK(sched_next(events, n, T0 + 600) == 1);
  CHECK(sched_wait_ms(T0 + 600, events[1].at) == 29000);
  CHECK(!sched_stay_open(events, n, T0 + 630, stay_until));
}

static void test_schedule_warning_same_time_as_other_alarm(void) {
  Mock m;
  mock_init(&m);
  SchedOps ops = mock_ops(&m);
  SchedTimer timers[] = {
      {.running = true, .end_at = T0 + 300},
      {.running = true, .end_at = T0 + 340},
  };
  SchedEvent events[SCHED_MAX_EVENTS];
  int n = sched_collect(timers, 2, 40, T0, events);
  CHECK(n == 4);
  CHECK(events[0].at == T0 + 260 && events[0].timer == 0 && events[0].kind == SCHED_EVENT_WARNING);
  CHECK(events[1].at == T0 + 300 && events[1].kind == SCHED_EVENT_ALARM);
  CHECK(events[2].at == T0 + 300 && events[2].kind == SCHED_EVENT_WARNING);
  SchedResult r = sched_schedule(events, n, &ops);
  CHECK(r.wake_at == T0 + 260);
  CHECK(m.calls == 1);
  CHECK(sched_stay_open(events, n, T0 + 260, sched_stay_until(T0 + 260, 0)));
}

static void test_schedule_invalid_argument_refreshes_now(void) {
  Mock m;
  mock_init(&m);
  m.script[m.script_len++] = SCHED_E_INVALID_ARGUMENT;
  m.jump_on_invalid = 580;
  SchedOps ops = mock_ops(&m);
  SchedEvent events[] = {ev(T0 + 600, 0, SCHED_EVENT_ALARM)};
  SchedResult r = sched_schedule(events, 1, &ops);
  CHECK(m.calls == 2);
  CHECK(m.call_at[0] == T0 + 590);
  CHECK(r.wakeup_id >= 0);
  CHECK(r.wake_at == T0 + 610);
  CHECK(r.wake_at >= m.now + SCHED_MIN_LEAD_S);
  CHECK(m.lead_violations == 0);
}

static void test_schedule_invalid_argument_twice_gives_up(void) {
  Mock m;
  mock_init(&m);
  m.script[m.script_len++] = SCHED_E_INVALID_ARGUMENT;
  m.script[m.script_len++] = SCHED_E_INVALID_ARGUMENT;
  SchedOps ops = mock_ops(&m);
  SchedEvent events[] = {ev(T0 + 600, 0, SCHED_EVENT_ALARM)};
  SchedResult r = sched_schedule(events, 1, &ops);
  CHECK(r.wakeup_id == SCHED_E_INVALID_ARGUMENT);
  CHECK(r.skipped_alarm_mask == 1);
  CHECK(m.calls == 2);
}

static void test_schedule_alarm_without_slot_falls_through(void) {
  Mock m;
  mock_init(&m);
  for (int i = 0; i < 8; i++) {
    m.busy[m.busy_count++] = T0 + 30 + i * 30;
  }
  SchedOps ops = mock_ops(&m);
  SchedEvent events[] = {ev(T0 + 100, 1, SCHED_EVENT_ALARM), ev(T0 + 900, 2, SCHED_EVENT_ALARM)};
  SchedResult r = sched_schedule(events, 2, &ops);
  CHECK(r.skipped_alarm_mask == (1u << 1));
  CHECK(r.event_at == T0 + 900);
  CHECK(r.wakeup_id >= 0);
}

static void test_schedule_out_of_resources_cancels_once(void) {
  Mock m;
  mock_init(&m);
  m.script[m.script_len++] = SCHED_E_OUT_OF_RESOURCES;
  SchedOps ops = mock_ops(&m);
  SchedEvent events[] = {ev(T0 + 600, 0, SCHED_EVENT_ALARM)};
  SchedResult r = sched_schedule(events, 1, &ops);
  CHECK(m.cancel_calls == 1);
  CHECK(m.calls == 2);
  CHECK(m.call_at[1] == m.call_at[0]);
  CHECK(r.wakeup_id >= 0);
}

static void test_schedule_out_of_resources_twice_fatal(void) {
  Mock m;
  mock_init(&m);
  m.script[m.script_len++] = SCHED_E_OUT_OF_RESOURCES;
  m.script[m.script_len++] = SCHED_E_OUT_OF_RESOURCES;
  SchedOps ops = mock_ops(&m);
  SchedEvent events[] = {ev(T0 + 600, 0, SCHED_EVENT_ALARM), ev(T0 + 900, 1, SCHED_EVENT_ALARM)};
  SchedResult r = sched_schedule(events, 2, &ops);
  CHECK(r.wakeup_id == SCHED_E_OUT_OF_RESOURCES);
  CHECK(m.cancel_calls == 1);
  CHECK(m.calls == 2);
}

static void test_schedule_internal_retry_once(void) {
  Mock m;
  mock_init(&m);
  m.script[m.script_len++] = SCHED_E_INTERNAL;
  SchedOps ops = mock_ops(&m);
  SchedEvent events[] = {ev(T0 + 600, 0, SCHED_EVENT_ALARM)};
  SchedResult r = sched_schedule(events, 1, &ops);
  CHECK(m.calls == 2);
  CHECK(r.wakeup_id >= 0);
}

static void test_schedule_internal_twice_fatal(void) {
  Mock m;
  mock_init(&m);
  m.script[m.script_len++] = SCHED_E_INTERNAL;
  m.script[m.script_len++] = SCHED_E_INTERNAL;
  SchedOps ops = mock_ops(&m);
  SchedEvent events[] = {ev(T0 + 600, 0, SCHED_EVENT_ALARM), ev(T0 + 900, 1, SCHED_EVENT_ALARM)};
  SchedResult r = sched_schedule(events, 2, &ops);
  CHECK(r.wakeup_id == SCHED_E_INTERNAL);
  CHECK(m.calls == 2);
}

static void test_schedule_paused_timer_no_wakeup(void) {
  Mock m;
  mock_init(&m);
  SchedOps ops = mock_ops(&m);
  SchedTimer timers[] = {{.running = false, .end_at = 0}};
  SchedEvent events[SCHED_MAX_EVENTS];
  int n = sched_collect(timers, 1, 60, T0, events);
  SchedResult r = sched_schedule(events, n, &ops);
  CHECK(n == 0);
  CHECK(r.wakeup_id == SCHED_NO_WAKEUP);
  CHECK(m.calls == 0);
}

static void test_reboot_multiple_overdue(void) {
  Mock m;
  mock_init(&m);
  SchedOps ops = mock_ops(&m);
  SchedTimer timers[] = {
      {.running = true, .end_at = T0 - 120},
      {.running = true, .end_at = T0 - 60},
      {.running = false},
      {.running = true, .end_at = T0 + 300},
  };
  SchedEvent events[SCHED_MAX_EVENTS];
  int n = sched_collect(timers, 4, 60, T0, events);
  CHECK(n == 4);
  int due = sched_next(events, n, T0);
  CHECK(due == 2);
  CHECK(events[0].timer == 0 && events[0].kind == SCHED_EVENT_ALARM);
  CHECK(events[1].timer == 1 && events[1].kind == SCHED_EVENT_ALARM);
  SchedResult r = sched_schedule(events, n, &ops);
  CHECK(r.event_at == T0 + 240);
}

static void test_time_change_forward_and_back(void) {
  SchedTimer timers[] = {{.running = true, .end_at = T0 + 300}};
  SchedEvent events[SCHED_MAX_EVENTS];

  int n = sched_collect(timers, 1, 60, T0 + 400, events);
  CHECK(n == 1);
  CHECK(sched_next(events, n, T0 + 400) == -1);

  n = sched_collect(timers, 1, 60, T0 - 600, events);
  CHECK(n == 2);
  CHECK(events[1].at == T0 + 300);
  CHECK(sched_wait_ms(T0 - 600, events[1].at) == 899000);
}

static void test_close_less_than_30s_before_end(void) {
  Mock m;
  mock_init(&m);
  SchedOps ops = mock_ops(&m);
  SchedEvent events[] = {ev(T0 + 20, 0, SCHED_EVENT_ALARM)};
  SchedResult r = sched_schedule(events, 1, &ops);
  CHECK(r.wake_at == T0 + 30);
  CHECK(m.call_cookie[0] == -10);
  CHECK(sched_next(events, 1, r.wake_at) == -1);
  CHECK(m.lead_violations == 0);
}

void run_schedule_tests(void) {
  RUN(test_collect_empty);
  RUN(test_collect_alarm_only_when_lead_off);
  RUN(test_collect_warning_and_alarm_sorted);
  RUN(test_collect_skips_paused_and_warned);
  RUN(test_collect_drops_stale_warning);
  RUN(test_collect_tie_alarm_before_warning);
  RUN(test_collect_four_timers_sorted);
  RUN(test_next_and_due_prefix);
  RUN(test_wait_ms);
  RUN(test_wait_fires_within_poll_after_event);
  RUN(test_stay_open_merge_window_59_60_61);
  RUN(test_schedule_no_events);
  RUN(test_schedule_alarm_10s_early);
  RUN(test_schedule_warning_no_shift);
  RUN(test_schedule_alarm_boundaries_30s);
  RUN(test_schedule_warning_boundaries_30s);
  RUN(test_schedule_skips_due_events);
  RUN(test_schedule_early_slot_and_exact_app_timer);
  RUN(test_schedule_late_slot_when_no_early);
  RUN(test_schedule_warning_shifted_earlier);
  RUN(test_schedule_warning_skipped_alarm_kept);
  RUN(test_schedule_four_timers_two_in_same_minute);
  RUN(test_schedule_warning_same_time_as_other_alarm);
  RUN(test_schedule_invalid_argument_refreshes_now);
  RUN(test_schedule_invalid_argument_twice_gives_up);
  RUN(test_schedule_alarm_without_slot_falls_through);
  RUN(test_schedule_out_of_resources_cancels_once);
  RUN(test_schedule_out_of_resources_twice_fatal);
  RUN(test_schedule_internal_retry_once);
  RUN(test_schedule_internal_twice_fatal);
  RUN(test_schedule_paused_timer_no_wakeup);
  RUN(test_reboot_multiple_overdue);
  RUN(test_time_change_forward_and_back);
  RUN(test_close_less_than_30s_before_end);
}
