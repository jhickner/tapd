// Synthesizes system-wide keyboard shortcuts via CGEvent. Owns the
// keyname->virtual-keycode table and the "cmd+shift+tab" spec parser.
//
// NOTE: posting synthetic events needs the Accessibility grant. On macOS Tahoe
// (26.x) modifier-bearing synthetic *global* shortcuts from unsigned binaries
// may be dropped by WindowServer — prefer shell actions there. Fine on Sonoma.
#ifndef TAPD_KEYSYNTH_H
#define TAPD_KEYSYNTH_H

#include <stdint.h>

typedef struct {
  uint64_t mods;   // CGEventFlags mask
  uint16_t code;   // CGKeyCode
} KeyCombo;

// A '>'-separated sequence of combos sent in order, e.g. a tmux leader pair
// "ctrl+a>l". Each step carries its own flags, so the second step ("l") is
// sent with no ctrl held even though it immediately follows "ctrl+a".
#define MAX_KEY_STEPS 6
typedef struct {
  KeyCombo steps[MAX_KEY_STEPS];
  int      count;
} KeyChord;

// Parses one combo ("cmd+tab", "escape") or a '>'-separated sequence of them
// ("ctrl+a>l"). Returns 0 on success, -1 on an unknown modifier/key, an empty
// spec, or more than MAX_KEY_STEPS steps.
int  keysynth_parse(const char *spec, KeyChord *out);
void keysynth_send(const KeyChord *chord);

#endif
