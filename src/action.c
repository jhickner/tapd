#include "action.h"
#include "keysynth.h"

#include <spawn.h>
#include <stdio.h>

extern char **environ;

void action_run(const Trigger *t) {
  if (t->action == ACT_KEY) {
    fprintf(stderr, "  dispatch: key chord (%d step%s)\n",
            t->key.count, t->key.count == 1 ? "" : "s");
    keysynth_send(&t->key);
    return;
  }
  fprintf(stderr, "  dispatch: shell `%s`\n", t->shell);

  // Shell: run via `/bin/sh -c "<cmd>"`, detached. SIGCHLD is ignored in main,
  // so the child is auto-reaped and we never block the run loop waiting.
  char *const argv[] = { "/bin/sh", "-c", (char *)t->shell, NULL };
  pid_t pid;
  if (posix_spawn(&pid, "/bin/sh", NULL, NULL, argv, environ) != 0)
    fprintf(stderr, "action: failed to spawn: %s\n", t->shell);
}
