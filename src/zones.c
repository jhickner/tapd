#include "zones.h"
#include <string.h>

// Inner cutoffs for the edge/corner bands. Kept tight (outer 20%) so corner and
// edge taps must land clearly near the edge and aren't triggered by mid-pad taps.
#define LO 0.20f
#define HI 0.80f

static const struct { const char *name; Zone z; } TABLE[] = {
  { "top-left",     { 0,   HI, LO,  1  } },
  { "top-right",    { HI,  HI, 1,   1  } },
  { "bottom-left",  { 0,   0,  LO,  LO } },
  { "bottom-right", { HI,  0,  1,   LO } },
  { "top",          { 0,   HI, 1,   1  } },
  { "bottom",       { 0,   0,  1,   LO } },
  { "left",         { 0,   0,  LO,  1  } },
  { "right",        { HI,  0,  1,   1  } },
  { "center",       { LO,  LO, HI,  HI } },
  { "any",          { 0,   0,  1,   1  } },
};

int zone_lookup(const char *name, Zone *out) {
  for (size_t i = 0; i < sizeof(TABLE) / sizeof(TABLE[0]); i++) {
    if (strcmp(name, TABLE[i].name) == 0) {
      *out = TABLE[i].z;
      return 0;
    }
  }
  return -1;
}

int zone_contains(const Zone *z, float x, float y) {
  return x >= z->x0 && x <= z->x1 && y >= z->y0 && y <= z->y1;
}
