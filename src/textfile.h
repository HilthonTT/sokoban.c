#ifndef SOKOBANI_TEXTFILE_H
#define SOKOBANI_TEXTFILE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

/* Far larger than any real level collection. */
enum { TEXTFILE_MAX = 16 * 1024 * 1024 };

/* Reads a whole file as a NUL-terminated string the caller frees. Unlike
   raylib's LoadFileText it does not trust the file's reported size, so pipes
   and other unseekable files are read safely. Returns NULL if the file cannot
   be read, is larger than max bytes, or, when regular_only is set, is not a
   regular file (so a FIFO cannot block the caller). */
char *textfile_read(const char *path, size_t max, bool regular_only);

/* Saving a file safely: textfile_begin opens a temporary file next to path
   and writes its name to tmp. Write to the returned stream, then pass it to
   textfile_commit with ok set if every write succeeded. textfile_commit
   flushes the data to disk and puts it in place of path in one step, so a
   crash or power cut leaves either the old file or the new one, never a
   missing or partial file. It removes the temporary file on failure.
   textfile_begin returns NULL if the file cannot be created. */
FILE *textfile_begin(const char *path, char *tmp, size_t tmp_size);

bool textfile_commit(FILE *file, const char *tmp, const char *path, bool ok);

#endif
