#include "font_data.h"
#include "game.h"
#include "levels.h"
#include "solver.h"
#include "sprites_data.h"

#include <math.h>
#include <raylib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
  WINDOW_WIDTH = 1024,
  WINDOW_HEIGHT = 768,
  HUD_TOP = 64,
  HUD_BOTTOM = 40,
  FONT_BASE = 16,
  BOARD_MARGIN = 24,
  MAX_TILE = 80,
  MIN_TILE = 4,
  QUEUE_MAX = 8192,
  EXPORT_MAX = (GAME_MAX_WIDTH + 1) * GAME_MAX_HEIGHT + 1,
};

static const float MOVE_DURATION = 0.09f;
static const float AUTO_MOVE_DURATION = 0.06f;
static const float HINT_DURATION = 6.0f;
static const float MESSAGE_DURATION = 2.5f;
static const float ZOOM_STEP = 1.15f;
static const float ZOOM_MIN = 0.25f;
static const float ZOOM_MAX = 4.0f;

static const Color COLOR_BACKGROUND = {88, 100, 108, 255};
static const Color COLOR_HUD = {34, 38, 48, 230};
static const Color COLOR_TARGET = {242, 176, 64, 255};
static const Color COLOR_SELECT = {255, 255, 255, 255};
static const Color COLOR_TEXT = {226, 230, 238, 255};
static const Color COLOR_TEXT_DIM = {150, 158, 176, 255};
static const Color COLOR_SOLVED = {110, 214, 132, 255};
static const Color COLOR_PANEL = {32, 35, 45, 255};
static const Color COLOR_PANEL_EDGE = {56, 61, 78, 255};

/* Regions of assets/sprites/sokoban_spritesheet.png (Kenney Sokoban pack). */
static const Rectangle SPRITE_FLOOR = {192, 528, 64, 64};
static const Rectangle SPRITE_GOAL_FLOOR = {320, 320, 64, 64};
static const Rectangle SPRITE_GOAL_MARK = {0, 576, 20, 20};
static const Rectangle SPRITE_WALL = {384, 320, 64, 64};
static const Rectangle SPRITE_BOX = {384, 192, 64, 64};
static const Rectangle SPRITE_BOX_DONE = {320, 128, 64, 64};

/* Idle frame followed by two walking frames, indexed by Direction. */
static const Rectangle SPRITE_PLAYER[4][3] = {
    {{554, 158, 42, 50}, {546, 350, 42, 50}, {546, 300, 42, 50}},
    {{558, 0, 42, 50}, {554, 208, 42, 50}, {557, 108, 42, 50}},
    {{543, 440, 45, 50}, {543, 490, 45, 50}, {538, 548, 45, 50}},
    {{512, 108, 45, 50}, {493, 548, 45, 50}, {448, 548, 45, 50}},
};

typedef struct {
  float tile;
  float x;
  float y;
} Board;

typedef struct {
  bool active;
  float t;
  float duration;
  Vector2 player_from;
  bool pushed;
  int box_x;
  int box_y;
  Vector2 box_from;
} Animation;

typedef struct {
  Game game;
  int level;
  Direction facing;
  Animation anim;
  bool all_done;
  bool show_help;
  bool instant;
  bool solved[LEVELS_MAX];

  Direction queue[QUEUE_MAX];
  int queue_len;
  int queue_pos;
  bool auto_solving;
  bool solve_pending;

  bool selected;
  int sel_x;
  int sel_y;
  GameMask targets;

  float zoom;
  Vector2 pan;

  char message[96];
  float message_time;
} App;

static Font ui_font;
static Texture2D sprites;

static float ease_out(float t) {
  return 1.0f - (1.0f - t) * (1.0f - t);
}

