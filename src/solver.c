#include "solver.h"

#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum {
  W = GAME_MAX_WIDTH,
  CELLS = GAME_MAX_WIDTH * GAME_MAX_HEIGHT,
  MAX_BOXES = 64,
  NO_DIST = 0xFFFF,
  HEURISTIC_WEIGHT = 2,
  MAX_STATE_BYTES = 64 * 1024 * 1024,
  /* Positions expanded between checks of the cancel flag. */
  CANCEL_INTERVAL = 256,
};

static const int STEP[4] = {-W, W, -1, 1};

typedef struct {
  int box_count;
  bool wall[CELLS];
  bool goal[CELLS];
  uint16_t dist[CELLS];

  int count;
  int limit;
  uint16_t *boxes;
  uint16_t *player;
  int *parent;
  uint16_t *push_from;
  unsigned char *push_dir;
  int *cost;

  int *table;
  size_t mask;

  int *heap;
  int *heap_key;
  int heap_len;

  const atomic_bool *cancel;
  /* Scratch space, kept here rather than in statics so searches can run on
     several threads at once. */
  bool occupied[CELLS];
  bool seen[CELLS];
  bool region[CELLS];
  Game sim;
} Solver;

/* Flood fill for the player. Returns the smallest reachable cell, which
   identifies the player's region. */
static int reach(const Solver *s, const bool occupied[CELLS], int start,
                 bool seen[CELLS]) {
  int queue[CELLS];
  int head = 0;
  int tail = 0;
  int min = start;

  memset(seen, 0, CELLS);
  seen[start] = true;
  queue[tail++] = start;

  while (head < tail) {
    int pos = queue[head++];
    if (pos < min) {
      min = pos;
    }

    for (int d = 0; d < 4; d++) {
      int next = pos + STEP[d];
      if (s->wall[next] || occupied[next] || seen[next]) {
        continue;
      }

      seen[next] = true;
      queue[tail++] = next;
    }
  }

  return min;
}

/* Minimum pushes from each cell to the nearest goal, ignoring other boxes.
   Cells a box can never leave towards a goal keep NO_DIST. */
static void compute_distances(Solver *s) {
  int queue[CELLS];
  int head = 0;
  int tail = 0;

  for (int i = 0; i < CELLS; i++) {
    s->dist[i] = NO_DIST;
    if (s->goal[i]) {
      s->dist[i] = 0;
      queue[tail++] = i;
    }
  }

  while (head < tail) {
    int target = queue[head++];
    for (int d = 0; d < 4; d++) {
      int from = target - STEP[d];
      if (s->wall[from] || s->dist[from] != NO_DIST) {
        continue;
      }

      int player = from - STEP[d];
      if (player < 0 || player >= CELLS || s->wall[player]) {
        continue;
      }

      s->dist[from] = (uint16_t)(s->dist[target] + 1);
      queue[tail++] = from;
    }
  }
}

static bool blocked(const Solver *s, const bool occupied[CELLS], int cell) {
  return s->wall[cell] || occupied[cell];
}

/* A box that ends up in a 2x2 square of walls and boxes can never move
   again; that is a dead end unless every box in the square is on a goal. */
static bool square_deadlock(const Solver *s, const bool occupied[CELLS],
                            int cell) {
  static const int SIDE[2] = {-1, 1};
  static const int ROW[2] = {-W, W};

  for (int a = 0; a < 2; a++) {
    for (int b = 0; b < 2; b++) {
      int square[4] = {cell, cell + SIDE[a], cell + ROW[b],
                       cell + SIDE[a] + ROW[b]};
      bool all_blocked = true;
      bool stuck_box = false;

      for (int k = 0; k < 4; k++) {
        if (!blocked(s, occupied, square[k])) {
          all_blocked = false;
          break;
        }

        if (occupied[square[k]] && !s->goal[square[k]]) {
          stuck_box = true;
        }
      }

      if (all_blocked && stuck_box) {
        return true;
      }
    }
  }

  return false;
}

static uint16_t *node_boxes(const Solver *s, int node) {
  return s->boxes + (size_t)node * (size_t)s->box_count;
}

static size_t hash_state(const Solver *s, const uint16_t *boxes,
                         uint16_t player) {
  uint64_t h = 1469598103934665603u;
  for (int i = 0; i < s->box_count; i++) {
    h = (h ^ boxes[i]) * 1099511628211u;
  }

  h = (h ^ player) * 1099511628211u;

  return (size_t)(h ^ (h >> 29));
}

/* Returns the node holding this state, creating it if needed. Sets *added
   when a new node was created, and returns -1 when the node limit is
   reached. */
