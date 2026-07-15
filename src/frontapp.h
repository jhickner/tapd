// Frontmost-application detection, for gating triggers by focused app.
#ifndef TAPD_FRONTAPP_H
#define TAPD_FRONTAPP_H

#include <stddef.h>

// Writes the frontmost application's name (e.g. "Ghostty") into buf. Returns 1
// on success, 0 if it couldn't be determined.
int frontapp_name(char *buf, size_t n);

#endif