static Vector2 lerp2(Vector2 a, Vector2 b, float t) {
  return (Vector2){a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
}

static Vector2 cell_vec(int x, int y) {
  return (Vector2){(float)x, (float)y};
}

static Rectangle cell_rect(const Board *board, Vector2 cell, float inset) {
  return (Rectangle){board->x + cell.x * board->tile + inset,
                     board->y + cell.y * board->tile + inset,
                     board->tile - 2.0f * inset, board->tile - 2.0f * inset};
}

static Vector2 cell_center(const Board *board, Vector2 cell) {
  return (Vector2){board->x + (cell.x + 0.5f) * board->tile,
                   board->y + (cell.y + 0.5f) * board->tile};
}

static bool ctrl_down(void) {
  return IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
}

static bool shift_down(void) {
  return IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
}

static bool key_hit(int key) {
  return IsKeyPressed(key) || IsKeyPressedRepeat(key);
}

static void set_message(App *app, const char *text) {
  snprintf(app->message, sizeof app->message, "%s", text);
  app->message_time = MESSAGE_DURATION;
}

static Board layout_board(const App *app) {
  const Game *game = &app->game;
  float avail_w = (float)(GetScreenWidth() - 2 * BOARD_MARGIN);
  float avail_h =
      (float)(GetScreenHeight() - HUD_TOP - HUD_BOTTOM - 2 * BOARD_MARGIN);
  float fit =
      fminf(avail_w / (float)game->width, avail_h / (float)game->height);
  fit = fminf(fit, (float)MAX_TILE);
  float tile = fmaxf(floorf(fit * app->zoom), (float)MIN_TILE);

  Board board;
  board.tile = tile;
  board.x = floorf(((float)GetScreenWidth() - tile * (float)game->width) /
                       2.0f +
                   app->pan.x);
  board.y = floorf((float)(HUD_TOP + BOARD_MARGIN) +
                   (avail_h - tile * (float)game->height) / 2.0f + app->pan.y);
  return board;
}

static bool cell_at(const App *app, const Board *board, Vector2 point,
                    int *x, int *y) {
  float fx = floorf((point.x - board->x) / board->tile);
  float fy = floorf((point.y - board->y) / board->tile);
  if (fx < 0.0f || fy < 0.0f || fx >= (float)app->game.width ||
      fy >= (float)app->game.height) {
    return false;
  }
  *x = (int)fx;
  *y = (int)fy;
  return true;
}

static void draw_sprite(Rectangle src, Rectangle dest) {
  /* Inset the source by half a texel so bilinear filtering does not pick up
     neighbouring sprites in the sheet. */
  src.x += 0.5f;
  src.y += 0.5f;
  src.width -= 1.0f;
  src.height -= 1.0f;
  DrawTexturePro(sprites, src, dest, (Vector2){0.0f, 0.0f}, 0.0f, WHITE);
}

static void draw_goal(const Board *board, int x, int y, float time) {
  draw_sprite(SPRITE_GOAL_FLOOR, cell_rect(board, cell_vec(x, y), 0.0f));
  float pulse = 0.5f + 0.5f * sinf(time * 3.0f + (float)(x + y));
  float size = board->tile * (0.3f + 0.04f * pulse);
  Vector2 c = cell_center(board, cell_vec(x, y));
  draw_sprite(SPRITE_GOAL_MARK,
              (Rectangle){c.x - size / 2.0f, c.y - size / 2.0f, size, size});
}

static void draw_player(const App *app, const Board *board, Vector2 cell,
                        float bob) {
  int frame = 0;
  if (app->anim.active) {
    frame = 1 + app->game.moves % 2;
  }
  Rectangle src = SPRITE_PLAYER[app->facing][frame];
  float scale = board->tile / 64.0f;
  float w = src.width * scale;
  float h = src.height * scale;
  Vector2 c = cell_center(board, cell);
  c.y -= bob * board->tile * 0.04f;
  draw_sprite(src, (Rectangle){c.x - w / 2.0f, c.y - h / 2.0f, w, h});
}

static bool is_box_cell(Cell cell) {
  return cell == CELL_BOX || cell == CELL_BOX_ON_GOAL;
}

static void draw_selection(const App *app, const Board *board, float time) {
  const Game *game = &app->game;
  if (!app->selected) {
    return;
  }
  float pulse = 0.5f + 0.5f * sinf(time * 5.0f);
  for (int y = 0; y < game->height; y++) {
    for (int x = 0; x < game->width; x++) {
      if (!app->targets[y][x]) {
        continue;
      }
      Rectangle r = cell_rect(board, cell_vec(x, y), board->tile * 0.08f);
      DrawRectangleRounded(r, 0.25f, 6,
                           ColorAlpha(COLOR_TARGET, 0.22f + 0.1f * pulse));
    }
  }
  Rectangle r =
      cell_rect(board, cell_vec(app->sel_x, app->sel_y), -board->tile * 0.04f);
  DrawRectangleRoundedLinesEx(r, 0.2f, 6, fmaxf(2.0f, board->tile * 0.05f),
                              ColorAlpha(COLOR_SELECT, 0.6f + 0.4f * pulse));
}

static void draw_hover(const App *app, const Board *board) {
  int x = 0;
  int y = 0;
  if (!cell_at(app, board, GetMousePosition(), &x, &y)) {
    return;
  }
  Cell cell = game_cell(&app->game, x, y);
  if (cell == CELL_VOID || cell == CELL_WALL) {
    return;
  }
  Rectangle r = cell_rect(board, cell_vec(x, y), board->tile * 0.04f);
  DrawRectangleRoundedLinesEx(r, 0.2f, 6, fmaxf(1.0f, board->tile * 0.03f),
                              ColorAlpha(WHITE, 0.35f));
}

static void draw_board(const App *app, const Board *board, float time) {
  const Game *game = &app->game;
  float k = app->anim.active
                ? ease_out(app->anim.t / app->anim.duration)
                : 1.0f;

  for (int y = 0; y < game->height; y++) {
    for (int x = 0; x < game->width; x++) {
      Cell cell = game_cell(game, x, y);
      Rectangle r = cell_rect(board, cell_vec(x, y), 0.0f);
      if (cell == CELL_VOID) {
        continue;
      }
      if (cell == CELL_GOAL || cell == CELL_BOX_ON_GOAL ||
          cell == CELL_PLAYER_ON_GOAL) {
        draw_goal(board, x, y, time);
      } else if (cell != CELL_WALL) {
        draw_sprite(SPRITE_FLOOR, r);
      }
    }
  }

  draw_selection(app, board, time);
  draw_hover(app, board);

  for (int y = 0; y < game->height; y++) {
    for (int x = 0; x < game->width; x++) {
      Cell cell = game_cell(game, x, y);
      if (cell == CELL_WALL) {
        draw_sprite(SPRITE_WALL, cell_rect(board, cell_vec(x, y), 0.0f));
      }
      if (!is_box_cell(cell)) {
        continue;
      }
      Vector2 pos = cell_vec(x, y);
      bool moving = app->anim.active && app->anim.pushed &&
                    x == app->anim.box_x && y == app->anim.box_y;
      if (moving) {
        pos = lerp2(app->anim.box_from, pos, k);
      }
      bool done = cell == CELL_BOX_ON_GOAL && !moving;
      draw_sprite(done ? SPRITE_BOX_DONE : SPRITE_BOX,
                  cell_rect(board, pos, 0.0f));
    }
  }

  Vector2 player = cell_vec(game->player_x, game->player_y);
  float bob = 0.0f;
  if (app->anim.active) {
    player = lerp2(app->anim.player_from, player, k);
    bob = sinf(k * PI);
  }
  draw_player(app, board, player, bob);
}

static float text_width(const char *text, int scale) {
  return MeasureTextEx(ui_font, text, (float)(FONT_BASE * scale), (float)scale)
      .x;
}

static void draw_text(const char *text, float x, float y, int scale,
                      Color color) {
  DrawTextEx(ui_font, text, (Vector2){floorf(x), floorf(y)},
             (float)(FONT_BASE * scale), (float)scale, color);
}

static void draw_text_centered(const char *text, float y, int scale,
                               Color color) {
  draw_text(text, ((float)GetScreenWidth() - text_width(text, scale)) / 2.0f, y,
            scale, color);
}

static void draw_hud(const App *app) {
  const Game *game = &app->game;
  char level[32];
  char total[16];
  char stats[64];
  snprintf(level, sizeof level, "Level %d", app->level + 1);
  snprintf(total, sizeof total, "/ %d", levels_count());
  snprintf(stats, sizeof stats, "%d moves   %d pushes", game->moves,
           game->pushes);

  float screen_w = (float)GetScreenWidth();
  DrawRectangle(0, 0, GetScreenWidth(), HUD_TOP, COLOR_HUD);

  float y = (float)(HUD_TOP - FONT_BASE * 2) / 2.0f;
  float left = (float)BOARD_MARGIN;
  float right = screen_w - (float)BOARD_MARGIN;
  float x = left;
  draw_text(level, x, y, 2, COLOR_TEXT);
  x += text_width(level, 2) + 10.0f;
  draw_text(total, x, y, 2, COLOR_TEXT_DIM);
  x += text_width(total, 2) + 16.0f;
  if (app->solved[app->level]) {
    draw_text("solved", x, y + 8.0f, 1, COLOR_SOLVED);
    x += text_width("solved", 1) + 12.0f;
  }
  if (app->instant) {
    draw_text("instant", x, y + 8.0f, 1, COLOR_TEXT_DIM);
    x += text_width("instant", 1) + 12.0f;
  }

  int stats_scale = right - text_width(stats, 2) > x + 16.0f ? 2 : 1;
  float stats_y = stats_scale == 2 ? y : y + 8.0f;
  draw_text(stats, right - text_width(stats, stats_scale), stats_y,
            stats_scale, COLOR_TEXT_DIM);

  float bottom = (float)(GetScreenHeight() - HUD_BOTTOM) + 8.0f;
  if (app->message_time > 0.0f) {
    float alpha = fminf(1.0f, app->message_time / 0.5f);
    draw_text_centered(app->message, bottom, 1, ColorAlpha(COLOR_TEXT, alpha));
    return;
  }
  float t = (float)GetTime();
  if (t < HINT_DURATION && !app->show_help) {
    float alpha = fminf(1.0f, (HINT_DURATION - t) / 1.5f);
    draw_text_centered("Press ? for controls", bottom, 1,
                       ColorAlpha(COLOR_TEXT, alpha));
  }
}

static Rectangle draw_panel(float width, float height) {
  int w = GetScreenWidth();
  int h = GetScreenHeight();
  DrawRectangle(0, 0, w, h, ColorAlpha(BLACK, 0.5f));
  Rectangle panel = {floorf(((float)w - width) / 2.0f),
                     floorf(((float)h - height) / 2.0f), width, height};
  DrawRectangleRounded(panel, 0.06f, 8, COLOR_PANEL);
  DrawRectangleRoundedLinesEx(panel, 0.06f, 8, 2.0f, COLOR_PANEL_EDGE);
  return panel;
}

static void draw_help(void) {
  static const char *const ROWS[][2] = {
      {"Arrows, WASD, HJKL", "Move"},
      {"Left click", "Walk there, pick a box, push it"},
      {"U, Z, Ctrl+Z, Mouse 4", "Undo"},
      {"Ctrl+Shift+Z, Ctrl+R, Mouse 5", "Redo"},
      {"R", "Restart level"},
      {"N, P or ], [", "Next or previous level"},
      {"Ctrl+], Ctrl+[", "Next or previous unsolved level"},
      {"Tab", "Solve and play the solution"},
      {"I", "Toggle instant moves"},
      {"Wheel, = and -, 0", "Zoom in and out, reset view"},
      {"Right drag", "Pan the view"},
      {"Ctrl+V, Ctrl+C, drop file", "Import or export XSB levels"},
      {"F11", "Toggle fullscreen"},
      {"?  /  Esc", "Close this panel  /  Quit"},
  };
  enum { ROW_COUNT = sizeof ROWS / sizeof ROWS[0] };
  const float pad = 36.0f;
  const float gap = 28.0f;
  const float row_h = 24.0f;

  float key_w = 0.0f;
  float action_w = 0.0f;
  for (int i = 0; i < ROW_COUNT; i++) {
    key_w = fmaxf(key_w, text_width(ROWS[i][0], 1));
    action_w = fmaxf(action_w, text_width(ROWS[i][1], 1));
  }
  Rectangle panel = draw_panel(2.0f * pad + key_w + gap + action_w,
                               96.0f + row_h * (float)ROW_COUNT);

  draw_text_centered("Controls", panel.y + 24.0f, 2, COLOR_TEXT);
  for (int i = 0; i < ROW_COUNT; i++) {
    float y = panel.y + 76.0f + row_h * (float)i;
    draw_text(ROWS[i][0], panel.x + pad, y, 1, COLOR_TEXT);
    draw_text(ROWS[i][1], panel.x + pad + key_w + gap, y, 1, COLOR_TEXT_DIM);
  }
}

static void draw_complete(const App *app) {
  const char *title = app->all_done ? "All levels complete" : "Level complete";
  const char *prompt =
      app->all_done ? "Press Enter to play again" : "Press Enter to continue";
  char stats[64];
  snprintf(stats, sizeof stats, "%d moves   %d pushes", app->game.moves,
           app->game.pushes);

  float width = fmaxf(text_width(title, 3), text_width(stats, 2));
  width = fmaxf(460.0f, width + 80.0f);
  Rectangle panel = draw_panel(width, 200.0f);
  draw_text_centered(title, panel.y + 32.0f, 3, COLOR_TEXT);
  draw_text_centered(stats, panel.y + 104.0f, 2, COLOR_TEXT_DIM);
  draw_text_centered(prompt, panel.y + 152.0f, 1, COLOR_TEXT_DIM);
}

static void clear_queue(App *app) {
  app->queue_len = 0;
  app->queue_pos = 0;
  app->auto_solving = false;
  app->solve_pending = false;
}

static void clear_selection(App *app) {
  app->selected = false;
}

static void stop_actions(App *app) {
  clear_queue(app);
  clear_selection(app);
  app->anim.active = false;
}

static bool queue_running(const App *app) {
  return app->queue_pos < app->queue_len;
}

static bool level_complete(const App *app) {
  return game_is_solved(&app->game) && !app->anim.active &&
         !queue_running(app);
}

static void load_level(App *app, int level) {
  const char *err = NULL;
  if (!game_load(&app->game, levels_get(level), &err)) {
    fprintf(stderr, "sokobani: level %d is invalid: %s\n", level + 1, err);
    CloseWindow();
    exit(EXIT_FAILURE);
  }
  app->level = level;
  app->facing = DIR_DOWN;
  app->all_done = false;
  app->show_help = false;
  app->zoom = 1.0f;
  app->pan = (Vector2){0.0f, 0.0f};
  memset(&app->anim, 0, sizeof app->anim);
  stop_actions(app);
}

static void step_level(App *app, int delta, bool unsolved_only) {
  int count = levels_count();
  for (int i = 1; i <= count; i++) {
    int level = ((app->level + delta * i) % count + count) % count;
    if (!unsolved_only || !app->solved[level]) {
      load_level(app, level);
      return;
    }
  }
  set_message(app, "Every level is solved");
}

static bool read_direction(Direction *dir) {
  static const int KEYS[4][3] = {
      {KEY_UP, KEY_W, KEY_K},
      {KEY_DOWN, KEY_S, KEY_J},
      {KEY_LEFT, KEY_A, KEY_H},
      {KEY_RIGHT, KEY_D, KEY_L},
  };
  if (ctrl_down()) {
    return false;
  }
  for (int d = 0; d < 4; d++) {
    for (int k = 0; k < 3; k++) {
      if (key_hit(KEYS[d][k])) {
        *dir = (Direction)d;
        return true;
      }
    }
  }
  return false;
}

static bool try_move(App *app, Direction dir) {
  Game *game = &app->game;
  Vector2 from = cell_vec(game->player_x, game->player_y);
  app->facing = dir;

  MoveResult result = game_move(game, dir);
  if (result == MOVE_BLOCKED) {
    return false;
  }
  if (app->instant) {
    app->anim.active = false;
    return true;
  }
  app->anim.active = true;
  app->anim.t = 0.0f;
  app->anim.duration = queue_running(app) ? AUTO_MOVE_DURATION : MOVE_DURATION;
  app->anim.player_from = from;
  app->anim.pushed = result == MOVE_PUSH;
  if (app->anim.pushed) {
    int dx = game->player_x - (int)from.x;
    int dy = game->player_y - (int)from.y;
    app->anim.box_x = game->player_x + dx;
    app->anim.box_y = game->player_y + dy;
    app->anim.box_from = cell_vec(game->player_x, game->player_y);
  }
  return true;
}

static void start_queue(App *app, int len) {
  app->queue_pos = 0;
  app->queue_len = len > 0 ? len : 0;
}

static void run_queue(App *app) {
  while (queue_running(app) && !app->anim.active) {
    if (!try_move(app, app->queue[app->queue_pos++])) {
      clear_queue(app);
      return;
    }
    if (!app->instant) {
      break;
    }
  }
  if (!queue_running(app)) {
    app->auto_solving = false;
  }
}

static void run_solver(App *app) {
  app->solve_pending = false;
  int len = solver_solve(&app->game, app->queue, QUEUE_MAX,
                         SOLVER_DEFAULT_NODES);
  if (len <= 0) {
    set_message(app, "No solution found from this position");
    return;
  }
  start_queue(app, len);
  app->auto_solving = true;
  set_message(app, TextFormat("Playing solution: %d moves", len));
}

static void toggle_solver(App *app) {
  if (app->auto_solving || app->solve_pending) {
    clear_queue(app);
    set_message(app, "Solution stopped");
    return;
  }
  if (game_is_solved(&app->game)) {
    return;
  }
  clear_selection(app);
  clear_queue(app);
  app->solve_pending = true;
  set_message(app, "Solving...");
}

static void handle_click(App *app, int x, int y) {
  Game *game = &app->game;
  Cell cell = game_cell(game, x, y);

  if (app->selected && app->targets[y][x]) {
    int len = game_push_path(game, app->sel_x, app->sel_y, x, y, app->queue,
                             QUEUE_MAX);
    clear_selection(app);
    clear_queue(app);
    start_queue(app, len);
    return;
  }
  if (is_box_cell(cell)) {
    bool same = app->selected && app->sel_x == x && app->sel_y == y;
    clear_selection(app);
    if (same) {
      return;
    }
    game_push_targets(game, x, y, app->targets);
    app->selected = true;
    app->sel_x = x;
    app->sel_y = y;
    return;
  }
  clear_selection(app);
  if (cell == CELL_FLOOR || cell == CELL_GOAL) {
    clear_queue(app);
    start_queue(app, game_walk_path(game, x, y, app->queue, QUEUE_MAX));
  }
}

static void import_text(App *app, const char *text) {
  int first = 0;
  int added = levels_import(text, &first);
  if (added == 0) {
    set_message(app, "No new levels found");
    return;
  }
  load_level(app, first);
  set_message(app, TextFormat("Imported %d level%s", added,
                              added == 1 ? "" : "s"));
}

static void export_level(App *app) {
  char buf[EXPORT_MAX];
  if (game_export(&app->game, buf, sizeof buf)) {
    SetClipboardText(buf);
    set_message(app, "Level copied to clipboard");
  }
}

static void import_dropped_files(App *app) {
  FilePathList files = LoadDroppedFiles();
  for (unsigned int i = 0; i < files.count; i++) {
    char *text = LoadFileText(files.paths[i]);
    if (text != NULL) {
      import_text(app, text);
      UnloadFileText(text);
    }
  }
  UnloadDroppedFiles(files);
}

static void set_zoom(App *app, float zoom) {
  zoom = fminf(fmaxf(zoom, ZOOM_MIN), ZOOM_MAX);
  app->pan.x *= zoom / app->zoom;
  app->pan.y *= zoom / app->zoom;
  app->zoom = zoom;
}

static void update_view(App *app) {
  float wheel = GetMouseWheelMove();
  if (wheel > 0.0f || key_hit(KEY_EQUAL) || key_hit(KEY_KP_ADD)) {
    set_zoom(app, app->zoom * ZOOM_STEP);
  } else if (wheel < 0.0f || key_hit(KEY_MINUS) ||
             key_hit(KEY_KP_SUBTRACT)) {
    set_zoom(app, app->zoom / ZOOM_STEP);
  }
  if (IsKeyPressed(KEY_ZERO)) {
    app->zoom = 1.0f;
    app->pan = (Vector2){0.0f, 0.0f};
  }
  if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) {
    Vector2 delta = GetMouseDelta();
    app->pan.x += delta.x;
    app->pan.y += delta.y;
  }
}

