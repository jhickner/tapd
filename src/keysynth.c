#include "keysynth.h"

#include <ApplicationServices/ApplicationServices.h>
#include <string.h>
#include <strings.h>

// US ANSI virtual keycodes — only the keys likely to be bound. Extend as needed.
static const struct { const char *name; uint16_t code; } KEYS[] = {
  { "a", 0 }, { "s", 1 }, { "d", 2 }, { "f", 3 }, { "h", 4 }, { "g", 5 },
  { "z", 6 }, { "x", 7 }, { "c", 8 }, { "v", 9 }, { "b", 11 }, { "q", 12 },
  { "w", 13 }, { "e", 14 }, { "r", 15 }, { "y", 16 }, { "t", 17 },
  { "1", 18 }, { "2", 19 }, { "3", 20 }, { "4", 21 }, { "6", 22 }, { "5", 23 },
  { "7", 26 }, { "8", 28 }, { "9", 25 }, { "0", 29 },
  { "o", 31 }, { "u", 32 }, { "i", 34 }, { "p", 35 }, { "l", 37 },
  { "j", 38 }, { "k", 40 }, { "n", 45 }, { "m", 46 },
  { "return", 36 }, { "tab", 48 }, { "space", 49 }, { "delete", 51 },
  { "escape", 53 }, { "left", 123 }, { "right", 124 }, { "down", 125 },
  { "up", 126 },
  // Punctuation — both the symbol and a word alias (US ANSI layout).
  { "=", 24 }, { "equal", 24 }, { "-", 27 }, { "minus", 27 },
  { "]", 30 }, { "rbracket", 30 }, { "[", 33 }, { "lbracket", 33 },
  { "'", 39 }, { "quote", 39 }, { ";", 41 }, { "semicolon", 41 },
  { "\\", 42 }, { "backslash", 42 }, { ",", 43 }, { "comma", 43 },
  { "/", 44 }, { "slash", 44 }, { ".", 47 }, { "period", 47 },
  { "`", 50 }, { "grave", 50 },
  { "f1", 122 }, { "f2", 120 }, { "f3", 99 }, { "f4", 118 }, { "f5", 96 },
  { "f6", 97 }, { "f7", 98 }, { "f8", 100 }, { "f9", 101 }, { "f10", 109 },
  { "f11", 103 }, { "f12", 111 },
};

static int lookup_key(const char *name, uint16_t *out) {
  for (size_t i = 0; i < sizeof(KEYS) / sizeof(KEYS[0]); i++) {
    if (strcasecmp(name, KEYS[i].name) == 0) { *out = KEYS[i].code; return 0; }
  }
  return -1;
}

static uint64_t lookup_mod(const char *name) {
  if (!strcasecmp(name, "cmd") || !strcasecmp(name, "command")) return kCGEventFlagMaskCommand;
  if (!strcasecmp(name, "shift"))                               return kCGEventFlagMaskShift;
  if (!strcasecmp(name, "alt") || !strcasecmp(name, "option"))  return kCGEventFlagMaskAlternate;
  if (!strcasecmp(name, "ctrl") || !strcasecmp(name, "control"))return kCGEventFlagMaskControl;
  if (!strcasecmp(name, "fn"))                                  return kCGEventFlagMaskSecondaryFn;
  return 0;
}

// Parses a single "cmd+shift+tab"-style combo (one key, zero+ modifiers).
static int parse_combo(const char *spec, KeyCombo *out) {
  char buf[128];
  strncpy(buf, spec, sizeof(buf) - 1);
  buf[sizeof(buf) - 1] = '\0';

  out->mods = 0;
  out->code = 0;
  int haveKey = 0;

  for (char *tok = strtok(buf, "+"); tok; tok = strtok(NULL, "+")) {
    uint64_t m = lookup_mod(tok);
    if (m) { out->mods |= m; continue; }
    // Non-modifier token: it's the key. Only one allowed.
    if (haveKey || lookup_key(tok, &out->code) != 0) return -1;
    haveKey = 1;
  }
  return haveKey ? 0 : -1;
}

int keysynth_parse(const char *spec, KeyChord *out) {
  char buf[256];
  strncpy(buf, spec, sizeof(buf) - 1);
  buf[sizeof(buf) - 1] = '\0';

  out->count = 0;
  // Split on '>' into ordered steps. strtok (used by parse_combo on its own
  // copy) and strtok_r keep independent state, so nesting them is safe.
  char *save;
  for (char *tok = strtok_r(buf, ">", &save); tok; tok = strtok_r(NULL, ">", &save)) {
    if (out->count >= MAX_KEY_STEPS) return -1;
    if (parse_combo(tok, &out->steps[out->count]) != 0) return -1;
    out->count++;
  }
  return out->count > 0 ? 0 : -1;
}

void keysynth_send(const KeyChord *chord) {
  // Each step is a full down/up carrying its own flags. Posting them in order
  // (WindowServer preserves order) reproduces a leader-then-key sequence such
  // as tmux's "ctrl+a l": the "l" event holds no ctrl flag of its own.
  for (int i = 0; i < chord->count; i++) {
    const KeyCombo *c = &chord->steps[i];
    CGEventRef down = CGEventCreateKeyboardEvent(NULL, c->code, true);
    CGEventRef up   = CGEventCreateKeyboardEvent(NULL, c->code, false);
    CGEventSetFlags(down, (CGEventFlags)c->mods);
    CGEventSetFlags(up,   (CGEventFlags)c->mods);
    CGEventPost(kCGHIDEventTap, down);
    CGEventPost(kCGHIDEventTap, up);
    CFRelease(down);
    CFRelease(up);
  }
}
