#include "app.h"
#include "input.h"
#include "launch.h"
#include "levels.h"
#include "menus.h"
#include "play.h"
#include "progress.h"
#include "settings.h"
#include "textfile.h"
#include "ui.h"

#include <raylib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef SOKOBANI_CAPTURE
#include "capture.h"
#endif

enum {
  WINDOW_WIDTH = 1024,
  WINDOW_HEIGHT = 768,
  MIN_WIDTH = 800,
  MIN_HEIGHT = 600,
};

static const float MESSAGE_DURATION = 2.5f;

void app_message(App *app, const char *text) {
  snprintf(app->message, sizeof(app->message), "%s", text);
  app->message_time = MESSAGE_DURATION;
}

void app_data_dir(char *out, size_t size) {
#if defined(_WIN32)
  const char *base = getenv("APPDATA");
  snprintf(out, size, "%s\\sokobani", base != NULL ? base : ".");
#else
  const char *xdg = getenv("XDG_DATA_HOME");
  const char *home = getenv("HOME");

  if (xdg != NULL && xdg[0] != '\0') {
    snprintf(out, size, "%s/sokobani", xdg);
  } else {
#if defined(__APPLE__)
    snprintf(out, size, "%s/Library/Application Support/sokobani",
             home != NULL ? home : ".");
#else
    snprintf(out, size, "%s/.local/share/sokobani", home != NULL ? home : ".");
#endif
  }
#endif
}

static void sync_level(App *app, int level) {
  const ProgressRecord *record = progress_find(progress_key(levels_get(level)));
  app->solved[level] = record != NULL;
  app->stars[level] = (unsigned char)progress_stars(record);
}

/* Lowers a built-in level's stored par to the known fewest pushes. Earlier
   versions stored the solver's first solution, which was sometimes longer.
   Returns true if the record changed. */
static bool fix_builtin_par(int level) {
  int par = levels_par(level);
  uint64_t key = progress_key(levels_get(level));
  const ProgressRecord *record = progress_find(key);

  if (par <= 0 || record == NULL || record->par <= par) {
    return false;
  }

  progress_record(key, record->moves, record->pushes, par);
  return true;
}

static void save_progress(App *app);

void app_sync_progress(App *app) {
  bool changed = false;
  for (int i = app->synced; i < levels_count(); i++) {
    changed = fix_builtin_par(i) || changed;
    sync_level(app, i);
  }

  app->synced = levels_count();

  if (changed) {
    save_progress(app);
  }
}

static void save_progress(App *app) {
  if (app->progress_path[0] == '\0') {
    return;
  }

  char dir[PATH_MAX_LEN];
  app_data_dir(dir, sizeof(dir));
  MakeDirectory(dir);

  if (!progress_save(app->progress_path)) {
    app_message(app, "Could not save your progress");
  }
}

void app_record_solution(App *app, int moves, int pushes, int par) {
  app->new_best =
      progress_record(progress_key(levels_get(app->level)), moves, pushes, par);
  sync_level(app, app->level);

  if (app->new_best) {
    save_progress(app);
  }
}

void app_record_par(App *app, int level, int par) {
  uint64_t key = progress_key(levels_get(level));
  const ProgressRecord *record = progress_find(key);
  if (record == NULL || par <= 0 || par >= record->par) {
    return;
  }

  progress_record(key, record->moves, record->pushes, par);
  sync_level(app, level);
  save_progress(app);
}

#ifndef SOKOBANI_CAPTURE
static void load_progress(App *app) {
  char dir[PATH_MAX_LEN - 16];
  app_data_dir(dir, sizeof(dir));
#if defined(_WIN32)
  snprintf(app->progress_path, sizeof(app->progress_path), "%s\\progress.txt",
           dir);
#else
  snprintf(app->progress_path, sizeof(app->progress_path), "%s/progress.txt",
           dir);
#endif

  if (!progress_load(app->progress_path)) {
    fprintf(stderr,
            "sokobani: %s is not a progress file this version can read; "
            "progress will not be saved\n",
            app->progress_path);
    app->progress_path[0] = '\0';
  }
}

static void load_settings(App *app) {
  char dir[PATH_MAX_LEN - 16];
  app_data_dir(dir, sizeof(dir));
#if defined(_WIN32)
  snprintf(app->settings_path, sizeof(app->settings_path), "%s\\settings.txt",
           dir);
#else
  snprintf(app->settings_path, sizeof(app->settings_path), "%s/settings.txt",
           dir);
#endif

  if (!settings_load(&app->settings, app->settings_path)) {
    fprintf(stderr,
            "sokobani: %s is not a settings file this version can read; "
            "settings will not be saved\n",
            app->settings_path);
    app->settings_path[0] = '\0';
  }
}
#endif

static void apply_settings(const App *app) {
  ui_set_sound(!app->settings.muted);
  ui_set_volume((float)app->settings.volume / (float)SETTINGS_VOLUME_MAX);
}

