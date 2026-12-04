#include "levels.h"
#include "progress.h"
#include "test.h"

#include <stdio.h>
#include <string.h>

static const char *const PATH = "progress_test.tmp";

static void write_file(const char *text) {
  FILE *file = fopen(PATH, "wb");
  if (file != NULL) {
    fputs(text, file);
    fclose(file);
  }
}

static void test_keys(void) {
  EXPECT(progress_key(levels_get(0)) == progress_key(levels_get(0)));
  EXPECT(progress_key(levels_get(0)) != progress_key(levels_get(1)));
}

static void test_record_keeps_bests(void) {
  progress_clear();
  EXPECT(progress_find(1) == NULL);
  EXPECT(progress_record(1, 40, 12, 10));
  EXPECT(!progress_record(1, 50, 14, 0));
  EXPECT(progress_record(1, 30, 15, 0));
  EXPECT(progress_record(1, 60, 11, 0));

  const ProgressRecord *r = progress_find(1);
  EXPECT(r != NULL && r->moves == 30 && r->pushes == 11 && r->par == 10);
  EXPECT_EQ(progress_count(), 1);
}

static void test_player_beats_par(void) {
  progress_clear();
  progress_record(2, 20, 9, 12);
  EXPECT_EQ(progress_find(2)->par, 9);
  progress_record(3, 20, 9, 0);
  EXPECT_EQ(progress_find(3)->par, 9);
  EXPECT_EQ(progress_stars(progress_find(3)), 3);
}

static void test_stars(void) {
  EXPECT_EQ(progress_stars(NULL), 0);
  EXPECT_EQ(progress_stars_for(10, 0), 3);
  EXPECT_EQ(progress_stars_for(10, 10), 3);
  EXPECT_EQ(progress_stars_for(12, 10), 2);
  EXPECT_EQ(progress_stars_for(13, 10), 1);
  EXPECT_EQ(progress_stars_for(50, 40), 2);
  EXPECT_EQ(progress_stars_for(51, 40), 1);
}

static void test_round_trip(void) {
  progress_clear();
  progress_record(0xfedcba9876543210ULL, 100, 30, 28);
  progress_record(7, 5, 1, 1);
  EXPECT(progress_save(PATH));

  progress_clear();
  EXPECT(progress_load(PATH));
  EXPECT_EQ(progress_count(), 2);
  const ProgressRecord *r = progress_find(0xfedcba9876543210ULL);
  EXPECT(r != NULL && r->moves == 100 && r->pushes == 30 && r->par == 28);
  r = progress_find(7);
  EXPECT(r != NULL && r->moves == 5 && r->pushes == 1 && r->par == 1);
  remove(PATH);
}

static void test_missing_file(void) {
  progress_record(9, 9, 9, 9);
  remove(PATH);
  EXPECT(progress_load(PATH));
  EXPECT_EQ(progress_count(), 0);
}

static void test_skips_bad_lines(void) {
  write_file("sokobani progress 1\n"
             "# comment\n"
             "00000000000000aa 10 4 4\n"
             "not a record\n"
             "00000000000000bb 3 9 1\n"
             "00000000000000cc -1 0 0\n"
             "00000000000000dd 10 4 4 extra\n"
             "00000000000000aa 12 3 0\n"
             "00000000000000ee 8 2 0\r\n");
  EXPECT(progress_load(PATH));
  EXPECT_EQ(progress_count(), 2);
  const ProgressRecord *r = progress_find(0xaa);
  EXPECT(r != NULL && r->moves == 10 && r->pushes == 3 && r->par == 3);
  EXPECT(progress_find(0xee) != NULL);
  remove(PATH);
}

static void test_rejects_unknown_file(void) {
  write_file("sokobani progress 3\n00000000000000aa 10 4 4\n");
  EXPECT(!progress_load(PATH));
  EXPECT_EQ(progress_count(), 0);
  write_file("");
  EXPECT(!progress_load(PATH));
  remove(PATH);
}

static void test_coins(void) {
  progress_clear();
  EXPECT(!progress_record_coins(5, 2));
  progress_record(5, 10, 4, 4);
  EXPECT(progress_record_coins(5, 2));
  EXPECT(!progress_record_coins(5, 1));
  EXPECT(progress_save(PATH));
  EXPECT(progress_load(PATH));
  const ProgressRecord *r = progress_find(5);
  EXPECT(r != NULL && r->coins == 2);

  write_file("sokobani progress 1\n00000000000000aa 10 4 4\n");
  EXPECT(progress_load(PATH));
  r = progress_find(0xaa);
  EXPECT(r != NULL && r->coins == 0);
  remove(PATH);
}

static void test_save_fails_cleanly(void) {
  progress_clear();
  progress_record(1, 1, 1, 1);
  EXPECT(!progress_save("no/such/dir/progress.txt"));
}

int main(void) {
  RUN_TEST(test_keys);
  RUN_TEST(test_record_keeps_bests);
  RUN_TEST(test_player_beats_par);
  RUN_TEST(test_stars);
  RUN_TEST(test_round_trip);
  RUN_TEST(test_missing_file);
  RUN_TEST(test_skips_bad_lines);
  RUN_TEST(test_rejects_unknown_file);
  RUN_TEST(test_coins);
  RUN_TEST(test_save_fails_cleanly);

  return TEST_REPORT();
}