static bool undo_pressed(void) {
  if (IsMouseButtonPressed(MOUSE_BUTTON_SIDE) ||
      IsMouseButtonPressed(MOUSE_BUTTON_BACK)) {
    return true;
  }
  if (ctrl_down()) {
    return !shift_down() && key_hit(KEY_Z);
  }
  return key_hit(KEY_U) || key_hit(KEY_Z) || key_hit(KEY_BACKSPACE);
}

static bool redo_pressed(void) {
  if (IsMouseButtonPressed(MOUSE_BUTTON_EXTRA) ||
      IsMouseButtonPressed(MOUSE_BUTTON_FORWARD)) {
    return true;
  }
  return ctrl_down() &&
         ((shift_down() && key_hit(KEY_Z)) || key_hit(KEY_R) || key_hit(KEY_Y));
}

/* Keys that work whether or not the level is complete. Returns true if the
   level changed. */
static bool update_commands(App *app) {
  int level = app->level;
  bool ctrl = ctrl_down();

  if (IsKeyPressed(KEY_I) && !ctrl) {
    app->instant = !app->instant;
    set_message(app, app->instant ? "Instant moves on" : "Instant moves off");
  }
  if (ctrl && IsKeyPressed(KEY_V)) {
    import_text(app, GetClipboardText());
  } else if (ctrl && IsKeyPressed(KEY_C)) {
    export_level(app);
  } else if (IsKeyPressed(KEY_RIGHT_BRACKET)) {
    step_level(app, 1, ctrl);
  } else if (IsKeyPressed(KEY_LEFT_BRACKET)) {
    step_level(app, -1, ctrl);
  } else if (IsKeyPressed(KEY_N) && !ctrl) {
    step_level(app, 1, false);
  } else if (IsKeyPressed(KEY_P) && !ctrl) {
    step_level(app, -1, false);
  } else if (IsKeyPressed(KEY_R) && !ctrl) {
    load_level(app, app->level);
  } else if (redo_pressed()) {
    stop_actions(app);
    game_redo(&app->game);
  } else if (undo_pressed()) {
    stop_actions(app);
    game_undo(&app->game);
  } else if (IsKeyPressed(KEY_TAB)) {
    toggle_solver(app);
  }
  if (IsFileDropped()) {
    import_dropped_files(app);
  }
  return app->level != level;
}

