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
  MIN_WIDTH = 800,
  MIN_HEIGHT = 600,
  HUD_TOP = 88,
  HUD_BOTTOM = 64,
  BOARD_MARGIN = 24,
  MAX_TILE = 80,
  MIN_TILE = 4,
  QUEUE_MAX = 8192,
  EXPORT_MAX = (GAME_MAX_WIDTH + 1) * GAME_MAX_HEIGHT + 1,
  FONT_COUNT = 4,
};

static const float MOVE_DURATION = 0.09f;
static const float AUTO_MOVE_DURATION = 0.06f;
static const float MESSAGE_DURATION = 2.5f;
static const float ZOOM_STEP = 1.15f;
static const float ZOOM_MIN = 0.25f;
static const float ZOOM_MAX = 4.0f;

static const float TEXT_SMALL = 14.0f;
static const float TEXT_BODY = 18.0f;
static const float TEXT_VALUE = 26.0f;
static const float TEXT_TITLE = 40.0f;

static const Color COLOR_BG_TOP = {84, 104, 116, 255};
static const Color COLOR_BG_BOTTOM = {50, 62, 74, 255};
static const Color COLOR_CARD = {28, 34, 44, 215};
static const Color COLOR_PANEL = {36, 42, 54, 255};
static const Color COLOR_PANEL_EDGE = {66, 75, 94, 255};
static const Color COLOR_TEXT = {240, 243, 248, 255};
static const Color COLOR_MUTED = {150, 162, 180, 255};
static const Color COLOR_ACCENT = {246, 170, 60, 255};
static const Color COLOR_SUCCESS = {98, 206, 120, 255};
static const Color COLOR_KEY_FACE = {236, 239, 244, 255};
static const Color COLOR_KEY_EDGE = {160, 168, 182, 255};
static const Color COLOR_KEY_TEXT = {44, 50, 62, 255};
static const Color COLOR_SHADOW = {0, 0, 0, 70};

/* Regions of assets/sprites/sokoban_spritesheet.png (Kenney Sokoban pack). */
static const Rectangle SPRITE_FLOOR = {192, 528, 64, 64};
static const Rectangle SPRITE_GOAL_FLOOR = {320, 320, 64, 64};
static const Rectangle SPRITE_GOAL_MARK = {0, 576, 20, 20};
static const Rectangle SPRITE_WALL = {384, 320, 64, 64};
static const Rectangle SPRITE_BOX = {384, 192, 64, 64};
static const Rectangle SPRITE_BOX_DONE = {384, 0, 64, 64};

/* Idle frame followed by two walking frames, indexed by Direction. */
static const Rectangle SPRITE_PLAYER[4][3] = {
    {{554, 158, 42, 50}, {546, 350, 42, 50}, {546, 300, 42, 50}},
    {{558, 0, 42, 50}, {554, 208, 42, 50}, {557, 108, 42, 50}},
    {{543, 440, 45, 50}, {543, 490, 45, 50}, {538, 548, 45, 50}},
    {{512, 108, 45, 50}, {493, 548, 45, 50}, {448, 548, 45, 50}},
};

/* UTF-8 for the arrow keys and the check mark. */
#define ARROWS "\xE2\x86\x90 \xE2\x86\x91 \xE2\x86\x93 \xE2\x86\x92"
#define CHECK "\xE2\x9C\x93"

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

static const int FONT_PX[FONT_COUNT] = {18, 28, 40, 56};
static Font fonts[FONT_COUNT];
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

