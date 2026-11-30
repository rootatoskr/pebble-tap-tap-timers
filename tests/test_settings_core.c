#include <string.h>

#include "editor_core.h"
#include "runner.h"
#include "settings_core.h"
#include "timer_core.h"

static SettingsValue num(int32_t n) {
  return (SettingsValue){.kind = SETTINGS_VALUE_NUMBER, .number = n};
}

static SettingsValue text(const char *t) {
  return (SettingsValue){.kind = SETTINGS_VALUE_TEXT, .text = t};
}

static void test_settings_size(void) {
  printf("  sizeof(Settings) = %u bytes (limit 256)\n", (unsigned)sizeof(Settings));
  CHECK(sizeof(Settings) == 28);
  CHECK(sizeof(Settings) <= 256);
}

static void test_settings_defaults(void) {
  Settings s;
  settings_defaults(&s);
  CHECK(s.version == SETTINGS_VERSION);
  CHECK(s.alarm_pattern == ALARM_PATTERN_DOUBLE);
  CHECK(s.warn_pattern == WARN_PATTERN_SINGLE);
  CHECK(s.warn_lead == WARN_LEAD_1MIN);
  CHECK(s.ring_limit == RING_LIMIT_1MIN);
  CHECK(s.quiet_vibe == 0);
  CHECK(s.shake_dismiss == 1);
  const uint16_t presets[] = {1, 3, 5, 10, 15, 25, 30, 60};
  CHECK(memcmp(s.presets_min, presets, sizeof(presets)) == 0);
  CHECK(s.last_custom_s == EDITOR_DEFAULT_S);
}

static void test_settings_apply_valid_number(void) {
  Settings s;
  settings_defaults(&s);
  SettingsValue v = num(ALARM_PATTERN_ESCALATING);
  CHECK(settings_apply(&s, SETTINGS_FIELD_ALARM_PATTERN, &v) == SETTINGS_APPLY_CHANGED);
  CHECK(s.alarm_pattern == ALARM_PATTERN_ESCALATING);
  CHECK(settings_apply(&s, SETTINGS_FIELD_ALARM_PATTERN, &v) == SETTINGS_APPLY_UNCHANGED);
  SettingsValue p = num(45);
  CHECK(settings_apply(&s, SETTINGS_FIELD_PRESET_0 + 7, &p) == SETTINGS_APPLY_CHANGED);
  CHECK(s.presets_min[7] == 45);
  CHECK(s.presets_min[6] == 30);
}

static void test_settings_apply_out_of_range_keeps_current(void) {
  Settings s;
  settings_defaults(&s);
  SettingsValue v = num(ALARM_PATTERN_SHORT);
  settings_apply(&s, SETTINGS_FIELD_ALARM_PATTERN, &v);
  SettingsValue bad = num(4);
  CHECK(settings_apply(&s, SETTINGS_FIELD_ALARM_PATTERN, &bad) == SETTINGS_APPLY_OUT_OF_RANGE);
  CHECK(s.alarm_pattern == ALARM_PATTERN_SHORT);
  SettingsValue p = num(20);
  settings_apply(&s, SETTINGS_FIELD_PRESET_0 + 2, &p);
  SettingsValue zero = num(0);
  CHECK(settings_apply(&s, SETTINGS_FIELD_PRESET_0 + 2, &zero) == SETTINGS_APPLY_OUT_OF_RANGE);
  CHECK(s.presets_min[2] == 20);
  SettingsValue big = num(1440);
  CHECK(settings_apply(&s, SETTINGS_FIELD_PRESET_0 + 2, &big) == SETTINGS_APPLY_OUT_OF_RANGE);
  CHECK(s.presets_min[2] == 20);
  SettingsValue max = num(1439);
  CHECK(settings_apply(&s, SETTINGS_FIELD_PRESET_0 + 2, &max) == SETTINGS_APPLY_CHANGED);
  CHECK(s.presets_min[2] == 1439);
  SettingsValue on = num(1);
  settings_apply(&s, SETTINGS_FIELD_QUIET_VIBE, &on);
  SettingsValue two = num(2);
  CHECK(settings_apply(&s, SETTINGS_FIELD_QUIET_VIBE, &two) == SETTINGS_APPLY_OUT_OF_RANGE);
  CHECK(s.quiet_vibe == 1);
  SettingsValue off = num(0);
  settings_apply(&s, SETTINGS_FIELD_SHAKE_DISMISS, &off);
  SettingsValue neg = num(-1);
  CHECK(settings_apply(&s, SETTINGS_FIELD_SHAKE_DISMISS, &neg) == SETTINGS_APPLY_OUT_OF_RANGE);
  CHECK(s.shake_dismiss == 0);
}

