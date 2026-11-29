#ifndef SOKOBANI_GAME_H
#define SOKOBANI_GAME_H

#include <stdbool.h>
#include <stddef.h>

enum {
  GAME_MAX_WIDTH = 40,
  GAME_MAX_HEIGHT = 24,
  GAME_MAX_HISTORY = 4096,
};

typedef enum { DIR_UP, DIR_DOWN, DIR_LEFT, DIR_RIGHT } Direction;

typedef enum { MOVE_BLOCKED, MOVE_STEP, MOVE_PUSH } MoveResult;

typedef enum {
  CELL_VOID,
  CELL_WALL,
  CELL_FLOOR,
  CELL_GOAL,
  CELL_BOX,
  CELL_BOX_ON_GOAL,
  CELL_PLAYER,
  CELL_PLAYER_ON_GOAL,
} Cell;

typedef struct {
  int width;
  int height;
  unsigned char tiles[GAME_MAX_HEIGHT][GAME_MAX_WIDTH];
  bool boxes[GAME_MAX_HEIGHT][GAME_MAX_WIDTH];
  int player_x;
  int player_y;
  int box_count;
  int moves;
  int pushes;
  unsigned char history[GAME_MAX_HISTORY];
  int history_start;
  int history_len;
  int redo_len;
} Game;

typedef bool GameMask[GAME_MAX_HEIGHT][GAME_MAX_WIDTH];

bool game_load(Game *game, const char *level, const char **err);

MoveResult game_move(Game *game, Direction dir);

bool game_undo(Game *game);

bool game_redo(Game *game);

bool game_is_solved(const Game *game);

int game_boxes_on_goal(const Game *game);

Cell game_cell(const Game *game, int x, int y);

/* Shortest walk to (x, y) without pushing anything. Writes the moves to out
   and returns their count, or -1 if the cell is unreachable or the path is
   longer than max. */
int game_walk_path(const Game *game, int x, int y, Direction *out, int max);

/* Marks every cell the box at (bx, by) can be pushed to, leaving the other
   boxes where they are. Returns false if there is no box at (bx, by). */
bool game_push_targets(const Game *game, int bx, int by, GameMask targets);

/* Moves (walks and pushes) that bring the box at (bx, by) to (x, y) with the
   fewest pushes. Same return convention as game_walk_path. */
int game_push_path(const Game *game, int bx, int by, int x, int y,
                   Direction *out, int max);

/* Walks behind the box at (bx, by) and pushes it once in dir, applying the
   moves to game without recording history. Writes the moves to out and
   returns their count, or -1 if the push is impossible or needs more than
   max moves. */
int game_append_push(Game *game, int bx, int by, Direction dir, Direction *out,
                     int max);

/* Marks every box that is off goal and can never reach one: it sits where
   no push leads to a goal, or it is frozen against walls and other boxes.
   Any marked box means the level can no longer be solved. Returns the
   number of marked boxes. Reports no false alarms, but can miss deadlocks
   that need more than local reasoning. */
int game_deadlocks(const Game *game, GameMask dead);

/* Writes the current position as an XSB level. Returns false if size is too
   small. */
bool game_export(const Game *game, char *buf, size_t size);

#endif