static Rectangle offset_rect(Rectangle r, float dx, float dy) {
  return (Rectangle){r.x + dx, r.y + dy, r.width, r.height};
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

/* ---- Text and widgets --------------------------------------------------- */

static void load_fonts(void) {
  int codepoints[95 + 5];
  int count = 0;
  for (int c = 32; c < 127; c++) {
    codepoints[count++] = c;
  }
  codepoints[count++] = 0x2190;
  codepoints[count++] = 0x2191;
  codepoints[count++] = 0x2192;
  codepoints[count++] = 0x2193;
  codepoints[count++] = 0x2713;
  for (int i = 0; i < FONT_COUNT; i++) {
    fonts[i] = LoadFontFromMemory(".ttf", FONT_DATA, (int)sizeof FONT_DATA,
                                  FONT_PX[i], codepoints, count);
    SetTextureFilter(fonts[i].texture, TEXTURE_FILTER_BILINEAR);
  }
}

static void unload_fonts(void) {
  for (int i = 0; i < FONT_COUNT; i++) {
    UnloadFont(fonts[i]);
  }
}

/* The smallest loaded font at least as large as size, so text is only ever
   scaled down. */
static Font font_for(float size) {
  for (int i = 0; i < FONT_COUNT; i++) {
    if ((float)FONT_PX[i] >= size) {
      return fonts[i];
    }
  }
  return fonts[FONT_COUNT - 1];
}

static float text_width(const char *text, float size) {
  return MeasureTextEx(font_for(size), text, size, 0.0f).x;
}

static void draw_text(const char *text, float x, float y, float size,
                      Color color) {
  DrawTextEx(font_for(size), text, (Vector2){roundf(x), roundf(y)}, size, 0.0f,
             color);
}

static void draw_text_centered(const char *text, float cx, float y, float size,
                               Color color) {
  draw_text(text, cx - text_width(text, size) / 2.0f, y, size, color);
}

/* raylib takes a roundness relative to the shorter side; the helpers below
   take a corner radius in pixels instead. */
static float roundness(Rectangle r, float radius) {
  float side = fminf(r.width, r.height);
  return side > 0.0f ? fminf(1.0f, 2.0f * radius / side) : 0.0f;
}

static void fill_rounded(Rectangle r, float radius, Color color) {
  DrawRectangleRounded(r, roundness(r, radius), 8, color);
}

static void stroke_rounded(Rectangle r, float radius, float thick,
                           Color color) {
  DrawRectangleRoundedLinesEx(r, roundness(r, radius), 8, thick, color);
}

static void draw_card(Rectangle r, Color color) {
  fill_rounded(offset_rect(r, 0.0f, 3.0f), 12.0f, COLOR_SHADOW);
  fill_rounded(r, 12.0f, color);
}

static float key_width(const char *label) {
  float h = TEXT_SMALL + 12.0f;
  return fmaxf(h, text_width(label, TEXT_SMALL) + 16.0f);
}

/* A keyboard key cap. Returns its width. */
static float draw_key(const char *label, float x, float y, float alpha) {
  float h = TEXT_SMALL + 12.0f;
  float w = key_width(label);
  Rectangle face = {x, y, w, h};
  fill_rounded(offset_rect(face, 0.0f, 3.0f), 6.0f,
               ColorAlpha(COLOR_KEY_EDGE, alpha));
  fill_rounded(face, 6.0f, ColorAlpha(COLOR_KEY_FACE, alpha));
  draw_text_centered(label, x + w / 2.0f, y + 6.0f, TEXT_SMALL,
                     ColorAlpha(COLOR_KEY_TEXT, alpha));
  return w;
}

/* A rounded label such as "SOLVED". Returns its width. */
static float draw_chip(const char *label, float x, float y, Color color) {
  float w = text_width(label, TEXT_SMALL) + 20.0f;
  Rectangle r = {x, y, w, TEXT_SMALL + 12.0f};
  fill_rounded(r, r.height / 2.0f, ColorAlpha(color, 0.18f));
  stroke_rounded(r, r.height / 2.0f, 1.5f, ColorAlpha(color, 0.8f));
  draw_text(label, x + 10.0f, y + 6.0f, TEXT_SMALL, color);
  return w;
}

/* ---- Board -------------------------------------------------------------- */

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
  board.x =
      floorf(((float)GetScreenWidth() - tile * (float)game->width) / 2.0f +
             app->pan.x);
  board.y = floorf((float)(HUD_TOP + BOARD_MARGIN) +
                   (avail_h - tile * (float)game->height) / 2.0f + app->pan.y);
  return board;
}

