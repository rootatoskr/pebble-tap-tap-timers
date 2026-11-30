#include "editor_core.h"

static const uint8_t s_field_max[EDITOR_FIELD_COUNT] = {23, 59, 59};

void editor_init(Editor *e, uint32_t seconds) {
  if (seconds > EDITOR_MAX_S) {
    seconds = EDITOR_MAX_S;
  }
  e->values[EDITOR_FIELD_HOURS] = (uint8_t)(seconds / 3600);
  e->values[EDITOR_FIELD_MINUTES] = (uint8_t)(seconds / 60 % 60);
  e->values[EDITOR_FIELD_SECONDS] = (uint8_t)(seconds % 60);
  e->field = EDITOR_FIELD_HOURS;
}

void editor_step(Editor *e, int delta) {
  int range = s_field_max[e->field] + 1;
  int v = (e->values[e->field] + delta) % range;
  if (v < 0) {
    v += range;
  }
  e->values[e->field] = (uint8_t)v;
}

uint32_t editor_seconds(const Editor *e) {
  return (uint32_t)e->values[EDITOR_FIELD_HOURS] * 3600 + (uint32_t)e->values[EDITOR_FIELD_MINUTES] * 60 +
         e->values[EDITOR_FIELD_SECONDS];
}

EditorAction editor_select(Editor *e) {
  if (e->field + 1 < EDITOR_FIELD_COUNT) {
    e->field++;
    return EDITOR_STAY;
  }
  // The cursor stays on the last field, so the user can fix the time right away.
  return editor_seconds(e) == 0 ? EDITOR_NEEDS_TIME : EDITOR_START;
}

EditorAction editor_back(Editor *e) {
  if (e->field == EDITOR_FIELD_HOURS) {
    return EDITOR_EXIT;
  }
  e->field--;
  return EDITOR_STAY;
}

// A long Select on a preset opens the editor with that preset's time, e.g. "10 min" -> 0:10:00.
void editor_init_from_preset(Editor *e, uint16_t preset_min) {
  editor_init(e, (uint32_t)preset_min * 60);
}
