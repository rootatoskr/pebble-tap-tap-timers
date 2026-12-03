#include <string.h>

#include "idle_core.h"
#include "runner.h"
#include "settings_core.h"

static void with_state(Timer *timers, int slot, uint8_t state) {
  memset(timers, 0, sizeof(Timer) * TIMERS_MAX);
  if (slot >= 0) {
    timers[slot].state = state;
    timers[slot].duration_s = 300;
  }
}

static void test_idle_no_timers_all_settings(void) {
  Timer t[TIMERS_MAX];
  with_state(t, -1, TIMER_IDLE);
  CHECK(idle_exit_ms(t, TIMERS_MAX, IDLE_EXIT_2MIN) == 120000);
  CHECK(idle_exit_ms(t, TIMERS_MAX, IDLE_EXIT_OFF) == 0);
  CHECK(idle_exit_ms(t, TIMERS_MAX, IDLE_EXIT_1MIN) == 60000);
  CHECK(idle_exit_ms(t, TIMERS_MAX, IDLE_EXIT_5MIN) == 300000);
}

// Any active timer stops the countdown, whatever the setting.
static void test_idle_active_timer_stops(void) {
  const uint8_t states[] = {TIMER_PAUSED, TIMER_OVERTIME, TIMER_RUNNING, TIMER_RINGING};
  Timer t[TIMERS_MAX];
  for (unsigned i = 0; i < sizeof(states); i++) {
    with_state(t, 3, states[i]);
    for (uint8_t setting = 0; setting < IDLE_EXIT_COUNT; setting++) {
      CHECK(idle_exit_ms(t, TIMERS_MAX, setting) == 0);
    }
  }
}

static void test_idle_after_last_reset(void) {
  Timer t[TIMERS_MAX];
  with_state(t, 1, TIMER_PAUSED);
  CHECK(idle_exit_ms(t, TIMERS_MAX, IDLE_EXIT_2MIN) == 0);
  CHECK(timer_reset(&t[1]));
  CHECK(idle_exit_ms(t, TIMERS_MAX, IDLE_EXIT_2MIN) == 120000);
}

void run_idle_core_tests(void) {
  RUN(test_idle_no_timers_all_settings);
  RUN(test_idle_active_timer_stops);
  RUN(test_idle_after_last_reset);
}