static bool cell_at(const App *app, const Board *board, Vector2 point, int *x,
                    int *y) {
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

static bool is_box_cell(Cell cell) {
  return cell == CELL_BOX || cell == CELL_BOX_ON_GOAL;
}

static bool is_goal_cell(Cell cell) {
  return cell == CELL_GOAL || cell == CELL_BOX_ON_GOAL ||
         cell == CELL_PLAYER_ON_GOAL;
}

static void draw_goal(const Board *board, int x, int y, float time) {
  draw_sprite(SPRITE_GOAL_FLOOR, cell_rect(board, cell_vec(x, y), 0.0f));
  float pulse = 0.5f + 0.5f * sinf(time * 3.0f + (float)(x + y));
  float size = board->tile * (0.3f + 0.04f * pulse);
  Vector2 c = cell_center(board, cell_vec(x, y));
  draw_sprite(SPRITE_GOAL_MARK,
              (Rectangle){c.x - size / 2.0f, c.y - size / 2.0f, size, size});
}

/* Soft shadow cast down and to the right by a raised tile. */
static void draw_tile_shadow(const Board *board, Vector2 cell, float inset) {
  Rectangle r = cell_rect(board, cell, inset);
  r = offset_rect(r, board->tile * 0.05f, board->tile * 0.09f);
  fill_rounded(r, board->tile * 0.12f, COLOR_SHADOW);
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
  DrawEllipse((int)c.x, (int)(c.y + h * 0.42f), w * 0.36f, h * 0.1f,
              COLOR_SHADOW);
  c.y -= bob * board->tile * 0.05f;
  draw_sprite(src, (Rectangle){c.x - w / 2.0f, c.y - h / 2.0f, w, h});
}

static void draw_targets(const App *app, const Board *board, float time) {
  const Game *game = &app->game;
  float pulse = 0.5f + 0.5f * sinf(time * 5.0f);
  for (int y = 0; y < game->height; y++) {
    for (int x = 0; x < game->width; x++) {
      if (!app->targets[y][x]) {
        continue;
      }
      Rectangle r = cell_rect(board, cell_vec(x, y), board->tile * 0.1f);
      float radius = board->tile * 0.14f;
      fill_rounded(r, radius, ColorAlpha(COLOR_ACCENT, 0.2f + 0.12f * pulse));
      stroke_rounded(r, radius, fmaxf(1.5f, board->tile * 0.035f),
                     ColorAlpha(COLOR_ACCENT, 0.85f));
      Vector2 c = cell_center(board, cell_vec(x, y));
      DrawCircleV(c, board->tile * 0.07f, ColorAlpha(COLOR_ACCENT, 0.9f));
    }
  }
}

static void draw_selection_outline(const App *app, const Board *board,
                                   float time) {
  float pulse = 0.5f + 0.5f * sinf(time * 5.0f);
  Rectangle r =
      cell_rect(board, cell_vec(app->sel_x, app->sel_y), -board->tile * 0.04f);
  stroke_rounded(r, board->tile * 0.16f, fmaxf(2.5f, board->tile * 0.06f),
                 ColorAlpha(COLOR_ACCENT, 0.65f + 0.35f * pulse));
}

static bool hover_cell(const App *app, const Board *board, int *x, int *y) {
  if (!cell_at(app, board, GetMousePosition(), x, y)) {
    return false;
  }
  Cell cell = game_cell(&app->game, *x, *y);
  return cell != CELL_VOID && cell != CELL_WALL;
}

static void draw_hover(const App *app, const Board *board) {
  int x = 0;
  int y = 0;
  if (!hover_cell(app, board, &x, &y)) {
    return;
  }
  Rectangle r = cell_rect(board, cell_vec(x, y), board->tile * 0.05f);
  stroke_rounded(r, board->tile * 0.14f, fmaxf(1.5f, board->tile * 0.03f),
                 ColorAlpha(WHITE, 0.45f));
}

static void draw_board(const App *app, const Board *board, float time) {
  const Game *game = &app->game;
  float k =
      app->anim.active ? ease_out(app->anim.t / app->anim.duration) : 1.0f;

  for (int y = 0; y < game->height; y++) {
    for (int x = 0; x < game->width; x++) {
      Cell cell = game_cell(game, x, y);
      if (cell == CELL_VOID || cell == CELL_WALL) {
        continue;
      }
      if (is_goal_cell(cell)) {
        draw_goal(board, x, y, time);
      } else {
        draw_sprite(SPRITE_FLOOR, cell_rect(board, cell_vec(x, y), 0.0f));
      }
    }
  }

  if (app->selected) {
    draw_targets(app, board, time);
  }
  draw_hover(app, board);

  /* Shadows first so no shadow is drawn over a neighbouring wall or box. */
  for (int y = 0; y < game->height; y++) {
    for (int x = 0; x < game->width; x++) {
      Cell cell = game_cell(game, x, y);
      if (cell == CELL_WALL) {
        draw_tile_shadow(board, cell_vec(x, y), 0.0f);
      } else if (is_box_cell(cell)) {
        draw_tile_shadow(board, cell_vec(x, y), board->tile * 0.04f);
      }
    }
  }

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

  if (app->selected) {
    draw_selection_outline(app, board, time);
  }

  Vector2 player = cell_vec(game->player_x, game->player_y);
  float bob = 0.0f;
  if (app->anim.active) {
    player = lerp2(app->anim.player_from, player, k);
    bob = sinf(k * PI);
  }
  draw_player(app, board, player, bob);
}

/* ---- HUD and panels ----------------------------------------------------- */

static void draw_background(void) {
  DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight(),
                         COLOR_BG_TOP, COLOR_BG_BOTTOM);
}

