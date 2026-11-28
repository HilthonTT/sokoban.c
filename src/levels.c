#include "levels.h"

#include "game.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

static const char *const LEVELS[] = {
    "#######\n"
    "#     #\n"
    "# @$  #\n"
    "#   . #\n"
    "#######\n",

    "  ######\n"
    "  #    #\n"
    "### $$ #\n"
    "#  .#. #\n"
    "# @    #\n"
    "########\n",

    "#######\n"
    "#.  # #\n"
    "# $   #\n"
    "#  #$ #\n"
    "##@  .#\n"
    " ######\n",

    "########\n"
    "#  .   #\n"
    "# #$## #\n"
    "# $@ . #\n"
    "## #$# #\n"
    " #  .  #\n"
    " #######\n",

    "######\n"
    "#.   #\n"
    "#  # #\n"
    "# $$ #\n"
    "#. @ #\n"
    "######\n",

    " ######\n"
    "##    #\n"
    "#  #$ ##\n"
    "# $  . #\n"
    "#.#@ $ #\n"
    "#   .  #\n"
    "########\n",

    " #######\n"
    " #  .  #\n"
    "## $#$ ##\n"
    "#. @   .#\n"
    "## $#$ ##\n"
    " #  .  #\n"
    " #######\n",

    "#######\n"
    "#. .  #\n"
    "# $#$ #\n"
    "#  @  #\n"
    "# $#$ #\n"
    "#. .  #\n"
    "#######\n",

    "#########\n"
    "#   #   #\n"
    "# $ . $ #\n"
    "## .@. ##\n"
    "# $ . $ #\n"
    "#   #   #\n"
    "#########\n",
};

enum { BUILTIN_COUNT = sizeof LEVELS / sizeof LEVELS[0] };

static char *imported[LEVELS_MAX];
static int imported_count = 0;

int levels_count(void) {
  return BUILTIN_COUNT + imported_count;
}

const char *levels_get(int index) {
  if (index < 0 || index >= levels_count()) {
    return NULL;
  }
  if (index < BUILTIN_COUNT) {
    return LEVELS[index];
  }
  return imported[index - BUILTIN_COUNT];
}

static bool is_board_line(const char *line, size_t len) {
  bool wall = false;
  for (size_t i = 0; i < len; i++) {
    if (strchr("#@+$*.-_ ", line[i]) == NULL) {
      return false;
    }
    wall = wall || line[i] == '#';
  }
  return wall;
}

static bool contains(const char *level) {
  for (int i = 0; i < levels_count(); i++) {
    if (strcmp(levels_get(i), level) == 0) {
      return true;
    }
  }
  return false;
}

/* Validates the board in buf and appends it. Returns true if added. */
static bool add_level(const char *buf) {
  static Game game;
  if (levels_count() >= LEVELS_MAX || contains(buf) ||
      !game_load(&game, buf, NULL)) {
    return false;
  }
  size_t size = strlen(buf) + 1;
  char *copy = malloc(size);
  if (copy == NULL) {
    return false;
  }
  memcpy(copy, buf, size);
  imported[imported_count++] = copy;
  return true;
}

int levels_import(const char *text, int *first) {
  enum { BUF_SIZE = (GAME_MAX_WIDTH + 1) * GAME_MAX_HEIGHT + 1 };
  char buf[BUF_SIZE];
  size_t len = 0;
  bool overflow = false;
  int added = 0;

  *first = levels_count();
  if (text == NULL) {
    return 0;
  }
  const char *line = text;
  for (;;) {
    size_t line_len = strcspn(line, "\n");
    size_t trimmed = line_len;
    while (trimmed > 0 &&
           (line[trimmed - 1] == '\r' || line[trimmed - 1] == ' ')) {
      trimmed--;
    }
    if (is_board_line(line, trimmed)) {
      /* Room for the line, its newline and the final terminator. */
      if (trimmed + 2 > sizeof buf - len) {
        overflow = true;
      } else {
        memcpy(buf + len, line, trimmed);
        len += trimmed;
        buf[len++] = '\n';
      }
    } else if (len > 0) {
      buf[len] = '\0';
      if (!overflow && add_level(buf)) {
        added++;
      }
      len = 0;
      overflow = false;
    }
    if (line[line_len] == '\0') {
      break;
    }
    line += line_len + 1;
  }
  if (len > 0) {
    buf[len] = '\0';
    if (!overflow && add_level(buf)) {
      added++;
    }
  }
  return added;
}

void levels_free(void) {
  for (int i = 0; i < imported_count; i++) {
    free(imported[i]);
  }
  imported_count = 0;
}
