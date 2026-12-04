#include "progress.h"
#include "textfile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char HEADER[] = "sokobani progress 2";
/* Version 1 files lack the coins column, and are read the same way. */
static const char HEADER_V1[] = "sokobani progress 1";

static ProgressRecord records[PROGRESS_MAX];
static int record_count = 0;

/* FNV-1a over the board text. */
uint64_t progress_key(const char *level) {
  uint64_t hash = 0xcbf29ce484222325ULL;

  for (const unsigned char *c = (const unsigned char *)level; *c != '\0'; c++) {
    hash ^= *c;
    hash *= 0x100000001b3ULL;
  }

  return hash;
}

static ProgressRecord *find(uint64_t key) {
  for (int i = 0; i < record_count; i++) {
    if (records[i].key == key) {
      return &records[i];
    }
  }

  return NULL;
}

const ProgressRecord *progress_find(uint64_t key) {
  return find(key);
}

bool progress_record(uint64_t key, int moves, int pushes, int par) {
  ProgressRecord *record = find(key);

  if (record == NULL) {
    if (record_count >= PROGRESS_MAX) {
      return false;
    }

    record = &records[record_count++];
    *record = (ProgressRecord){.key = key, .moves = moves, .pushes = pushes};
    record->par = par > 0 && par < pushes ? par : pushes;
    return true;
  }

  bool better = false;
  if (moves < record->moves) {
    record->moves = moves;
    better = true;
  }

  if (pushes < record->pushes) {
    record->pushes = pushes;
    better = true;
  }

  if (par > 0 && (record->par == 0 || par < record->par)) {
    record->par = par;
  }

  if (record->par == 0 || record->pushes < record->par) {
    record->par = record->pushes;
  }

  return better;
}

bool progress_record_coins(uint64_t key, int coins) {
  ProgressRecord *record = find(key);
  if (record == NULL || coins <= record->coins) {
    return false;
  }

  record->coins = coins;
  return true;
}

int progress_stars_for(int pushes, int par) {
  if (par <= 0 || pushes <= par) {
    return 3;
  }

  int slack = par / 4 > 2 ? par / 4 : 2;
  return pushes <= par + slack ? 2 : 1;
}

int progress_stars(const ProgressRecord *record) {
  return record != NULL ? progress_stars_for(record->pushes, record->par) : 0;
}

int progress_count(void) {
  return record_count;
}

void progress_clear(void) {
  record_count = 0;
}

static bool parse_line(const char *line, ProgressRecord *out) {
  char *end = NULL;
  unsigned long long key = strtoull(line, &end, 16);

  if (end == line || (*end != ' ' && *end != '\t')) {
    return false;
  }

  long values[3];
  const char *p = end;

  for (int i = 0; i < 3; i++) {
    values[i] = strtol(p, &end, 10);
    if (end == p || values[i] < 0 || values[i] > 1000000) {
      return false;
    }

    p = end;
  }

  long coins = strtol(p, &end, 10);
  if (end == p) {
    coins = 0;
  } else if (coins < 0 || coins > 1000000) {
    return false;
  }

  p = end;
  while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
    p++;
  }

  if (*p != '\0' || values[1] > values[0]) {
    return false;
  }

  *out = (ProgressRecord){.key = (uint64_t)key,
                          .moves = (int)values[0],
                          .pushes = (int)values[1],
                          .par = (int)values[2],
                          .coins = (int)coins};
  return true;
}

bool progress_load(const char *path) {
  progress_clear();
  FILE *file = fopen(path, "rb");

  if (file == NULL) {
    return true;
  }

  char line[256];
  bool ok = fgets(line, sizeof(line), file) != NULL &&
            (strncmp(line, HEADER, sizeof(HEADER) - 1) == 0 ||
             strncmp(line, HEADER_V1, sizeof(HEADER_V1) - 1) == 0) &&
            strspn(line + sizeof(HEADER) - 1, " \t\r\n") ==
                strlen(line + sizeof(HEADER) - 1);

  while (ok && fgets(line, sizeof(line), file) != NULL) {
    ProgressRecord record;
    if (line[0] != '#' && parse_line(line, &record)) {
      progress_record(record.key, record.moves, record.pushes, record.par);
      progress_record_coins(record.key, record.coins);
    }
  }

  fclose(file);
  if (!ok) {
    progress_clear();
  }

  return ok;
}

bool progress_save(const char *path) {
  char tmp[1024];
  FILE *file = textfile_begin(path, tmp, sizeof(tmp));
  if (file == NULL) {
    return false;
  }

  bool ok = fprintf(file, "%s\n# level moves pushes par coins\n", HEADER) > 0;
  for (int i = 0; ok && i < record_count; i++) {
    const ProgressRecord *r = &records[i];
    ok = fprintf(file, "%016llx %d %d %d %d\n", (unsigned long long)r->key,
                 r->moves, r->pushes, r->par, r->coins) > 0;
  }

  return textfile_commit(file, tmp, path, ok);
}