/* A card with a small caption above a large value. Returns its width. */
static float stat_card_width(const char *label, const char *value) {
  return fmaxf(text_width(label, TEXT_SMALL), text_width(value, TEXT_VALUE)) +
         32.0f;
}

static void draw_stat_card(float x, float y, const char *label,
                           const char *value, Color value_color) {
  float w = stat_card_width(label, value);
  draw_card((Rectangle){x, y, w, 56.0f}, COLOR_CARD);
  draw_text(label, x + 16.0f, y + 7.0f, TEXT_SMALL, COLOR_MUTED);
  draw_text(value, x + 16.0f, y + 23.0f, TEXT_VALUE, value_color);
}

static void draw_hud(const App *app) {
  const Game *game = &app->game;
  const float top = 16.0f;
  const float gap = 10.0f;
  char value[32];

  float x = (float)BOARD_MARGIN;
  snprintf(value, sizeof value, "%d / %d", app->level + 1, levels_count());
  draw_stat_card(x, top, "LEVEL", value, COLOR_TEXT);
  x += stat_card_width("LEVEL", value) + gap + 4.0f;

  float chip_y = top + 15.0f;
  if (app->solved[app->level]) {
    x += draw_chip(CHECK " SOLVED", x, chip_y, COLOR_SUCCESS) + 8.0f;
  }
  if (app->solve_pending) {
    x += draw_chip("SOLVING...", x, chip_y, COLOR_ACCENT) + 8.0f;
  } else if (app->auto_solving) {
    x += draw_chip("AUTO-PLAY", x, chip_y, COLOR_ACCENT) + 8.0f;
  }
  if (app->instant) {
    draw_chip("INSTANT", x, chip_y, COLOR_MUTED);
  }

  char moves[16];
  char pushes[16];
  char goals[16];
  snprintf(moves, sizeof moves, "%d", game->moves);
  snprintf(pushes, sizeof pushes, "%d", game->pushes);
  snprintf(goals, sizeof goals, "%d / %d", game_boxes_on_goal(game),
           game->box_count);
  bool complete = game_is_solved(game);

  float right = (float)(GetScreenWidth() - BOARD_MARGIN);
  right -= stat_card_width("PUSHES", pushes);
  draw_stat_card(right, top, "PUSHES", pushes, COLOR_TEXT);
  right -= gap + stat_card_width("MOVES", moves);
  draw_stat_card(right, top, "MOVES", moves, COLOR_TEXT);
  right -= gap + stat_card_width("BOXES", goals);
  draw_stat_card(right, top, "BOXES", goals,
                 complete ? COLOR_SUCCESS : COLOR_TEXT);
}

typedef struct {
  const char *key;
  const char *action;
} Hint;

static float hint_row_width(const Hint *hints, int count) {
  float w = 0.0f;
  for (int i = 0; i < count; i++) {
    w += key_width(hints[i].key) + 8.0f +
         text_width(hints[i].action, TEXT_SMALL);
    if (i + 1 < count) {
      w += 22.0f;
    }
  }
  return w;
}

