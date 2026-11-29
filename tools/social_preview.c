/* Renders the GitHub social preview (docs/social_preview.png, 1280x640) from
   the game's own sprites, fonts and UI textures, and the website favicon
   (docs/favicon.png) when a second path is given.

     make social-preview

   Needs a display, like `make media`. */

#include <math.h>
#include <raylib.h>
#include <stdio.h>
#include <string.h>

enum { W = 1280, H = 640, TILE = 56 };

static const Color BG_TOP = {84, 104, 116, 255};
static const Color BG_BOTTOM = {50, 62, 74, 255};
static const Color INK = {58, 64, 82, 255};
static const Color WHITE_UI = {250, 251, 255, 255};
static const Color SHADOW = {0, 0, 0, 70};

static const Rectangle SPRITE_FLOOR = {192, 528, 64, 64};
static const Rectangle SPRITE_GOAL_FLOOR = {320, 320, 64, 64};
static const Rectangle SPRITE_GOAL_MARK = {0, 576, 20, 20};
static const Rectangle SPRITE_WALL = {384, 320, 64, 64};
static const Rectangle SPRITE_BOX = {384, 192, 64, 64};
static const Rectangle SPRITE_BOX_DONE = {384, 0, 64, 64};
static const Rectangle SPRITE_PLAYER = {558, 0, 42, 50};

static Texture2D sprites;
static Font display;
static Font display_big;
static Font narrow;

static void fill_rounded(Rectangle r, float radius, Color c) {
  float m = fminf(r.width, r.height);
  DrawRectangleRounded(r, m > 0.0f ? 2.0f * radius / m : 0.0f, 8, c);
}

static void sprite(Rectangle src, Rectangle dst) {
  DrawTexturePro(sprites, src, dst, (Vector2){0, 0}, 0.0f, WHITE);
}

static Vector2 measure(Font f, const char *s, float size, float spacing) {
  return MeasureTextEx(f, s, size, spacing);
}

static void text(Font f, const char *s, float x, float y, float size,
                 float spacing, Color c) {
  DrawTextEx(f, s, (Vector2){roundf(x), roundf(y)}, size, spacing, c);
}

/* A raised Kenney button with a centered label, as ui_button draws it. */
static void button(const char *path, const char *label, Color ink,
                   Rectangle r) {
  Texture2D t = LoadTexture(path);
  SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);
  fill_rounded((Rectangle){r.x + 1, r.y + 4, r.width, r.height}, 6,
               ColorAlpha(BLACK, 0.18f));
  NPatchInfo info = {
      .source = {0, 0, (float)t.width, (float)t.height},
      .left = 12,
      .top = 12,
      .right = 12,
      .bottom = 16,
      .layout = NPATCH_NINE_PATCH,
  };
  DrawTextureNPatch(t, info, r, (Vector2){0, 0}, 0.0f, WHITE);
  float size = 19.0f;
  float sp = 1.5f;
  Vector2 m = measure(display, label, size, sp);
  float x = r.x + (r.width - m.x) / 2.0f;
  float y = r.y + (r.height - 4.0f - size) / 2.0f;

  if (ink.r > 200) { /* white label on a coloured button gets a drop shadow */
    text(display, label, x, y + 2, size, sp, ColorAlpha(BLACK, 0.25f));
  }

  text(display, label, x, y, size, sp, ink);
}

static void board(float x0, float y0) {
  /* clang-format off */
  static const char *rows[] = {
      " #######",
      "##  .  #",
      "#  $#$ #",
      "# .@ * #",
      "#   $. #",
      "########",
  };
  /* clang-format on */
  int nrows = (int)(sizeof(rows) / sizeof(rows[0]));

  /* Floor under the interior, then wall shadows, then walls and objects. */
  for (int y = 0; y < nrows; y++) {
    for (int x = 0; rows[y][x] != '\0'; x++) {
      char c = rows[y][x];
      Rectangle r = {x0 + x * TILE, y0 + y * TILE, TILE, TILE};

      if (c != '#' && c != ' ') {
        sprite(c == '.' || c == '*' ? SPRITE_GOAL_FLOOR : SPRITE_FLOOR, r);
      } else if (c == ' ' && x > 0 && y > 0 && y < nrows - 1 &&
                 x < (int)strlen(rows[y]) - 1) {
        sprite(SPRITE_FLOOR, r);
      }
    }
  }

  for (int y = 0; y < nrows; y++) {
    for (int x = 0; rows[y][x] != '\0'; x++) {
      if (rows[y][x] == '#') {
        Rectangle shadow = {x0 + x * TILE + 3, y0 + y * TILE + 6, TILE, TILE};
        fill_rounded(shadow, 6, SHADOW);
      }
    }
  }

  for (int y = 0; y < nrows; y++) {
    for (int x = 0; rows[y][x] != '\0'; x++) {
      char c = rows[y][x];
      float px = x0 + x * TILE;
      float py = y0 + y * TILE;
      Rectangle r = {px, py, TILE, TILE};

      if (c == '#') {
        sprite(SPRITE_WALL, r);
      } else if (c == '.') {
        float s = 22.0f;
        sprite(SPRITE_GOAL_MARK, (Rectangle){px + (TILE - s) / 2.0f,
                                             py + (TILE - s) / 2.0f, s, s});
      } else if (c == '$' || c == '*') {
        fill_rounded((Rectangle){px + 4, py + 6, TILE - 4, TILE - 2}, 6,
                     SHADOW);
        sprite(c == '*' ? SPRITE_BOX_DONE : SPRITE_BOX, r);
      } else if (c == '@') {
        float w = SPRITE_PLAYER.width * 0.95f;
        float h = SPRITE_PLAYER.height * 0.95f;
        float cx = px + TILE / 2.0f;
        float cy = py + TILE / 2.0f;
        DrawEllipse((int)cx, (int)(cy + h * 0.42f), w * 0.36f, h * 0.1f,
                    SHADOW);
        Rectangle dst = {cx - w / 2.0f, cy - h / 2.0f, w, h};
        sprite(SPRITE_PLAYER, dst);
      }
    }
  }
}

