// Loads the trigger table from a config file and matches recognized gestures
// against it. A trigger pairs a gesture shape (type + finger count + zones)
// with an action (synthesized key combo or shell command).
#ifndef TAPD_CONFIG_H
#define TAPD_CONFIG_H

#include "gesture.h"
#include "keysynth.h"
#include "zones.h"

typedef enum { ACT_KEY, ACT_SHELL } ActionType;

// Swipe direction constraint. DIR_NONE = unspecified (direction not checked).
typedef enum { DIR_NONE, DIR_LEFT, DIR_RIGHT, DIR_UP, DIR_DOWN } SwipeDir;

// One step of a knock: a tap in `zone`, or a swipe from `zone` in direction
// `dir` (`kind` selects which; `dir` is DIR_NONE for taps and for any-direction
// swipes). `zone` is the tap point / swipe start; defaults to "any".
typedef struct { GestureType kind; int fingers; Zone zone; SwipeDir dir; } KnockStep;
#define MAX_KNOCK_STEPS 6

typedef struct {
  GestureType type;    // GEST_TAP / GEST_SWIPE match live events; GEST_KNOCK is
                       // matched by the knock layer, never by a single event
  int   fingers;
  Zone  from;          // tap zone, or swipe start zone (defaults to "any" for swipes)
  int   hasTo;
  Zone  to;            // swipe end zone (when hasTo)
  SwipeDir dir;        // swipe direction (when != DIR_NONE)

  int       nsteps;                    // knock: number of steps (>= 1)
  KnockStep steps[MAX_KNOCK_STEPS];    // knock: the ordered tap sequence

  int  hasApp;                         // gate: only fire when frontmost app matches
  char app[64];                        // app name (case-insensitive), e.g. "Ghostty"

  ActionType action;
  KeyChord   key;              // when action == ACT_KEY (one or more chord steps)
  char       shell[512];       // when action == ACT_SHELL
} Trigger;

#define MAX_TRIGGERS 64

typedef struct {
  Trigger triggers[MAX_TRIGGERS];
  int     count;

  // Optional leader/unlock gesture. When set, knocks are matched ONLY during a
  // short armed window after this tap, so ordinary taps never defer. `unlock`
  // holds the arming tap (fingers + `from` zone) and, if given, a feedback
  // action to run on arm (e.g. play a sound).
  int     hasUnlock;
  int     hasUnlockAction;
  Trigger unlock;
} Config;

// Returns 0 on success, -1 if the file can't be opened. Malformed lines are
// skipped with a warning on stderr.
int config_load(const char *path, Config *cfg);

// First trigger matching the event, or NULL.
const Trigger *config_match(const Config *cfg, const GestureEvent *e);

// True if the trigger's app gate is satisfied (no gate, or the frontmost app
// matches its `app` name case-insensitively). Checks focus at call time.
int app_matches(const Trigger *t);

// True if a swipe of displacement (dx, dy) goes in `dir` (DIR_NONE always true).
// Shared by swipe triggers and swipe knock-steps.
int swipe_dir_matches(float dx, float dy, SwipeDir dir);

#endif