static void draw_hint_row(const Hint *hints, int count, float cx, float y,
                          float alpha) {
  float x = cx - hint_row_width(hints, count) / 2.0f;
  for (int i = 0; i < count; i++) {
    x += draw_key(hints[i].key, x, y, alpha) + 8.0f;
    draw_text(hints[i].action, x, y + 6.0f, TEXT_SMALL,
              ColorAlpha(COLOR_TEXT, 0.9f * alpha));
    x += text_width(hints[i].action, TEXT_SMALL) + 22.0f;
  }
}

static void draw_footer(const App *app) {
  static const Hint HINTS[] = {
      {"?", "Controls"}, {"Z", "Undo"}, {"R", "Restart"}, {"Tab", "Solve"}};
  float cx = (float)GetScreenWidth() / 2.0f;
  float bottom = (float)GetScreenHeight();
  draw_hint_row(HINTS, (int)(sizeof HINTS / sizeof HINTS[0]), cx,
                bottom - 42.0f, 0.85f);

  if (app->message_time > 0.0f) {
    float alpha = fminf(1.0f, app->message_time / 0.4f);
    float w = text_width(app->message, TEXT_BODY) + 40.0f;
    Rectangle r = {cx - w / 2.0f, bottom - (float)HUD_BOTTOM - 46.0f, w,
                   TEXT_BODY + 18.0f};
    fill_rounded(offset_rect(r, 0.0f, 3.0f), r.height / 2.0f,
                 ColorAlpha(COLOR_SHADOW, alpha));
    fill_rounded(r, r.height / 2.0f, ColorAlpha(COLOR_PANEL, 0.95f * alpha));
    draw_text_centered(app->message, cx, r.y + 9.0f, TEXT_BODY,
                       ColorAlpha(COLOR_TEXT, alpha));
  }
}

static Rectangle draw_panel(float width, float height) {
  int w = GetScreenWidth();
  int h = GetScreenHeight();
  DrawRectangle(0, 0, w, h, ColorAlpha(BLACK, 0.55f));
  Rectangle panel = {floorf(((float)w - width) / 2.0f),
                     floorf(((float)h - height) / 2.0f), width, height};
  fill_rounded(offset_rect(panel, 0.0f, 8.0f), 20.0f, ColorAlpha(BLACK, 0.35f));
  fill_rounded(panel, 20.0f, COLOR_PANEL);
  stroke_rounded(panel, 20.0f, 2.0f, COLOR_PANEL_EDGE);
  return panel;
}

typedef struct {
  const char *keys[2];
  const char *action;
} HelpRow;

typedef struct {
  const char *title;
  const HelpRow *rows;
  int count;
} HelpSection;

static float help_keys_width(const HelpRow *row) {
  float w = 0.0f;
  for (int k = 0; k < 2 && row->keys[k] != NULL; k++) {
    w += key_width(row->keys[k]) + 6.0f;
  }
  return w;
}

static float help_column_height(const HelpSection *sections, int count) {
  float h = 0.0f;
  for (int s = 0; s < count; s++) {
    h += 30.0f + 32.0f * (float)sections[s].count;
    if (s + 1 < count) {
      h += 14.0f;
    }
  }
  return h;
}

static float help_column_width(const HelpSection *sections, int count,
                               float *keys_w) {
  float action_w = 0.0f;
  *keys_w = 0.0f;
  for (int s = 0; s < count; s++) {
    for (int i = 0; i < sections[s].count; i++) {
      *keys_w = fmaxf(*keys_w, help_keys_width(&sections[s].rows[i]));
      action_w =
          fmaxf(action_w, text_width(sections[s].rows[i].action, TEXT_BODY));
    }
  }
  return *keys_w + 12.0f + action_w;
}

static void draw_help_column(const HelpSection *sections, int count, float x,
                             float y, float keys_w) {
  for (int s = 0; s < count; s++) {
    draw_text(sections[s].title, x, y, TEXT_SMALL, COLOR_ACCENT);
    y += 30.0f;
    for (int i = 0; i < sections[s].count; i++) {
      const HelpRow *row = &sections[s].rows[i];
      float kx = x;
      for (int k = 0; k < 2 && row->keys[k] != NULL; k++) {
        kx += draw_key(row->keys[k], kx, y, 1.0f) + 6.0f;
      }
      draw_text(row->action, x + keys_w + 12.0f, y + 4.0f, TEXT_BODY,
                COLOR_TEXT);
      y += 32.0f;
    }
    y += 14.0f;
  }
}

