#include "game.h"

#include <string.h>

enum { TILE_VOID, TILE_WALL, TILE_FLOOR, TILE_GOAL };

enum { HISTORY_PUSH_FLAG = 0x4, HISTORY_DIR_MASK = 0x3 };

static const int DX[] = {0, 0, -1, 1};
static const int DY[] = {-1, 1, 0, 0};

static bool in_bounds(const Game *game, int x, int y) {
  return x >= 0 && y >= 0 && x < game->width && y < game->height;
}

static bool is_wall(const Game *game, int x, int y) {
  return !in_bounds(game, x, y) || game->tiles[y][x] == TILE_WALL ||
         game->tiles[y][x] == TILE_VOID;
}

_Static_assert(GAME_MAX_WIDTH == 64 && GAME_MAX_HEIGHT == 64,
               "update the size in game_load's error message");

static bool set_error(const char **err, const char *msg) {
  if (err != NULL) {
    *err = msg;
  }

  return false;
}

static bool mark_interior(Game *game) {
  static int stack[GAME_MAX_WIDTH * GAME_MAX_HEIGHT];
  bool seen[GAME_MAX_HEIGHT][GAME_MAX_WIDTH];
  int top = 0;

  memset(seen, 0, sizeof(seen));
  seen[game->player_y][game->player_x] = true;
  stack[top++] = game->player_y * GAME_MAX_WIDTH + game->player_x;

  while (top > 0) {
    int pos = stack[--top];
    int x = pos % GAME_MAX_WIDTH;
    int y = pos / GAME_MAX_WIDTH;

    for (int d = 0; d < 4; d++) {
      int nx = x + DX[d];
      int ny = y + DY[d];

      if (!in_bounds(game, nx, ny) || game->tiles[ny][nx] == TILE_VOID) {
        return false;
      }

      if (game->tiles[ny][nx] == TILE_WALL || seen[ny][nx]) {
        continue;
      }

      seen[ny][nx] = true;
      stack[top++] = ny * GAME_MAX_WIDTH + nx;
    }
  }

  for (int y = 0; y < game->height; y++) {
    for (int x = 0; x < game->width; x++) {
      if (game->tiles[y][x] != TILE_WALL && !seen[y][x]) {
        game->tiles[y][x] = TILE_VOID;
        game->boxes[y][x] = false;
      }
    }
  }

  return true;
}

bool game_load(Game *game, const char *level, const char **err) {
  int players = 0;
  int x = 0;
  int y = 0;

  memset(game, 0, sizeof(*game));

  for (const char *c = level; *c != '\0'; c++) {
    if (*c == '\n') {
      if (x > 0) {
        y++;
      }

      x = 0;
      continue;
    }

    if (x >= GAME_MAX_WIDTH || y >= GAME_MAX_HEIGHT) {
      return set_error(err, "level is larger than 64x64");
    }

    switch (*c) {
    case '#':
      game->tiles[y][x] = TILE_WALL;
      break;
    case ' ':
    case '-':
    case '_':
      game->tiles[y][x] = TILE_FLOOR;
      break;
    case '.':
      game->tiles[y][x] = TILE_GOAL;
      break;
    case '$':
      game->tiles[y][x] = TILE_FLOOR;
      game->boxes[y][x] = true;
      break;
    case '*':
      game->tiles[y][x] = TILE_GOAL;
      game->boxes[y][x] = true;
      break;
    case '@':
    case '+':
      game->tiles[y][x] = *c == '+' ? TILE_GOAL : TILE_FLOOR;
      game->player_x = x;
      game->player_y = y;
      players++;
      break;
    default:
      return set_error(err, "level contains an unknown character");
    }

    x++;
    if (x > game->width) {
      game->width = x;
    }

    if (y + 1 > game->height) {
      game->height = y + 1;
    }
  }

  if (players != 1) {
    return set_error(err, "level must contain exactly one player");
  }

  if (!mark_interior(game)) {
    return set_error(err, "level is not enclosed by walls");
  }

  int goals = 0;
  for (int row = 0; row < game->height; row++) {
    for (int col = 0; col < game->width; col++) {
      if (game->tiles[row][col] == TILE_GOAL) {
        goals++;
      }

      if (game->boxes[row][col]) {
        game->box_count++;
      }
    }
  }

  if (game->box_count == 0) {
    return set_error(err, "level has no boxes");
  }

  if (goals != game->box_count) {
    return set_error(err, "number of boxes and goals differ");
  }

  return true;
}

