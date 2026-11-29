#include "menus.h"

#include "play.h"
#include "textfile.h"
#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
  GRID_COLS = 6,
  GRID_ROWS = 4,
  GRID_PAGE = GRID_COLS * GRID_ROWS,
  FILES_PAGE = 5,
};

static const Rectangle SPRITE_FLOOR = {192, 528, 64, 64};
static const Rectangle SPRITE_GOAL_FLOOR = {320, 320, 64, 64};
static const Rectangle SPRITE_WALL = {384, 320, 64, 64};
static const Rectangle SPRITE_BOX = {384, 192, 64, 64};
static const Rectangle SPRITE_BOX_DONE = {384, 0, 64, 64};
static const Rectangle SPRITE_PLAYER_RIGHT = {512, 108, 45, 50};
static const Rectangle SPRITE_PLAYER_WALK = {493, 548, 45, 50};

static bool key_hit(int key) {
  return IsKeyPressed(key) || IsKeyPressedRepeat(key);
}

static void draw_sprite(Rectangle src, Rectangle dest) {
  src.x += 0.5f;
  src.y += 0.5f;
  src.width -= 1.0f;
  src.height -= 1.0f;
  DrawTexturePro(ui_sprites(), src, dest, (Vector2){0, 0}, 0.0f, WHITE);
}

static void screen_title(const char *title, float y) {
  ui_text_shadowed(title,
                   ((float)GetScreenWidth() -
                    ui_text_width(title, TEXT_TITLE, FONT_DISPLAY)) /
                       2.0f,
                   y, TEXT_TITLE, FONT_DISPLAY, UI_WHITE);
}

/* A "Back" button in the top-left corner. Returns true if it, or Escape,
   was pressed. */
static bool back_button(void) {
  UiButton b = {.label = "Back",
                .icon = ICON_ARROW_LEFT,
                .color = UI_GREY,
                .text_size = 18.0f};
  bool hit = ui_button((Rectangle){24.0f, 20.0f, 132.0f, 52.0f}, &b);

  return hit || IsKeyPressed(KEY_ESCAPE);
}

static void draw_hints(const char *const *keys, const char *const *actions,
                       int count) {
  const float h = 26.0f;
  float total = 0.0f;

  for (int i = 0; i < count; i++) {
    total += ui_keycap_width(keys[i], h) + 8.0f +
             ui_text_width(actions[i], TEXT_BODY, FONT_BODY) + 24.0f;
  }

  total -= 24.0f;
  float x = roundf(((float)GetScreenWidth() - total) / 2.0f);
  float y = (float)GetScreenHeight() - 44.0f;

  for (int i = 0; i < count; i++) {
    x += ui_keycap(keys[i], x, y, h) + 8.0f;
    ui_text(actions[i], x, y + 3.0f, TEXT_BODY, FONT_BODY,
            ColorAlpha(UI_WHITE, 0.85f));
    x += ui_text_width(actions[i], TEXT_BODY, FONT_BODY) + 24.0f;
  }
}

/* ---- Main menu ---------------------------------------------------------- */

/* A row of tiles under the logo: the player pushing a crate towards a goal,
   on a loop. */
static void draw_scene(float cx, float y, float tile, float time) {
  enum { TILES = 8 };
  float x0 = roundf(cx - tile * (float)TILES / 2.0f);

  for (int i = 0; i < TILES; i++) {
    Rectangle r = {x0 + (float)i * tile, y, tile, tile};
    if (i == 0 || i == TILES - 1) {
      ui_fill_rounded((Rectangle){r.x + 3.0f, r.y + 6.0f, tile, tile}, 6.0f,
                      UI_SHADOW);
      draw_sprite(SPRITE_WALL, r);
    } else {
      draw_sprite(i == TILES - 2 ? SPRITE_GOAL_FLOOR : SPRITE_FLOOR, r);
    }
  }

  /* The crate travels from tile 2 to the goal on tile 6, then rests. */
  const float period = 5.0f;
  float t = fmodf(time, period);
  float travel = fminf(t / 3.2f, 1.0f);
  float step = floorf(travel * 4.0f);
  float frac = travel * 4.0f - step;
  float eased = step + (1.0f - (1.0f - frac) * (1.0f - frac));

  if (travel >= 1.0f) {
    eased = 4.0f;
  }

  float box_x = x0 + (2.0f + eased) * tile;
  bool done = travel >= 1.0f;
  ui_fill_rounded((Rectangle){box_x + 4.0f, y + 6.0f, tile - 4.0f, tile - 2.0f},
                  6.0f, UI_SHADOW);
  draw_sprite(done ? SPRITE_BOX_DONE : SPRITE_BOX,
              (Rectangle){box_x, y, tile, tile});

  Rectangle src =
      done || fmodf(t, 0.4f) < 0.2f ? SPRITE_PLAYER_RIGHT : SPRITE_PLAYER_WALK;
  float scale = tile / 64.0f;
  float w = src.width * scale;
  float h = src.height * scale;
  float px = box_x - tile / 2.0f;
  DrawEllipse((int)px, (int)(y + tile / 2.0f + h * 0.42f), w * 0.36f, h * 0.1f,
              UI_SHADOW);
  draw_sprite(src,
              (Rectangle){px - w / 2.0f, y + tile / 2.0f - h / 2.0f, w, h});
}