static void draw_help(void) {
  static const HelpRow MOVE[] = {
      {{ARROWS, "WASD"}, "Move"},
      {{"Click", NULL}, "Walk to a cell"},
      {{"Click box", NULL}, "Pick where to push it"},
  };
  static const HelpRow LEVELS[] = {
      {{"N", "P"}, "Next or previous level"},
      {{"Ctrl", "]"}, "Next unsolved level"},
      {{"Tab", NULL}, "Solve it for me"},
      {{"Ctrl", "V"}, "Paste XSB levels"},
      {{"Ctrl", "C"}, "Copy level as XSB"},
  };
  static const HelpRow HISTORY[] = {
      {{"Z", "U"}, "Undo"},
      {{"Ctrl", "R"}, "Redo"},
      {{"R", NULL}, "Restart level"},
  };
  static const HelpRow VIEW[] = {
      {{"Wheel", NULL}, "Zoom"},     {{"Right drag", NULL}, "Pan"},
      {{"0", NULL}, "Reset view"},   {{"I", NULL}, "Instant moves"},
      {{"F11", NULL}, "Fullscreen"},
  };
  static const HelpSection LEFT[] = {
      {"MOVE", MOVE, 3},
      {"LEVELS", LEVELS, 5},
  };
  static const HelpSection RIGHT[] = {
      {"UNDO", HISTORY, 3},
      {"VIEW", VIEW, 5},
  };
  const float pad = 36.0f;
  const float col_gap = 48.0f;

  float left_keys = 0.0f;
  float right_keys = 0.0f;
  float left_w = help_column_width(LEFT, 2, &left_keys);
  float right_w = help_column_width(RIGHT, 2, &right_keys);
  float body_h =
      fmaxf(help_column_height(LEFT, 2), help_column_height(RIGHT, 2));
  Rectangle panel = draw_panel(2.0f * pad + left_w + col_gap + right_w,
                               96.0f + body_h + 56.0f);
  float cx = panel.x + panel.width / 2.0f;

  draw_text_centered("Controls", cx, panel.y + 28.0f, TEXT_TITLE * 0.8f,
                     COLOR_TEXT);
  float y = panel.y + 92.0f;
  draw_help_column(LEFT, 2, panel.x + pad, y, left_keys);
  draw_help_column(RIGHT, 2, panel.x + pad + left_w + col_gap, y, right_keys);

  static const Hint CLOSE[] = {{"?", "Close"}, {"Esc", "Close"}};
  draw_hint_row(CLOSE, 2, cx, panel.y + panel.height - 48.0f, 1.0f);
}

