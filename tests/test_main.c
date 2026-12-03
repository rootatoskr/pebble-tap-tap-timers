#include "runner.h"

int g_checks = 0;
int g_failures = 0;
const char *g_test = "";

static int s_tests = 0;
static int s_failed_tests = 0;

void run_test(const char *name, void (*fn)(void)) {
  int before = g_failures;
  g_test = name;
  fn();
  s_tests++;
  if (g_failures == before) {
    printf("PASS %s\n", name);
  } else {
    s_failed_tests++;
  }
}

int main(void) {
  run_schedule_tests();
  run_taps_tests();
  run_timer_core_tests();
  run_format_tests();
  run_editor_core_tests();
  run_settings_core_tests();
  run_ring_core_tests();
  run_launch_core_tests();
  run_idle_core_tests();
  printf("\n%d tests, %d checks, %d failed tests, %d failed checks\n", s_tests, g_checks, s_failed_tests, g_failures);
  return g_failures == 0 ? 0 : 1;
}
