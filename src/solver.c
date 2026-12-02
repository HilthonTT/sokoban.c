#include "solver.h"

#include <limits.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum {
  W = GAME_MAX_WIDTH,
  CELLS = GAME_MAX_WIDTH * GAME_MAX_HEIGHT,
  MAX_BOXES = 64,
  NO_DIST = 0xFFFF,
  MAX_STATE_BYTES = 64 * 1024 * 1024,
  /* Positions expanded between checks of the cancel flag. */
  CANCEL_INTERVAL = 256,
  /* Matching cost of a box that can never reach a goal. Above any real
     total, so a sum including it means the position is dead. */
  UNREACHABLE = 1 << 20,
  /* Steps a freeze check may take, so a large tangle of boxes is treated
     as not frozen rather than searched at length. */
  FREEZE_BUDGET = 4096,
  /* An estimate never reaches this; it is the low part of a heap key. */
  ESTIMATE_RANGE = 1 << 20,
};

static const int STEP[4] = {-W, W, -1, 1};

typedef struct SolverRun Solver;

struct SolverRun {
  int box_count;
  int weight;
  bool wall[CELLS];
  bool goal[CELLS];
  /* Pushes from each cell to the nearest goal, and to each goal in turn,
     ignoring other boxes. NO_DIST where no push sequence gets there. */
  uint16_t dist[CELLS];
  uint16_t goal_dist[MAX_BOXES][CELLS];
  int goal_count;

  int count;
  int limit;
  uint16_t *boxes;
  uint16_t *player;
  int *parent;
  uint16_t *push_from;
  unsigned char *push_dir;
  int *cost;
  int *estimate;

  int *table;
  size_t mask;

  /* Open positions, ordered by key. heap_pos[node] is the node's index in
     the heap, or -1 once it has been taken out. */
  int *heap;
  int64_t *heap_key;
  int *heap_pos;
  int heap_len;

  const atomic_bool *cancel;
  /* Scratch space, kept here rather than in statics so searches can run on
     several threads at once. */
  bool occupied[CELLS];
  bool seen[CELLS];
  bool region[CELLS];
  bool solid[CELLS];
  int freeze_budget;
  int match_cost[MAX_BOXES + 1][MAX_BOXES + 1];
  int match_u[MAX_BOXES + 1];
  int match_v[MAX_BOXES + 1];
  int match_p[MAX_BOXES + 1];
  int match_way[MAX_BOXES + 1];
  int match_min[MAX_BOXES + 1];
  bool match_used[MAX_BOXES + 1];
  Game sim;

  /* The position searched from, and where the search has got to. */
  Game start;
  int expanded;
  bool finished;
  /* Already solved at the start, so the answer is no moves. */
  bool trivial;
  /* The solved node once finished, or -1 if there is none. */
  int node;
};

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

/* Pulls a box backwards from goal, filling dist with the fewest pushes from
   each cell to goal, ignoring other boxes. */
static void distances_to(const Solver *s, int goal, uint16_t dist[CELLS]) {
  int queue[CELLS];
  int head = 0;
  int tail = 0;

  for (int i = 0; i < CELLS; i++) {
    dist[i] = NO_DIST;
  }

  dist[goal] = 0;
  queue[tail++] = goal;

  while (head < tail) {
    int target = queue[head++];
    for (int d = 0; d < 4; d++) {
      int from = target - STEP[d];
      if (s->wall[from] || dist[from] != NO_DIST) {
        continue;
      }

      int player = from - STEP[d];
      if (player < 0 || player >= CELLS || s->wall[player]) {
        continue;
      }

      dist[from] = (uint16_t)(dist[target] + 1);
      queue[tail++] = from;
    }
  }
}

static void compute_distances(Solver *s) {
  s->goal_count = 0;
  for (int i = 0; i < CELLS; i++) {
    s->dist[i] = NO_DIST;
  }

  for (int cell = 0; cell < CELLS && s->goal_count < MAX_BOXES; cell++) {
    if (!s->goal[cell]) {
      continue;
    }

    uint16_t *dist = s->goal_dist[s->goal_count++];
    distances_to(s, cell, dist);

    for (int i = 0; i < CELLS; i++) {
      if (dist[i] < s->dist[i]) {
        s->dist[i] = dist[i];
      }
    }
  }
}

static bool frozen(Solver *s, int cell);

