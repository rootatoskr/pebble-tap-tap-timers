#include "launch_core.h"
#include "runner.h"
#include "schedule.h"

#define T0 1700000000

static const TimerConfig CFG = {.warn_lead_s = 60, .ring_limit_s = 60};

// Starts a 120 s timer at T0 and runs the engine at ``now``, as the launch does before deciding.
static TimerTick launch_at(Timer *timers, int64_t now) {
  timer_start(&timers[0], 120, T0, &CFG);
  return timers_core_tick(timers, TIMERS_MAX, now, &CFG);
}

static void test_launch_ringing_shows_alarm(void) {
  Timer timers[TIMERS_MAX] = {{0}};
  TimerTick tick = launch_at(timers, T0 + 120);
  CHECK(tick.ring_started_mask == 1);
  CHECK(launch_decide(timers, TIMERS_MAX, &CFG, T0 + 120, T0 + 120, tick.warn_mask, tick.ring_started_mask,
                      true) == LAUNCH_SHOW_ALARM);
  CHECK(launch_decide(timers, TIMERS_MAX, &CFG, T0 + 125, T0 + 120, 0, 0, true) == LAUNCH_SHOW_ALARM);
}

static void test_launch_late_alarm_past_limit_still_shows_alarm(void) {
  Timer timers[TIMERS_MAX] = {{0}};
  TimerTick tick = launch_at(timers, T0 + 1000);
  CHECK(timers[0].state == TIMER_OVERTIME);
  CHECK(launch_decide(timers, TIMERS_MAX, &CFG, T0 + 1000, T0 + 1000, tick.warn_mask, tick.ring_started_mask,
                      true) == LAUNCH_SHOW_ALARM);
}

static void test_launch_old_overtime_alone_does_not_hold(void) {
  Timer timers[TIMERS_MAX] = {{0}};
  launch_at(timers, T0 + 1000);
  CHECK(launch_decide(timers, TIMERS_MAX, &CFG, T0 + 1001, T0 + 1000, 0, 0, true) ==
        LAUNCH_RESCHEDULE_AND_EXIT);
}

static void test_launch_warning_only_exits(void) {
  Timer timers[TIMERS_MAX] = {{0}};
  TimerTick tick = launch_at(timers, T0 + 60);
  CHECK(tick.warn_mask == 1);
  CHECK(launch_decide(timers, TIMERS_MAX, &CFG, T0 + 60, T0 + 60, tick.warn_mask, 0, true) ==
        LAUNCH_WARN_AND_EXIT);
  CHECK(launch_decide(timers, TIMERS_MAX, &CFG, T0 + 60, T0 + 60, tick.warn_mask, 0, false) == LAUNCH_EXIT_SILENT);
}

static void test_launch_stay_boundary_40s(void) {
  TimerConfig no_lead = {.warn_lead_s = 0, .ring_limit_s = 60};
  for (int ahead = 39; ahead <= 41; ahead++) {
    Timer timers[TIMERS_MAX] = {{0}};
    timer_start(&timers[0], (uint32_t)ahead, T0, &no_lead);
    LaunchAction a = launch_decide(timers, TIMERS_MAX, &no_lead, T0, T0, 0, 0, true);
    CHECK(a == (ahead <= LAUNCH_STAY_S ? LAUNCH_STAY_OPEN : LAUNCH_RESCHEDULE_AND_EXIT));
  }
}

static void test_launch_warning_with_another_alarm_close_stays(void) {
  Timer timers[TIMERS_MAX] = {{0}};
  timer_start(&timers[1], 90, T0, &CFG);
  TimerTick tick = launch_at(timers, T0 + 60);
  CHECK(tick.warn_mask == 3);
  CHECK(launch_decide(timers, TIMERS_MAX, &CFG, T0 + 60, T0 + 60, tick.warn_mask, 0, true) == LAUNCH_STAY_OPEN);
}

static void test_launch_alarm_wakeup_10s_early_stays(void) {
  Timer timers[TIMERS_MAX] = {{0}};
  launch_at(timers, T0 + 60);
  // The alarm wakeup is set 10 s before the end; the cookie carries those 10 s.
  int64_t launch = T0 + 110;
  int64_t stay_until = sched_stay_until(launch, 10);
  CHECK(launch_decide(timers, TIMERS_MAX, &CFG, launch, stay_until, 0, 0, true) == LAUNCH_STAY_OPEN);
}

static void test_launch_early_slot_beyond_a_minute_stays(void) {
  TimerConfig no_lead = {.warn_lead_s = 0, .ring_limit_s = 60};
  Timer timers[TIMERS_MAX] = {{0}};
  timer_start(&timers[0], 600, T0, &no_lead);
  // E_RANGE pushed the wakeup 150 s before the event (cookie 150).
  int64_t launch = T0 + 450;
  CHECK(launch_decide(timers, TIMERS_MAX, &no_lead, launch, sched_stay_until(launch, 150), 0, 0, true) ==
        LAUNCH_STAY_OPEN);
  CHECK(launch_decide(timers, TIMERS_MAX, &no_lead, launch, sched_stay_until(launch, 0), 0, 0, true) ==
        LAUNCH_RESCHEDULE_AND_EXIT);
}

static void test_launch_nothing_due_reschedules(void) {
  Timer timers[TIMERS_MAX] = {{0}};
  CHECK(launch_decide(timers, TIMERS_MAX, &CFG, T0, T0, 0, 0, true) == LAUNCH_RESCHEDULE_AND_EXIT);
  timer_start(&timers[0], 600, T0, &CFG);
  timer_toggle_pause(&timers[0], T0 + 10, &CFG);
  CHECK(launch_decide(timers, TIMERS_MAX, &CFG, T0 + 20, T0 + 20, 0, 0, true) == LAUNCH_RESCHEDULE_AND_EXIT);
}

static void test_launch_after_dismiss_exits(void) {
  Timer timers[TIMERS_MAX] = {{0}};
  launch_at(timers, T0 + 120);
  int dismissed;
  CHECK(timers_core_dismiss_head(timers, TIMERS_MAX, &dismissed) == 0);
  CHECK(launch_decide(timers, TIMERS_MAX, &CFG, T0 + 125, T0 + 120, 0, 0, true) == LAUNCH_RESCHEDULE_AND_EXIT);
}

static void test_launch_action_names(void) {
  CHECK(launch_action_name(LAUNCH_SHOW_ALARM)[0] == 'a');
  CHECK(launch_action_name(LAUNCH_STAY_OPEN)[0] == 'b');
  CHECK(launch_action_name(LAUNCH_WARN_AND_EXIT)[0] == 'c');
  CHECK(launch_action_name(LAUNCH_EXIT_SILENT)[0] == 'd');
  CHECK(launch_action_name(LAUNCH_RESCHEDULE_AND_EXIT)[0] == 'e');
}

void run_launch_core_tests(void) {
  RUN(test_launch_ringing_shows_alarm);
  RUN(test_launch_late_alarm_past_limit_still_shows_alarm);
  RUN(test_launch_old_overtime_alone_does_not_hold);
  RUN(test_launch_warning_only_exits);
  RUN(test_launch_stay_boundary_40s);
  RUN(test_launch_warning_with_another_alarm_close_stays);
  RUN(test_launch_alarm_wakeup_10s_early_stays);
  RUN(test_launch_early_slot_beyond_a_minute_stays);
  RUN(test_launch_nothing_due_reschedules);
  RUN(test_launch_after_dismiss_exits);
  RUN(test_launch_action_names);
}
