#include "levels.h"
#include "test.h"

#include <string.h>

static void test_import(void) {
  int builtin = levels_count();
  int first = -1;
  const char *text = "; Pack title\r\n"
                     "Title: one\r\n"
                     "#####\r\n"
                     "#@$.#\r\n"
                     "#####\r\n"
                     "\r\n"
                     "Title: two\n"
                     "######   \n"
                     "#@ $.#\n"
                     "######\n"
                     "Comment: not a board line\n"
                     "######\n"
                     "#@  ##\n"
                     "######\n";
  EXPECT_EQ(levels_import(text, &first), 2);
  EXPECT_EQ(first, builtin);
  EXPECT_EQ(levels_count(), builtin + 2);
  EXPECT(strcmp(levels_get(builtin), "#####\n#@$.#\n#####\n") == 0);
  EXPECT(strcmp(levels_get(builtin + 1), "######\n#@ $.#\n######\n") == 0);
}

static void test_import_skips_duplicates(void) {
  int count = levels_count();
  int first = -1;
  EXPECT_EQ(levels_import("#####\n#@$.#\n#####", &first), 0);
  EXPECT_EQ(levels_import(levels_get(0), &first), 0);
  EXPECT_EQ(levels_import("", &first), 0);
  EXPECT_EQ(levels_import(NULL, &first), 0);
  EXPECT_EQ(levels_count(), count);
}

int main(void) {
  RUN_TEST(test_import);
  RUN_TEST(test_import_skips_duplicates);
  levels_free();
  return TEST_REPORT();
}
