#include "input.h"

#include <raylib.h>
#include <stdio.h>
#include <string.h>

static const char *const LABELS[ACTION_COUNT] = {
    "Move up",      "Move down",  "Move left",      "Move right",
    "Undo",         "Redo",       "Restart level",  "Hint",
    "Solve",        "Next level", "Previous level", "Instant moves",
    "Sound on/off", "Zoom in",    "Zoom out",       "Reset view",
};

void input_defaults(KeyBindings out) {
  const KeyBindings defaults = {
      [ACTION_UP] = {KEY_UP, KEY_W, KEY_K},
      [ACTION_DOWN] = {KEY_DOWN, KEY_S, KEY_J},
      [ACTION_LEFT] = {KEY_LEFT, KEY_A, KEY_H},
      [ACTION_RIGHT] = {KEY_RIGHT, KEY_D, KEY_L},
      [ACTION_UNDO] = {KEY_Z, KEY_U, KEY_BACKSPACE},
      [ACTION_REDO] = {KEY_Y},
      [ACTION_RESTART] = {KEY_R},
      [ACTION_HINT] = {KEY_G},
      [ACTION_SOLVE] = {KEY_TAB},
      [ACTION_NEXT] = {KEY_N, KEY_RIGHT_BRACKET},
      [ACTION_PREV] = {KEY_P, KEY_LEFT_BRACKET},
      [ACTION_INSTANT] = {KEY_I},
      [ACTION_SOUND] = {KEY_M},
      [ACTION_ZOOM_IN] = {KEY_EQUAL, KEY_KP_ADD},
      [ACTION_ZOOM_OUT] = {KEY_MINUS, KEY_KP_SUBTRACT},
      [ACTION_RESET_VIEW] = {KEY_ZERO, KEY_KP_0},
  };
  memcpy(out, defaults, sizeof(KeyBindings));
}

const char *input_key_name(int key) {
  static char buf[16];
  static const struct {
    int key;
    const char *name;
  } NAMES[] = {
      {KEY_UP, "Up"},
      {KEY_DOWN, "Down"},
      {KEY_LEFT, "Left"},
      {KEY_RIGHT, "Right"},
      {KEY_SPACE, "Space"},
      {KEY_TAB, "Tab"},
      {KEY_BACKSPACE, "Bksp"},
      {KEY_DELETE, "Del"},
      {KEY_INSERT, "Ins"},
      {KEY_HOME, "Home"},
      {KEY_END, "End"},
      {KEY_PAGE_UP, "PgUp"},
      {KEY_PAGE_DOWN, "PgDn"},
      {KEY_LEFT_SHIFT, "Shift"},
      {KEY_RIGHT_SHIFT, "RShift"},
      {KEY_LEFT_ALT, "Alt"},
      {KEY_RIGHT_ALT, "AltGr"},
      {KEY_CAPS_LOCK, "Caps"},
      {KEY_KP_ADD, "Num+"},
      {KEY_KP_SUBTRACT, "Num-"},
      {KEY_KP_MULTIPLY, "Num*"},
      {KEY_KP_DIVIDE, "Num/"},
      {KEY_KP_DECIMAL, "Num."},
      {KEY_APOSTROPHE, "'"},
      {KEY_COMMA, ","},
      {KEY_MINUS, "-"},
      {KEY_PERIOD, "."},
      {KEY_SEMICOLON, ";"},
      {KEY_EQUAL, "="},
      {KEY_LEFT_BRACKET, "["},
      {KEY_RIGHT_BRACKET, "]"},
      {KEY_BACKSLASH, "\\"},
      {KEY_GRAVE, "`"},
  };

  if (key <= 0) {
    return "";
  }

  for (size_t i = 0; i < sizeof(NAMES) / sizeof(NAMES[0]); i++) {
    if (NAMES[i].key == key) {
      return NAMES[i].name;
    }
  }

  if ((key >= KEY_A && key <= KEY_Z) || (key >= KEY_ZERO && key <= KEY_NINE)) {
    snprintf(buf, sizeof(buf), "%c", (char)key);
  } else if (key >= KEY_KP_0 && key <= KEY_KP_9) {
    snprintf(buf, sizeof(buf), "Num%d", key - KEY_KP_0);
  } else if (key >= KEY_F1 && key <= KEY_F12) {
    snprintf(buf, sizeof(buf), "F%d", key - KEY_F1 + 1);
  } else {
    snprintf(buf, sizeof(buf), "#%d", key);
  }

  return buf;
}

bool input_key_reserved(int key) {
  return key == KEY_ESCAPE || key == KEY_ENTER || key == KEY_KP_ENTER ||
         key == KEY_F1 || key == KEY_F11 || key == KEY_SLASH ||
         key == KEY_LEFT_CONTROL || key == KEY_RIGHT_CONTROL ||
         key == KEY_LEFT_SUPER || key == KEY_RIGHT_SUPER;
}

const char *input_action_label(Action action) {
  return action >= 0 && action < ACTION_COUNT ? LABELS[action] : "";
}

const char *input_action_key(const Settings *settings, Action action) {
  for (int s = 0; s < SETTINGS_KEYS; s++) {
    if (settings->keys[action][s] != 0) {
      return input_key_name(settings->keys[action][s]);
    }
  }

  return "";
}

static bool repeats(Action action) {
  return action <= ACTION_REDO || action == ACTION_ZOOM_IN ||
         action == ACTION_ZOOM_OUT;
}

static bool ctrl_down(void) {
  return IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
}

bool input_action(const Settings *settings, Action action) {
  if (action < 0 || action >= ACTION_COUNT) {
    return false;
  }

  if (ctrl_down()) {
    return false;
  }

  for (int s = 0; s < SETTINGS_KEYS; s++) {
    int key = settings->keys[action][s];
    if (key == 0) {
      continue;
    }

    if (IsKeyPressed(key) || (repeats(action) && IsKeyPressedRepeat(key))) {
      return true;
    }
  }

  return false;
}
