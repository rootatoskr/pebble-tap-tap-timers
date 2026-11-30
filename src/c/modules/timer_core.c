#include <string.h>

#include "ring_core.h"
#include "timer_core.h"

static bool is_ringing_or_overtime(const Timer *t) {
  return t->state == TIMER_RINGING || t->state == TIMER_OVERTIME;
}

static int32_t ring_limit(const TimerConfig *cfg) {
  return ring_effective_limit_s(cfg->ring_limit_s);
}

static void run_for(Timer *t, uint32_t seconds, int64_t now, const TimerConfig *cfg) {
  t->state = TIMER_RUNNING;
  t->end_at = (uint32_t)(now + seconds);
  t->remaining_s = 0;
  // A countdown that already starts inside the warning lead gets no warning.
  if (cfg->warn_lead_s > 0 && seconds <= (uint32_t)cfg->warn_lead_s) {
    t->flags |= TIMER_FLAG_WARNED;
  } else {
    t->flags &= (uint8_t)~TIMER_FLAG_WARNED;
  }
}

bool timer_start(Timer *t, uint32_t duration_s, int64_t now, const TimerConfig *cfg) {
  if (t->state != TIMER_IDLE || duration_s == 0) {
    return false;
  }
  *t = (Timer){.duration_s = duration_s};
  run_for(t, duration_s, now, cfg);
  return true;
}

bool timer_toggle_pause(Timer *t, int64_t now, const TimerConfig *cfg) {
  if (t->state == TIMER_RUNNING) {
    if ((int64_t)t->end_at <= now) {
      return false;
    }
    t->remaining_s = (uint32_t)((int64_t)t->end_at - now);
    t->end_at = 0;
    t->state = TIMER_PAUSED;
    return true;
  }
  if (t->state == TIMER_PAUSED) {
    run_for(t, t->remaining_s, now, cfg);
    return true;
  }
  return false;
}

bool timer_reset(Timer *t) {
  if (t->state != TIMER_RUNNING && t->state != TIMER_PAUSED) {
    return false;
  }
  *t = (Timer){0};
  return true;
}

bool timer_dismiss(Timer *t) {
  if (!is_ringing_or_overtime(t)) {
    return false;
  }
  *t = (Timer){0};
  return true;
}

bool timer_extend(Timer *t, uint32_t seconds, int64_t now, const TimerConfig *cfg) {
  if (!is_ringing_or_overtime(t) || seconds == 0) {
    return false;
  }
  run_for(t, seconds, now, cfg);
  return true;
}

bool timer_restart(Timer *t, int64_t now, const TimerConfig *cfg) {
  if (!is_ringing_or_overtime(t)) {
    return false;
  }
  run_for(t, t->duration_s, now, cfg);
  return true;
}

TimerTick timers_core_tick(Timer *timers, int count, int64_t now, const TimerConfig *cfg) {
  TimerTick tick = {0};
  int32_t limit = ring_limit(cfg);
  for (int i = 0; i < count; i++) {
    Timer *t = &timers[i];
    uint8_t bit = (uint8_t)(1u << i);
    if (t->state == TIMER_RUNNING && now >= (int64_t)t->end_at) {
      t->state = TIMER_RINGING;
      tick.ring_started_mask |= bit;
      tick.changed = true;
    }
    // Checked in the same pass, so a timer restored long after its end goes straight to silent overtime.
    if (t->state == TIMER_RINGING && now >= (int64_t)t->end_at + limit) {
      t->state = TIMER_OVERTIME;
      tick.overtime_mask |= bit;
      tick.changed = true;
    }
  }
  bool ringing = timers_core_vibrating(timers, count);
  for (int i = 0; i < count; i++) {
    Timer *t = &timers[i];
    if (t->state != TIMER_RUNNING || cfg->warn_lead_s <= 0 || (t->flags & TIMER_FLAG_WARNED)) {
      continue;
    }
    if (now >= (int64_t)t->end_at - cfg->warn_lead_s) {
      t->flags |= TIMER_FLAG_WARNED;
      tick.changed = true;
      // While an alarm vibrates a new pattern has no effect, so the warning is consumed silently.
      if (!ringing) {
        tick.warn_mask |= (uint8_t)(1u << i);
      }
    }
  }
  return tick;
}

int64_t timers_core_next_change(const Timer *timers, int count, int64_t now, const TimerConfig *cfg) {
  int64_t next = -1;
  int32_t limit = ring_limit(cfg);
  for (int i = 0; i < count; i++) {
    const Timer *t = &timers[i];
    int64_t candidates[2];
    int n = 0;
    if (t->state == TIMER_RUNNING) {
      candidates[n++] = t->end_at;
      if (cfg->warn_lead_s > 0 && !(t->flags & TIMER_FLAG_WARNED)) {
        candidates[n++] = (int64_t)t->end_at - cfg->warn_lead_s;
      }
    } else if (t->state == TIMER_RINGING) {
      candidates[n++] = (int64_t)t->end_at + limit;
    }
    for (int k = 0; k < n; k++) {
      if (candidates[k] > now && (next < 0 || candidates[k] < next)) {
        next = candidates[k];
      }
    }
  }
  return next;
}

