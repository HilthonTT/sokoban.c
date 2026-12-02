/* Loads the input as a level, then runs everything a player or the solver
   can do to a loaded level on it. */
#include "fuzz_common.h"
#include "game.h"
#include "solver.h"

enum { FUZZ_NODES = 2000, FUZZ_MOVES = 4096 };

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  static Game game;
  static GameMask mask;
  static Direction moves[FUZZ_MOVES];
  static char exported[(GAME_MAX_WIDTH + 1) * GAME_MAX_HEIGHT + 1];

  char *text = fuzz_string(data, size);
  if (text == NULL) {
    return 0;
  }

  if (game_load(&game, text, NULL)) {
    game_deadlocks(&game, mask);
    game_export(&game, exported, sizeof(exported));

    for (int y = 0; y < game.height; y++) {
      for (int x = 0; x < game.width; x++) {
        game_walk_path(&game, x, y, moves, FUZZ_MOVES);
        if (game_push_targets(&game, x, y, mask)) {
          game_push_path(&game, x, y, 1, 1, moves, FUZZ_MOVES);
        }
      }
    }

    int len = solver_search(&game, SOLVER_FEWEST_PUSHES, moves, FUZZ_MOVES,
                            FUZZ_NODES, NULL);
    for (int i = 0; i < len; i++) {
      game_move(&game, moves[i]);
    }

    if (len > 0 && !game_is_solved(&game)) {
      abort(); /* The solver's moves must solve the level. */
    }

    while (game_undo(&game)) {
    }

    while (game_redo(&game)) {
    }
  }

  free(text);
  return 0;
}
