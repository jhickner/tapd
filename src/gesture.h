// Turns the stream of TouchFrames into discrete recognized gestures.
//
// A "gesture" spans from the first finger touching down to the moment the last
// finger lifts. Every distinct finger that participated during that span is
// collected; on release the group is classified as a tap or a swipe and, if it
// looks like a real gesture, emitted once (with a debounce cooldown so a
// lingering hand can't retrigger it).
#ifndef TAPD_GESTURE_H
#define TAPD_GESTURE_H

#include "mt_input.h"

// GEST_KNOCK is never emitted by the recognizer — it only tags knock triggers
// in the config, matched by the knock layer from a sequence of taps.
typedef enum { GEST_TAP, GEST_SWIPE, GEST_KNOCK } GestureType;

typedef struct {
  GestureType type;
  int   fingerCount;
  float sx, sy;   // start centroid (normalized) — the "from" point / tap point
  float ex, ey;   // end centroid   (normalized) — the "to" point for swipes
} GestureEvent;

typedef void (*GestureHandler)(const GestureEvent *e, void *ctx);

void gesture_init(GestureHandler handler, void *ctx);
void gesture_feed(const TouchFrame *frame);   // matches TouchFrameHandler shape via wrapper

// Cancel the post-emit cooldown so the very next contact starts a gesture
// immediately. The knock layer calls this after an unlock/armed tap so a
// deliberate follow-up isn't debounced away.
void gesture_clear_cooldown(void);

#endif