static bool freeze_wall(const Solver *s, int cell) {
  return s->wall[cell] || s->solid[cell];
}

/* True if the box at cell cannot move along the axis step. */
static bool axis_blocked(Solver *s, int cell, int step) {
  int a = cell - step;
  int b = cell + step;

  if (freeze_wall(s, a) || freeze_wall(s, b)) {
    return true;
  }

  /* Either push along this axis lands the box where it can never reach a
     goal, so it may as well be blocked. */
  if (s->dist[a] == NO_DIST && s->dist[b] == NO_DIST) {
    return true;
  }

  return (s->occupied[a] && frozen(s, a)) || (s->occupied[b] && frozen(s, b));
}

/* True if the box at cell can never be pushed again, given the boxes in
   s->occupied. Boxes on the current check's path count as walls. Runs out
   of budget as "not frozen", so it never reports a false deadlock. */
static bool frozen(Solver *s, int cell) {
  if (s->freeze_budget-- <= 0) {
    return false;
  }

  s->solid[cell] = true;
  bool result = axis_blocked(s, cell, 1) && axis_blocked(s, cell, W);
  s->solid[cell] = false;

  return result;
}

/* True if a box that can never move again sits off goal after a box was
   pushed onto cell. Only the pushed box and its neighbours can have become
   stuck. */
static bool freeze_deadlock(Solver *s, int cell) {
  for (int d = -1; d < 4; d++) {
    int box = d < 0 ? cell : cell + STEP[d];
    if (!s->occupied[box] || s->goal[box]) {
      continue;
    }

    s->freeze_budget = FREEZE_BUDGET;
    if (frozen(s, box)) {
      return true;
    }
  }

  return false;
}

/* Fewest pushes to bring every box to its own goal, ignoring how the boxes
   get in each other's way: a minimum cost assignment of boxes to goals,
   found with the Hungarian method. Returns -1 if no assignment exists. */
static int match_boxes(Solver *s, const uint16_t *boxes, int n) {
  int *u = s->match_u;
  int *v = s->match_v;
  int *p = s->match_p;
  int *way = s->match_way;
  int *min = s->match_min;
  bool *used = s->match_used;

  for (int i = 1; i <= n; i++) {
    for (int j = 1; j <= n; j++) {
      uint16_t d = s->goal_dist[j - 1][boxes[i - 1]];
      s->match_cost[i][j] = d == NO_DIST ? UNREACHABLE : d;
    }
  }

  for (int j = 0; j <= n; j++) {
    u[j] = 0;
    v[j] = 0;
    p[j] = 0;
    way[j] = 0;
  }

  for (int i = 1; i <= n; i++) {
    int j0 = 0;
    p[0] = i;

    for (int j = 0; j <= n; j++) {
      min[j] = INT_MAX;
      used[j] = false;
    }

    do {
      used[j0] = true;
      int i0 = p[j0];
      int delta = INT_MAX;
      int j1 = 0;

      for (int j = 1; j <= n; j++) {
        if (used[j]) {
          continue;
        }

        int cur = s->match_cost[i0][j] - u[i0] - v[j];
        if (cur < min[j]) {
          min[j] = cur;
          way[j] = j0;
        }

        if (min[j] < delta) {
          delta = min[j];
          j1 = j;
        }
      }

      for (int j = 0; j <= n; j++) {
        if (used[j]) {
          u[p[j]] += delta;
          v[j] -= delta;
        } else {
          min[j] -= delta;
        }
      }

      j0 = j1;
    } while (p[j0] != 0);

    do {
      int j1 = way[j0];
      p[j0] = p[j1];
      j0 = j1;
    } while (j0 != 0);
  }

  int total = 0;
  for (int j = 1; j <= n; j++) {
    int c = s->match_cost[p[j]][j];
    if (c >= UNREACHABLE) {
      return -1;
    }

    total += c;
  }

  return total;
}

/* A lower bound on the pushes still needed, or -1 if the boxes can never
   all reach goals. It never drops by more than one per push, which keeps
   a search for the fewest pushes exact. Pairing boxes with goals one to
   one costs time cubic in the box count, but cuts the search by far more
   than summing each box's distance to its nearest goal. */
