#ifndef SOKOBANI_PROGRESS_H
#define SOKOBANI_PROGRESS_H

#include <stdbool.h>
#include <stdint.h>

/* Best results for every level the player has solved, kept across runs in a
   small text file. Levels are identified by a hash of their board, so a
   record follows a level whether it is built in or imported again later. */

enum { PROGRESS_MAX = 8192 };

typedef struct {
  uint64_t key;
  /* Fewest moves and fewest pushes, each from its own best solution. */
  int moves;
  int pushes;
  /* Fewest pushes known for the level, from the solver or the player. */
  int par;
  /* Most coins picked up in one solution. */
  int coins;
} ProgressRecord;

uint64_t progress_key(const char *level);

/* The record for key, or NULL if the level has not been solved. */
const ProgressRecord *progress_find(uint64_t key);

/* Records a solution. A par of 0 leaves the stored par as it is. Returns
   true if it set a new best for moves or pushes, including a first solve. */
bool progress_record(uint64_t key, int moves, int pushes, int par);

/* Records the coins picked up in a solution of a level that has a record.
   Returns true if that is more than before. */
bool progress_record_coins(uint64_t key, int coins);

/* Stars for a solution with this many pushes: 3 at or under par, 2 within a
   quarter over it (at least 2 pushes), 1 otherwise. 3 if par is unknown. */
int progress_stars_for(int pushes, int par);

/* Stars for a record's best pushes, 0 if record is NULL. */
int progress_stars(const ProgressRecord *record);

int progress_count(void);

void progress_clear(void);

/* Replaces the records with those in the file at path. A missing file loads
   as empty. Malformed lines are skipped. Returns false, leaving the records
   empty, if the file exists but is not a progress file this version can
   read; saving over it would lose its contents. */
bool progress_load(const char *path);

/* Writes the records to path through a temporary file. Returns false on any
   write error, leaving the existing file in place. */
bool progress_save(const char *path);

#endif
