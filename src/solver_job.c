#include "solver.h"

#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#endif

struct SolverJob {
  Game game;
  SolverMode mode;
  int max;
  int node_limit;
  int result;
  Direction *moves;
  atomic_bool cancel;
  atomic_bool done;
  bool threaded;
#if defined(_WIN32)
  HANDLE thread;
#else
  pthread_t thread;
#endif
};

static void run(SolverJob *job) {
  job->result = solver_search(&job->game, job->mode, job->moves, job->max,
                              job->node_limit, &job->cancel);
  atomic_store(&job->done, true);
}

#if defined(_WIN32)
static DWORD WINAPI thread_main(LPVOID arg) {
  run(arg);
  return 0;
}

static bool start_thread(SolverJob *job) {
  job->thread = CreateThread(NULL, 0, thread_main, job, 0, NULL);
  return job->thread != NULL;
}

static void join_thread(SolverJob *job) {
  WaitForSingleObject(job->thread, INFINITE);
  CloseHandle(job->thread);
}
#else
static void *thread_main(void *arg) {
  run(arg);
  return NULL;
}

static bool start_thread(SolverJob *job) {
  return pthread_create(&job->thread, NULL, thread_main, job) == 0;
}

static void join_thread(SolverJob *job) {
  pthread_join(job->thread, NULL);
}
#endif

SolverJob *solver_job_start(const Game *game, SolverMode mode, int max,
                            int node_limit) {
  SolverJob *job = calloc(1, sizeof(*job));
  if (job == NULL) {
    return NULL;
  }

  job->moves = malloc((size_t)(max > 0 ? max : 1) * sizeof(Direction));
  if (job->moves == NULL) {
    free(job);
    return NULL;
  }

  job->game = *game;
  job->mode = mode;
  job->max = max;
  job->node_limit = node_limit;
  job->result = -1;
  atomic_init(&job->cancel, false);
  atomic_init(&job->done, false);
  job->threaded = start_thread(job);

  if (!job->threaded) {
    run(job);
  }

  return job;
}

bool solver_job_done(SolverJob *job) {
  return atomic_load(&job->done);
}

static void job_free(SolverJob *job) {
  if (job->threaded) {
    join_thread(job);
  }

  free(job->moves);
  free(job);
}

int solver_job_finish(SolverJob *job, Direction *out) {
  if (job->threaded) {
    join_thread(job);
    job->threaded = false;
  }

  int result = job->result;
  if (result > 0) {
    memcpy(out, job->moves, (size_t)result * sizeof(Direction));
  }

  job_free(job);

  return result;
}

void solver_job_cancel(SolverJob *job) {
  if (job == NULL) {
    return;
  }

  atomic_store(&job->cancel, true);
  job_free(job);
}
