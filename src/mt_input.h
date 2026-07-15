// Multitouch input source: opens the default trackpad and delivers per-frame
// snapshots of every contact, normalized to a device-independent shape so the
// rest of the app never sees the private framework's Finger struct.
#ifndef TAPD_MT_INPUT_H
#define TAPD_MT_INPUT_H

typedef struct {
  int   id;       // stable contact identifier while the finger is down
  int   state;    // raw touch phase (exposed for the --log calibration path)
  float x, y;     // normalized 0..1, origin bottom-left
  float size;     // contact size / pressure proxy
} Touch;

typedef struct {
  const Touch *touches;
  int    count;
  double timestamp;   // seconds; monotonic-ish, use for gesture timing
} TouchFrame;

typedef void (*TouchFrameHandler)(const TouchFrame *frame, void *ctx);

// Opens the default device and begins delivering frames to `handler` on the
// current run loop. Returns 0 on success, -1 if no device could be opened.
int  mt_input_start(TouchFrameHandler handler, void *ctx);
void mt_input_stop(void);

#endif
