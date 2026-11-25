#pragma once

#include <stdbool.h>
#include <stdint.h>

#define RING_MAX_SEGMENTS 3
#define RING_BACKLIGHT_MAX_MS 60000
#define RING_UNTIL_DISMISSED_CAP_S 1800
#define RING_ESCALATE_STEP_MS 10000

typedef struct {
  uint32_t segments[RING_MAX_SEGMENTS];
  uint8_t count;
  uint32_t period_ms;
} RingStep;

RingStep ring_step(uint8_t alarm_pattern, uint32_t elapsed_ms);
uint32_t ring_step_length_ms(const RingStep *step);
int32_t ring_effective_limit_s(int32_t ring_limit_s);
bool ring_should_vibrate(bool any_ringing, bool quiet_time, bool quiet_vibe);
bool ring_backlight_on(bool vibrating, uint32_t elapsed_ms);