int timers_core_ring_queue(const Timer *timers, int count, uint8_t *out) {
  int n = 0;
  for (int i = 0; i < count; i++) {
    if (!is_ringing_or_overtime(&timers[i])) {
      continue;
    }
    int j = n;
    while (j > 0 && timers[out[j - 1]].end_at > timers[i].end_at) {
      out[j] = out[j - 1];
      j--;
    }
    out[j] = (uint8_t)i;
    n++;
  }
  return n;
}

// Timers with an end time (running, ringing, overtime) come first by end time; paused ones follow
// by remaining time, since they have no end time to compare.
static bool display_before(const Timer *a, int ia, const Timer *b, int ib) {
  bool a_paused = a->state == TIMER_PAUSED;
  bool b_paused = b->state == TIMER_PAUSED;
  if (a_paused != b_paused) {
    return !a_paused;
  }
  uint32_t ka = a_paused ? a->remaining_s : a->end_at;
  uint32_t kb = b_paused ? b->remaining_s : b->end_at;
  if (ka != kb) {
    return ka < kb;
  }
  return ia < ib;
}

int timers_core_display_order(const Timer *timers, int count, uint8_t *out) {
  int n = 0;
  for (int i = 0; i < count; i++) {
    if (timers[i].state == TIMER_IDLE) {
      continue;
    }
    int j = n;
    while (j > 0 && display_before(&timers[i], i, &timers[out[j - 1]], out[j - 1])) {
      out[j] = out[j - 1];
      j--;
    }
    out[j] = (uint8_t)i;
    n++;
  }
  return n;
}

// Dismisses the oldest ringing or overtime timer and returns how many are left in the queue, so
// the alarm screen knows whether to show the next one or to close. ``dismissed`` gets the slot, or -1.
int timers_core_dismiss_head(Timer *timers, int count, int *dismissed) {
  uint8_t queue[TIMERS_MAX];
  int n = timers_core_ring_queue(timers, count, queue);
  *dismissed = -1;
  if (n == 0) {
    return 0;
  }
  timer_dismiss(&timers[queue[0]]);
  *dismissed = queue[0];
  return n - 1;
}

bool timers_core_vibrating(const Timer *timers, int count) {
  for (int i = 0; i < count; i++) {
    if (timers[i].state == TIMER_RINGING) {
      return true;
    }
  }
  return false;
}

int timers_core_free_slot(const Timer *timers, int count) {
  for (int i = 0; i < count; i++) {
    if (timers[i].state == TIMER_IDLE) {
      return i;
    }
  }
  return -1;
}

void timers_core_to_sched(const Timer *timers, int count, SchedTimer *out) {
  for (int i = 0; i < count; i++) {
    out[i] = (SchedTimer){
        .running = timers[i].state == TIMER_RUNNING,
        .warned = (timers[i].flags & TIMER_FLAG_WARNED) != 0,
        .end_at = timers[i].end_at,
    };
  }
}

void timers_core_mark_warned(Timer *timers, int count, uint8_t mask) {
  for (int i = 0; i < count; i++) {
    if (mask & (1u << i)) {
      timers[i].flags |= TIMER_FLAG_WARNED;
    }
  }
}

// After a new warning lead, a running timer already inside it is marked warned silently, the same
// rule as at start; otherwise the next tick would fire a warning right after saving the settings.
// Paused timers need nothing here: resuming recomputes the flag.
bool timers_core_apply_lead(Timer *timers, int count, int64_t now, const TimerConfig *cfg) {
  bool changed = false;
  if (cfg->warn_lead_s <= 0) {
    return false;
  }
  for (int i = 0; i < count; i++) {
    Timer *t = &timers[i];
    if (t->state != TIMER_RUNNING || (t->flags & TIMER_FLAG_WARNED)) {
      continue;
    }
    if ((int64_t)t->end_at - now <= cfg->warn_lead_s) {
      t->flags |= TIMER_FLAG_WARNED;
      changed = true;
    }
  }
  return changed;
}

static bool timer_valid(const Timer *t) {
  switch (t->state) {
    case TIMER_RUNNING:
    case TIMER_RINGING:
    case TIMER_OVERTIME:
      return t->duration_s > 0 && t->end_at > 0;
    case TIMER_PAUSED:
      return t->duration_s > 0 && t->remaining_s > 0;
    default:
      return false;
  }
}

void timers_core_restore(Timer *timers, int count, const void *blob, int len) {
  memset(timers, 0, sizeof(Timer) * (size_t)count);
  // A blob of any other size is from an unknown layout; starting idle is safer than misreading it.
  if (blob == NULL || len != (int)(sizeof(Timer) * (size_t)count)) {
    return;
  }
  memcpy(timers, blob, (size_t)len);
  for (int i = 0; i < count; i++) {
    if (!timer_valid(&timers[i])) {
      timers[i] = (Timer){0};
    }
  }
}

const char *timer_state_name(uint8_t state) {
  switch (state) {
    case TIMER_IDLE:
      return "idle";
    case TIMER_RUNNING:
      return "running";
    case TIMER_PAUSED:
      return "paused";
    case TIMER_RINGING:
      return "ringing";
    case TIMER_OVERTIME:
      return "overtime";
    default:
      return "invalid";
  }
}

// Row of a timer slot in the display order from timers_core_display_order, or -1 if it is not listed.
int timers_core_display_row(const uint8_t *order, int count, int slot) {
  for (int i = 0; i < count; i++) {
    if (order[i] == slot) {
      return i;
    }
  }
  return -1;
}
