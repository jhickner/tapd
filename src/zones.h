// Named rectangular regions of the trackpad in normalized 0..1 space.
// Origin is bottom-left (so "top" == high y); flip Y in zone_lookup if the
// --log calibration shows the pad reports the opposite orientation.
#ifndef TAPD_ZONES_H
#define TAPD_ZONES_H

typedef struct { float x0, y0, x1, y1; } Zone;

// Resolves a name ("top-right", "bottom-left", "center", "any", ...) into a
// rect. Returns 0 on success, -1 if the name is unknown.
int zone_lookup(const char *name, Zone *out);

int zone_contains(const Zone *z, float x, float y);

#endif