static void draw_logo(float cx, float y) {
  const char *logo = "SOKOBANI";
  float w = ui_text_width(logo, TEXT_LOGO, FONT_DISPLAY);
  float x = roundf(cx - w / 2.0f);
  ui_text(logo, x, y + 7.0f, TEXT_LOGO, FONT_DISPLAY, ColorAlpha(BLACK, 0.25f));
  ui_text(logo, x, y + 4.0f, TEXT_LOGO, FONT_DISPLAY, (Color){38, 48, 60, 255});
  ui_text(logo, x, y, TEXT_LOGO, FONT_DISPLAY, UI_WHITE);
  ui_text_centered("A box-pushing puzzle game", cx, y + TEXT_LOGO + 8.0f,
                   TEXT_BODY + 4.0f, FONT_BODY, ColorAlpha(UI_WHITE, 0.8f));
}

typedef enum {
  MENU_PLAY,
  MENU_LEVELS,
  MENU_CUSTOM,
  MENU_HELP,
  MENU_QUIT,
  MENU_COUNT,
} MenuItem;

static int first_unsolved(const App *app) {
  for (int i = 0; i < levels_count(); i++) {
    if (!app->solved[i]) {
      return i;
    }
  }

  return 0;
}

static void menu_activate(App *app, MenuItem item) {
  switch (item) {
  case MENU_PLAY:
    if (app->started) {
      app->screen = SCREEN_PLAY;
      app->focus = app->complete ? 0 : -1;
    } else {
      play_load_level(app, first_unsolved(app));
      app_show(app, SCREEN_PLAY);
    }
    break;
  case MENU_LEVELS:
    levels_show(app);
    break;
  case MENU_CUSTOM:
    custom_scan(app);
    app_show(app, SCREEN_CUSTOM);
    break;
  case MENU_HELP:
    app_open_overlay(app, OVERLAY_HELP);
    break;
  default:
    app->quit = true;
    break;
  }
}

void menu_screen(App *app, bool interactive) {
  ui_background();
  float sw = (float)GetScreenWidth();
  float sh = (float)GetScreenHeight();
  float cx = sw / 2.0f;
  bool roomy = sh >= 700.0f;
  float tile = roomy ? 56.0f : 44.0f;

  float y = roundf(sh * (roomy ? 0.07f : 0.04f));
  draw_logo(cx, y);
  y += TEXT_LOGO + 52.0f;
  draw_scene(cx, y, tile, ui_time());
  y += tile + (roomy ? 40.0f : 24.0f);

  static const char *const LABELS[MENU_COUNT] = {
      "Play", "Select level", "Custom levels", "Controls", "Quit",
  };
  static const UiColor COLORS[MENU_COUNT] = {UI_BLUE, UI_GREY, UI_GREY, UI_GREY,
                                             UI_RED};
  bool nav = interactive && app_nav(app, MENU_COUNT);
  const float button_h = roomy ? 58.0f : 50.0f;
  const float gap = roomy ? 14.0f : 10.0f;

  for (int i = 0; i < MENU_COUNT; i++) {
    Rectangle r = {roundf(cx - 170.0f), y, 340.0f, button_h};
    const char *label = LABELS[i];

    if (i == MENU_PLAY && app->started) {
      label = "Continue";
    }

    UiButton b = {.label = label,
                  .color = COLORS[i],
                  .focused = interactive && app->focus == i,
                  .icon = i == MENU_PLAY ? ICON_PLAY : ICON_NONE,
                  .text_size = 22.0f};
    if (ui_hover_entered(r) && app->focus != i) {
      app->focus = i;
      ui_play(SFX_FOCUS);
    }

    if (ui_button(r, &b) || (nav && app->focus == i)) {
      menu_activate(app, (MenuItem)i);
    }

    y += button_h + gap;
  }

  UiButton sound = {.label = ui_sound_enabled() ? "Sound on" : "Sound off",
                    .key = "M",
                    .color = UI_GREY,
                    .text_size = 16.0f};
  if (ui_button((Rectangle){24.0f, sh - 70.0f, 172.0f, 48.0f}, &sound)) {
    ui_set_sound(!ui_sound_enabled());
    ui_play(SFX_TOGGLE);
  }

  const char *credit = "Art, font & sounds by Kenney.nl";
  ui_text(credit, sw - 24.0f - ui_text_width(credit, TEXT_BODY, FONT_BODY),
          sh - 52.0f, TEXT_BODY, FONT_BODY, ColorAlpha(UI_WHITE, 0.6f));

  if (interactive && IsKeyPressed(KEY_ESCAPE)) {
    app->quit = true;
  }
}

