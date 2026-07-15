// launchd service management — mirrors `yabai --start-service` etc. Writes a
// per-user LaunchAgent that runs the installed binary at login and restarts it
// if it dies. Each function is a one-shot command that returns a process exit
// code (0 = success).
#ifndef TAPD_SERVICE_H
#define TAPD_SERVICE_H

int service_install(void);    // write the LaunchAgent plist
int service_uninstall(void);  // stop + remove the plist
int service_start(void);      // load (and launch) the agent
int service_stop(void);       // unload the agent
int service_restart(void);

#endif
