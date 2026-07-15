#include "config.h"

#include "frontapp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <math.h>

// Copies the whitespace-delimited value following `key` (e.g. "fingers=") into
// `out`. Returns 1 if found. Used for all fields except shell=, which runs to
// end of line and is read separately.
static int get_val(const char *line, const char *key, char *out, size_t n) {
  const char *p = strstr(line, key);
  if (!p) return 0;
  p += strlen(key);
  size_t i = 0;
  while (*p && !isspace((unsigned char)*p) && i < n - 1) out[i++] = *p++;
  out[i] = '\0';
  return 1;
}

static int parse_zone_field(const char *line, const char *key, Zone *z) {
  char name[64];
  if (!get_val(line, key, name, sizeof(name))) return -1;
  return zone_lookup(name, z);
}

static SwipeDir dir_by_name(const char *v) {
  if (!strcmp(v, "left"))  return DIR_LEFT;
  if (!strcmp(v, "right")) return DIR_RIGHT;
  if (!strcmp(v, "up"))    return DIR_UP;
  if (!strcmp(v, "down"))  return DIR_DOWN;
  return DIR_NONE;
}

static SwipeDir parse_dir(const char *line) {
  char v[16];
  if (!get_val(line, "dir=", v, sizeof(v))) return DIR_NONE;
  return dir_by_name(v);
}

int swipe_dir_matches(float dx, float dy, SwipeDir dir) {
  switch (dir) {
    case DIR_RIGHT: return dx > 0 && fabsf(dx) > fabsf(dy);
    case DIR_LEFT:  return dx < 0 && fabsf(dx) > fabsf(dy);
    case DIR_UP:    return dy > 0 && fabsf(dy) > fabsf(dx);   // origin bottom-left: +y up
    case DIR_DOWN:  return dy < 0 && fabsf(dy) > fabsf(dx);
    default:        return 1;   // DIR_NONE
  }
}

// Fills t->action + payload from a shell= or key= token. shell= wins if present
// (its value may contain spaces). Returns 1 if an action was set, 0 if none is
// present, -1 on a malformed key= combo.
static int parse_action(const char *line, Trigger *t) {
  const char *sh = strstr(line, "shell=");
  if (sh) {
    sh += strlen("shell=");
    strncpy(t->shell, sh, sizeof(t->shell) - 1);
    size_t len = strlen(t->shell);
    while (len > 0 && isspace((unsigned char)t->shell[len - 1])) t->shell[--len] = '\0';
    t->action = ACT_SHELL;
    return t->shell[0] ? 1 : -1;
  }
  char buf[128];
  if (get_val(line, "key=", buf, sizeof(buf))) {
    if (keysynth_parse(buf, &t->key) != 0) return -1;
    t->action = ACT_KEY;
    return 1;
  }
  return 0;
}

static int parse_line(const char *line, Trigger *t) {
  // Leading token = gesture type.
  while (isspace((unsigned char)*line)) line++;
  if (*line == '\0' || *line == '#') return -1;

  memset(t, 0, sizeof(*t));
  if (strncmp(line, "tap", 3) == 0)        t->type = GEST_TAP;
  else if (strncmp(line, "swipe", 5) == 0) t->type = GEST_SWIPE;
  else if (strncmp(line, "knock", 5) == 0) t->type = GEST_KNOCK;
  else return -1;

  char buf[256];
  if (t->type == GEST_KNOCK) {
    // steps=<fingers>[@<zone>],<fingers>[@<zone>],...  (>= 2 steps)
    if (!get_val(line, "steps=", buf, sizeof(buf))) return -1;
    // Each step: <fingers>[@<zone>][:<dir>].  A trailing :dir makes it a swipe
    // step (e.g. 1@top-left:down); otherwise it's a tap (e.g. 1, 2@bottom-right).
    char *save;
    for (char *tok = strtok_r(buf, ",", &save);
         tok && t->nsteps < MAX_KNOCK_STEPS;
         tok = strtok_r(NULL, ",", &save)) {
      KnockStep *st = &t->steps[t->nsteps];
      memset(st, 0, sizeof(*st));
      st->kind = GEST_TAP;
      zone_lookup("any", &st->zone);

      char *colon = strchr(tok, ':');
      if (colon) {
        *colon = '\0';
        st->dir = dir_by_name(colon + 1);
        if (st->dir == DIR_NONE) return -1;
        st->kind = GEST_SWIPE;
      }
      char *at = strchr(tok, '@');
      if (at) { *at = '\0'; if (zone_lookup(at + 1, &st->zone) != 0) return -1; }
      st->fingers = atoi(tok);
      if (st->fingers < 1) return -1;
      t->nsteps++;
    }
    // A single-step knock is valid: with an unlock leader it's a gesture that
    // only fires while armed (inert otherwise).
    if (t->nsteps < 1) return -1;
  } else {
    t->fingers = get_val(line, "fingers=", buf, sizeof(buf)) ? atoi(buf) : 1;
    if (t->type == GEST_TAP) {
      if (parse_zone_field(line, "zone=", &t->from) != 0) return -1;
    } else {
      // Swipe: from/to zones and direction are all optional. A missing start zone
      // means "anywhere", so a plain `dir=right` is a short flick anywhere on the
      // pad rather than a corner-to-corner drag.
      if (parse_zone_field(line, "from=", &t->from) != 0) zone_lookup("any", &t->from);
      if (parse_zone_field(line, "to=", &t->to) == 0) t->hasTo = 1;
      t->dir = parse_dir(line);
    }
  }

  // Optional app-focus gate (any trigger type).
  char appbuf[64];
  if (get_val(line, "app=", appbuf, sizeof(appbuf))) {
    strncpy(t->app, appbuf, sizeof(t->app) - 1);
    t->hasApp = 1;
  }

  return parse_action(line, t) == 1 ? 0 : -1;
}