static void history_push(Game *game, Direction dir, bool pushed) {
  unsigned char entry =
      (unsigned char)((unsigned)dir | (pushed ? HISTORY_PUSH_FLAG : 0u));
  if (game->history_len == GAME_MAX_HISTORY) {
    game->history_start = (game->history_start + 1) % GAME_MAX_HISTORY;
    game->history_len--;
  }

  int index = (game->history_start + game->history_len) % GAME_MAX_HISTORY;
  game->history[index] = entry;
  game->history_len++;
  game->redo_len = 0;
}

static MoveResult step(Game *game, Direction dir) {
  int nx = game->player_x + DX[dir];
  int ny = game->player_y + DY[dir];

  if (is_wall(game, nx, ny)) {
    return MOVE_BLOCKED;
  }

  bool pushed = false;
  if (game->boxes[ny][nx]) {
    int bx = nx + DX[dir];
    int by = ny + DY[dir];

    if (is_wall(game, bx, by) || game->boxes[by][bx]) {
      return MOVE_BLOCKED;
    }

    game->boxes[ny][nx] = false;
    game->boxes[by][bx] = true;
    game->pushes++;
    pushed = true;
  }

  game->player_x = nx;
  game->player_y = ny;
  game->moves++;

  return pushed ? MOVE_PUSH : MOVE_STEP;
}

MoveResult game_move(Game *game, Direction dir) {
  MoveResult result = step(game, dir);
  if (result != MOVE_BLOCKED) {
    history_push(game, dir, result == MOVE_PUSH);
  }

  return result;
}

bool game_undo(Game *game) {
  if (game->history_len == 0) {
    return false;
  }

  game->history_len--;
  game->redo_len++;
  int index = (game->history_start + game->history_len) % GAME_MAX_HISTORY;
  unsigned char entry = game->history[index];
  int dir = entry & HISTORY_DIR_MASK;
  int x = game->player_x;
  int y = game->player_y;

  if (entry & HISTORY_PUSH_FLAG) {
    game->boxes[y + DY[dir]][x + DX[dir]] = false;
    game->boxes[y][x] = true;
    game->pushes--;
  }

  game->player_x = x - DX[dir];
  game->player_y = y - DY[dir];
  game->moves--;

  return true;
}

bool game_redo(Game *game) {
  if (game->redo_len == 0) {
    return false;
  }

  int index = (game->history_start + game->history_len) % GAME_MAX_HISTORY;
  Direction dir = (Direction)(game->history[index] & HISTORY_DIR_MASK);

  if (step(game, dir) == MOVE_BLOCKED) {
    game->redo_len = 0;
    return false;
  }

  game->history_len++;
  game->redo_len--;

  return true;
}

int game_boxes_on_goal(const Game *game) {
  int count = 0;
  for (int y = 0; y < game->height; y++) {
    for (int x = 0; x < game->width; x++) {
      if (game->boxes[y][x] && game->tiles[y][x] == TILE_GOAL) {
        count++;
      }
    }
  }

  return count;
}

bool game_is_solved(const Game *game) {
  return game->box_count > 0 && game_boxes_on_goal(game) == game->box_count;
}