/* ---- Level select ------------------------------------------------------- */

void levels_show(App *app) {
  app->pack = app->started ? levels_pack(app->level) : 0;
  app->page = -1;
  app_show(app, SCREEN_LEVELS);
}

static int solved_in_pack(const App *app, int pack) {
  int first = levels_pack_first(pack);
  int count = 0;

  for (int i = 0; i < levels_pack_size(pack); i++) {
    count += app->solved[first + i] ? 1 : 0;
  }

  return count;
}

static void draw_pack_tabs(App *app, float y) {
  const float h = 46.0f;
  const float gap = 8.0f;
  int count = levels_pack_count();
  float widths[LEVELS_PACK_MAX];
  float total = 0.0f;

  for (int i = 0; i < count; i++) {
    const char *name =
        ui_ellipsize(levels_pack_name(i), 16.0f, FONT_DISPLAY, 160.0f);
    widths[i] = ui_text_width(name, 16.0f, FONT_DISPLAY) + 36.0f;
    total += widths[i] + gap;
  }

  total -= gap;
  /* Start from the selected tab if they don't all fit. */
  float avail = (float)GetScreenWidth() - 48.0f;
  int start = 0;

  while (start < app->pack && start + 1 < count && total > avail) {
    total -= widths[start] + gap;
    start++;
  }

  float x = roundf(((float)GetScreenWidth() - fminf(total, avail)) / 2.0f);
  for (int i = start; i < count; i++) {
    if (x + widths[i] > (float)GetScreenWidth() - 24.0f) {
      break;
    }

    UiButton b = {
        .label = ui_ellipsize(levels_pack_name(i), 16.0f, FONT_DISPLAY, 160.0f),
        .color = i == app->pack ? UI_BLUE : UI_GREY,
        .text_size = 16.0f};
    if (ui_button((Rectangle){x, y, widths[i], h}, &b) && i != app->pack) {
      app->pack = i;
      app->page = 0;
      app->focus = 0;
    }

    x += widths[i] + gap;
  }
}

static void levels_keys(App *app, int size, int pages) {
  int page_first = app->page * GRID_PAGE;
  int on_page = size - page_first < GRID_PAGE ? size - page_first : GRID_PAGE;
  int focus = app->focus;

  if (focus < 0 || focus >= on_page) {
    focus = 0;
  }

  int moved = focus;
  if (key_hit(KEY_RIGHT) || key_hit(KEY_D)) {
    moved++;
  } else if (key_hit(KEY_LEFT) || key_hit(KEY_A)) {
    moved--;
  } else if (key_hit(KEY_DOWN) || key_hit(KEY_S)) {
    moved += GRID_COLS;
  } else if (key_hit(KEY_UP) || key_hit(KEY_W)) {
    moved -= GRID_COLS;
  }

  if (moved != focus || app->focus < 0) {
    if (app->focus >= 0) {
      ui_play(SFX_FOCUS);
    }

    if (moved < 0 && app->page > 0) {
      app->page--;
      moved = GRID_PAGE - 1;
    } else if (moved >= on_page && app->page + 1 < pages) {
      app->page++;
      moved -= GRID_PAGE;

      if (moved < 0) {
        moved = 0;
      }
    }

    int max = size - app->page * GRID_PAGE;
    max = max < GRID_PAGE ? max : GRID_PAGE;

    if (moved < 0) {
      moved = 0;
    } else if (moved >= max) {
      moved = max - 1;
    }

    app->focus = moved;
  }

  if (key_hit(KEY_PAGE_DOWN) && app->page + 1 < pages) {
    app->page++;
    app->focus = 0;
  } else if (key_hit(KEY_PAGE_UP) && app->page > 0) {
    app->page--;
    app->focus = 0;
  }

  int packs = levels_pack_count();
  if (IsKeyPressed(KEY_RIGHT_BRACKET) || IsKeyPressed(KEY_TAB)) {
    app->pack = (app->pack + 1) % packs;
    app->page = 0;
    app->focus = 0;
  } else if (IsKeyPressed(KEY_LEFT_BRACKET)) {
    app->pack = (app->pack + packs - 1) % packs;
    app->page = 0;
    app->focus = 0;
  }
}

