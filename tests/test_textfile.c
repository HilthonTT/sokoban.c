#include "test.h"
#include "textfile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void write_file(const char *path, const char *text) {
  FILE *file = fopen(path, "wb");
  if (file != NULL) {
    fputs(text, file);
    fclose(file);
  }
}

static void test_reads_whole_file(void) {
  const char *path = "textfile_test.tmp";
  write_file(path, "#####\n#@$.#\n#####\n");
  char *text = textfile_read(path, TEXTFILE_MAX, true);
  EXPECT(text != NULL && strcmp(text, "#####\n#@$.#\n#####\n") == 0);
  free(text);
  remove(path);
}

static void test_rejects_large_file(void) {
  const char *path = "textfile_test.tmp";
  static char big[200001];
  memset(big, '#', sizeof(big) - 1);
  write_file(path, big);
  EXPECT(textfile_read(path, 1000, true) == NULL);
  char *text = textfile_read(path, sizeof(big), true);
  EXPECT(text != NULL && strlen(text) == sizeof(big) - 1);
  free(text);
  remove(path);
}

static void test_missing_file(void) {
  EXPECT(textfile_read("no/such/file.xsb", TEXTFILE_MAX, false) == NULL);
  EXPECT(textfile_read(NULL, TEXTFILE_MAX, false) == NULL);
}

static void test_rejects_directory(void) {
  EXPECT(textfile_read(".", TEXTFILE_MAX, true) == NULL);
}

static void test_commit_replaces_file(void) {
  const char *path = "textfile_commit.tmp";
  char tmp[256];
  write_file(path, "old");

  FILE *file = textfile_begin(path, tmp, sizeof(tmp));
  EXPECT(file != NULL);
  if (file != NULL) {
    fputs("new", file);
    EXPECT(textfile_commit(file, tmp, path, true));
  }

  char *text = textfile_read(path, TEXTFILE_MAX, true);
  EXPECT(text != NULL && strcmp(text, "new") == 0);
  free(text);
  EXPECT(textfile_read(tmp, TEXTFILE_MAX, false) == NULL);
  remove(path);
}

static void test_failed_commit_keeps_old_file(void) {
  const char *path = "textfile_commit.tmp";
  char tmp[256];
  write_file(path, "old");

  FILE *file = textfile_begin(path, tmp, sizeof(tmp));
  EXPECT(file != NULL);
  if (file != NULL) {
    fputs("partial", file);
    EXPECT(!textfile_commit(file, tmp, path, false));
  }

  char *text = textfile_read(path, TEXTFILE_MAX, true);
  EXPECT(text != NULL && strcmp(text, "old") == 0);
  free(text);
  EXPECT(textfile_read(tmp, TEXTFILE_MAX, false) == NULL);
  remove(path);
}

static void test_begin_rejects_long_path(void) {
  char tmp[8];
  EXPECT(textfile_begin("much_too_long", tmp, sizeof(tmp)) == NULL);
}

int main(void) {
  RUN_TEST(test_reads_whole_file);
  RUN_TEST(test_rejects_large_file);
  RUN_TEST(test_missing_file);
  RUN_TEST(test_rejects_directory);
  RUN_TEST(test_commit_replaces_file);
  RUN_TEST(test_failed_commit_keeps_old_file);
  RUN_TEST(test_begin_rejects_long_path);

  return TEST_REPORT();
}
