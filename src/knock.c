#include "knock.h"
#include "zones.h"

#include <CoreFoundation/CoreFoundation.h>

// Max seconds between consecutive steps of a knock — kept short so a knock is a
// quick burst, not slow separate taps. Measured tap-completion to tap-completion.
// (The recognizer cooldown is cleared between steps, so it doesn't limit this.)
#define STEP_GAP 0.15

// How long the daemon waits for the FIRST knock step after the unlock gesture.
#define ARM_WINDOW 0.5

// Far-future date used to "disarm" the persistent timer without destroying it.
#define NEVER (CFAbsoluteTimeGetCurrent() + 1e9)

// A recognized gesture as a sequence element: enough to re-match it as a knock
// step and to re-dispatch it as a standalone gesture.
typedef struct { GestureType type; int fingers; float sx, sy, ex, ey; } SeqGesture;

typedef enum { LOCKED, ARMED } Mode;

static const Config *g_cfg;
static void (*g_fire)(const Trigger *);

static SeqGesture g_seq[MAX_KNOCK_STEPS];
static int        g_nseq;
static Mode       g_mode;              // only meaningful when an unlock is configured
static CFRunLoopTimerRef g_timer;

static int step_matches(const KnockStep *s, const SeqGesture *g) {
  if (s->kind != g->type) return 0;
  if (s->fingers != g->fingers) return 0;
  if (!zone_contains(&s->zone, g->sx, g->sy)) return 0;   // tap point / swipe start
  if (s->kind == GEST_SWIPE &&
      !swipe_dir_matches(g->ex - g->sx, g->ey - g->sy, s->dir)) return 0;
  return 1;
}

// A knock whose steps exactly equal the current sequence.
static const Trigger *exact_match(void) {
  for (int i = 0; i < g_cfg->count; i++) {
    const Trigger *t = &g_cfg->triggers[i];
    if (t->type != GEST_KNOCK || t->nsteps != g_nseq) continue;
    int ok = 1;
    for (int s = 0; s < g_nseq; s++)
      if (!step_matches(&t->steps[s], &g_seq[s])) { ok = 0; break; }
    if (ok && app_matches(t)) return t;
  }
  return NULL;
}

// True if the current sequence is a prefix of some strictly longer knock — i.e.
// another step could still extend it into (or toward) a match.
static int has_longer_prefix(void) {
  for (int i = 0; i < g_cfg->count; i++) {
    const Trigger *t = &g_cfg->triggers[i];
    if (t->type != GEST_KNOCK || t->nsteps <= g_nseq) continue;
    if (!app_matches(t)) continue;   // a knock that can't fire here shouldn't defer
    int ok = 1;
    for (int s = 0; s < g_nseq; s++)
      if (!step_matches(&t->steps[s], &g_seq[s])) { ok = 0; break; }
    if (ok) return 1;
  }
  return 0;
}

static void arm_timer(double secs) { CFRunLoopTimerSetNextFireDate(g_timer, CFAbsoluteTimeGetCurrent() + secs); }
static void disarm_timer(void)      { CFRunLoopTimerSetNextFireDate(g_timer, NEVER); }

static int unlock_matches(const SeqGesture *g) {
  return g->type == GEST_TAP &&
         g_cfg->unlock.fingers == g->fingers &&
         zone_contains(&g_cfg->unlock.from, g->sx, g->sy);
}

static void fire_single(const SeqGesture *g) {
  GestureEvent e = { .type = g->type, .fingerCount = g->fingers,
                     .sx = g->sx, .sy = g->sy, .ex = g->ex, .ey = g->ey };
  const Trigger *tr = config_match(g_cfg, &e);
  if (tr) g_fire(tr);
}