// Off / two shakes / one shake; 0 and 1 mean what the old on/off setting meant.
static void test_settings_shake_dismiss_three_values(void) {
  Settings s;
  settings_defaults(&s);
  CHECK(s.shake_dismiss == SHAKE_DISMISS_TWO);
  SettingsValue one = num(2);
  CHECK(settings_apply(&s, SETTINGS_FIELD_SHAKE_DISMISS, &one) == SETTINGS_APPLY_CHANGED);
  CHECK(s.shake_dismiss == SHAKE_DISMISS_ONE);
  SettingsValue three = num(3);
  CHECK(settings_apply(&s, SETTINGS_FIELD_SHAKE_DISMISS, &three) == SETTINGS_APPLY_OUT_OF_RANGE);
  CHECK(s.shake_dismiss == SHAKE_DISMISS_ONE);
  SettingsValue text_two = text("1");
  CHECK(settings_apply(&s, SETTINGS_FIELD_SHAKE_DISMISS, &text_two) == SETTINGS_APPLY_CHANGED);
  CHECK(s.shake_dismiss == SHAKE_DISMISS_TWO);
  Settings stored;
  settings_defaults(&stored);
  stored.shake_dismiss = SHAKE_DISMISS_ONE;
  Settings r;
  settings_restore(&r, &stored, sizeof(stored));
  CHECK(r.shake_dismiss == SHAKE_DISMISS_ONE);
  stored.shake_dismiss = 3;
  settings_restore(&r, &stored, sizeof(stored));
  CHECK(r.shake_dismiss == SHAKE_DISMISS_TWO);
  stored.shake_dismiss = 0;
  settings_restore(&r, &stored, sizeof(stored));
  CHECK(r.shake_dismiss == SHAKE_DISMISS_OFF);
}

static void test_settings_apply_text(void) {
  Settings s;
  settings_defaults(&s);
  SettingsValue t = text("12");
  CHECK(settings_apply(&s, SETTINGS_FIELD_PRESET_0, &t) == SETTINGS_APPLY_CHANGED);
  CHECK(s.presets_min[0] == 12);
  SettingsValue junk = text("12a");
  CHECK(settings_apply(&s, SETTINGS_FIELD_PRESET_0, &junk) == SETTINGS_APPLY_NOT_A_NUMBER);
  CHECK(s.presets_min[0] == 12);
  SettingsValue lead = text("3");
  settings_apply(&s, SETTINGS_FIELD_WARN_LEAD, &lead);
  CHECK(s.warn_lead == WARN_LEAD_2MIN);
  SettingsValue far = text("9");
  CHECK(settings_apply(&s, SETTINGS_FIELD_WARN_LEAD, &far) == SETTINGS_APPLY_OUT_OF_RANGE);
  CHECK(s.warn_lead == WARN_LEAD_2MIN);
}

static void test_settings_apply_other_type_keeps_current(void) {
  Settings s;
  settings_defaults(&s);
  SettingsValue v = num(RING_LIMIT_15S);
  settings_apply(&s, SETTINGS_FIELD_RING_LIMIT, &v);
  SettingsValue other = {.kind = SETTINGS_VALUE_OTHER};
  CHECK(settings_apply(&s, SETTINGS_FIELD_RING_LIMIT, &other) == SETTINGS_APPLY_WRONG_TYPE);
  CHECK(s.ring_limit == RING_LIMIT_15S);
}

static void test_settings_apply_unknown_field_ignored(void) {
  Settings s;
  settings_defaults(&s);
  Settings before = s;
  SettingsValue v = num(1);
  CHECK(settings_apply(&s, SETTINGS_FIELD_COUNT, &v) == SETTINGS_APPLY_UNKNOWN_FIELD);
  CHECK(settings_apply(&s, (SettingsField)-1, &v) == SETTINGS_APPLY_UNKNOWN_FIELD);
  CHECK(memcmp(&s, &before, sizeof(s)) == 0);
}

static void test_settings_apply_result_names(void) {
  CHECK(strcmp(settings_apply_result_name(SETTINGS_APPLY_OUT_OF_RANGE), "out of range") == 0);
  CHECK(strcmp(settings_apply_result_name(SETTINGS_APPLY_NOT_A_NUMBER), "not a number") == 0);
  CHECK(strcmp(settings_apply_result_name(SETTINGS_APPLY_WRONG_TYPE), "wrong type") == 0);
}

static void test_settings_partial_message_keeps_other_fields(void) {
  Settings s;
  settings_defaults(&s);
  SettingsValue a = num(ALARM_PATTERN_LONG);
  settings_apply(&s, SETTINGS_FIELD_ALARM_PATTERN, &a);
  Settings before = s;
  SettingsValue p = num(7);
  settings_apply(&s, SETTINGS_FIELD_PRESET_0 + 1, &p);
  CHECK(s.presets_min[1] == 7);
  CHECK(s.alarm_pattern == ALARM_PATTERN_LONG);
  before.presets_min[1] = 7;
  CHECK(memcmp(&s, &before, sizeof(s)) == 0);
}