void levels_screen(App *app, bool interactive) {
  ui_background();
  float sw = (float)GetScreenWidth();
  float sh = (float)GetScreenHeight();

  if (app->pack < 0 || app->pack >= levels_pack_count()) {
    app->pack = 0;
  }

  int first = levels_pack_first(app->pack);
  int size = levels_pack_size(app->pack);
  int pages = (size + GRID_PAGE - 1) / GRID_PAGE;

  if (app->page < 0) {
    /* Open on the page holding the current level. */
    int current = app->level - first;
    bool here = app->started && current >= 0 && current < size;
    app->page = here ? current / GRID_PAGE : 0;
    app->focus = here ? current % GRID_PAGE : 0;
  }

  if (app->page >= pages) {
    app->page = pages > 0 ? pages - 1 : 0;
  }

  screen_title("Select level", 28.0f);
  char progress[48];
  snprintf(progress, sizeof(progress), "%d / %d solved",
           solved_in_pack(app, app->pack), size);
  ui_text(progress, sw - 24.0f - ui_text_width(progress, TEXT_BODY, FONT_BODY),
          38.0f, TEXT_BODY, FONT_BODY, ColorAlpha(UI_WHITE, 0.8f));
  if (interactive && back_button()) {
    app_show(app, SCREEN_MENU);
    return;
  }

  if (!interactive) {
    UiButton b = {.label = "Back", .icon = ICON_ARROW_LEFT, .color = UI_GREY};
    ui_button((Rectangle){24.0f, 20.0f, 132.0f, 52.0f}, &b);
  }

  draw_pack_tabs(app, 96.0f);
  if (interactive) {
    levels_keys(app, size, pages);
  }

  /* Fit the grid between the tabs and the page controls. */
  const float gap = 14.0f;
  float top = 164.0f;
  float bottom = sh - 140.0f;
  float cell = fminf(96.0f, (bottom - top - gap * (float)(GRID_ROWS - 1)) /
                                (float)GRID_ROWS);
  cell = fminf(cell,
               (sw - 48.0f - gap * (float)(GRID_COLS - 1)) / (float)GRID_COLS);
  cell = floorf(cell);
  /* Center a page that does not fill a whole row. */
  int on_page = size - app->page * GRID_PAGE;
  int cols = on_page < GRID_COLS ? (on_page > 0 ? on_page : 1) : GRID_COLS;
  float grid_w = cell * (float)cols + gap * (float)(cols - 1);
  float gx = roundf((sw - grid_w) / 2.0f);
  bool activate =
      interactive && (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) ||
                      IsKeyPressed(KEY_SPACE));

  for (int i = 0; i < GRID_PAGE; i++) {
    int index = app->page * GRID_PAGE + i;
    if (index >= size) {
      break;
    }

    int level = first + index;
    int col = i % GRID_COLS;
    int row = i / GRID_COLS;
    Rectangle r = {gx + (float)col * (cell + gap),
                   top + (float)row * (cell + gap), cell, cell};
    bool solved = app->solved[level];
    bool current = app->started && level == app->level;
    char label[16];
    snprintf(label, sizeof(label), "%d", index + 1);
    UiButton b = {.label = label,
                  .color = solved ? UI_GREEN : (current ? UI_BLUE : UI_GREY),
                  .focused = interactive && app->focus == i,
                  .selected = current,
                  .text_size = cell >= 80.0f ? TEXT_VALUE : TEXT_BUTTON};
    if (ui_hover_entered(r)) {
      app->focus = i;
    }

    bool hit = ui_button(r, &b) || (activate && app->focus == i);
    if (solved) {
      float s = roundf(cell * 0.34f);
      ui_icon(ICON_STAR,
              (Rectangle){r.x + r.width - s * 0.75f, r.y - s * 0.3f, s, s},
              WHITE);
    }

    if (hit) {
      play_load_level(app, level);
      app_show(app, SCREEN_PLAY);
      return;
    }
  }

  float py = sh - 124.0f;
  if (pages > 1) {
    char page[40];
    snprintf(page, sizeof(page), "Page %d / %d", app->page + 1, pages);
    float cx = sw / 2.0f;
    ui_text_centered(page, cx, py + 16.0f, TEXT_BODY, FONT_DISPLAY, UI_WHITE);
    UiButton prev = {.icon = ICON_ARROW_LEFT, .color = UI_BLUE};
    UiButton next = {.icon = ICON_ARROW_RIGHT, .color = UI_BLUE};

    if (app->page > 0 &&
        ui_button((Rectangle){cx - 170.0f, py, 64.0f, 52.0f}, &prev)) {
      app->page--;
      app->focus = 0;
    }

    if (app->page + 1 < pages &&
        ui_button((Rectangle){cx + 106.0f, py, 64.0f, 52.0f}, &next)) {
      app->page++;
      app->focus = 0;
    }
  }

  static const char *const KEYS[] = {"Arrows", "Enter", "Tab", "Esc"};
  static const char *const ACTIONS[] = {"Choose", "Play", "Next pack", "Back"};
  draw_hints(KEYS, ACTIONS, 4);
}

