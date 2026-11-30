#include "editor_core.h"
#include "runner.h"

static void test_editor_init_splits_fields(void) {
  Editor e;
  editor_init(&e, 1 * 3600 + 2 * 60 + 3);
  CHECK(e.values[EDITOR_FIELD_HOURS] == 1);
  CHECK(e.values[EDITOR_FIELD_MINUTES] == 2);
  CHECK(e.values[EDITOR_FIELD_SECONDS] == 3);
  CHECK(e.field == EDITOR_FIELD_HOURS);
  CHECK(editor_seconds(&e) == 3723);
}

// The editor always opens at 0:00:00 (editor_window_push calls editor_init(..., 0)); starting it
// unchanged asks for a time, also when Select is pressed again on the last field.
static void test_editor_opens_at_zero_and_needs_time(void) {
  Editor e;
  editor_init(&e, 0);
  CHECK(e.values[EDITOR_FIELD_HOURS] == 0 && e.values[EDITOR_FIELD_MINUTES] == 0 && e.values[EDITOR_FIELD_SECONDS] == 0);
  CHECK(editor_seconds(&e) == 0);
  CHECK(e.field == EDITOR_FIELD_HOURS);
  CHECK(editor_select(&e) == EDITOR_STAY);
  CHECK(editor_select(&e) == EDITOR_STAY);
  CHECK(editor_select(&e) == EDITOR_NEEDS_TIME);
  CHECK(editor_select(&e) == EDITOR_NEEDS_TIME);
  CHECK(e.field == EDITOR_FIELD_SECONDS);
  editor_step(&e, 1);
  CHECK(editor_select(&e) == EDITOR_START);
  CHECK(editor_seconds(&e) == 1);
}

static void test_editor_init_default_and_clamp(void) {
  Editor e;
  editor_init(&e, EDITOR_DEFAULT_S);
  CHECK(editor_seconds(&e) == 300);
  CHECK(e.values[EDITOR_FIELD_MINUTES] == 5);
  editor_init(&e, EDITOR_MAX_S);
  CHECK(editor_seconds(&e) == 86399);
  editor_init(&e, 100000);
  CHECK(editor_seconds(&e) == EDITOR_MAX_S);
}

static void test_editor_hours_wrap(void) {
  Editor e;
  editor_init(&e, 23 * 3600);
  editor_step(&e, 1);
  CHECK(e.values[EDITOR_FIELD_HOURS] == 0);
  editor_step(&e, -1);
  CHECK(e.values[EDITOR_FIELD_HOURS] == 23);
  editor_step(&e, -1);
  CHECK(e.values[EDITOR_FIELD_HOURS] == 22);
}

static void test_editor_minutes_and_seconds_wrap(void) {
  Editor e;
  editor_init(&e, 59 * 60 + 59);
  editor_select(&e);
  editor_step(&e, 1);
  CHECK(e.values[EDITOR_FIELD_MINUTES] == 0);
  editor_step(&e, -1);
  CHECK(e.values[EDITOR_FIELD_MINUTES] == 59);
  editor_select(&e);
  editor_step(&e, 1);
  CHECK(e.values[EDITOR_FIELD_SECONDS] == 0);
  editor_step(&e, -1);
  CHECK(e.values[EDITOR_FIELD_SECONDS] == 59);
  CHECK(e.values[EDITOR_FIELD_HOURS] == 0);
}

static void test_editor_step_touches_only_active_field(void) {
  Editor e;
  editor_init(&e, 0);
  editor_select(&e);
  for (int i = 0; i < 61; i++) {
    editor_step(&e, 1);
  }
  CHECK(e.values[EDITOR_FIELD_MINUTES] == 1);
  CHECK(e.values[EDITOR_FIELD_HOURS] == 0);
  CHECK(e.values[EDITOR_FIELD_SECONDS] == 0);
}

static void test_editor_select_walks_then_starts(void) {
  Editor e;
  editor_init(&e, 90);
  CHECK(editor_select(&e) == EDITOR_STAY);
  CHECK(e.field == EDITOR_FIELD_MINUTES);
  CHECK(editor_select(&e) == EDITOR_STAY);
  CHECK(e.field == EDITOR_FIELD_SECONDS);
  CHECK(editor_select(&e) == EDITOR_START);
  CHECK(e.field == EDITOR_FIELD_SECONDS);
}

static void test_editor_zero_needs_time(void) {
  Editor e;
  editor_init(&e, 0);
  editor_select(&e);
  editor_select(&e);
  CHECK(editor_select(&e) == EDITOR_NEEDS_TIME);
  CHECK(e.field == EDITOR_FIELD_SECONDS);
  editor_step(&e, 1);
  CHECK(editor_select(&e) == EDITOR_START);
  CHECK(editor_seconds(&e) == 1);
}

static void test_editor_back_walks_then_exits(void) {
  Editor e;
  editor_init(&e, 300);
  CHECK(editor_back(&e) == EDITOR_EXIT);
  editor_select(&e);
  editor_select(&e);
  CHECK(editor_back(&e) == EDITOR_STAY);
  CHECK(e.field == EDITOR_FIELD_MINUTES);
  CHECK(editor_back(&e) == EDITOR_STAY);
  CHECK(e.field == EDITOR_FIELD_HOURS);
  CHECK(editor_back(&e) == EDITOR_EXIT);
  CHECK(editor_seconds(&e) == 300);
}

void run_editor_core_tests(void) {
  RUN(test_editor_init_splits_fields);
  RUN(test_editor_opens_at_zero_and_needs_time);
  RUN(test_editor_init_default_and_clamp);
  RUN(test_editor_hours_wrap);
  RUN(test_editor_minutes_and_seconds_wrap);
  RUN(test_editor_step_touches_only_active_field);
  RUN(test_editor_select_walks_then_starts);
  RUN(test_editor_zero_needs_time);
  RUN(test_editor_back_walks_then_exits);
}