Cell game_cell(const Game *game, int x, int y) {
  if (!in_bounds(game, x, y)) {
    return CELL_VOID;
  }

  bool goal = game->tiles[y][x] == TILE_GOAL;
  if (x == game->player_x && y == game->player_y) {
    return goal ? CELL_PLAYER_ON_GOAL : CELL_PLAYER;
  }

  if (game->boxes[y][x]) {
    return goal ? CELL_BOX_ON_GOAL : CELL_BOX;
  }

  switch (game->tiles[y][x]) {
  case TILE_WALL:
    return CELL_WALL;
  case TILE_FLOOR:
    return CELL_FLOOR;
  case TILE_GOAL:
    return CELL_GOAL;
  default:
    return CELL_VOID;
  }
}

enum {
  CELLS = GAME_MAX_WIDTH * GAME_MAX_HEIGHT,
  FROM_NONE = -1,
  FROM_START = 4,
  NODES = CELLS * 4,
  NODE_UNSEEN = -2,
  NODE_START = -1,
};

static int cell_index(int x, int y) {
  return y * GAME_MAX_WIDTH + x;
}

static int cell_step(Direction dir) {
  return DY[dir] * GAME_MAX_WIDTH + DX[dir];
}

/* Breadth-first search for the player from (sx, sy). from[i] is the direction
   used to enter cell i, FROM_START for the start and FROM_NONE if
   unreachable. */
static void reach(const Game *game, const bool *boxes, int sx, int sy,
                  signed char from[CELLS]) {
  int queue[CELLS];
  int head = 0;
  int tail = 0;

  memset(from, FROM_NONE, CELLS);
  from[cell_index(sx, sy)] = FROM_START;
  queue[tail++] = cell_index(sx, sy);

  while (head < tail) {
    int pos = queue[head++];
    int x = pos % GAME_MAX_WIDTH;
    int y = pos / GAME_MAX_WIDTH;

    for (int d = 0; d < 4; d++) {
      int nx = x + DX[d];
      int ny = y + DY[d];

      if (is_wall(game, nx, ny) || boxes[cell_index(nx, ny)]) {
        continue;
      }

      int next = cell_index(nx, ny);
      if (from[next] != FROM_NONE) {
        continue;
      }

      from[next] = (signed char)d;
      queue[tail++] = next;
    }
  }
}

static int trace(const signed char from[CELLS], int target, Direction *out,
                 int max) {
  if (from[target] == FROM_NONE) {
    return -1;
  }

  int count = 0;
  for (int i = target; from[i] != FROM_START;
       i -= cell_step((Direction)from[i])) {
    count++;
  }

  if (count > max) {
    return -1;
  }

  int k = count;
  for (int i = target; from[i] != FROM_START;
       i -= cell_step((Direction)from[i])) {
    out[--k] = (Direction)from[i];
  }

  return count;
}

int game_walk_path(const Game *game, int x, int y, Direction *out, int max) {
  if (is_wall(game, x, y) || game->boxes[y][x]) {
    return -1;
  }

  signed char from[CELLS];
  reach(game, &game->boxes[0][0], game->player_x, game->player_y, from);

  return trace(from, cell_index(x, y), out, max);
}

int game_append_push(Game *game, int bx, int by, Direction dir, Direction *out,
                     int max) {
  int walk = game_walk_path(game, bx - DX[dir], by - DY[dir], out, max);
  if (walk < 0 || walk >= max) {
    return -1;
  }

  for (int k = 0; k < walk; k++) {
    step(game, out[k]);
  }

  if (step(game, dir) != MOVE_PUSH) {
    return -1;
  }

  out[walk] = dir;

  return walk + 1;
}

/* Breadth-first search over box positions. Node (cell * 4 + dir) means the
   box was just pushed in dir onto cell, so the player stands behind it.
   parent[] holds the previous node, NODE_START or NODE_UNSEEN. Returns the
   first node that reaches the target cell, or -1. */