static void test_settings_parse_number(void) {
  int32_t v;
  CHECK(settings_parse_number("0", &v) && v == 0);
  CHECK(settings_parse_number("1439", &v) && v == 1439);
  CHECK(settings_parse_number("-5", &v) && v == -5);
  CHECK(!settings_parse_number("", &v));
  CHECK(!settings_parse_number("-", &v));
  CHECK(!settings_parse_number(" 5", &v));
  CHECK(!settings_parse_number("5.0", &v));
  CHECK(!settings_parse_number("1234567890", &v));
  CHECK(!settings_parse_number(NULL, &v));
}

static void test_settings_restore_roundtrip(void) {
  Settings s;
  settings_defaults(&s);
  s.alarm_pattern = ALARM_PATTERN_ESCALATING;
  s.presets_min[3] = 90;
  s.last_custom_s = 4321;
  uint8_t blob[sizeof(Settings)];
  memcpy(blob, &s, sizeof(s));
  Settings r;
  settings_restore(&r, blob, (int)sizeof(blob));
  CHECK(memcmp(&r, &s, sizeof(s)) == 0);
}

static void test_settings_restore_bad_blob_is_defaults(void) {
  Settings d;
  settings_defaults(&d);
  Settings r;
  settings_restore(&r, NULL, 0);
  CHECK(memcmp(&r, &d, sizeof(d)) == 0);
  Settings s = d;
  s.alarm_pattern = ALARM_PATTERN_LONG;
  settings_restore(&r, &s, (int)sizeof(s) - 1);
  CHECK(r.alarm_pattern == ALARM_PATTERN_DOUBLE);
  s.version = 2;
  settings_restore(&r, &s, (int)sizeof(s));
  CHECK(r.alarm_pattern == ALARM_PATTERN_DOUBLE);
}

static void test_settings_restore_invalid_fields_fall_back(void) {
  Settings s;
  settings_defaults(&s);
  s.alarm_pattern = 9;
  s.warn_lead = WARN_LEAD_OFF;
  s.presets_min[0] = 0;
  s.presets_min[1] = 2000;
  s.presets_min[2] = 7;
  s.last_custom_s = EDITOR_MAX_S + 1;
  Settings r;
  settings_restore(&r, &s, (int)sizeof(s));
  CHECK(r.alarm_pattern == ALARM_PATTERN_DOUBLE);
  CHECK(r.warn_lead == WARN_LEAD_OFF);
  CHECK(r.presets_min[0] == 1);
  CHECK(r.presets_min[1] == 3);
  CHECK(r.presets_min[2] == 7);
  CHECK(r.last_custom_s == EDITOR_DEFAULT_S);
}

static void test_settings_field_value(void) {
  Settings s;
  settings_defaults(&s);
  s.presets_min[7] = 99;
  s.ring_limit = RING_LIMIT_15S;
  CHECK(settings_field_value(&s, SETTINGS_FIELD_ALARM_PATTERN) == ALARM_PATTERN_DOUBLE);
  CHECK(settings_field_value(&s, SETTINGS_FIELD_RING_LIMIT) == RING_LIMIT_15S);
  CHECK(settings_field_value(&s, SETTINGS_FIELD_SHAKE_DISMISS) == 1);
  CHECK(settings_field_value(&s, SETTINGS_FIELD_PRESET_0) == 1);
  CHECK(settings_field_value(&s, SETTINGS_FIELD_PRESET_0 + 7) == 99);
}

static void test_settings_to_seconds(void) {
  Settings s;
  settings_defaults(&s);
  CHECK(settings_warn_lead_s(&s) == 60);
  CHECK(settings_ring_limit_s(&s) == 60);
  s.warn_lead = WARN_LEAD_OFF;
  s.ring_limit = RING_LIMIT_UNTIL_DISMISSED;
  CHECK(settings_warn_lead_s(&s) == 0);
  CHECK(settings_ring_limit_s(&s) == TIMER_RING_UNTIL_DISMISSED);
  s.warn_lead = WARN_LEAD_2MIN;
  s.ring_limit = RING_LIMIT_15S;
  CHECK(settings_warn_lead_s(&s) == 120);
  CHECK(settings_ring_limit_s(&s) == 15);
}

void run_settings_core_tests(void) {
  RUN(test_settings_shake_dismiss_three_values);
  RUN(test_settings_size);
  RUN(test_settings_defaults);
  RUN(test_settings_apply_valid_number);
  RUN(test_settings_apply_out_of_range_keeps_current);
  RUN(test_settings_apply_text);
  RUN(test_settings_apply_other_type_keeps_current);
  RUN(test_settings_apply_unknown_field_ignored);
  RUN(test_settings_apply_result_names);
  RUN(test_settings_partial_message_keeps_other_fields);
  RUN(test_settings_parse_number);
  RUN(test_settings_restore_roundtrip);
  RUN(test_settings_restore_bad_blob_is_defaults);
  RUN(test_settings_restore_invalid_fields_fall_back);
  RUN(test_settings_field_value);
  RUN(test_settings_to_seconds);
}
