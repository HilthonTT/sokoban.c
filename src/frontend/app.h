#ifndef SOKOBANI_APP_H
#define SOKOBANI_APP_H

#include "game.h"
#include "levels.h"

#include <raylib.h>
#include <stdbool.h>

enum {
  QUEUE_MAX = 8192,
  PACK_FILES_MAX = 64,
  PATH_MAX_LEN = 512,
};

typedef enum {
  SCREEN_MENU,
  SCREEN_LEVELS,
  SCREEN_CUSTOM,
  SCREEN_PLAY,
} Screen;

typedef enum {
  OVERLAY_NONE,
  OVERLAY_PAUSE,
  OVERLAY_HELP,
} Overlay;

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

/* An XSB file found in a levels folder. */
typedef struct {
  char path[PATH_MAX_LEN];
  char name[LEVELS_NAME_MAX];
  int levels;
} PackFile;

typedef struct {
  Screen screen;
  Overlay overlay;
  /* Keyboard focus in the current screen or overlay, -1 for none. */
  int focus;
  bool quit;
  bool started;
  bool instant;
  bool solved[LEVELS_MAX];

  /* Playing */
  Game game;
  int level;
  Direction facing;
  Animation anim;
  bool complete;
  bool all_done;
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

  /* Level select */
  int pack;
  int page;

  /* Custom levels */
  PackFile files[PACK_FILES_MAX];
  int file_count;
  int file_page;
  char folder[PATH_MAX_LEN];

  char message[96];
  float message_time;
} App;

void app_message(App *app, const char *text);

/* Switches screen and resets keyboard focus. */
void app_show(App *app, Screen screen);

void app_open_overlay(App *app, Overlay overlay);

/* Imports XSB text into the pack named name and starts its first level. */
void app_import(App *app, const char *text, const char *name);

/* Arrow-key and Enter navigation over count stacked items. Returns true if
   the focused item was activated. */
bool app_nav(App *app, int count);

#endif