static int estimate(Solver *s, const uint16_t *boxes, int n) {
  if (s->goal_count != n) {
    return -1;
  }

  return match_boxes(s, boxes, n);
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

static void heap_place(Solver *s, int i, int node, int64_t key) {
  s->heap[i] = node;
  s->heap_key[i] = key;
  s->heap_pos[node] = i;
}

/* Moves the node towards the top of the heap from index i until its parent
   has a smaller key. */
static void heap_sift_up(Solver *s, int i, int node, int64_t key) {
  while (i > 0) {
    int up = (i - 1) / 2;
    if (s->heap_key[up] <= key) {
      break;
    }

    heap_place(s, i, s->heap[up], s->heap_key[up]);
    i = up;
  }

  heap_place(s, i, node, key);
}

static void heap_push(Solver *s, int node, int64_t key) {
  heap_sift_up(s, s->heap_len++, node, key);
}

static int heap_pop(Solver *s) {
  int top = s->heap[0];
  int node = s->heap[--s->heap_len];
  int64_t key = s->heap_key[s->heap_len];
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

    heap_place(s, i, s->heap[child], s->heap_key[child]);
    i = child;
  }

  if (s->heap_len > 0) {
    heap_place(s, i, node, key);
  }

  s->heap_pos[top] = -1;
  return top;
}

/* Orders the search: lowest cost plus weighted estimate first, and among
   equals the one closer to done. */
static int64_t node_key(const Solver *s, int node) {
  int64_t f = (int64_t)s->cost[node] + (int64_t)s->weight * s->estimate[node];
  return f * ESTIMATE_RANGE + s->estimate[node];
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

static bool solver_init(Solver *s, const Game *game, SolverMode mode,
                        int node_limit) {
  s->box_count = game->box_count;
  /* With weight 1 and an estimate that never overshoots, the first solved
     position taken from the heap has the fewest pushes. Weight 2 leans on
     the estimate to finish sooner. */
  s->weight = mode == SOLVER_FEWEST_PUSHES ? 1 : 2;

  for (int y = 0; y < GAME_MAX_HEIGHT; y++) {
    for (int x = 0; x < W; x++) {
      Cell cell = game_cell(game, x, y);
      s->wall[y * W + x] = cell == CELL_VOID || cell == CELL_WALL;
      s->goal[y * W + x] = cell == CELL_GOAL || cell == CELL_BOX_ON_GOAL ||
                           cell == CELL_PLAYER_ON_GOAL;
    }
  }

  compute_distances(s);

  size_t per_node = (size_t)s->box_count * sizeof(uint16_t) + 48;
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
  s->estimate = malloc(n * sizeof(int));
  s->heap = malloc(n * sizeof(int));
  s->heap_key = malloc(n * sizeof(int64_t));
  s->heap_pos = malloc(n * sizeof(int));
  s->table = calloc(table_size, sizeof(int));

  return s->boxes != NULL && s->player != NULL && s->parent != NULL &&
         s->push_from != NULL && s->push_dir != NULL && s->cost != NULL &&
         s->estimate != NULL && s->heap != NULL && s->heap_key != NULL &&
         s->heap_pos != NULL && s->table != NULL;
}

static void solver_free(Solver *s) {
  free(s->boxes);
  free(s->player);
  free(s->parent);
  free(s->push_from);
  free(s->push_dir);
  free(s->cost);
  free(s->estimate);
  free(s->heap);
  free(s->heap_key);
  free(s->heap_pos);
  free(s->table);
  free(s);
}

/* Records that child is reached from node by pushing the box at box in
   direction d, if that is cheaper than any way found so far. */
static void relax(Solver *s, int node, int child, bool added, int box, int d,
                  int est) {
  int cost = s->cost[node] + 1;
  if (!added && (s->heap_pos[child] < 0 || cost >= s->cost[child])) {
    return;
  }

  s->parent[child] = node;
  s->push_from[child] = (uint16_t)box;
  s->push_dir[child] = (unsigned char)d;
  s->cost[child] = cost;

  if (added) {
    s->estimate[child] = est;
    heap_push(s, child, node_key(s, child));
  } else {
    heap_sift_up(s, s->heap_pos[child], child, node_key(s, child));
  }
}

/* Puts the start position in the heap. Returns false if the search is over
   before it starts: no solution can exist or memory ran out. */
static bool search_begin(Solver *s, const Game *game) {
  bool *occupied = s->occupied;
  uint16_t boxes[MAX_BOXES] = {0};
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
    return false;
  }

  int est = estimate(s, boxes, n);
  if (est < 0) {
    return false;
  }

  for (int i = 0; i < n; i++) {
    if (s->dist[boxes[i]] == NO_DIST) {
      return false;
    }
  }

  int start = game->player_y * W + game->player_x;
  uint16_t player = (uint16_t)reach(s, occupied, start, s->seen);
  int root = intern(s, boxes, player, &added);

  if (root < 0) {
    return false;
  }

  s->parent[root] = -1;
  s->cost[root] = 0;
  s->estimate[root] = est;
  heap_push(s, root, node_key(s, root));

  return true;
}

