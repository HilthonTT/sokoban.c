#include "solver.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

/* A browser build without thread support runs searches in slices on the
   main thread instead. */
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
#define SOLVER_JOB_THREADS 0
#include <emscripten.h>
#else
#define SOLVER_JOB_THREADS 1
#endif

#if !SOLVER_JOB_THREADS
#elif defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#endif

enum {
  /* Positions expanded between checks of the clock in a slice. */
  SLICE_STEPS = 64,
};

/* How long each call to solver_job_done may search without a thread, so
   a few searches at once still leave room for a smooth frame. */
static const double SLICE_SECONDS = 0.005;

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
  /* The search being run in slices when there is no thread. */
  SolverRun *run;
#if !SOLVER_JOB_THREADS
#elif defined(_WIN32)
  HANDLE thread;
#else
  pthread_t thread;
#endif
};

#if SOLVER_JOB_THREADS
static void run(SolverJob *job) {
  job->result = solver_search(&job->game, job->mode, job->moves, job->max,
                              job->node_limit, &job->cancel);
  atomic_store(&job->done, true);
}
#endif

#if !SOLVER_JOB_THREADS
static bool start_thread(SolverJob *job) {
  (void)job;
  return false;
}

static void join_thread(SolverJob *job) {
  (void)job;
}
#elif defined(_WIN32)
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

static double now_seconds(void) {
#if defined(__EMSCRIPTEN__)
  return emscripten_get_now() / 1000.0;
#else
  return (double)clock() / CLOCKS_PER_SEC;
#endif
}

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
    job->run = solver_run_start(&job->game, mode, node_limit, NULL);
    if (job->run == NULL) {
      free(job->moves);
      free(job);
      return NULL;
    }
  }

  return job;
}

/* Without a thread, runs the search until it ends or the slice is used. */
static void run_slice(SolverJob *job) {
  double end = now_seconds() + SLICE_SECONDS;

  while (!solver_run_step(job->run, SLICE_STEPS)) {
    if (now_seconds() >= end) {
      return;
    }
  }

  job->result = solver_run_finish(job->run, job->moves, job->max);
  job->run = NULL;
  atomic_store(&job->done, true);
}

bool solver_job_done(SolverJob *job) {
  if (job->run != NULL) {
    run_slice(job);
  }

  return atomic_load(&job->done);
}

static void job_free(SolverJob *job) {
  if (job->threaded) {
    join_thread(job);
  }

  if (job->run != NULL) {
    /* Stopped part way: free the search without running it further. */
    solver_run_cancel(job->run);
  }

  free(job->moves);
  free(job);
}

int solver_job_finish(SolverJob *job, Direction *out) {
  if (job->threaded) {
    join_thread(job);
    job->threaded = false;
  }

  if (job->run != NULL) {
    job->result = solver_run_finish(job->run, job->moves, job->max);
    job->run = NULL;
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
