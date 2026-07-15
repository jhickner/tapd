// Reverse-engineered declarations for the private MultitouchSupport.framework.
// This is the ONLY place that knows the private ABI. If Apple changes the
// struct layout or a symbol bus-errors under direct linking, the fix is
// localized here (or swap this + mt_input.c to dlopen/dlsym).
//
// Layout is the long-lived "Calf Trail" Finger layout used by virtually every
// working open-source consumer. Only the fields up to and including `size` are
// trustworthy across reversers; everything past it (angle/axes/mm/unk2) is
// present only to make the struct the right size — do not rely on those values.
#ifndef TAPD_MULTITOUCHSUPPORT_H
#define TAPD_MULTITOUCHSUPPORT_H

#include <CoreFoundation/CoreFoundation.h>

typedef struct { float x, y; } MTPoint;
typedef struct { MTPoint pos, vel; } MTReadout;

typedef struct {
  int   frame;
  double timestamp;
  int   identifier;   // stable while a finger stays on the pad
  int   state;        // touch phase (enum values vary by reverser; not relied on)
  int   foo3, foo4;
  MTReadout normalized;   // normalized.pos.{x,y} in 0..1, origin bottom-left
  float size;             // contact size / pressure proxy
  int   zero1;
  float angle, majorAxis, minorAxis;
  MTReadout mm;           // physical mm coords (unused)
  int   zero2[2];
  float unk2;
} Finger;

typedef void *MTDeviceRef;
typedef int (*MTContactCallbackFunction)(MTDeviceRef, Finger *, int numFingers,
                                         double timestamp, int frame);

MTDeviceRef MTDeviceCreateDefault(void);
void MTRegisterContactFrameCallback(MTDeviceRef, MTContactCallbackFunction);
void MTDeviceStart(MTDeviceRef, int);
void MTDeviceStop(MTDeviceRef);

#endif
