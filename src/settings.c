#include "settings.h"

#include <stdio.h>
#include <string.h>

static const char *const HEADER = "sokobani settings 1";

static const char *const ACTION_IDS[ACTION_COUNT] = {
    "up",      "down",    "left",     "right",      "undo",     "redo",
    "restart", "hint",    "solve",    "next",       "previous", "instant",
    "sound",   "zoom-in", "zoom-out", "reset-view",
};

static const char *const SPEED_IDS[SPEED_COUNT] = {"slow", "normal", "fast"};

const char *settings_action_id(Action action) {
  return action >= 0 && action < ACTION_COUNT ? ACTION_IDS[action] : "";
}

void settings_reset(Settings *settings, const int *defaults) {
  settings->volume = 80;
  settings->muted = false;
  settings->speed = SPEED_NORMAL;
  settings->instant = false;
  settings->markers = false;
  settings->fullscreen = false;
  memcpy(settings->keys, defaults, sizeof(KeyBindings));
}

static bool valid_key(int key) {
  return key > 0 && key <= SETTINGS_KEY_MAX;
}

void settings_bind(Settings *settings, Action action, int slot, int key) {
  if (action < 0 || action >= ACTION_COUNT || slot < 0 ||
      slot >= SETTINGS_KEYS) {
    return;
  }

  if (valid_key(key)) {
    for (int a = 0; a < ACTION_COUNT; a++) {
      for (int s = 0; s < SETTINGS_KEYS; s++) {
        if (settings->keys[a][s] == key) {
          settings->keys[a][s] = 0;
        }
      }
    }
  } else {
    key = 0;
  }

  settings->keys[action][slot] = key;
}

int settings_action_for(const Settings *settings, int key) {
  if (!valid_key(key)) {
    return -1;
  }

  for (int a = 0; a < ACTION_COUNT; a++) {
    for (int s = 0; s < SETTINGS_KEYS; s++) {
      if (settings->keys[a][s] == key) {
        return a;
      }
    }
  }

  return -1;
}

static bool read_bool(const char *value, bool *out) {
  if (strcmp(value, "on") == 0) {
    *out = true;
  } else if (strcmp(value, "off") == 0) {
    *out = false;
  } else {
    return false;
  }

  return true;
}

static const char *bool_id(bool value) {
  return value ? "on" : "off";
}

static void read_keys(Settings *settings, const char *line) {
  char id[32];
  int keys[SETTINGS_KEYS] = {0};
  int n = sscanf(line, "key %31s %d %d %d", id, &keys[0], &keys[1], &keys[2]);

  if (n < 2) {
    return;
  }

  for (int a = 0; a < ACTION_COUNT; a++) {
    if (strcmp(id, ACTION_IDS[a]) != 0) {
      continue;
    }

    for (int s = 0; s < SETTINGS_KEYS; s++) {
      settings->keys[a][s] = 0;
    }

    for (int s = 0; s < n - 1; s++) {
      settings_bind(settings, (Action)a, s, keys[s]);
    }

    return;
  }
}

static void read_line(Settings *settings, const char *line) {
  char name[32];
  char value[32];
  int number = 0;

  if (strncmp(line, "key ", 4) == 0) {
    read_keys(settings, line);
    return;
  }

  if (sscanf(line, "%31s %31s", name, value) != 2) {
    return;
  }

  if (strcmp(name, "volume") == 0 && sscanf(value, "%d", &number) == 1 &&
      number >= 0 && number <= SETTINGS_VOLUME_MAX) {
    settings->volume = number;
  } else if (strcmp(name, "muted") == 0) {
    read_bool(value, &settings->muted);
  } else if (strcmp(name, "instant") == 0) {
    read_bool(value, &settings->instant);
  } else if (strcmp(name, "markers") == 0) {
    read_bool(value, &settings->markers);
  } else if (strcmp(name, "fullscreen") == 0) {
    read_bool(value, &settings->fullscreen);
  } else if (strcmp(name, "speed") == 0) {
    for (int i = 0; i < SPEED_COUNT; i++) {
      if (strcmp(value, SPEED_IDS[i]) == 0) {
        settings->speed = (AnimSpeed)i;
      }
    }
  }
}

bool settings_load(Settings *settings, const char *path) {
  FILE *file = fopen(path, "rb");
  if (file == NULL) {
    return true;
  }

  char line[256];
  /* The header must match exactly, so "sokobani settings 10" from a later
     version is not read as version 1. */
  size_t header_len = strlen(HEADER);
  bool ok = fgets(line, sizeof(line), file) != NULL &&
            strncmp(line, HEADER, header_len) == 0 &&
            strspn(line + header_len, " \t\r\n") == strlen(line + header_len);

  while (ok && fgets(line, sizeof(line), file) != NULL) {
    if (line[0] != '#') {
      read_line(settings, line);
    }
  }

  fclose(file);

  return ok;
}

bool settings_save(const Settings *settings, const char *path) {
  char tmp[1024];
  if ((size_t)snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= sizeof(tmp)) {
    return false;
  }

  FILE *file = fopen(tmp, "wb");
  if (file == NULL) {
    return false;
  }

  int speed = settings->speed >= 0 && settings->speed < SPEED_COUNT
                  ? (int)settings->speed
                  : (int)SPEED_NORMAL;
  bool ok =
      fprintf(file,
              "%s\nvolume %d\nmuted %s\nspeed %s\ninstant %s\n"
              "markers %s\nfullscreen %s\n"
              "# key ACTION KEY... (raylib key codes, 0 for none)\n",
              HEADER, settings->volume, bool_id(settings->muted),
              SPEED_IDS[speed], bool_id(settings->instant),
              bool_id(settings->markers), bool_id(settings->fullscreen)) > 0;

  for (int a = 0; ok && a < ACTION_COUNT; a++) {
    ok = fprintf(file, "key %s %d %d %d\n", ACTION_IDS[a], settings->keys[a][0],
                 settings->keys[a][1], settings->keys[a][2]) > 0;
  }

  ok = fclose(file) == 0 && ok;
#if defined(_WIN32)
  /* rename does not replace an existing file on Windows. */
  if (ok) {
    remove(path);
  }
#endif
  if (!ok || rename(tmp, path) != 0) {
    remove(tmp);
    return false;
  }

  return true;
}
