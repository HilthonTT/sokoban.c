#include "capture.h"

#include <msf_gif.h>
#include <raylib.h>
#include <rlgl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Script commands, one per line ('#' starts a comment):
     size W H          resize the window
     wait N            run N frames
     key NAME          tap a key (held for one frame)
     hold NAME         press a key until release
     release NAME
     mouse X Y         move the mouse
     click X Y         move the mouse and click the left button
     cursor on|off     draw a mouse pointer into captured frames
     shot FILE.png     save the next frame
     gif FILE.gif      start recording every frame
     end               stop recording and write the gif */

/* raylib's AutomationEventType, which raylib.h does not expose. */
enum {
  INPUT_KEY_UP = 1,
  INPUT_KEY_DOWN = 2,
  INPUT_MOUSE_BUTTON_UP = 5,
  INPUT_MOUSE_BUTTON_DOWN = 6,
  INPUT_MOUSE_POSITION = 7,
};

enum { MAX_LINES = 4096, MAX_RELEASES = 16 };

static const float FRAME_TIME = 1.0f / 30.0f;

static char *script;
static char *lines[MAX_LINES];
static int line_count;
static int line_pos;
static int wait_frames;
static int releases[MAX_RELEASES];
static int release_count;
static bool release_mouse;
static bool draw_cursor;
/* Starts off-screen; re-sent every frame so the real mouse cannot move it. */
static Vector2 cursor = {-100.0f, -100.0f};

static char shot_path[512];
static bool recording;
static char gif_path[512];
static MsfGifState gif;
static int gif_frames;

typedef struct {
  const char *name;
  int key;
} KeyName;

/* clang-format off */
static const KeyName KEYS[] = {
    {"up", KEY_UP},       {"down", KEY_DOWN},
    {"left", KEY_LEFT},   {"right", KEY_RIGHT},
    {"enter", KEY_ENTER}, {"escape", KEY_ESCAPE},
    {"tab", KEY_TAB},     {"space", KEY_SPACE},
    {"slash", KEY_SLASH}, {"pagedown", KEY_PAGE_DOWN},
    {"shift", KEY_LEFT_SHIFT},
};
/* clang-format on */

static int key_code(const char *name) {
  for (size_t i = 0; i < sizeof(KEYS) / sizeof(KEYS[0]); i++) {
    if (strcmp(KEYS[i].name, name) == 0) {
      return KEYS[i].key;
    }
  }

  if (strlen(name) == 1) {
    char c = name[0];
    if (c >= 'a' && c <= 'z') {
      return KEY_A + (c - 'a');
    }

    if (c >= '0' && c <= '9') {
      return KEY_ZERO + (c - '0');
    }
  }

  fprintf(stderr, "capture: unknown key '%s'\n", name);

  return KEY_NULL;
}

static void send(unsigned int type, int a, int b) {
  AutomationEvent event = {0, type, {a, b, 0, 0}};
  PlayAutomationEvent(event);
}

bool capture_start(const char *script_path) {
  script = LoadFileText(script_path);
  if (script == NULL) {
    fprintf(stderr, "capture: cannot read %s\n", script_path);
    return false;
  }

  char *p = script;
  while (*p != '\0' && line_count < MAX_LINES) {
    lines[line_count++] = p;
    p += strcspn(p, "\n");

    if (*p == '\n') {
      *p++ = '\0';
    }
  }

  return true;
}

static void finish_gif(void) {
  if (!recording) {
    return;
  }

  MsfGifResult result = msf_gif_end(&gif);
  if (result.data != NULL &&
      SaveFileData(gif_path, result.data, (int)result.dataSize)) {
    printf("capture: wrote %s (%d frames)\n", gif_path, gif_frames);
  } else {
    fprintf(stderr, "capture: failed to write %s\n", gif_path);
  }

  msf_gif_free(result);
  recording = false;
}

