#include "format.h"

typedef struct {
  char *buf;
  size_t size;
  size_t len;
} Out;

static void put_char(Out *o, char c) {
  if (o->len + 1 < o->size) {
    o->buf[o->len++] = c;
    o->buf[o->len] = '\0';
  }
}

static void put_str(Out *o, const char *s) {
  while (*s) {
    put_char(o, *s++);
  }
}

static void put_uint(Out *o, uint32_t v, int min_digits) {
  char digits[10];
  int n = 0;
  do {
    digits[n++] = (char)('0' + v % 10);
    v /= 10;
  } while (v > 0);
  while (n < min_digits) {
    digits[n++] = '0';
  }
  while (n > 0) {
    put_char(o, digits[--n]);
  }
}

static Out out_begin(char *buf, size_t size) {
  if (size > 0) {
    buf[0] = '\0';
  }
  return (Out){.buf = buf, .size = size};
}

void fmt_duration(char *buf, size_t size, int32_t seconds) {
  Out o = out_begin(buf, size);
  uint32_t s = seconds > 0 ? (uint32_t)seconds : 0;
  uint32_t h = s / 3600;
  uint32_t m = s / 60 % 60;
  if (h > 0) {
    put_uint(&o, h, 1);
    put_char(&o, ':');
    put_uint(&o, m, 2);
  } else {
    put_uint(&o, m, 1);
  }
  put_char(&o, ':');
  put_uint(&o, s % 60, 2);
}

void fmt_clock(char *buf, size_t size, int hour, int minute, bool is_24h) {
  Out o = out_begin(buf, size);
  if (is_24h) {
    put_uint(&o, (uint32_t)hour, 2);
    put_char(&o, ':');
    put_uint(&o, (uint32_t)minute, 2);
    return;
  }
  int h12 = hour % 12 == 0 ? 12 : hour % 12;
  put_uint(&o, (uint32_t)h12, 1);
  put_char(&o, ':');
  put_uint(&o, (uint32_t)minute, 2);
  put_str(&o, hour < 12 ? " AM" : " PM");
}

void fmt_preset(char *buf, size_t size, uint16_t minutes) {
  Out o = out_begin(buf, size);
  put_uint(&o, minutes, 1);
  put_str(&o, " min");
}
