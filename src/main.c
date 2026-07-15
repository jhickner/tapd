#include "mt_input.h"
#include "gesture.h"
#include "config.h"
#include "action.h"
#include "knock.h"
#include "service.h"
#include "frontapp.h"

#include <CoreFoundation/CoreFoundation.h>
#include <ApplicationServices/ApplicationServices.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <time.h>
#include <sys/stat.h>

#define TAPD_VERSION "0.2.0"
#define RELOAD_POLL 1.0    // seconds between config mtime checks

static Config g_config;
static int    g_verbose;   // -v: log every recognized gesture, not just matches

static char            g_config_path[PATH_MAX];
static struct timespec g_config_mtime;

// --log: dump raw contacts so we can calibrate axis orientation, the size
// threshold, and the state enum against the physical pad.
static void log_frame(const TouchFrame *f, void *ctx) {
  (void)ctx;
  if (f->count == 0) return;
  printf("t=%.3f  n=%d\n", f->timestamp, f->count);
  for (int i = 0; i < f->count; i++) {
    const Touch *t = &f->touches[i];
    printf("  id=%-3d state=%-2d x=%.3f y=%.3f size=%.3f\n",
           t->id, t->state, t->x, t->y, t->size);
  }
  fflush(stdout);
}

static void on_frame(const TouchFrame *f, void *ctx) {
  (void)ctx;
  gesture_feed(f);
}

static void on_gesture(const GestureEvent *e, void *ctx) {
  (void)ctx;
  if (g_verbose) {
    char app[128];
    if (!frontapp_name(app, sizeof(app))) strcpy(app, "?");
    fprintf(stderr, "gesture: %s fingers=%d from=(%.2f,%.2f) to=(%.2f,%.2f) app=%s\n",
            e->type == GEST_TAP ? "tap" : "swipe", e->fingerCount,
            e->sx, e->sy, e->ex, e->ey, app);
    fflush(stderr);
  }
  // Everything routes through the knock layer: it dispatches standalone taps and
  // swipes immediately, and also assembles them into knock sequences.
  knock_feed(e);
}

// Polls the config file's mtime; reloads in place when it changes. Loading into
// a temp first means a half-written file (or the brief unlink during an editor's
// atomic save) is skipped and retried on the next poll rather than clobbering
// the live config. Runs on the main run loop, same thread as gesture handling.
static void reload_if_changed(CFRunLoopTimerRef timer, void *info) {
  (void)timer; (void)info;
  struct stat st;
  if (stat(g_config_path, &st) != 0) return;
  if (st.st_mtimespec.tv_sec  == g_config_mtime.tv_sec &&
      st.st_mtimespec.tv_nsec == g_config_mtime.tv_nsec) return;

  Config tmp;
  if (config_load(g_config_path, &tmp) != 0) return;   // busy/gone; retry next poll
  g_config = tmp;
  g_config_mtime = st.st_mtimespec;
  knock_reset();                                        // drop any in-flight sequence
  fprintf(stderr, "config reloaded: %d trigger(s)\n", g_config.count);
  fflush(stderr);
}

static void handle_sigint(int sig) {
  (void)sig;
  CFRunLoopStop(CFRunLoopGetMain());
}

// ~/.config/tapd/tapd.conf — the default when no path is given, so the
// launchd agent and a bare `tapd` invocation find the same file.
static const char *default_config_path(void) {
  static char path[PATH_MAX];
  const char *h = getenv("HOME");
  if (!h) return "tapd.conf";
  snprintf(path, sizeof path, "%s/.config/tapd/tapd.conf", h);
  return path;
}

// --frontapp: print the frontmost app once a second so you can focus an app and
// read the exact name to use in an `app=` gate.
static int run_frontapp_probe(void) {
  printf("frontmost app (focus a window; Ctrl-C to quit):\n");
  char name[128];
  for (;;) {
    printf("  %s\n", frontapp_name(name, sizeof(name)) ? name : "(unknown)");
    fflush(stdout);
    nanosleep(&(struct timespec){ .tv_sec = 1 }, NULL);
  }
}

int main(int argc, char **argv) {
  int log_mode = 0;
  const char *config_path = NULL;

  for (int i = 1; i < argc; i++) {
    const char *a = argv[i];
    if      (!strcmp(a, "--version"))           { printf("tapd %s\n", TAPD_VERSION); return 0; }
    else if (!strcmp(a, "--frontapp"))          return run_frontapp_probe();
    else if (!strcmp(a, "--log"))               log_mode = 1;
    else if (!strcmp(a, "-v") || !strcmp(a, "--verbose")) g_verbose = 1;
    else if (!strcmp(a, "--install-service"))   return service_install();
    else if (!strcmp(a, "--uninstall-service")) return service_uninstall();
    else if (!strcmp(a, "--start-service"))     return service_start();
    else if (!strcmp(a, "--stop-service"))      return service_stop();
    else if (!strcmp(a, "--restart-service"))   return service_restart();
    else                                        config_path = a;
  }
  if (!config_path) config_path = default_config_path();

  signal(SIGINT, handle_sigint);
  signal(SIGCHLD, SIG_IGN);   // auto-reap spawned shell actions

  TouchFrameHandler handler = log_mode ? log_frame : on_frame;

  if (!log_mode) {
    if (config_load(config_path, &g_config) != 0) {
      fprintf(stderr, "could not open config: %s\n", config_path);
      return 1;
    }
    printf("loaded %d trigger(s) from %s\n", g_config.count, config_path);
    if (!AXIsProcessTrusted())
      fprintf(stderr, "WARNING: not trusted for Accessibility — key= actions "
                      "will silently do nothing. Grant this binary in System "
                      "Settings > Privacy & Security > Accessibility.\n");
    gesture_init(on_gesture, NULL);
    knock_init(&g_config, action_run);   // creates its timer on this run loop

    // Auto-reload: remember the file + its mtime and poll for changes.
    strncpy(g_config_path, config_path, sizeof(g_config_path) - 1);
    struct stat st;
    if (stat(config_path, &st) == 0) g_config_mtime = st.st_mtimespec;
    CFRunLoopTimerRef rt = CFRunLoopTimerCreate(NULL,
        CFAbsoluteTimeGetCurrent() + RELOAD_POLL, RELOAD_POLL, 0, 0,
        reload_if_changed, NULL);
    CFRunLoopAddTimer(CFRunLoopGetCurrent(), rt, kCFRunLoopDefaultMode);
  } else {
    printf("raw log mode — touch the pad; Ctrl-C to quit\n");
  }

  if (mt_input_start(handler, NULL) != 0) {
    fprintf(stderr, "no multitouch device found\n");
    return 1;
  }

  CFRunLoopRun();

  mt_input_stop();
  printf("\nstopped\n");
  return 0;
}