/* Runs one command. Returns false at a wait. */
static bool run_line(const char *line) {
  char cmd[32] = "";
  char arg[512] = "";
  int x = 0;
  int y = 0;

  if (sscanf(line, " %31s", cmd) != 1 || cmd[0] == '#') {
    return true;
  }

  if (strcmp(cmd, "wait") == 0 && sscanf(line, " %*s %d", &x) == 1) {
    wait_frames = x;
    return false;
  } else if (strcmp(cmd, "size") == 0 &&
             sscanf(line, " %*s %d %d", &x, &y) == 2) {
    SetWindowSize(x, y);
  } else if (strcmp(cmd, "key") == 0 && sscanf(line, " %*s %31s", arg) == 1) {
    int key = key_code(arg);
    send(INPUT_KEY_DOWN, key, 0);

    if (release_count < MAX_RELEASES) {
      releases[release_count++] = key;
    }
  } else if (strcmp(cmd, "hold") == 0 && sscanf(line, " %*s %31s", arg) == 1) {
    send(INPUT_KEY_DOWN, key_code(arg), 0);
  } else if (strcmp(cmd, "release") == 0 &&
             sscanf(line, " %*s %31s", arg) == 1) {
    send(INPUT_KEY_UP, key_code(arg), 0);
  } else if (strcmp(cmd, "mouse") == 0 &&
             sscanf(line, " %*s %d %d", &x, &y) == 2) {
    send(INPUT_MOUSE_POSITION, x, y);
    cursor = (Vector2){(float)x, (float)y};
  } else if (strcmp(cmd, "click") == 0 &&
             sscanf(line, " %*s %d %d", &x, &y) == 2) {
    send(INPUT_MOUSE_POSITION, x, y);
    send(INPUT_MOUSE_BUTTON_DOWN, MOUSE_BUTTON_LEFT, 0);
    cursor = (Vector2){(float)x, (float)y};
    release_mouse = true;
  } else if (strcmp(cmd, "cursor") == 0 &&
             sscanf(line, " %*s %31s", arg) == 1) {
    draw_cursor = strcmp(arg, "on") == 0;
  } else if (strcmp(cmd, "shot") == 0 && sscanf(line, " %*s %511s", arg) == 1) {
    snprintf(shot_path, sizeof(shot_path), "%s", arg);
  } else if (strcmp(cmd, "gif") == 0 && sscanf(line, " %*s %511s", arg) == 1) {
    finish_gif();
    snprintf(gif_path, sizeof(gif_path), "%s", arg);
    msf_gif_begin(&gif, GetScreenWidth(), GetScreenHeight());
    recording = true;
    gif_frames = 0;
  } else if (strcmp(cmd, "end") == 0) {
    finish_gif();
  } else {
    fprintf(stderr, "capture: bad command '%s'\n", line);
  }

  return true;
}

bool capture_step(float *dt) {
  *dt = FRAME_TIME;
  send(INPUT_MOUSE_POSITION, (int)cursor.x, (int)cursor.y);

  for (int i = 0; i < release_count; i++) {
    send(INPUT_KEY_UP, releases[i], 0);
  }

  release_count = 0;
  if (release_mouse) {
    send(INPUT_MOUSE_BUTTON_UP, MOUSE_BUTTON_LEFT, 0);
    release_mouse = false;
  }

  if (wait_frames > 0) {
    wait_frames--;
    return true;
  }

  while (line_pos < line_count) {
    if (!run_line(lines[line_pos++])) {
      return true;
    }
  }

  finish_gif();
  UnloadFileText(script);

  return false;
}

static void draw_pointer(Vector2 p) {
  /* A classic arrow pointer, white with a dark outline. */
  const Vector2 shape[] = {{0, 0},   {0, 17}, {4, 13}, {7, 20},
                           {10, 19}, {7, 12}, {12, 12}};
  const int n = (int)(sizeof(shape) / sizeof(shape[0]));
  Vector2 pts[8];

  for (int i = 0; i < n; i++) {
    pts[i] = (Vector2){p.x + shape[i].x * 1.2f, p.y + shape[i].y * 1.2f};
  }

  /* Fan the polygon from its tip. raylib culls one winding order, so draw
     both. */
  for (int i = 2; i < n; i++) {
    DrawTriangle(pts[0], pts[i], pts[i - 1], WHITE);
    DrawTriangle(pts[0], pts[i - 1], pts[i], WHITE);
  }

  for (int i = 0; i < n; i++) {
    DrawLineEx(pts[i], pts[(i + 1) % n], 1.6f, (Color){30, 30, 30, 255});
  }
}

void capture_frame(void) {
  if (draw_cursor) {
    draw_pointer(cursor);
  }

  if (shot_path[0] == '\0' && !recording) {
    return;
  }

  rlDrawRenderBatchActive();
  Image image = LoadImageFromScreen();

  if (shot_path[0] != '\0') {
    if (ExportImage(image, shot_path)) {
      printf("capture: wrote %s\n", shot_path);
    }

    shot_path[0] = '\0';
  }

  if (recording) {
    /* 30 frames a second in whole centiseconds: 3, 3, 4, ... */
    int cs = gif_frames % 3 == 2 ? 4 : 3;
    msf_gif_frame(&gif, image.data, cs, 16, image.width * 4);
    gif_frames++;
  }

  UnloadImage(image);
}