void app_settings_changed(App *app) {
  apply_settings(app);
  if (app->settings_path[0] == '\0') {
    return;
  }

  char dir[PATH_MAX_LEN];
  app_data_dir(dir, sizeof(dir));
  MakeDirectory(dir);

  if (!settings_save(&app->settings, app->settings_path)) {
    app_message(app, "Could not save your settings");
  }
}

void app_toggle_fullscreen(App *app) {
  ToggleBorderlessWindowed();
  app->settings.fullscreen = IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE);
  app_settings_changed(app);
}

void app_open_settings(App *app) {
  app->settings_back = app->screen;
  app->overlay = OVERLAY_NONE;
  app->rebind_action = -1;
  app_show(app, SCREEN_SETTINGS);
}

void app_show(App *app, Screen screen) {
  app->screen = screen;
  app->overlay = OVERLAY_NONE;
  app->focus = screen == SCREEN_PLAY ? -1 : 0;
}

void app_open_overlay(App *app, Overlay overlay) {
  app->overlay = overlay;
  app->focus = 0;

  if (overlay == OVERLAY_PAUSE) {
    play_stop(app);
  }
}

void app_import(App *app, const char *text, const char *name) {
  int first = -1;
  int added = levels_import(text, name, &first);

  if (first < 0) {
    ui_play(SFX_ERROR);
    app_message(app, "No levels found");
    return;
  }

  play_load_level(app, first);
  app_show(app, SCREEN_PLAY);

  if (added == 0) {
    app_message(app, "Those levels are already loaded");
  } else {
    app_message(
        app, TextFormat("Imported %d level%s", added, added == 1 ? "" : "s"));
  }
}

static bool key_hit(int key) {
  return IsKeyPressed(key) || IsKeyPressedRepeat(key);
}

bool app_nav(App *app, int count) {
  int focus = app->focus;
  if (key_hit(KEY_DOWN) || key_hit(KEY_RIGHT) || key_hit(KEY_S) ||
      key_hit(KEY_D)) {
    focus = focus < 0 ? 0 : (focus + 1) % count;
  } else if (key_hit(KEY_UP) || key_hit(KEY_LEFT) || key_hit(KEY_W) ||
             key_hit(KEY_A)) {
    focus = focus <= 0 ? count - 1 : focus - 1;
  }

  if (focus != app->focus) {
    app->focus = focus;
    ui_play(SFX_FOCUS);
  }

  if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) ||
      IsKeyPressed(KEY_SPACE)) {
    if (app->focus < 0) {
      app->focus = 0;
    }

    return true;
  }

  return false;
}

static void import_dropped_files(App *app) {
  FilePathList files = LoadDroppedFiles();
  for (unsigned int i = 0; i < files.count; i++) {
    char *text = textfile_read(files.paths[i], TEXTFILE_MAX, true);
    if (text == NULL) {
      ui_play(SFX_ERROR);
      app_message(app, "Could not read that file");
      continue;
    }

    app_import(app, text, GetFileNameWithoutExt(files.paths[i]));
    free(text);
  }

  UnloadDroppedFiles(files);
}

static void update_global(App *app) {
  if (input_gamepad_connected()) {
    app_message(app, "Controller connected");
  }

  /* While a key is being rebound, every key press belongs to that. */
  if (app->rebind_action >= 0) {
    return;
  }

  if (IsKeyPressed(KEY_F11)) {
    app_toggle_fullscreen(app);
  }

  bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
  if (input_action(&app->settings, ACTION_SOUND)) {
    app->settings.muted = !app->settings.muted;
    app_settings_changed(app);
    ui_play(SFX_TOGGLE);
    app_message(app, app->settings.muted ? "Sound off" : "Sound on");
  }

  if (ctrl && IsKeyPressed(KEY_V) && app->screen != SCREEN_PLAY &&
      app->overlay == OVERLAY_NONE) {
    app_import(app, GetClipboardText(), "Clipboard");
  }

  if (IsFileDropped()) {
    import_dropped_files(app);
  }
}

/* Picks up the result of opening the levels folder in the background. */
static void poll_launch(App *app) {
  LaunchState state = launch_poll();
  if (state == LAUNCH_RUNNING) {
    return;
  }

  if (state == LAUNCH_FAILED) {
    SetClipboardText(app->folder);
    ui_play(SFX_ERROR);
    app_message(app, "Could not open the folder - its path is copied");
  }

  app->opening = false;
}

static void draw_screen(App *app, float dt, bool interactive) {
  ui_set_input(interactive);
  /* The menus are laid out for the design size and zoomed to fill a larger
     window. The play screen sizes its board itself and zooms only its HUD. */
  if (app->screen != SCREEN_PLAY) {
    ui_begin_scaled();
  }

  switch (app->screen) {
  case SCREEN_MENU:
    menu_screen(app, interactive);
    break;
  case SCREEN_LEVELS:
    levels_screen(app, interactive);
    break;
  case SCREEN_CUSTOM:
    custom_screen(app, interactive);
    break;
  case SCREEN_SETTINGS:
    settings_screen(app, interactive);
    break;
  default:
    play_frame(app, dt, interactive);
    break;
  }

  ui_end_scaled();
}