static void draw_complete(const App *app) {
  const char *title =
      app->all_done ? "All levels complete!" : "Level complete!";
  const float width = 520.0f;
  const float height = 300.0f;
  Rectangle panel = draw_panel(width, height);
  float cx = panel.x + panel.width / 2.0f;

  float icon = 76.0f;
  Rectangle crate = {cx - icon / 2.0f, panel.y - icon / 2.0f, icon, icon};
  fill_rounded(offset_rect(crate, 4.0f, 6.0f), 12.0f, COLOR_SHADOW);
  draw_sprite(SPRITE_BOX_DONE, crate);

  draw_text_centered(title, cx, panel.y + 58.0f, TEXT_TITLE, COLOR_TEXT);

  char moves[16];
  char pushes[16];
  char level[32];
  snprintf(moves, sizeof moves, "%d", app->game.moves);
  snprintf(pushes, sizeof pushes, "%d", app->game.pushes);
  snprintf(level, sizeof level, "%d / %d", app->level + 1, levels_count());
  const char *labels[3] = {"LEVEL", "MOVES", "PUSHES"};
  const char *values[3] = {level, moves, pushes};
  float card_w = 132.0f;
  float cards_x = cx - (3.0f * card_w + 2.0f * 12.0f) / 2.0f;
  for (int i = 0; i < 3; i++) {
    Rectangle r = {cards_x + (float)i * (card_w + 12.0f), panel.y + 122.0f,
                   card_w, 68.0f};
    fill_rounded(r, 12.0f, ColorAlpha(BLACK, 0.22f));
    draw_text_centered(labels[i], r.x + card_w / 2.0f, r.y + 10.0f, TEXT_SMALL,
                       COLOR_MUTED);
    draw_text_centered(values[i], r.x + card_w / 2.0f, r.y + 30.0f, TEXT_VALUE,
                       COLOR_TEXT);
  }

  bool last = app->level + 1 >= levels_count();
  const char *next = last ? "Play again" : "Next level";
  Hint hints[3] = {{"Enter", next}, {"Z", "Undo"}, {"R", "Replay"}};
  draw_hint_row(hints, 3, cx, panel.y + panel.height - 62.0f, 1.0f);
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
  return game_is_solved(&app->game) && !app->anim.active && !queue_running(app);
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

static bool all_solved(const App *app) {
  for (int i = 0; i < levels_count(); i++) {
    if (!app->solved[i]) {
      return false;
    }
  }
  return true;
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

static bool try_move(App *app, Direction dir, float duration) {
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
  app->anim.duration = duration;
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
    Direction dir = app->queue[app->queue_pos++];
    if (!try_move(app, dir, AUTO_MOVE_DURATION)) {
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
  int len =
      solver_solve(&app->game, app->queue, QUEUE_MAX, SOLVER_DEFAULT_NODES);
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
    clear_queue(app);
    if (same) {
      return;
    }
    game_push_targets(game, x, y, app->targets);
    bool movable = false;
    for (int ty = 0; ty < game->height && !movable; ty++) {
      for (int tx = 0; tx < game->width && !movable; tx++) {
        movable = app->targets[ty][tx];
      }
    }
    if (!movable) {
      set_message(app, "That box can't be moved right now");
      return;
    }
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
  int added = levels_import(text, "Imported", &first);
  if (added == 0) {
    set_message(app, "No new levels found");
    return;
  }
  load_level(app, first);
  set_message(app,
              TextFormat("Imported %d level%s", added, added == 1 ? "" : "s"));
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
  } else if (wheel < 0.0f || key_hit(KEY_MINUS) || key_hit(KEY_KP_SUBTRACT)) {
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
    app->all_done = all_solved(app);
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE) ||
        IsKeyPressed(KEY_KP_ENTER)) {
      load_level(app, (app->level + 1) % levels_count());
    }
    return;
  }

  Direction dir;
  if (read_direction(&dir)) {
    stop_actions(app);
    try_move(app, dir, MOVE_DURATION);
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

/* Shows a pointing hand over cells that react to a click. */
static void update_cursor(const App *app) {
  Board board = layout_board(app);
  int x = 0;
  int y = 0;
  int cursor = MOUSE_CURSOR_DEFAULT;
  if (!app->show_help && !level_complete(app) &&
      hover_cell(app, &board, &x, &y)) {
    Cell cell = game_cell(&app->game, x, y);
    bool target = app->selected && app->targets[y][x];
    if (target || is_box_cell(cell) || cell == CELL_FLOOR ||
        cell == CELL_GOAL) {
      cursor = MOUSE_CURSOR_POINTING_HAND;
    }
  }
  SetMouseCursor(cursor);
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
  SetWindowMinSize(MIN_WIDTH, MIN_HEIGHT);
  SetTargetFPS(60);
  SetExitKey(KEY_NULL);

  load_fonts();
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
    update_cursor(&app);

    Board board = layout_board(&app);
    BeginDrawing();
    ClearBackground(COLOR_BG_BOTTOM);
    draw_background();
    draw_board(&app, &board, (float)GetTime());
    draw_hud(&app);
    draw_footer(&app);
    if (app.show_help) {
      draw_help();
    } else if (level_complete(&app)) {
      draw_complete(&app);
    }
    EndDrawing();
  }

  UnloadTexture(sprites);
  unload_fonts();
  CloseWindow();
  levels_free();
  return EXIT_SUCCESS;
}
