#include "frontapp.h"

#include <ApplicationServices/ApplicationServices.h>

// The on-screen window list comes back front-to-back; the first window at the
// normal window layer (0) belongs to the frontmost app. Reading the owner *name*
// needs no Screen Recording grant (only window *contents/titles* do).
int frontapp_name(char *buf, size_t n) {
  CFArrayRef wins = CGWindowListCopyWindowInfo(
      kCGWindowListOptionOnScreenOnly | kCGWindowListExcludeDesktopElements,
      kCGNullWindowID);
  if (!wins) return 0;

  int found = 0;
  CFIndex count = CFArrayGetCount(wins);
  for (CFIndex i = 0; i < count; i++) {
    CFDictionaryRef w = CFArrayGetValueAtIndex(wins, i);

    CFNumberRef layerRef = CFDictionaryGetValue(w, kCGWindowLayer);
    int layer = -1;
    if (layerRef) CFNumberGetValue(layerRef, kCFNumberIntType, &layer);
    if (layer != 0) continue;   // skip menubar/dock/overlays

    CFStringRef owner = CFDictionaryGetValue(w, kCGWindowOwnerName);
    if (owner && CFStringGetCString(owner, buf, n, kCFStringEncodingUTF8))
      found = 1;
    break;   // first layer-0 window is the frontmost app
  }

  CFRelease(wins);
  return found;
}
