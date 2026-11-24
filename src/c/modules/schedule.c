#include "schedule.h"

typedef enum {
  STEP_OK,
  STEP_NEXT,
  STEP_RESTART,
  STEP_NO_SLOT,
  STEP_FATAL,
} StepResult;

typedef enum {
  TRY_OK,
  TRY_NO_SLOT,
  TRY_FATAL,
} TryOutcome;

typedef struct {
  const SchedOps *ops;
  int64_t now;
  bool cancel_used;
  bool internal_retry_used;
  bool refresh_used;
  int32_t last_result;
  int64_t wake_at;
} Ctx;

static bool event_before(const SchedEvent *a, const SchedEvent *b) {
  if (a->at != b->at) {
    return a->at < b->at;
  }
  return a->kind < b->kind;
}

static void sort_events(SchedEvent *events, int count) {
  for (int i = 1; i < count; i++) {
    SchedEvent key = events[i];
    int j = i - 1;
    while (j >= 0 && event_before(&key, &events[j])) {
      events[j + 1] = events[j];
      j--;
    }
    events[j + 1] = key;
  }
}

int sched_collect(const SchedTimer *timers, int count, int32_t warn_lead_s, int64_t now, SchedEvent *out) {
  int n = 0;
  for (int i = 0; i < count; i++) {
    const SchedTimer *t = &timers[i];
    if (!t->running) {
      continue;
    }
    out[n++] = (SchedEvent){.at = t->end_at, .timer = (uint8_t)i, .kind = SCHED_EVENT_ALARM};
    if (warn_lead_s > 0 && !t->warned && now < t->end_at) {
      out[n++] = (SchedEvent){.at = t->end_at - warn_lead_s, .timer = (uint8_t)i, .kind = SCHED_EVENT_WARNING};
    }
  }
  sort_events(out, n);
  return n;
}

int sched_next(const SchedEvent *events, int count, int64_t now) {
  for (int i = 0; i < count; i++) {
    if (events[i].at > now) {
      return i;
    }
  }
  return -1;
}

// Only whole seconds from time() are trusted: in the emulator the milliseconds of time_ms() are
// out of phase with its seconds. Without knowing where inside the current second "now" is, a wait
// of (at - now) seconds could end up to 1 s late, so the timer is armed one second early and then
// polls every SCHED_POLL_MS until time() reaches the event.
uint32_t sched_wait_ms(int64_t now, int64_t at) {
  int64_t ahead = at - now;
  if (ahead <= 0) {
    return 0;
  }
  if (ahead == 1) {
    return SCHED_POLL_MS;
  }
  int64_t wait = (ahead - 1) * 1000;
  if (wait > (int64_t)UINT32_MAX) {
    return UINT32_MAX;
  }
  return (uint32_t)wait;
}

int64_t sched_stay_until(int64_t launch_now, int32_t cookie) {
  return launch_now + cookie;
}

bool sched_stay_open(const SchedEvent *events, int count, int64_t now, int64_t stay_until) {
  int64_t horizon = now + SCHED_MERGE_WINDOW_S;
  if (stay_until > horizon) {
    horizon = stay_until;
  }
  for (int i = 0; i < count; i++) {
    if (events[i].at > now && events[i].at <= horizon) {
      return true;
    }
  }
  return false;
}

static int32_t attempt(Ctx *c, int64_t at, int32_t cookie) {
  int32_t r = c->ops->try_schedule(at, cookie, c->ops->ctx);
  if (r == SCHED_E_OUT_OF_RESOURCES && !c->cancel_used) {
    c->cancel_used = true;
    c->ops->cancel_all(c->ops->ctx);
    r = c->ops->try_schedule(at, cookie, c->ops->ctx);
  }
  if (r == SCHED_E_INTERNAL && !c->internal_retry_used) {
    c->internal_retry_used = true;
    r = c->ops->try_schedule(at, cookie, c->ops->ctx);
  }
  c->last_result = r;
  return r;
}

static StepResult step(Ctx *c, const SchedEvent *ev, int64_t at) {
  // The cookie is how many seconds the wakeup precedes its event (negative for a late slot).
  // After an early wakeup the app stays open for that long instead of exiting and rescheduling.
  int32_t r = attempt(c, at, (int32_t)(ev->at - at));
  if (r >= 0) {
    c->wake_at = at;
    return STEP_OK;
  }
  if (r == SCHED_E_RANGE) {
    return STEP_NEXT;
  }
  if (r == SCHED_E_INVALID_ARGUMENT) {
    if (c->refresh_used) {
      return STEP_NO_SLOT;
    }
    c->refresh_used = true;
    c->now = c->ops->now(c->ops->ctx);
    return STEP_RESTART;
  }
  return STEP_FATAL;
}

static TryOutcome try_event(Ctx *c, const SchedEvent *ev) {
  bool is_alarm = ev->kind == SCHED_EVENT_ALARM;
  int64_t target = is_alarm ? ev->at - SCHED_ALARM_EARLY_S : ev->at;
  for (;;) {
    int64_t min_at = c->now + SCHED_MIN_LEAD_S;
    // A warning after its moment is useless and would only delay the alarm's slot, so warnings
    // never take a late slot: they are skipped instead.
    if (!is_alarm && min_at > ev->at) {
      return TRY_NO_SLOT;
    }
    StepResult s = STEP_NEXT;
    int64_t last = INT64_MIN;
    for (int64_t back = 0; back <= SCHED_SLOT_BACK_S && s == STEP_NEXT; back += SCHED_SLOT_STEP_S) {
      int64_t at = target - back;
      if (at < min_at) {
        at = min_at;
      }
      if (at == last) {
        break;
      }
      last = at;
      s = step(c, ev, at);
    }
    if (is_alarm) {
      int64_t base = target > min_at ? target : min_at;
      for (int64_t late = SCHED_SLOT_STEP_S; late <= SCHED_SLOT_LATE_S && s == STEP_NEXT; late += SCHED_SLOT_STEP_S) {
        s = step(c, ev, base + late);
      }
    }
    switch (s) {
      case STEP_OK:
        return TRY_OK;
      case STEP_RESTART:
        continue;
      case STEP_FATAL:
        return TRY_FATAL;
      case STEP_NEXT:
      case STEP_NO_SLOT:
        return TRY_NO_SLOT;
    }
  }
}

SchedResult sched_schedule(const SchedEvent *events, int count, const SchedOps *ops) {
  Ctx c = {.ops = ops, .now = ops->now(ops->ctx), .last_result = SCHED_NO_WAKEUP};
  SchedResult res = {.wakeup_id = SCHED_NO_WAKEUP};
  for (int i = 0; i < count; i++) {
    const SchedEvent *ev = &events[i];
    if (ev->at <= c.now) {
      continue;
    }
    TryOutcome o = try_event(&c, ev);
    if (o == TRY_OK) {
      res.wakeup_id = c.last_result;
      res.wake_at = c.wake_at;
      res.event_at = ev->at;
      return res;
    }
    if (o == TRY_FATAL) {
      res.wakeup_id = c.last_result;
      return res;
    }
    // The caller marks these timers as warned, so a launch for a later event does not fire a stale warning.
    if (ev->kind == SCHED_EVENT_WARNING) {
      res.skipped_warning_mask |= (uint8_t)(1u << ev->timer);
    } else {
      res.skipped_alarm_mask |= (uint8_t)(1u << ev->timer);
    }
  }
  res.wakeup_id = c.last_result;
  return res;
}
