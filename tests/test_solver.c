#include "game.h"
#include "levels.h"
#include "solver.h"
#include "test.h"

static Game game;
static Direction moves[8192];

static void expect_solves(void) {
  int len = solver_solve(&game, moves, 8192, SOLVER_DEFAULT_NODES);
  EXPECT(len > 0);

  for (int i = 0; i < len; i++) {
    EXPECT(game_move(&game, moves[i]) != MOVE_BLOCKED);
  }

  EXPECT(game_is_solved(&game));
}

static void test_solves_builtin_levels(void) {
  for (int i = 0; i < levels_count(); i++) {
    EXPECT(game_load(&game, levels_get(i), NULL));
    expect_solves();
  }
}

static void test_solves_from_midgame(void) {
  EXPECT(game_load(&game, levels_get(6), NULL));
  game_move(&game, DIR_UP);
  game_move(&game, DIR_DOWN);
  game_move(&game, DIR_LEFT);
  expect_solves();
}

static void test_already_solved(void) {
  EXPECT(game_load(&game, "#####\n#@* #\n#####\n", NULL));
  EXPECT_EQ(solver_solve(&game, moves, 8192, 1000), 0);
}

static void test_unsolvable(void) {
  EXPECT(game_load(&game, "#####\n#@ .#\n#  $#\n#####\n", NULL));
  EXPECT_EQ(solver_solve(&game, moves, 8192, 1000), -1);
  EXPECT(game_load(&game, "######\n#@   #\n# $$ #\n# $$ #\n#....#\n######\n",
                   NULL));
  EXPECT_EQ(solver_solve(&game, moves, 8192, 1000), -1);
}

static void test_node_limit(void) {
  EXPECT(game_load(&game, levels_get(8), NULL));
  EXPECT_EQ(solver_solve(&game, moves, 8192, 3), -1);
  EXPECT_EQ(solver_solve(&game, moves, 2, SOLVER_DEFAULT_NODES), -1);
}

int main(void) {
  RUN_TEST(test_solves_builtin_levels);
  RUN_TEST(test_solves_from_midgame);
  RUN_TEST(test_already_solved);
  RUN_TEST(test_unsolvable);
  RUN_TEST(test_node_limit);

  return TEST_REPORT();
}
