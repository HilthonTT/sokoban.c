#ifndef SOKOBANI_SOLVER_H
#define SOKOBANI_SOLVER_H

#include "game.h"

enum { SOLVER_DEFAULT_NODES = 400000 };

/* Searches for a solution from the current position, expanding at most
   node_limit positions. Writes the moves to out and returns their count, 0
   if the level is already solved, or -1 if no solution was found. */
int solver_solve(const Game *game, Direction *out, int max, int node_limit);

#endif
