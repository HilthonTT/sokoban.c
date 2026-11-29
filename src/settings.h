#ifndef SOKOBANI_SETTINGS_H
#define SOKOBANI_SETTINGS_H

#include <stdbool.h>

/* Player preferences, kept across runs in a small text file next to the
   saved progress. Key codes are stored as plain numbers; the frontend
   supplies the defaults and gives the numbers their meaning. */

/* Things a key can be bound to while playing. */
typedef enum {
  ACTION_UP,
  ACTION_DOWN,
  ACTION_LEFT,
  ACTION_RIGHT,
  ACTION_UNDO,
  ACTION_REDO,
  ACTION_RESTART,
  ACTION_HINT,
  ACTION_SOLVE,
  ACTION_NEXT,
  ACTION_PREV,
  ACTION_INSTANT,
  ACTION_SOUND,
  ACTION_ZOOM_IN,
  ACTION_ZOOM_OUT,
  ACTION_RESET_VIEW,
  ACTION_COUNT,
} Action;

enum {
  /* Keys per action. 0 is an empty slot. */
  SETTINGS_KEYS = 3,
  SETTINGS_KEY_MAX = 511,
  SETTINGS_VOLUME_MAX = 100,
};

typedef enum {
  SPEED_SLOW,
  SPEED_NORMAL,
  SPEED_FAST,
  SPEED_COUNT,
} AnimSpeed;

typedef int KeyBindings[ACTION_COUNT][SETTINGS_KEYS];

typedef struct {
  int volume;
  bool muted;
  AnimSpeed speed;
  bool instant;
  /* Marks boxes on goals with a check and stuck boxes with a cross, so
     they do not rely on color alone. */
  bool markers;
  bool fullscreen;
  KeyBindings keys;
} Settings;

/* A short name for the action, used in the settings file. */
const char *settings_action_id(Action action);

/* Sets every preference to its default, with the key bindings at defaults:
   ACTION_COUNT rows of SETTINGS_KEYS keys, such as &bindings[0][0]. */
void settings_reset(Settings *settings, const int *defaults);

/* Binds key to slot of action, first removing it from wherever else it is
   bound so one key never does two things. key 0 clears the slot. */
void settings_bind(Settings *settings, Action action, int slot, int key);

/* The action key is bound to, or -1. */
int settings_action_for(const Settings *settings, int key);

/* Reads the file at path over settings, which should already hold the
   defaults. Missing files and unknown or malformed lines are ignored, so
   anything not in the file keeps its default. Returns false if the file
   exists but cannot be read. */
bool settings_load(Settings *settings, const char *path);

/* Writes settings to path through a temporary file. Returns false on any
   write error, leaving the existing file in place. */
bool settings_save(const Settings *settings, const char *path);

#endif
