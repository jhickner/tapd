// Abstract input-source seam. Only the multitouch source is implemented for the
// MVP; a keyboard CGEventTap source can later expose this same shape without the
// recognizer/dispatcher above it needing to change. Both would run on the shared
// CFRunLoop and ultimately feed the gesture/action pipeline.
//
// Deliberately minimal — start returns 0 on success, -1 on failure.
#ifndef TAPD_INPUT_SOURCE_H
#define TAPD_INPUT_SOURCE_H

typedef struct InputSource {
  const char *name;
  int  (*start)(struct InputSource *self);
  void (*stop)(struct InputSource *self);
  void *state;
} InputSource;

#endif
