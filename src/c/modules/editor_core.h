#pragma once

#include <stdint.h>

#define EDITOR_DEFAULT_S 300
#define EDITOR_MAX_S (23 * 3600 + 59 * 60 + 59)

typedef enum {
  EDITOR_FIELD_HOURS,
  EDITOR_FIELD_MINUTES,
  EDITOR_FIELD_SECONDS,
  EDITOR_FIELD_COUNT,
} EditorField;

typedef enum {
  EDITOR_STAY,
  EDITOR_START,
  EDITOR_NEEDS_TIME,
  EDITOR_EXIT,
} EditorAction;

typedef struct {
  uint8_t values[EDITOR_FIELD_COUNT];
  uint8_t field;
} Editor;

void editor_init(Editor *e, uint32_t seconds);
void editor_init_from_preset(Editor *e, uint16_t preset_min);
void editor_step(Editor *e, int delta);
uint32_t editor_seconds(const Editor *e);
EditorAction editor_select(Editor *e);
EditorAction editor_back(Editor *e);