int main(int argc, char **argv) {
  const char *out = argc > 1 ? argv[1] : "docs/social_preview.png";
  SetTraceLogLevel(LOG_WARNING);
  SetConfigFlags(FLAG_WINDOW_HIDDEN | FLAG_MSAA_4X_HINT);
  InitWindow(W, H, "social preview");

  sprites = LoadTexture("assets/sprites/sokobani_spritesheet.png");
  display_big = LoadFontEx("assets/fonts/KenneyFuture.ttf", 128, NULL, 0);
  display = LoadFontEx("assets/fonts/KenneyFuture.ttf", 48, NULL, 0);
  narrow = LoadFontEx("assets/fonts/KenneyFutureNarrow.ttf", 48, NULL, 0);
  SetTextureFilter(display_big.texture, TEXTURE_FILTER_BILINEAR);
  SetTextureFilter(display.texture, TEXTURE_FILTER_BILINEAR);
  SetTextureFilter(narrow.texture, TEXTURE_FILTER_BILINEAR);

  RenderTexture2D target = LoadRenderTexture(W, H);
  BeginTextureMode(target);
  DrawRectangleGradientV(0, 0, W, H, BG_TOP, BG_BOTTOM);

  /* Left column: logo, tagline, feature buttons. */
  float lx = 88.0f;
  const char *logo = "SOKOBANI";
  float logo_size = 84.0f;
  float logo_sp = 4.0f;
  /* Logo, tagline, buttons and footer stack to about 280px; center it. */
  float ly = (H - 280.0f) / 2.0f;
  text(display_big, logo, lx, ly + 9, logo_size, logo_sp,
       ColorAlpha(BLACK, 0.25f));
  text(display_big, logo, lx, ly + 5, logo_size, logo_sp,
       (Color){38, 48, 60, 255});
  text(display_big, logo, lx, ly, logo_size, logo_sp, WHITE_UI);
  float logo_w = measure(display_big, logo, logo_size, logo_sp).x;

  float tag_y = ly + logo_size + 12;
  Color tag = ColorAlpha(WHITE_UI, 0.85f);
  text(narrow, "A box-pushing puzzle game", lx + 3, tag_y, 26, 2, tag);

  float by = ly + logo_size + 70.0f;
  float gap = 14.0f;
  float bw = (logo_w - 2 * gap) / 3.0f;
  button("assets/ui/button_blue.png", "30 LEVELS", WHITE_UI,
         (Rectangle){lx, by, bw, 60});
  button("assets/ui/button_green.png", "SOLVER", WHITE_UI,
         (Rectangle){lx + bw + gap, by, bw, 60});
  button("assets/ui/button_grey.png", "UNDO", INK,
         (Rectangle){lx + 2 * (bw + gap), by, bw, 60});

  text(narrow, "Written in C11 with raylib", lx + 3, by + 88, 20, 2,
       ColorAlpha(WHITE_UI, 0.55f));

  /* Right column: a small level mid-solve. */
  float board_w = 8 * TILE;
  float board_h = 6 * TILE;
  board(W - 80 - board_w, (H - board_h) / 2.0f);

  EndTextureMode();

  Image img = LoadImageFromTexture(target.texture);
  ImageFlipVertical(&img);
  bool ok = ExportImage(img, out);
  UnloadImage(img);

  /* The crate sprite doubles as the website's favicon. */
  if (ok && argc > 2) {
    Image sheet = LoadImage("assets/sprites/sokobani_spritesheet.png");
    Image icon = ImageFromImage(sheet, SPRITE_BOX);
    ok = ExportImage(icon, argv[2]);
    UnloadImage(icon);
    UnloadImage(sheet);
  }

  CloseWindow();
  if (!ok) {
    fprintf(stderr, "failed to write %s\n", out);
    return 1;
  }

  printf("wrote %s\n", out);

  return 0;
}