/* The screen gets input only if no overlay was open when the frame began;
   an overlay opened during the frame starts taking input on the next one, so
   the key that opened it does not also close it. */
static void frame(App *app, float dt) {
  /* The gamepad works the menus and dialogs through their keys, and plays
     through actions. */
  bool menu = app->screen != SCREEN_PLAY || app->overlay != OVERLAY_NONE ||
              app->complete;
  input_update(dt, menu, app->overlay == OVERLAY_PAUSE);
  ui_begin_frame(dt);
  play_poll(app);
  poll_launch(app);
  app_sync_progress(app);
  if (app->message_time > 0.0f) {
    app->message_time -= dt;
  }

  Overlay overlay = app->overlay;
  bool interactive = overlay == OVERLAY_NONE;

  if (interactive) {
    update_global(app);
  }

  BeginDrawing();
  ClearBackground(UI_BG_BOTTOM);
  Screen screen = app->screen;
  draw_screen(app, dt, interactive);

  if (app->screen != screen) {
    /* The screen changed part way through drawing; draw the new one so the
       frame is not left half-drawn. */
    draw_screen(app, 0.0f, false);
  }

  ui_set_input(true);
  ui_begin_scaled();
  if (app->screen != SCREEN_PLAY && app->message_time > 0.0f) {
    /* Screens other than play show messages at the bottom too. */
    float alpha = app->message_time < 0.4f ? app->message_time / 0.4f : 1.0f;
    float w = ui_text_width(app->message, TEXT_BODY, FONT_BODY) + 44.0f;
    Rectangle r = {(ui_screen_width() - w) / 2.0f, ui_screen_height() - 100.0f,
                   w, TEXT_BODY + 20.0f};
    ui_fill_rounded(r, r.height / 2.0f, ColorAlpha(UI_INK, 0.95f * alpha));
    ui_text_centered(app->message, ui_screen_width() / 2.0f, r.y + 10.0f,
                     TEXT_BODY, FONT_BODY, ColorAlpha(UI_WHITE, alpha));
  }

  if (overlay != OVERLAY_NONE && app->overlay == overlay) {
    if (overlay == OVERLAY_PAUSE) {
      pause_overlay(app);
    } else {
      help_overlay(app);
    }
  }

  ui_end_scaled();
#ifdef SOKOBANI_CAPTURE
  capture_frame();
#endif
  EndDrawing();
  SetMouseCursor(ui_wants_pointer() ? MOUSE_CURSOR_POINTING_HAND
                                    : MOUSE_CURSOR_DEFAULT);
}

static void usage(FILE *stream) {
  fprintf(stream,
          "usage: sokobani [LEVEL | FILE.xsb]\n"
          "Push every box onto a goal. With no arguments the game opens on\n"
          "its menu. LEVEL (1-%d) starts that level; a FILE is read as XSB\n"
          "levels and play starts at its first level.\n",
          levels_count());
}

int main(int argc, char **argv) {
  static App app;
  int level = -1;
  KeyBindings keys;

  input_defaults(keys);
  settings_reset(&app.settings, &keys[0][0]);
  app.rebind_action = -1;
  const char *import_path = NULL;

  int args = argc;
#ifdef SOKOBANI_CAPTURE
  const char *script = NULL;

  if (argc >= 3 && strcmp(argv[1], "--capture") == 0) {
    script = argv[2];
    argv += 2;
    args -= 2;
  }
#endif
  if (args > 2) {
    usage(stderr);
    return EXIT_FAILURE;
  }

  if (args == 2) {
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
  ui_load();
#ifndef SOKOBANI_CAPTURE
  /* Capture builds record the README media from a fresh start and leave the
     player's progress alone. */
  load_progress(&app);
  load_settings(&app);
#endif
  apply_settings(&app);
  if (app.settings.fullscreen) {
    ToggleBorderlessWindowed();
  }

  app_sync_progress(&app);

  app_show(&app, SCREEN_MENU);
  if (level >= 0) {
    play_load_level(&app, level);
    app_show(&app, SCREEN_PLAY);
  }

  if (import_path != NULL) {
    /* Not regular_only, so a pipe such as <(cmd) can be played. */
    char *text = textfile_read(import_path, TEXTFILE_MAX, false);
    if (text == NULL) {
      fprintf(stderr, "sokobani: cannot read %s\n", import_path);
      ui_unload();
      CloseWindow();
      return EXIT_FAILURE;
    }

    app_import(&app, text, GetFileNameWithoutExt(import_path));
    free(text);
  }

#ifdef SOKOBANI_CAPTURE
  if (script != NULL && !capture_start(script)) {
    ui_unload();
    CloseWindow();
    return EXIT_FAILURE;
  }
#endif
  while (!WindowShouldClose() && !app.quit) {
    float dt = GetFrameTime();
#ifdef SOKOBANI_CAPTURE
    if (!capture_step(&dt)) {
      break;
    }
#endif
    frame(&app, dt);
  }

  play_shutdown(&app);
  ui_unload();
  CloseWindow();
  levels_free();

  return EXIT_SUCCESS;
}
