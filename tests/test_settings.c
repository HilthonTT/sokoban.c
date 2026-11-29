#include "settings.h"
#include "test.h"

#include <stdio.h>
#include <string.h>

static const char *const PATH = "settings_test.tmp";

static KeyBindings defaults;

static void make_defaults(void) {
  memset(defaults, 0, sizeof(defaults));
  for (int a = 0; a < ACTION_COUNT; a++) {
    defaults[a][0] = 100 + a;
  }

  defaults[ACTION_UP][1] = 87;
}

static void write_file(const char *text) {
  FILE *file = fopen(PATH, "wb");
  if (file != NULL) {
    fputs(text, file);
    fclose(file);
  }
}

static void test_defaults(void) {
  Settings s;
  settings_reset(&s, &defaults[0][0]);
  EXPECT_EQ(s.volume, 80);
  EXPECT(!s.muted);
  EXPECT_EQ(s.speed, SPEED_NORMAL);
  EXPECT_EQ(s.keys[ACTION_UP][1], 87);
  EXPECT_EQ(settings_action_for(&s, 87), ACTION_UP);
  EXPECT_EQ(settings_action_for(&s, 99), -1);
  EXPECT_EQ(settings_action_for(&s, 0), -1);
}

static void test_bind_moves_key(void) {
  Settings s;
  settings_reset(&s, &defaults[0][0]);

  /* W moves from up to hint. */
  settings_bind(&s, ACTION_HINT, 1, 87);
  EXPECT_EQ(s.keys[ACTION_UP][1], 0);
  EXPECT_EQ(s.keys[ACTION_HINT][1], 87);
  EXPECT_EQ(settings_action_for(&s, 87), ACTION_HINT);

  settings_bind(&s, ACTION_HINT, 1, 0);
  EXPECT_EQ(s.keys[ACTION_HINT][1], 0);
  EXPECT_EQ(settings_action_for(&s, 87), -1);

  /* Out of range is ignored. */
  settings_bind(&s, ACTION_COUNT, 0, 5);
  settings_bind(&s, ACTION_UP, SETTINGS_KEYS, 5);
  EXPECT_EQ(settings_action_for(&s, 5), -1);
}

static void test_round_trip(void) {
  Settings s;
  settings_reset(&s, &defaults[0][0]);
  s.volume = 35;
  s.muted = true;
  s.speed = SPEED_FAST;
  s.instant = true;
  s.markers = true;
  s.fullscreen = true;
  settings_bind(&s, ACTION_SOLVE, 2, 300);
  EXPECT(settings_save(&s, PATH));

  Settings t;
  settings_reset(&t, &defaults[0][0]);
  EXPECT(settings_load(&t, PATH));
  EXPECT_EQ(t.volume, 35);
  EXPECT(t.muted && t.instant && t.markers && t.fullscreen);
  EXPECT_EQ(t.speed, SPEED_FAST);
  EXPECT(memcmp(t.keys, s.keys, sizeof(KeyBindings)) == 0);
  remove(PATH);
}

static void test_bad_input(void) {
  Settings s;
  settings_reset(&s, &defaults[0][0]);

  remove(PATH);
  EXPECT(settings_load(&s, PATH));
  EXPECT_EQ(s.volume, 80);

  write_file("not a settings file\nvolume 10\n");
  EXPECT(!settings_load(&s, PATH));
  EXPECT_EQ(s.volume, 80);

  /* A later version's header is not mistaken for this one's. */
  write_file("sokobani settings 10\nvolume 10\n");
  EXPECT(!settings_load(&s, PATH));
  EXPECT_EQ(s.volume, 80);

  write_file("sokobani settings 1\nvolume 900\nspeed warp\nmuted maybe\n"
             "key nothing 1 2 3\nkey hint 87\ngarbage\n");
  EXPECT(settings_load(&s, PATH));
  EXPECT_EQ(s.volume, 80);
  EXPECT_EQ(s.speed, SPEED_NORMAL);
  EXPECT(!s.muted);
  /* A key line replaces every slot of its action and takes the key from
     the action that had it. */
  EXPECT_EQ(s.keys[ACTION_HINT][0], 87);
  EXPECT_EQ(s.keys[ACTION_HINT][1], 0);
  EXPECT_EQ(s.keys[ACTION_UP][1], 0);
  remove(PATH);
}

int main(void) {
  make_defaults();
  RUN_TEST(test_defaults);
  RUN_TEST(test_bind_moves_key);
  RUN_TEST(test_round_trip);
  RUN_TEST(test_bad_input);

  return TEST_REPORT();
}