static int push_search(const Game *game, int bx, int by, int target,
                       int parent[NODES], GameMask targets) {
  static GameMask boxes;
  int queue[NODES];
  int head = 0;
  int tail = 0;
  int current = NODE_START;
  int box = cell_index(bx, by);
  int px = game->player_x;
  int py = game->player_y;

  memcpy(boxes, game->boxes, sizeof(boxes));
  boxes[by][bx] = false;

  for (int i = 0; i < NODES; i++) {
    parent[i] = NODE_UNSEEN;
  }

  for (;;) {
    int x = box % GAME_MAX_WIDTH;
    int y = box / GAME_MAX_WIDTH;
    signed char from[CELLS];
    boxes[y][x] = true;
    reach(game, &boxes[0][0], px, py, from);
    boxes[y][x] = false;

    for (int d = 0; d < 4; d++) {
      int tx = x + DX[d];
      int ty = y + DY[d];
      int behind = box - cell_step((Direction)d);

      if (from[behind] == FROM_NONE || is_wall(game, tx, ty) || boxes[ty][tx]) {
        continue;
      }

      int node = cell_index(tx, ty) * 4 + d;
      if (parent[node] != NODE_UNSEEN) {
        continue;
      }

      parent[node] = current;
      queue[tail++] = node;

      if (targets != NULL) {
        targets[ty][tx] = true;
      }

      if (cell_index(tx, ty) == target) {
        return node;
      }
    }

    if (head == tail) {
      return -1;
    }

    current = queue[head++];
    box = current / 4;
    int d = current % 4;
    px = box % GAME_MAX_WIDTH - DX[d];
    py = box / GAME_MAX_WIDTH - DY[d];
  }
}

bool game_push_targets(const Game *game, int bx, int by, GameMask targets) {
  static int parent[NODES];
  memset(targets, 0, sizeof(GameMask));

  if (!in_bounds(game, bx, by) || !game->boxes[by][bx]) {
    return false;
  }

  push_search(game, bx, by, -1, parent, targets);
  targets[by][bx] = false;

  return true;
}

int game_push_path(const Game *game, int bx, int by, int x, int y,
                   Direction *out, int max) {
  static int parent[NODES];
  static Game sim;
  Direction pushes[NODES];
  int count = 0;

  if (!in_bounds(game, bx, by) || !game->boxes[by][bx] ||
      !in_bounds(game, x, y)) {
    return -1;
  }

  if (bx == x && by == y) {
    return 0;
  }

  int node = push_search(game, bx, by, cell_index(x, y), parent, NULL);
  if (node < 0) {
    return -1;
  }

  for (int n = node; n != NODE_START; n = parent[n]) {
    pushes[count++] = (Direction)(n % 4);
  }

  sim = *game;
  int len = 0;

  for (int i = count - 1; i >= 0; i--) {
    Direction dir = pushes[i];
    int added = game_append_push(&sim, bx, by, dir, out + len, max - len);

    if (added < 0) {
      return -1;
    }

    len += added;
    bx += DX[dir];
    by += DY[dir];
  }

  return len;
}

bool game_export(const Game *game, char *buf, size_t size) {
  size_t len = 0;
  for (int y = 0; y < game->height; y++) {
    int end = game->width;
    while (end > 0 && game_cell(game, end - 1, y) == CELL_VOID) {
      end--;
    }

    for (int x = 0; x < end; x++) {
      static const char SYMBOLS[] = " # .$*@+";
      if (len + 1 >= size) {
        return false;
      }

      buf[len++] = SYMBOLS[game_cell(game, x, y)];
    }

    if (len + 1 >= size) {
      return false;
    }

    buf[len++] = '\n';
  }

  buf[len] = '\0';

  return true;
}

/* Marks the cells a box can be pushed from towards some goal, ignoring every
   other box. A box anywhere else can never reach a goal. */
