#ifndef SOKOBANI_SOLVER_H
#define SOKOBANI_SOLVER_H

#include "game.h"

#include <stdatomic.h>
#include <stdbool.h>

enum { SOLVER_DEFAULT_NODES = 400000 };

typedef enum {
  /* Finds a solution quickly, though not always with the fewest pushes. */
  SOLVER_FAST,
  /* Finds a solution with the fewest pushes possible, which takes longer
     and gives up sooner on large levels. */
  SOLVER_FEWEST_PUSHES,
} SolverMode;

/* Searches for a solution from the current position in SOLVER_FAST mode,
   expanding at most node_limit positions. Writes the moves to out and
   returns their count, 0 if the level is already solved, or -1 if no
   solution was found. */
int solver_solve(const Game *game, Direction *out, int max, int node_limit);

/* As solver_solve, in the given mode. Gives up and returns -1 soon after
   the flag cancel points to becomes true; cancel may be NULL. */
int solver_search(const Game *game, SolverMode mode, Direction *out, int max,
                  int node_limit, const atomic_bool *cancel);

/* A search run a slice at a time, for callers that cannot use a thread. */
typedef struct SolverRun SolverRun;

/* Prepares a search as solver_search does, without starting it. Returns
   NULL if out of memory. */
SolverRun *solver_run_start(const Game *game, SolverMode mode, int node_limit,
                            const atomic_bool *cancel);

/* Expands at most steps more positions. Returns true once the search is
   over. */
bool solver_run_step(SolverRun *run, int steps);

/* Runs the search to its end if it is not over yet, writes the moves to out
   and frees run. Returns as solver_solve. */
int solver_run_finish(SolverRun *run, Direction *out, int max);

/* Frees run without searching further. Accepts NULL. */
void solver_run_cancel(SolverRun *run);

/* A search running on a background thread, so the caller can keep drawing
   frames while it works. */
typedef struct SolverJob SolverJob;

/* Starts solving a copy of game, keeping up to max moves. Where no thread
   can be started, as in a browser build, solver_job_done advances the
   search a few milliseconds at a time instead. Returns NULL if out of
   memory. */
SolverJob *solver_job_start(const Game *game, SolverMode mode, int max,
                            int node_limit);

/* True once the search has finished. Call it every frame: without a
   thread, this is what runs the search. */
bool solver_job_done(SolverJob *job);

/* Waits for the search to finish, copies its moves to out (which holds the
   max given to solver_job_start) and frees the job. Returns as
   solver_solve. */
int solver_job_finish(SolverJob *job, Direction *out);

/* Stops the search, waits for it and frees the job. Accepts NULL. */
void solver_job_cancel(SolverJob *job);

#endif