/* ---- Custom levels ------------------------------------------------------ */

static void user_folder(char *out, size_t size) {
#if defined(_WIN32)
  const char *base = getenv("APPDATA");
  snprintf(out, size, "%s\\sokobani\\levels", base != NULL ? base : ".");
#else
  const char *xdg = getenv("XDG_DATA_HOME");
  const char *home = getenv("HOME");

  if (xdg != NULL && xdg[0] != '\0') {
    snprintf(out, size, "%s/sokobani/levels", xdg);
  } else {
#if defined(__APPLE__)
    snprintf(out, size, "%s/Library/Application Support/sokobani/levels",
             home != NULL ? home : ".");
#else
    snprintf(out, size, "%s/.local/share/sokobani/levels",
             home != NULL ? home : ".");
#endif
  }
#endif
}

static void scan_folder(App *app, const char *folder) {
  if (!DirectoryExists(folder)) {
    return;
  }

  FilePathList list = LoadDirectoryFilesEx(folder, ".xsb;.sok;.txt", false);
  for (unsigned int i = 0; i < list.count && app->file_count < PACK_FILES_MAX;
       i++) {
    char *text = textfile_read(list.paths[i], TEXTFILE_MAX, true);
    if (text == NULL) {
      continue;
    }

    int levels = levels_count_text(text);
    free(text);

    if (levels == 0) {
      continue;
    }

    PackFile *file = &app->files[app->file_count++];
    snprintf(file->path, sizeof(file->path), "%s", list.paths[i]);
    snprintf(file->name, sizeof(file->name), "%s",
             GetFileNameWithoutExt(list.paths[i]));
    file->levels = levels;
  }

  UnloadDirectoryFiles(list);
}

static int compare_files(const void *a, const void *b) {
  return strcmp(((const PackFile *)a)->name, ((const PackFile *)b)->name);
}

void custom_scan(App *app) {
  app->file_count = 0;
  app->file_page = 0;
  user_folder(app->folder, sizeof(app->folder));
  scan_folder(app, "levels");

  if (strcmp(app->folder, "levels") != 0) {
    scan_folder(app, app->folder);
  }

  qsort(app->files, (size_t)app->file_count, sizeof(app->files[0]),
        compare_files);
}

static int loaded_pack(const char *name) {
  for (int i = 1; i < levels_pack_count(); i++) {
    if (strcmp(levels_pack_name(i), name) == 0) {
      return i;
    }
  }

  return -1;
}