static void live_squares(const Game *game, bool live[CELLS]) {
  int queue[CELLS];
  int head = 0;
  int tail = 0;

  memset(live, 0, CELLS);
  for (int y = 0; y < game->height; y++) {
    for (int x = 0; x < game->width; x++) {
      if (game->tiles[y][x] == TILE_GOAL) {
        live[cell_index(x, y)] = true;
        queue[tail++] = cell_index(x, y);
      }
    }
  }

  /* Pull boxes backwards from the goals: a box at (x, y) pushed in dir
     arrives at (x + dx, y + dy) with the player at (x - dx, y - dy). */
  while (head < tail) {
    int pos = queue[head++];
    int tx = pos % GAME_MAX_WIDTH;
    int ty = pos / GAME_MAX_WIDTH;

    for (int d = 0; d < 4; d++) {
      int x = tx - DX[d];
      int y = ty - DY[d];

      if (is_wall(game, x, y) || is_wall(game, x - DX[d], y - DY[d]) ||
          live[cell_index(x, y)]) {
        continue;
      }

      live[cell_index(x, y)] = true;
      queue[tail++] = cell_index(x, y);
    }
  }
}

enum { FREEZE_BUDGET = 4096 };

typedef struct {
  const Game *game;
  bool live[CELLS];
  /* Boxes on the current freeze check's path, which count as walls. */
  bool solid[CELLS];
  int budget;
} Freeze;

static bool freeze_wall(const Freeze *f, int x, int y) {
  return is_wall(f->game, x, y) || f->solid[cell_index(x, y)];
}

static bool frozen(Freeze *f, int x, int y);

/* True if the box at (x, y) cannot move along the axis (dx, dy). */
static bool axis_blocked(Freeze *f, int x, int y, int dx, int dy) {
  int ax = x - dx;
  int ay = y - dy;
  int bx = x + dx;
  int by = y + dy;
  int w = f->game->width;
  int h = f->game->height;

  /* The edge of the board blocks like a wall. is_wall checks this too, but
     the check here keeps every index below visibly in range, which the
     static analyzer cannot otherwise follow through the recursion. */
  if (ax < 0 || ay < 0 || ax >= w || ay >= h || bx < 0 || by < 0 || bx >= w ||
      by >= h) {
    return true;
  }

  if (freeze_wall(f, ax, ay) || freeze_wall(f, bx, by)) {
    return true;
  }

  /* Either push along this axis lands the box where it can never reach a
     goal, so it may as well be blocked. */
  if (!f->live[cell_index(ax, ay)] && !f->live[cell_index(bx, by)]) {
    return true;
  }

  return (f->game->boxes[ay][ax] && frozen(f, ax, ay)) ||
         (f->game->boxes[by][bx] && frozen(f, bx, by));
}

/* True if the box at (x, y) can never be pushed again. Runs out of budget
   as "not frozen", so a large tangle of boxes is never wrongly reported. */
static bool frozen(Freeze *f, int x, int y) {
  if (f->budget-- <= 0) {
    return false;
  }

  f->solid[cell_index(x, y)] = true;
  bool result = axis_blocked(f, x, y, 1, 0) && axis_blocked(f, x, y, 0, 1);
  f->solid[cell_index(x, y)] = false;

  return result;
}

int game_deadlocks(const Game *game, GameMask dead) {
  Freeze f;
  int count = 0;

  memset(dead, 0, sizeof(GameMask));
  f.game = game;
  memset(f.solid, 0, sizeof(f.solid));
  live_squares(game, f.live);

  for (int y = 0; y < game->height; y++) {
    for (int x = 0; x < game->width; x++) {
      if (!game->boxes[y][x] || game->tiles[y][x] == TILE_GOAL) {
        continue;
      }

      f.budget = FREEZE_BUDGET;
      if (!f.live[cell_index(x, y)] || frozen(&f, x, y)) {
        dead[y][x] = true;
        count++;
      }
    }
  }

  return count;
}
