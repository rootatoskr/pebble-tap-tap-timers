#pragma once

#include <stdio.h>

extern int g_checks;
extern int g_failures;
extern const char *g_test;

#define CHECK(cond) \
  do { \
    g_checks++; \
    if (!(cond)) { \
      g_failures++; \
      printf("FAIL %s:%d %s: %s\n", __FILE__, __LINE__, g_test, #cond); \
    } \
  } while (0)

void run_schedule_tests(void);
void run_taps_tests(void);
void run_timer_core_tests(void);
void run_format_tests(void);
void run_editor_core_tests(void);
void run_settings_core_tests(void);
void run_ring_core_tests(void);
void run_launch_core_tests(void);
void run_idle_core_tests(void);
void run_test(const char *name, void (*fn)(void));

#define RUN(fn) run_test(#fn, fn)
