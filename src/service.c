#include "service.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <limits.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <spawn.h>
#include <fcntl.h>
#include <mach-o/dyld.h>

extern char **environ;

#define LABEL "com.jhickner.tapd"

static const char *home(void) {
  const char *h = getenv("HOME");
  return h ? h : "";
}

static void plist_path(char *out, size_t n) {
  snprintf(out, n, "%s/Library/LaunchAgents/%s.plist", home(), LABEL);
}

// Absolute path of the currently-running binary — baked into the plist so the
// agent launches whichever `tapd` you ran --install-service on.
static int exe_path(char *out, size_t n) {
  char raw[PATH_MAX];
  uint32_t rsz = sizeof(raw);
  if (_NSGetExecutablePath(raw, &rsz) != 0) return -1;
  if (!realpath(raw, out)) { strncpy(out, raw, n - 1); out[n - 1] = '\0'; }
  return 0;
}

// Runs a command, waits, returns its exit code. `quiet` sends its stdout+stderr
// to /dev/null — used for best-effort cleanup calls (e.g. booting out a service
// that isn't loaded) whose failure is expected and shouldn't reach the user.
static int run_ex(char *const argv[], int quiet) {
  posix_spawn_file_actions_t fa, *pfa = NULL;
  if (quiet) {
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&fa, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
    pfa = &fa;
  }
  pid_t pid;
  int rc = posix_spawn(&pid, argv[0], pfa, NULL, argv, environ);
  if (pfa) posix_spawn_file_actions_destroy(pfa);
  if (rc != 0) return -1;
  int st;
  waitpid(pid, &st, 0);
  return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

// launchctl domain/service targets for the current GUI login session.
static void gui_domain(char *out, size_t n) { snprintf(out, n, "gui/%u", getuid()); }
static void svc_target(char *out, size_t n) { snprintf(out, n, "gui/%u/%s", getuid(), LABEL); }

int service_install(void) {
  char exe[PATH_MAX];
  if (exe_path(exe, sizeof exe) != 0) {
    fprintf(stderr, "could not resolve executable path\n");
    return 1;
  }

  char plist[PATH_MAX], cfg[PATH_MAX], outlog[PATH_MAX], errlog[PATH_MAX], ladir[PATH_MAX];
  plist_path(plist, sizeof plist);
  snprintf(cfg,    sizeof cfg,    "%s/.config/tapd/tapd.conf", home());
  snprintf(outlog, sizeof outlog, "%s/Library/Logs/tapd.out.log", home());
  snprintf(errlog, sizeof errlog, "%s/Library/Logs/tapd.err.log", home());
  snprintf(ladir,  sizeof ladir,  "%s/Library/LaunchAgents", home());
  mkdir(ladir, 0755);  // ok if it already exists

  FILE *f = fopen(plist, "w");
  if (!f) { perror("open plist"); return 1; }
  fprintf(f,
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
    "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
    "<plist version=\"1.0\">\n<dict>\n"
    "  <key>Label</key><string>%s</string>\n"
    "  <key>ProgramArguments</key>\n  <array>\n"
    "    <string>%s</string>\n"
    "    <string>%s</string>\n"
    "  </array>\n"
    "  <key>RunAtLoad</key><true/>\n"
    "  <key>KeepAlive</key><true/>\n"
    "  <key>ProcessType</key><string>Interactive</string>\n"
    "  <key>StandardOutPath</key><string>%s</string>\n"
    "  <key>StandardErrorPath</key><string>%s</string>\n"
    "</dict>\n</plist>\n",
    LABEL, exe, cfg, outlog, errlog);
  fclose(f);

  printf("wrote %s\n  program: %s\n  config:  %s\n", plist, exe, cfg);
  printf("start it with: %s --start-service\n", exe);
  return 0;
}

int service_start(void) {
  char plist[PATH_MAX], dom[64], tgt[128];
  plist_path(plist, sizeof plist);
  gui_domain(dom, sizeof dom);
  svc_target(tgt, sizeof tgt);

  // Boot out any prior instance (quietly — expected to fail when not loaded) and
  // clear any lingering disabled override, so start is idempotent.
  char *bootout[] = { "/bin/launchctl", "bootout", tgt, NULL };
  run_ex(bootout, 1);
  char *enable[] = { "/bin/launchctl", "enable", tgt, NULL };
  run_ex(enable, 1);

  char *bootstrap[] = { "/bin/launchctl", "bootstrap", dom, plist, NULL };
  int rc = run_ex(bootstrap, 0);
  if (rc == 0) printf("started %s\n", LABEL);
  else fprintf(stderr, "launchctl bootstrap failed (%d) — run --install-service first?\n", rc);
  return rc ? 1 : 0;
}

int service_stop(void) {
  char tgt[128];
  svc_target(tgt, sizeof tgt);
  char *bootout[] = { "/bin/launchctl", "bootout", tgt, NULL };
  int rc = run_ex(bootout, 0);
  if (rc == 0) printf("stopped %s\n", LABEL);
  else fprintf(stderr, "launchctl bootout failed (%d) — not running?\n", rc);
  return rc ? 1 : 0;
}

int service_restart(void) {
  char tgt[128];
  svc_target(tgt, sizeof tgt);
  // kickstart -k restarts the running instance in one step; fall back to a full
  // start if it isn't loaded yet.
  char *kick[] = { "/bin/launchctl", "kickstart", "-k", tgt, NULL };
  if (run_ex(kick, 1) == 0) { printf("restarted %s\n", LABEL); return 0; }
  return service_start();
}

int service_uninstall(void) {
  char tgt[128], plist[PATH_MAX];
  svc_target(tgt, sizeof tgt);
  plist_path(plist, sizeof plist);
  char *bootout[] = { "/bin/launchctl", "bootout", tgt, NULL };
  run_ex(bootout, 1);
  if (unlink(plist) == 0) printf("removed %s\n", plist);
  return 0;
}