static int intern(Solver *s, const uint16_t *boxes, uint16_t player,
                  bool *added) {
  size_t size = (size_t)s->box_count * sizeof(boxes[0]);
  size_t slot = hash_state(s, boxes, player) & s->mask;

  *added = false;
  while (s->table[slot] != 0) {
    int node = s->table[slot] - 1;
    if (s->player[node] == player &&
        memcmp(node_boxes(s, node), boxes, size) == 0) {
      return node;
    }

    slot = (slot + 1) & s->mask;
  }

  if (s->count == s->limit) {
    return -1;
  }

  int node = s->count++;
  memcpy(node_boxes(s, node), boxes, size);
  s->player[node] = player;
  s->table[slot] = node + 1;

  *added = true;
  return node;
}

static void heap_push(Solver *s, int node, int key) {
  int i = s->heap_len++;
  while (i > 0) {
    int up = (i - 1) / 2;
    if (s->heap_key[up] <= key) {
      break;
    }

    s->heap[i] = s->heap[up];
    s->heap_key[i] = s->heap_key[up];
    i = up;
  }

  s->heap[i] = node;
  s->heap_key[i] = key;
}

static int heap_pop(Solver *s) {
  int top = s->heap[0];
  int node = s->heap[--s->heap_len];
  int key = s->heap_key[s->heap_len];
  int i = 0;

  for (;;) {
    int child = 2 * i + 1;
    if (child >= s->heap_len) {
      break;
    }

    if (child + 1 < s->heap_len &&
        s->heap_key[child + 1] < s->heap_key[child]) {
      child++;
    }

    if (key <= s->heap_key[child]) {
      break;
    }

    s->heap[i] = s->heap[child];
    s->heap_key[i] = s->heap_key[child];
    i = child;
  }

  s->heap[i] = node;
  s->heap_key[i] = key;

  return top;
}

/* Sum of each box's push distance to its nearest goal. Takes the box count
   explicitly so only the filled part of boxes is read. */
static int heuristic(const Solver *s, const uint16_t *boxes, int count) {
  int total = 0;
  for (int i = 0; i < count; i++) {
    total += s->dist[boxes[i]];
  }

  return total;
}

static void sort_boxes(uint16_t *boxes, int count) {
  for (int i = 1; i < count; i++) {
    uint16_t value = boxes[i];
    int j = i - 1;

    while (j >= 0 && boxes[j] > value) {
      boxes[j + 1] = boxes[j];
      j--;
    }

    boxes[j + 1] = value;
  }
}

static bool solver_init(Solver *s, const Game *game, int node_limit) {
  s->box_count = game->box_count;
  for (int y = 0; y < GAME_MAX_HEIGHT; y++) {
    for (int x = 0; x < W; x++) {
      Cell cell = game_cell(game, x, y);
      s->wall[y * W + x] = cell == CELL_VOID || cell == CELL_WALL;
      s->goal[y * W + x] = cell == CELL_GOAL || cell == CELL_BOX_ON_GOAL ||
                           cell == CELL_PLAYER_ON_GOAL;
    }
  }

  compute_distances(s);

  size_t per_node = (size_t)s->box_count * sizeof(uint16_t) + 32;
  size_t max_nodes = MAX_STATE_BYTES / per_node;
  s->limit = node_limit < (int)max_nodes ? node_limit : (int)max_nodes;
  size_t table_size = 1;

  while (table_size < (size_t)s->limit * 2) {
    table_size *= 2;
  }

  s->mask = table_size - 1;

  size_t n = (size_t)s->limit;
  s->boxes = malloc(n * (size_t)s->box_count * sizeof(uint16_t));
  s->player = malloc(n * sizeof(uint16_t));
  s->parent = malloc(n * sizeof(int));
  s->push_from = malloc(n * sizeof(uint16_t));
  s->push_dir = malloc(n);
  s->cost = malloc(n * sizeof(int));
  s->heap = malloc(n * sizeof(int));
  s->heap_key = malloc(n * sizeof(int));
  s->table = calloc(table_size, sizeof(int));

  return s->boxes != NULL && s->player != NULL && s->parent != NULL &&
         s->push_from != NULL && s->push_dir != NULL && s->cost != NULL &&
         s->heap != NULL && s->heap_key != NULL && s->table != NULL;
}

static void solver_free(Solver *s) {
  free(s->boxes);
  free(s->player);
  free(s->parent);
  free(s->push_from);
  free(s->push_dir);
  free(s->cost);
  free(s->heap);
  free(s->heap_key);
  free(s->table);
  free(s);
}

