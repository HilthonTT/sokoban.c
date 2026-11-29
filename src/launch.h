#ifndef SOKOBANI_LAUNCH_H
#define SOKOBANI_LAUNCH_H

#include <stdbool.h>

/* Opens folders in the system file manager without blocking the game. The
   opener (xdg-open, open or explorer) can take seconds to start, so it is
   started in the background and its result picked up later. */

typedef enum {
  LAUNCH_IDLE,
  /* Started; on Linux and macOS, waiting for the opener to finish. */
  LAUNCH_RUNNING,
  LAUNCH_OK,
  LAUNCH_FAILED,
} LaunchState;

/* Starts opening path. Returns false if the opener could not be started at
   all, or one is still running. */
bool launch_open_folder(const char *path);

/* The state of the last launch. LAUNCH_OK and LAUNCH_FAILED are reported
   once, then the state goes back to LAUNCH_IDLE. */
LaunchState launch_poll(void);

#endif
