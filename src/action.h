// Executes the action bound to a matched trigger: synthesize a key combo or
// spawn a shell command (async, so it never blocks the run loop).
#ifndef TAPD_ACTION_H
#define TAPD_ACTION_H

#include "config.h"

void action_run(const Trigger *t);

#endif