// Window elapsed with the sequence incomplete: take the best interpretation of
// what we have, then reset.
static void timer_cb(CFRunLoopTimerRef timer, void *info) {
  (void)timer; (void)info;
  disarm_timer();
  const Trigger *tr = exact_match();
  if (tr) g_fire(tr);
  else if (!g_cfg->hasUnlock && g_nseq == 1) fire_single(&g_seq[0]);
  // unlock mode: a lone armed gesture that matched nothing is just cancelled
  g_nseq = 0;
  g_mode = LOCKED;
}

void knock_init(const Config *cfg, void (*fire)(const Trigger *)) {
  g_cfg  = cfg;
  g_fire = fire;
  g_timer = CFRunLoopTimerCreate(NULL, NEVER, 0, 0, 0, timer_cb, NULL);
  CFRunLoopAddTimer(CFRunLoopGetCurrent(), g_timer, kCFRunLoopDefaultMode);
}

// Unlock mode: gestures fire instantly while LOCKED; the unlock tap switches to
// ARMED, where gestures feed the knock matcher until one matches or the window
// lapses.
static void feed_unlock_mode(const GestureEvent *e) {
  SeqGesture g = { e->type, e->fingerCount, e->sx, e->sy, e->ex, e->ey };

  if (g_mode == LOCKED) {
    if (unlock_matches(&g)) {
      g_mode = ARMED;
      g_nseq = 0;
      arm_timer(ARM_WINDOW);
      gesture_clear_cooldown();   // let the first knock step land immediately
      if (g_cfg->hasUnlockAction) g_fire(&g_cfg->unlock);   // e.g. play a sound
    } else {
      fire_single(&g);   // instant, no deferral
    }
    return;
  }

  // ARMED: build the knock sequence.
  if (g_nseq >= MAX_KNOCK_STEPS) { g_mode = LOCKED; g_nseq = 0; disarm_timer(); return; }
  g_seq[g_nseq++] = g;

  const Trigger *full = exact_match();
  if (full && !has_longer_prefix()) {
    g_fire(full);
    g_mode = LOCKED; g_nseq = 0; disarm_timer();
    return;
  }
  if (has_longer_prefix()) { arm_timer(STEP_GAP); gesture_clear_cooldown(); return; }
  // Nothing matches — cancel back to locked.
  g_mode = LOCKED; g_nseq = 0; disarm_timer();
}

// Prefix-deferral mode (no unlock configured): a gesture fires immediately unless
// it could begin a knock, in which case it waits for the rest.
static void feed_prefix_mode(const GestureEvent *e) {
  if (g_nseq >= MAX_KNOCK_STEPS) g_nseq = 0;   // safety; shouldn't happen
  g_seq[g_nseq++] = (SeqGesture){ e->type, e->fingerCount, e->sx, e->sy, e->ex, e->ey };

  const Trigger *full = exact_match();
  if (full && !has_longer_prefix()) {   // complete, nothing longer to wait for
    g_fire(full);
    g_nseq = 0;
    disarm_timer();
    return;
  }
  if (has_longer_prefix()) {            // could still grow — wait, and let it flow
    arm_timer(STEP_GAP);
    gesture_clear_cooldown();
    return;
  }
  // Not part of any knock. A lone gesture acts now; a broken sequence restarts
  // from this gesture (which itself might begin a knock).
  if (g_nseq == 1) {
    fire_single(&g_seq[0]);
    g_nseq = 0;
    disarm_timer();
    return;
  }
  SeqGesture last = g_seq[g_nseq - 1];
  g_nseq = 0;
  g_seq[g_nseq++] = last;
  if (has_longer_prefix()) {
    arm_timer(STEP_GAP);
    gesture_clear_cooldown();
  } else {
    fire_single(&g_seq[0]);
    g_nseq = 0;
    disarm_timer();
  }
}

void knock_feed(const GestureEvent *e) {
  if (g_cfg->hasUnlock) feed_unlock_mode(e);
  else                  feed_prefix_mode(e);
}

void knock_reset(void) {
  g_nseq = 0;
  g_mode = LOCKED;
  disarm_timer();
}