static void update(App *app, float dt) {
  if (IsKeyPressed(KEY_F11)) {
    ToggleBorderlessWindowed();
  }
  if (IsKeyPressed(KEY_SLASH) || IsKeyPressed(KEY_F1)) {
    app->show_help = !app->show_help;
  }
  if (app->show_help) {
    if (IsKeyPressed(KEY_ESCAPE)) {
      app->show_help = false;
    }
    return;
  }

  if (app->message_time > 0.0f) {
    app->message_time -= dt;
  }
  if (app->anim.active) {
    app->anim.t += dt;
    if (app->anim.t >= app->anim.duration) {
      app->anim.active = false;
    }
  }
  if (app->solve_pending) {
    run_solver(app);
  }

  update_view(app);
  if (update_commands(app)) {
    return;
  }

  if (level_complete(app)) {
    app->solved[app->level] = true;
    app->all_done = app->level + 1 >= levels_count();
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE) ||
        IsKeyPressed(KEY_KP_ENTER)) {
      load_level(app, (app->level + 1) % levels_count());
    }
    return;
  }

  Direction dir;
  if (read_direction(&dir)) {
    stop_actions(app);
    try_move(app, dir);
    return;
  }
  if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
    Board board = layout_board(app);
    int x = 0;
    int y = 0;
    if (cell_at(app, &board, GetMousePosition(), &x, &y)) {
      handle_click(app, x, y);
    } else {
      clear_selection(app);
    }
  }
  run_queue(app);
}