static void open_file(App *app, const PackFile *file) {
  char *text = textfile_read(file->path, TEXTFILE_MAX, true);
  if (text == NULL) {
    ui_play(SFX_ERROR);
    app_message(app, "Could not read that file");
    return;
  }

  int first = -1;
  int added = levels_import(text, file->name, &first);
  free(text);

  if (first < 0) {
    ui_play(SFX_ERROR);
    app_message(app, "No levels found in that file");
    return;
  }

  app->pack = levels_pack(first);
  app->page = 0;
  app_show(app, SCREEN_LEVELS);

  if (added > 0) {
    app_message(app, TextFormat("Loaded %d level%s from %s", added,
                                added == 1 ? "" : "s", file->name));
  }
}

static void draw_file_row(Rectangle r, const PackFile *file, bool focused,
                          bool *hit) {
  int pack = loaded_pack(file->name);
  UiButton b = {.label = "", .color = UI_GREY, .focused = focused};
  *hit = ui_button(r, &b);
  bool down = CheckCollisionPointRec(GetMousePosition(), r) &&
              IsMouseButtonDown(MOUSE_BUTTON_LEFT);
  float y = r.y + (down ? 4.0f : 0.0f);
  float face_h = r.height - 4.0f;

  char count[32];
  snprintf(count, sizeof(count), "%d level%s", file->levels,
           file->levels == 1 ? "" : "s");
  float count_w = ui_text_width(count, TEXT_BODY, FONT_BODY);
  float right = r.x + r.width - 20.0f;

  if (pack >= 0) {
    ui_icon(ICON_CHECK,
            (Rectangle){right - 22.0f, y + face_h / 2.0f - 10.0f, 22.0f, 20.0f},
            UI_SUCCESS);
    right -= 34.0f;
  }

  ui_text(count, right - count_w, y + (face_h - TEXT_BODY) / 2.0f, TEXT_BODY,
          FONT_BODY, UI_INK_MUTED);
  const char *name = ui_ellipsize(file->name, TEXT_BUTTON, FONT_DISPLAY,
                                  right - count_w - r.x - 44.0f);
  ui_text(name, r.x + 20.0f, y + (face_h - TEXT_BUTTON) / 2.0f, TEXT_BUTTON,
          FONT_DISPLAY, UI_INK);
}

typedef enum {
  CUSTOM_PASTE = FILES_PAGE,
  CUSTOM_FOLDER,
  CUSTOM_REFRESH,
} CustomItem;

static void custom_action(App *app, int item) {
  if (item == CUSTOM_PASTE) {
    app_import(app, GetClipboardText(), "Clipboard");
  } else if (item == CUSTOM_FOLDER) {
    MakeDirectory(app->folder);
    OpenURL(app->folder);
    app_message(app, "Opened the levels folder");
  } else if (item == CUSTOM_REFRESH) {
    custom_scan(app);
    app_message(app, TextFormat("Found %d level file%s", app->file_count,
                                app->file_count == 1 ? "" : "s"));
  }
}

