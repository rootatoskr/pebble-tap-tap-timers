#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void fmt_duration(char *buf, size_t size, int32_t seconds);
void fmt_clock(char *buf, size_t size, int hour, int minute, bool is_24h);
void fmt_preset(char *buf, size_t size, uint16_t minutes);
