#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "launch.h"

#include <stdatomic.h>

static atomic_int state = LAUNCH_IDLE;

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <stdio.h>
#include <windows.h>

/* explorer.exe returns at once when started without waiting on it, and its
   exit code means nothing, so a successful start counts as opened. */
bool launch_open_folder(const char *path) {
  char command[1024];
  if (atomic_load(&state) == LAUNCH_RUNNING ||
      (size_t)snprintf(command, sizeof(command), "explorer.exe \"%s\"", path) >=
          sizeof(command)) {
    return false;
  }

  STARTUPINFOA startup = {.cb = sizeof(startup)};
  PROCESS_INFORMATION process;
  if (!CreateProcessA(NULL, command, NULL, NULL, FALSE, 0, NULL, NULL, &startup,
                      &process)) {
    return false;
  }

  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  atomic_store(&state, LAUNCH_OK);

  return true;
}
#else
#include <pthread.h>
#include <spawn.h>
#include <sys/types.h>
#include <sys/wait.h>

extern char **environ;

static pid_t child;

/* Waits for the opener so it does not linger as a zombie, and records
   whether it managed to open the folder. */
static void *wait_child(void *arg) {
  (void)arg;
  int status = 0;
  bool ok = waitpid(child, &status, 0) == child && WIFEXITED(status) &&
            WEXITSTATUS(status) == 0;
  atomic_store(&state, ok ? LAUNCH_OK : LAUNCH_FAILED);

  return NULL;
}

bool launch_open_folder(const char *path) {
#if defined(__APPLE__)
  char opener[] = "open";
#else
  char opener[] = "xdg-open";
#endif
  if (atomic_load(&state) == LAUNCH_RUNNING) {
    return false;
  }

  /* The path goes to the opener as its own argument, never through a
     shell, so no character in it needs quoting. */
  char *argv[] = {opener, (char *)path, NULL};
  if (posix_spawnp(&child, opener, NULL, NULL, argv, environ) != 0) {
    return false;
  }

  atomic_store(&state, LAUNCH_RUNNING);
  pthread_t thread;
  if (pthread_create(&thread, NULL, wait_child, NULL) != 0) {
    /* Cannot watch it: assume it worked rather than block on it. */
    atomic_store(&state, LAUNCH_OK);
    return true;
  }

  pthread_detach(thread);

  return true;
}
#endif

LaunchState launch_poll(void) {
  int current = atomic_load(&state);
  if (current == LAUNCH_OK || current == LAUNCH_FAILED) {
    atomic_compare_exchange_strong(&state, &current, LAUNCH_IDLE);
  }

  return (LaunchState)current;
}