/* Best-first search over box pushes, expanding at most steps positions.
   Returns true once the search is over, with the solved node, or -1, in
   s->node. */
static bool search_steps(Solver *s, int steps) {
  bool *occupied = s->occupied;
  bool *seen = s->seen;
  uint16_t boxes[MAX_BOXES] = {0};
  uint16_t next[MAX_BOXES] = {0};
  int n = s->box_count;
  bool added = false;

  for (int step = 0; step < steps; step++) {
    if (s->heap_len == 0) {
      return true;
    }

    if (s->cancel != NULL && ++s->expanded % CANCEL_INTERVAL == 0 &&
        atomic_load(s->cancel)) {
      return true;
    }

    int node = heap_pop(s);
    memcpy(boxes, node_boxes(s, node), (size_t)n * sizeof(boxes[0]));

    bool solved = true;
    for (int i = 0; i < n && solved; i++) {
      solved = s->goal[boxes[i]];
    }

    if (solved) {
      s->node = node;
      return true;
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
        if (!seen[box - STEP[d]] || s->wall[target] || occupied[target] ||
            s->dist[target] == NO_DIST) {
          continue;
        }

        occupied[box] = false;
        occupied[target] = true;

        if (!freeze_deadlock(s, target)) {
          memcpy(next, boxes, (size_t)n * sizeof(next[0]));
          next[i] = (uint16_t)target;
          sort_boxes(next, n);
          uint16_t player = (uint16_t)reach(s, occupied, box, s->region);
          int child = intern(s, next, player, &added);

          if (child < 0) {
            return true;
          }

          /* A position already seen has its estimate stored, so the
             matching only runs for new ones. */
          int est = added ? estimate(s, next, n) : s->estimate[child];
          if (est >= 0) {
            relax(s, node, child, added, box, d, est);
          } else {
            /* Dead: leave it out of the heap so it is never expanded. */
            s->estimate[child] = -1;
            s->heap_pos[child] = -1;
          }
        }

        occupied[target] = false;
        occupied[box] = true;
      }
    }
  }

  return false;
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

SolverRun *solver_run_start(const Game *game, SolverMode mode, int node_limit,
                            const atomic_bool *cancel) {
  Solver *s = calloc(1, sizeof(*s));
  if (s == NULL) {
    return NULL;
  }

  s->cancel = cancel;
  s->start = *game;
  s->node = -1;
  s->finished = true;

  if (game_is_solved(game)) {
    s->trivial = true;
  } else if (game->box_count <= MAX_BOXES && node_limit > 0 &&
             solver_init(s, game, mode, node_limit) && search_begin(s, game)) {
    s->finished = false;
  }

  return s;
}

bool solver_run_step(SolverRun *run, int steps) {
  if (!run->finished) {
    run->finished = search_steps(run, steps);
  }

  return run->finished;
}

int solver_run_finish(SolverRun *run, Direction *out, int max) {
  while (!solver_run_step(run, INT_MAX)) {
  }

  int result = -1;
  if (run->trivial) {
    result = 0;
  } else if (run->node >= 0) {
    result = expand_moves(run, &run->start, run->node, out, max);
  }

  solver_free(run);

  return result;
}

void solver_run_cancel(SolverRun *run) {
  if (run != NULL) {
    solver_free(run);
  }
}

int solver_solve(const Game *game, Direction *out, int max, int node_limit) {
  return solver_search(game, SOLVER_FAST, out, max, node_limit, NULL);
}

int solver_search(const Game *game, SolverMode mode, Direction *out, int max,
                  int node_limit, const atomic_bool *cancel) {
  SolverRun *run = solver_run_start(game, mode, node_limit, cancel);
  if (run == NULL) {
    return -1;
  }

  return solver_run_finish(run, out, max);
}
