// Knock layer: turns a sequence of taps into a matched knock, or falls back to a
// single-tap match. It owns all tap handling so it can decide, per tap, whether
// to act immediately or wait for the rest of a sequence.
//
// A tap fires its single-tap action immediately UNLESS it could be the start of a
// defined knock — in that case it waits up to a short gap for the next tap. So
// ordinary taps keep zero latency; only knock-prefix taps are deferred.
#ifndef TAPD_KNOCK_H
#define TAPD_KNOCK_H

#include "config.h"
#include "gesture.h"

// Creates the sequence timer on the current run loop. `fire` runs a matched
// trigger's action (pass action_run).
void knock_init(const Config *cfg, void (*fire)(const Trigger *));

// Feed a recognized gesture (tap OR swipe). Handles single-gesture dispatch and
// knock-sequence matching internally.
void knock_feed(const GestureEvent *e);

// Drop any in-flight sequence and return to the locked/idle state. Call after a
// config reload so stale sequence state can't match against the new triggers.
void knock_reset(void);

#endif
