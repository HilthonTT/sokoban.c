#ifndef SOKOBANI_LEVELS_H
#define SOKOBANI_LEVELS_H

enum { LEVELS_MAX = 1024 };

int levels_count(void);

const char *levels_get(int index);

/* Adds every valid level found in XSB text. Lines that are not part of a
   board (titles, comments, metadata) separate levels. Levels already in the
   list are skipped. Returns the number of levels added and sets *first to
   the index of the first one. */
int levels_import(const char *text, int *first);

void levels_free(void);

#endif