static void usage(FILE *stream) {
  fprintf(stream,
          "usage: sokobani [LEVEL | FILE.xsb]\n"
          "Push every box onto a goal. LEVEL is 1-%d (default 1). A FILE is\n"
          "read as XSB levels and play starts at its first level.\n",
          levels_count());
}

int main(int argc, char **argv) {
  static App app;
  int level = 0;
  const char *import_path = NULL;

  if (argc > 2) {
    usage(stderr);
    return EXIT_FAILURE;
  }
  if (argc == 2) {
    if (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0) {
      usage(stdout);
      return EXIT_SUCCESS;
    }
    char *end = NULL;
    long n = strtol(argv[1], &end, 10);
    if (end != argv[1] && *end == '\0') {
      if (n < 1 || n > levels_count()) {
        usage(stderr);
        return EXIT_FAILURE;
      }
      level = (int)n - 1;
    } else {
      import_path = argv[1];
    }
  }

  SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT);
  SetTraceLogLevel(LOG_ERROR);
  InitWindow(WINDOW_WIDTH, WINDOW_HEIGHT, "Sokobani");
  SetWindowMinSize(640, 480);
  SetTargetFPS(60);
  SetExitKey(KEY_NULL);

  ui_font = LoadFontFromMemory(".ttf", FONT_DATA, (int)sizeof FONT_DATA,
                               FONT_BASE, NULL, 0);
  SetTextureFilter(ui_font.texture, TEXTURE_FILTER_POINT);
  Image sheet =
      LoadImageFromMemory(".png", SPRITES_DATA, (int)sizeof SPRITES_DATA);
  sprites = LoadTextureFromImage(sheet);
  UnloadImage(sheet);
  SetTextureFilter(sprites, TEXTURE_FILTER_BILINEAR);

  load_level(&app, level);
  if (import_path != NULL) {
    char *text = LoadFileText(import_path);
    if (text == NULL) {
      fprintf(stderr, "sokobani: cannot read %s\n", import_path);
      CloseWindow();
      return EXIT_FAILURE;
    }
    import_text(&app, text);
    UnloadFileText(text);
  }

  while (!WindowShouldClose()) {
    if (IsKeyPressed(KEY_ESCAPE) && !app.show_help) {
      break;
    }
    update(&app, GetFrameTime());

    Board board = layout_board(&app);
    BeginDrawing();
    ClearBackground(COLOR_BACKGROUND);
    draw_board(&app, &board, (float)GetTime());
    draw_hud(&app);
    if (app.show_help) {
      draw_help();
    } else if (level_complete(&app)) {
      draw_complete(&app);
    }
    EndDrawing();
  }

  UnloadTexture(sprites);
  UnloadFont(ui_font);
  CloseWindow();
  levels_free();
  return EXIT_SUCCESS;
}
