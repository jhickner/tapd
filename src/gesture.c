#include "gesture.h"

#include <math.h>
#include <string.h>

// A finger only counts as a real contact once its size crosses this; hovering
// fingers report a near-zero size. Sidesteps having to hardcode the (uncertain)
// Finger.state phase enum. Calibrate against --log output if taps are missed.
#define TOUCH_SIZE_MIN   0.05f

// Tap: brief, barely moved. Swipe: travelled far enough, not too slow.
#define TAP_MAX_DURATION 0.30    // seconds
#define TAP_MAX_DISP     0.06f   // normalized distance the finger may drift
#define SWIPE_MIN_DISP   0.08f   // normalized distance to count as a swipe (a short flick)
#define SWIPE_MAX_DURATION 0.80  // seconds

// Even when every finger clears SWIPE_MIN_DISP, a 2-finger click-and-drag can
// nudge the "held" finger just past the threshold while the dragging finger
// travels much farther. Require the least-moved finger to keep pace with the
// most-moved one; a lopsided drag falls below this and won't read as a swipe.
#define SWIPE_MIN_DISP_RATIO 0.8f

#define COOLDOWN         0.25    // seconds of quiet required after an emit

#define MAX_CONTACTS     16

// One finger's life within the current gesture. Kept until the whole gesture
// ends (not removed on lift) so we can classify from the full group.
typedef struct {
  int   id;
  int   active;                 // still on the pad this frame?
  float startX, startY;
  float endX, endY;             // last seen position
  double startTime;
  float maxDisp;                // furthest drift from start
} Contact;

static GestureHandler g_handler;
static void          *g_ctx;

static Contact g_group[MAX_CONTACTS];
static int     g_groupCount;    // distinct fingers seen this gesture
static int     g_gestureActive; // between first-down and all-up
static int     g_fired;         // a swipe already emitted mid-gesture this round
static double  g_cooldownUntil;

static Contact *find_contact(int id) {
  for (int i = 0; i < g_groupCount; i++)
    if (g_group[i].id == id) return &g_group[i];
  return NULL;
}

// Aggregate the current group into `e` (centroids + finger count) and report the
// max drift and elapsed duration.
static void aggregate(double now, GestureEvent *e, float *maxDispOut,
                      float *minDispOut, double *durationOut) {
  double startTime = g_group[0].startTime;
  float sxSum = 0, sySum = 0, exSum = 0, eySum = 0, maxDisp = 0, minDisp = 1e9f;
  for (int i = 0; i < g_groupCount; i++) {
    Contact *c = &g_group[i];
    if (c->startTime < startTime) startTime = c->startTime;
    sxSum += c->startX; sySum += c->startY;
    exSum += c->endX;   eySum += c->endY;
    if (c->maxDisp > maxDisp) maxDisp = c->maxDisp;
    if (c->maxDisp < minDisp) minDisp = c->maxDisp;   // least-moved finger
  }
  float n = (float)g_groupCount;
  e->fingerCount = g_groupCount;
  e->sx = sxSum / n; e->sy = sySum / n;
  e->ex = exSum / n; e->ey = eySum / n;
  *maxDispOut = maxDisp;
  *minDispOut = minDisp;
  *durationOut = now - startTime;
}

static void emit(GestureEvent *e, double now) {
  // Arm the cooldown *before* dispatching, so a handler may override it — e.g.
  // the knock layer clears it after an unlock so the next tap isn't swallowed.
  g_cooldownUntil = now + COOLDOWN;
  if (g_handler) g_handler(e, g_ctx);
}

// Emit a swipe the moment the group has moved far enough — no need to wait for
// lift. Returns 1 if it fired. Taps can't reach SWIPE_MIN_DISP, so this never
// pre-empts a tap.
static int try_early_swipe(double now) {
  if (g_groupCount == 0) return 0;
  GestureEvent e; float maxDisp, minDisp; double duration;
  aggregate(now, &e, &maxDisp, &minDisp, &duration);
  // Require EVERY finger to have moved — a held finger (press-drag to select)
  // leaves minDisp ~0, so it won't masquerade as a multi-finger swipe. The ratio
  // guard rejects a lopsided drag where the held finger only just crept past
  // SWIPE_MIN_DISP.
  if (minDisp < SWIPE_MIN_DISP || duration > SWIPE_MAX_DURATION) return 0;
  if (maxDisp > 0 && minDisp < maxDisp * SWIPE_MIN_DISP_RATIO) return 0;
  e.type = GEST_SWIPE;
  emit(&e, now);
  return 1;
}

// On lift: resolve a tap (or a swipe that only just crossed the threshold).
static void classify_and_emit(double now) {
  if (g_groupCount == 0) return;
  GestureEvent e; float maxDisp, minDisp; double duration;
  aggregate(now, &e, &maxDisp, &minDisp, &duration);

  if (duration <= TAP_MAX_DURATION && maxDisp <= TAP_MAX_DISP) {
    e.type = GEST_TAP;                    // no finger moved much
  } else if (duration <= SWIPE_MAX_DURATION && minDisp >= SWIPE_MIN_DISP &&
             (maxDisp == 0 || minDisp >= maxDisp * SWIPE_MIN_DISP_RATIO)) {
    e.type = GEST_SWIPE;                  // every finger moved together (not a lopsided drag)
  } else {
    return;  // ambiguous (slow drag, press-drag select, resting fingers) — ignore
  }
  emit(&e, now);
}

void gesture_init(GestureHandler handler, void *ctx) {
  g_handler = handler;
  g_ctx     = ctx;
}

void gesture_clear_cooldown(void) {
  g_cooldownUntil = 0;
}

void gesture_feed(const TouchFrame *frame) {
  double now = frame->timestamp;

  // Mark all tracked contacts absent; touches present this frame revive them.
  for (int i = 0; i < g_groupCount; i++) g_group[i].active = 0;

  int downThisFrame = 0;
  for (int i = 0; i < frame->count; i++) {
    const Touch *t = &frame->touches[i];
    if (t->size < TOUCH_SIZE_MIN) continue;
    downThisFrame++;

    Contact *c = find_contact(t->id);
    if (!c) {
      // New finger. Start a gesture if one isn't already in progress and we're
      // past the post-emit cooldown.
      if (!g_gestureActive) {
        if (now < g_cooldownUntil) continue;
        g_groupCount    = 0;
        g_gestureActive = 1;
        g_fired         = 0;
      }
      if (g_groupCount >= MAX_CONTACTS) continue;
      c = &g_group[g_groupCount++];
      c->id = t->id;
      c->startX = c->endX = t->x;
      c->startY = c->endY = t->y;
      c->startTime = now;
      c->maxDisp = 0;
    }
    c->active = 1;
    c->endX = t->x;
    c->endY = t->y;
    float dx = t->x - c->startX, dy = t->y - c->startY;
    float disp = sqrtf(dx * dx + dy * dy);
    if (disp > c->maxDisp) c->maxDisp = disp;
  }

  // Fire a swipe as soon as it's unambiguous, while fingers are still down.
  if (g_gestureActive && !g_fired && downThisFrame > 0 && try_early_swipe(now))
    g_fired = 1;

  // All fingers lifted -> resolve the gesture (unless a swipe already fired).
  if (g_gestureActive && downThisFrame == 0) {
    if (!g_fired) classify_and_emit(now);
    g_gestureActive = 0;
    g_groupCount    = 0;
    g_fired         = 0;
  }
}