void custom_screen(App *app, bool interactive) {
  ui_background();
  float sw = (float)GetScreenWidth();
  float sh = (float)GetScreenHeight();
  screen_title("Custom levels", 28.0f);

  if (interactive && back_button()) {
    app_show(app, SCREEN_MENU);
    return;
  }

  if (!interactive) {
    UiButton b = {.label = "Back", .icon = ICON_ARROW_LEFT, .color = UI_GREY};
    ui_button((Rectangle){24.0f, 20.0f, 132.0f, 52.0f}, &b);
  }

  int pages = (app->file_count + FILES_PAGE - 1) / FILES_PAGE;
  if (app->file_page >= pages) {
    app->file_page = pages > 0 ? pages - 1 : 0;
  }

  int first = app->file_page * FILES_PAGE;
  int shown = app->file_count - first < FILES_PAGE ? app->file_count - first
                                                   : FILES_PAGE;
  const float row_h = 60.0f;
  const float row_gap = 10.0f;
  float pw = fminf(640.0f, sw - 48.0f);
  float px = roundf((sw - pw) / 2.0f);
  float top = 104.0f;
  float list_h = (float)FILES_PAGE * (row_h + row_gap) - row_gap;
  Rectangle panel = {px - 16.0f, top - 16.0f, pw + 32.0f, list_h + 32.0f};
  ui_fill_rounded(panel, 14.0f, ColorAlpha(BLACK, 0.18f));

  /* Focus runs over the file rows on this page, then the action buttons;
     map it onto one list for the arrow keys. */
  int items[FILES_PAGE + 3];
  int count = 0;

  for (int i = 0; i < shown; i++) {
    items[count++] = i;
  }

  items[count++] = CUSTOM_PASTE;
  items[count++] = CUSTOM_FOLDER;
  items[count++] = CUSTOM_REFRESH;
  int pos = 0;

  for (int i = 0; i < count; i++) {
    if (items[i] == app->focus) {
      pos = i;
    }
  }

  int nav_focus = app->focus < 0 ? -1 : pos;
  int saved = app->focus;
  app->focus = nav_focus;
  bool activate = interactive && app_nav(app, count);
  app->focus = app->focus < 0 ? saved : items[app->focus];

  for (int i = 0; i < shown; i++) {
    Rectangle r = {px, top + (float)i * (row_h + row_gap), pw, row_h};
    bool hit = false;

    if (ui_hover_entered(r)) {
      app->focus = i;
    }

    draw_file_row(r, &app->files[first + i], interactive && app->focus == i,
                  &hit);
    if (hit || (activate && app->focus == i)) {
      open_file(app, &app->files[first + i]);
      return;
    }
  }

  if (app->file_count == 0) {
    float cy = top + list_h / 2.0f;
    ui_text_centered("No level files yet", sw / 2.0f, cy - 34.0f, TEXT_BUTTON,
                     FONT_DISPLAY, UI_WHITE);
    ui_text_centered("Add .xsb, .sok or .txt files to a levels folder,",
                     sw / 2.0f, cy + 2.0f, TEXT_BODY, FONT_BODY,
                     ColorAlpha(UI_WHITE, 0.8f));
    ui_text_centered("drop them on this window, or paste them.", sw / 2.0f,
                     cy + 26.0f, TEXT_BODY, FONT_BODY,
                     ColorAlpha(UI_WHITE, 0.8f));
  }

  float y = panel.y + panel.height + 18.0f;
  if (pages > 1) {
    UiButton prev = {.icon = ICON_ARROW_LEFT, .color = UI_BLUE};
    UiButton next = {.icon = ICON_ARROW_RIGHT, .color = UI_BLUE};
    char page[40];
    snprintf(page, sizeof(page), "%d / %d", app->file_page + 1, pages);
    ui_text_centered(page, sw / 2.0f, y + 14.0f, TEXT_BODY, FONT_DISPLAY,
                     UI_WHITE);
    if (app->file_page > 0 &&
        ui_button((Rectangle){sw / 2.0f - 110.0f, y, 56.0f, 48.0f}, &prev)) {
      app->file_page--;
    }

    if (app->file_page + 1 < pages &&
        ui_button((Rectangle){sw / 2.0f + 54.0f, y, 56.0f, 48.0f}, &next)) {
      app->file_page++;
    }

    y += 60.0f;
  }

  const char *where = TextFormat("Folders: ./levels and %s", app->folder);
  ui_text_centered(ui_ellipsize(where, TEXT_BODY, FONT_BODY, sw - 48.0f),
                   sw / 2.0f, y, TEXT_BODY, FONT_BODY,
                   ColorAlpha(UI_WHITE, 0.75f));
  y += 36.0f;

  static const char *const LABELS[3] = {"Paste levels", "Open folder",
                                        "Refresh"};
  static const char *const KEYS[3] = {"Ctrl+V", NULL, NULL};
  static const UiColor COLORS[3] = {UI_BLUE, UI_GREY, UI_GREY};
  const float widths[3] = {250.0f, 190.0f, 150.0f};
  float total = widths[0] + widths[1] + widths[2] + 20.0f;
  float x = roundf((sw - total) / 2.0f);

  for (int i = 0; i < 3; i++) {
    int item = CUSTOM_PASTE + i;
    Rectangle r = {x, y, widths[i], 54.0f};

    if (ui_hover_entered(r)) {
      app->focus = item;
    }

    UiButton b = {.label = LABELS[i],
                  .key = KEYS[i],
                  .color = COLORS[i],
                  .focused = interactive && app->focus == item,
                  .text_size = 18.0f};
    if (ui_button(r, &b) || (activate && app->focus == item)) {
      custom_action(app, item);
    }

    x += widths[i] + 10.0f;
  }

  if (sh - y > 120.0f) {
    static const char *const HINT_KEYS[] = {"Arrows", "Enter", "Esc"};
    static const char *const HINT_ACTIONS[] = {"Choose", "Open", "Back"};
    draw_hints(HINT_KEYS, HINT_ACTIONS, 3);
  }
}

/* ---- Controls ----------------------------------------------------------- */

