#include <string.h>

#include "format.h"
#include "runner.h"

static int dur_eq(int32_t s, const char *expected) {
  char buf[16];
  fmt_duration(buf, sizeof(buf), s);
  return strcmp(buf, expected) == 0;
}

static int clock_eq(int h, int m, bool is_24h, const char *expected) {
  char buf[16];
  fmt_clock(buf, sizeof(buf), h, m, is_24h);
  return strcmp(buf, expected) == 0;
}

static void test_fmt_duration(void) {
  CHECK(dur_eq(0, "0:00"));
  CHECK(dur_eq(-5, "0:00"));
  CHECK(dur_eq(59, "0:59"));
  CHECK(dur_eq(60, "1:00"));
  CHECK(dur_eq(452, "7:32"));
  CHECK(dur_eq(3599, "59:59"));
  CHECK(dur_eq(3600, "1:00:00"));
  CHECK(dur_eq(86399, "23:59:59"));
}

static void test_fmt_clock_24h(void) {
  CHECK(clock_eq(17, 49, true, "17:49"));
  CHECK(clock_eq(9, 5, true, "09:05"));
  CHECK(clock_eq(0, 0, true, "00:00"));
}

static void test_fmt_clock_12h(void) {
  CHECK(clock_eq(17, 49, false, "5:49 PM"));
  CHECK(clock_eq(0, 5, false, "12:05 AM"));
  CHECK(clock_eq(12, 0, false, "12:00 PM"));
  CHECK(clock_eq(11, 59, false, "11:59 AM"));
}

static void test_fmt_preset(void) {
  char buf[16];
  fmt_preset(buf, sizeof(buf), 5);
  CHECK(strcmp(buf, "5 min") == 0);
  fmt_preset(buf, sizeof(buf), 1439);
  CHECK(strcmp(buf, "1439 min") == 0);
}

static void test_fmt_truncates_to_buffer(void) {
  char buf[5];
  fmt_duration(buf, sizeof(buf), 86399);
  CHECK(strcmp(buf, "23:5") == 0);
  char one[1];
  fmt_clock(one, sizeof(one), 17, 49, true);
  CHECK(one[0] == '\0');
}

void run_format_tests(void) {
  RUN(test_fmt_duration);
  RUN(test_fmt_clock_24h);
  RUN(test_fmt_clock_12h);
  RUN(test_fmt_preset);
  RUN(test_fmt_truncates_to_buffer);
}
