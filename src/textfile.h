#ifndef SOKOBANI_TEXTFILE_H
#define SOKOBANI_TEXTFILE_H

#include <stdbool.h>
#include <stddef.h>

/* Far larger than any real level collection. */
enum { TEXTFILE_MAX = 16 * 1024 * 1024 };

/* Reads a whole file as a NUL-terminated string the caller frees. Unlike
   raylib's LoadFileText it does not trust the file's reported size, so pipes
   and other unseekable files are read safely. Returns NULL if the file cannot
   be read, is larger than max bytes, or, when regular_only is set, is not a
   regular file (so a FIFO cannot block the caller). */
char *textfile_read(const char *path, size_t max, bool regular_only);

#endif