typedef struct {
  const char *keys[2];
  const char *action;
} HelpRow;

typedef struct {
  const char *title;
  const HelpRow *rows;
  int count;
} HelpSection;

static const float CAP_H = 26.0f;
static const float ROW_H = 34.0f;

static float help_keys_width(const HelpRow *row) {
  float w = 0.0f;
  for (int k = 0; k < 2 && row->keys[k] != NULL; k++) {
    w += ui_keycap_width(row->keys[k], CAP_H) + 6.0f;
  }

  return w;
}

static float help_column_height(const HelpSection *sections, int count) {
  float h = 0.0f;
  for (int s = 0; s < count; s++) {
    h += 28.0f + ROW_H * (float)sections[s].count;
    if (s + 1 < count) {
      h += 12.0f;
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
      action_w = fmaxf(action_w, ui_text_width(sections[s].rows[i].action,
                                               TEXT_BODY, FONT_BODY));
    }
  }

  return *keys_w + 10.0f + action_w;
}

static void draw_help_column(const HelpSection *sections, int count, float x,
                             float y, float keys_w) {
  for (int s = 0; s < count; s++) {
    ui_text(sections[s].title, x, y, TEXT_SMALL, FONT_DISPLAY,
            (Color){28, 159, 215, 255});
    y += 28.0f;

    for (int i = 0; i < sections[s].count; i++) {
      const HelpRow *row = &sections[s].rows[i];
      float kx = x;

      for (int k = 0; k < 2 && row->keys[k] != NULL; k++) {
        kx += ui_keycap(row->keys[k], kx, y, CAP_H) + 6.0f;
      }

      ui_text(row->action, x + keys_w + 10.0f, y + 3.0f, TEXT_BODY, FONT_BODY,
              UI_INK);
      y += ROW_H;
    }

    y += 12.0f;
  }
}

void help_overlay(App *app) {
  static const HelpRow MOVE[] = {
      {{"Arrows", "WASD"}, "Move"},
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
      {{"Y", NULL}, "Redo"},
      {{"R", NULL}, "Restart level"},
  };
  static const HelpRow VIEW[] = {
      {{"Wheel", NULL}, "Zoom"},        {{"Right drag", NULL}, "Pan"},
      {{"0", NULL}, "Reset view"},      {{"I", NULL}, "Instant moves"},
      {{"M", NULL}, "Sound on or off"}, {{"F11", NULL}, "Fullscreen"},
  };
  static const HelpSection LEFT[] = {
      {"MOVE", MOVE, 3},
      {"LEVELS", LEVELS, 5},
  };
  static const HelpSection RIGHT[] = {
      {"UNDO", HISTORY, 3},
      {"VIEW", VIEW, 6},
  };
  float left_keys = 0.0f;
  float right_keys = 0.0f;
  float left_w = help_column_width(LEFT, 2, &left_keys);
  float right_w = help_column_width(RIGHT, 2, &right_keys);
  /* Tighten the spacing in a small window. */
  float pad = 36.0f;
  float col_gap = 44.0f;

  if (2.0f * pad + left_w + col_gap + right_w >
      (float)GetScreenWidth() - 40.0f) {
    pad = 24.0f;
    col_gap = 24.0f;
  }

  float body_h =
      fmaxf(help_column_height(LEFT, 2), help_column_height(RIGHT, 2));
  Rectangle body =
      ui_dialog(2.0f * pad + left_w + col_gap + right_w,
                64.0f + 26.0f + body_h + 90.0f, "Controls", UI_BLUE);
  float y = body.y + 26.0f;
  draw_help_column(LEFT, 2, body.x + pad, y, left_keys);
  draw_help_column(RIGHT, 2, body.x + pad + left_w + col_gap, y, right_keys);

  UiButton close = {.label = "Close",
                    .key = "Esc",
                    .color = UI_BLUE,
                    .focused = true,
                    .text_size = 18.0f};
  Rectangle r = {roundf(body.x + body.width / 2.0f - 90.0f),
                 body.y + body.height - 80.0f, 180.0f, 54.0f};
  bool closing = ui_button(r, &close) || IsKeyPressed(KEY_ESCAPE) ||
                 IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SLASH) ||
                 IsKeyPressed(KEY_F1);
  if (closing) {
    app->overlay = OVERLAY_NONE;
    app->focus = app->screen == SCREEN_PLAY && !app->complete ? -1 : 0;
  }
}