int app_matches(const Trigger *t) {
  if (!t->hasApp) return 1;
  char cur[128];
  if (!frontapp_name(cur, sizeof(cur))) return 0;   // unknown focus -> don't fire
  return strcasecmp(cur, t->app) == 0;
}

static int parse_unlock(const char *line, Config *cfg) {
  Trigger *u = &cfg->unlock;
  memset(u, 0, sizeof(*u));
  char buf[64];
  u->fingers = get_val(line, "fingers=", buf, sizeof(buf)) ? atoi(buf) : 1;
  if (parse_zone_field(line, "zone=", &u->from) != 0) zone_lookup("any", &u->from);
  cfg->hasUnlockAction = (parse_action(line, u) == 1);
  cfg->hasUnlock = 1;
  return 0;
}

// Truncate an inline comment: the first '#' that begins a line or follows
// whitespace starts a comment. A '#' embedded in a token (e.g. a URL fragment)
// is left alone so shell= values can still contain one.
static void strip_comment(char *line) {
  int prev_space = 1;   // start-of-line counts as a boundary
  for (char *p = line; *p; p++) {
    if (*p == '#' && prev_space) { *p = '\0'; return; }
    prev_space = isspace((unsigned char)*p);
  }
}

int config_load(const char *path, Config *cfg) {
  FILE *f = fopen(path, "r");
  if (!f) return -1;

  cfg->count = 0;
  cfg->hasUnlock = 0;
  cfg->hasUnlockAction = 0;
  char line[1024];
  int lineno = 0;
  while (fgets(line, sizeof(line), f)) {
    lineno++;
    strip_comment(line);
    // Skip blank/comment lines quietly.
    const char *p = line;
    while (isspace((unsigned char)*p)) p++;
    if (*p == '\0' || *p == '#') continue;

    if (strncmp(p, "unlock", 6) == 0) {
      parse_unlock(line, cfg);
      continue;
    }

    if (cfg->count >= MAX_TRIGGERS) {
      fprintf(stderr, "config: too many triggers, ignoring line %d\n", lineno);
      break;
    }
    if (parse_line(line, &cfg->triggers[cfg->count]) == 0) {
      cfg->count++;
    } else {
      fprintf(stderr, "config: skipping malformed line %d\n", lineno);
    }
  }
  fclose(f);
  return 0;
}

const Trigger *config_match(const Config *cfg, const GestureEvent *e) {
  for (int i = 0; i < cfg->count; i++) {
    const Trigger *t = &cfg->triggers[i];
    if (t->type != e->type) continue;
    if (t->fingers != e->fingerCount) continue;
    if (!zone_contains(&t->from, e->sx, e->sy)) continue;
    if (t->type == GEST_SWIPE && t->hasTo && !zone_contains(&t->to, e->ex, e->ey)) continue;
    if (t->type == GEST_SWIPE && !swipe_dir_matches(e->ex - e->sx, e->ey - e->sy, t->dir)) continue;
    if (!app_matches(t)) continue;   // focus gate last (it queries the window list)
    return t;
  }
  return NULL;
}