/* Best-first search over box pushes. Returns the solved node or -1. */
static int search(Solver *s, const Game *game) {
  bool *occupied = s->occupied;
  bool *seen = s->seen;
  int expanded = 0;
  uint16_t boxes[MAX_BOXES];
  uint16_t next[MAX_BOXES];
  int n = 0;
  bool added = false;

  memset(occupied, 0, CELLS);
  for (int y = 0; y < game->height; y++) {
    for (int x = 0; x < game->width; x++) {
      if (game->boxes[y][x]) {
        boxes[n++] = (uint16_t)(y * W + x);
        occupied[y * W + x] = true;
      }
    }
  }

  if (n != s->box_count) {
    return -1;
  }

  for (int i = 0; i < n; i++) {
    if (s->dist[boxes[i]] == NO_DIST) {
      return -1;
    }
  }

  int start = game->player_y * W + game->player_x;
  uint16_t player = (uint16_t)reach(s, occupied, start, seen);
  int root = intern(s, boxes, player, &added);

  if (root < 0) {
    return -1;
  }

  s->parent[root] = -1;
  s->cost[root] = 0;
  heap_push(s, root, heuristic(s, boxes, n));

  while (s->heap_len > 0) {
    if (s->cancel != NULL && ++expanded % CANCEL_INTERVAL == 0 &&
        atomic_load(s->cancel)) {
      return -1;
    }

    int node = heap_pop(s);
    memcpy(boxes, node_boxes(s, node), (size_t)n * sizeof(boxes[0]));

    if (heuristic(s, boxes, n) == 0) {
      return node;
    }

    memset(occupied, 0, CELLS);
    for (int i = 0; i < n; i++) {
      occupied[boxes[i]] = true;
    }

    reach(s, occupied, s->player[node], seen);

    for (int i = 0; i < n; i++) {
      int box = boxes[i];
      for (int d = 0; d < 4; d++) {
        int target = box + STEP[d];
        if (!seen[box - STEP[d]] || blocked(s, occupied, target) ||
            s->dist[target] == NO_DIST) {
          continue;
        }

        occupied[box] = false;
        occupied[target] = true;

        if (!square_deadlock(s, occupied, target)) {
          memcpy(next, boxes, (size_t)n * sizeof(next[0]));
          next[i] = (uint16_t)target;
          sort_boxes(next, n);
          player = (uint16_t)reach(s, occupied, box, s->region);
          int child = intern(s, next, player, &added);

          if (child < 0) {
            return -1;
          }

          if (added) {
            s->parent[child] = node;
            s->push_from[child] = (uint16_t)box;
            s->push_dir[child] = (unsigned char)d;
            s->cost[child] = s->cost[node] + 1;
            int h = heuristic(s, next, n);
            heap_push(s, child, s->cost[child] + HEURISTIC_WEIGHT * h);
          }
        }

        occupied[target] = false;
        occupied[box] = true;
      }
    }
  }

  return -1;
}

/* Turns the chain of pushes ending at node into player moves. */
static int expand_moves(Solver *s, const Game *game, int node, Direction *out,
                        int max) {
  Game *sim = &s->sim;
  int pushes = s->cost[node];

  if (pushes <= 0) {
    return 0;
  }

  int *chain = malloc((size_t)pushes * sizeof(int));
  if (chain == NULL) {
    return -1;
  }

  for (int k = pushes - 1, i = node; k >= 0; k--, i = s->parent[i]) {
    chain[k] = i;
  }

  *sim = *game;
  int len = 0;

  for (int k = 0; k < pushes; k++) {
    int box = s->push_from[chain[k]];
    Direction dir = (Direction)s->push_dir[chain[k]];
    int added =
        game_append_push(sim, box % W, box / W, dir, out + len, max - len);
    if (added < 0) {
      len = -1;
      break;
    }

    len += added;
  }

  free(chain);

  return len;
}

int solver_solve(const Game *game, Direction *out, int max, int node_limit) {
  return solver_solve_cancellable(game, out, max, node_limit, NULL);
}

int solver_solve_cancellable(const Game *game, Direction *out, int max,
                             int node_limit, const atomic_bool *cancel) {
  if (game_is_solved(game)) {
    return 0;
  }

  if (game->box_count > MAX_BOXES || node_limit <= 0) {
    return -1;
  }

  Solver *s = calloc(1, sizeof(*s));
  if (s == NULL) {
    return -1;
  }

  s->cancel = cancel;
  int result = -1;
  if (solver_init(s, game, node_limit)) {
    int node = search(s, game);
    if (node >= 0) {
      result = expand_moves(s, game, node, out, max);
    }
  }

  solver_free(s);

  return result;
}
