#include "mt_input.h"
#include "MultitouchSupport.h"

#include <stdlib.h>

#define MAX_TOUCHES 32

// MTRegisterContactFrameCallback takes a bare C function pointer with no user
// context, so the handler + ctx live in file statics. Single device for the MVP.
static MTDeviceRef       g_device;
static TouchFrameHandler g_handler;
static void             *g_ctx;

static int contact_frame_cb(MTDeviceRef dev, Finger *fingers, int n,
                            double timestamp, int frame) {
  (void)dev;
  (void)frame;
  if (!g_handler) return 0;

  Touch touches[MAX_TOUCHES];
  if (n > MAX_TOUCHES) n = MAX_TOUCHES;
  for (int i = 0; i < n; i++) {
    touches[i].id    = fingers[i].identifier;
    touches[i].state = fingers[i].state;
    touches[i].x     = fingers[i].normalized.pos.x;
    touches[i].y     = fingers[i].normalized.pos.y;
    touches[i].size  = fingers[i].size;
  }

  TouchFrame f = { .touches = touches, .count = n, .timestamp = timestamp };
  g_handler(&f, g_ctx);
  return 0;
}

int mt_input_start(TouchFrameHandler handler, void *ctx) {
  g_handler = handler;
  g_ctx     = ctx;

  g_device = MTDeviceCreateDefault();
  if (!g_device) return -1;

  MTRegisterContactFrameCallback(g_device, contact_frame_cb);
  MTDeviceStart(g_device, 0);
  return 0;
}

void mt_input_stop(void) {
  if (!g_device) return;
  MTDeviceStop(g_device);
  g_device  = NULL;
  g_handler = NULL;
  g_ctx     = NULL;
}
