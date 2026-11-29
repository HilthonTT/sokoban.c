#include "textfile.h"

#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

#if !defined(S_ISREG) && defined(S_IFMT) && defined(S_IFREG)
#define S_ISREG(m) (((m) & S_IFMT) == S_IFREG)
#endif

enum { CHUNK = 64 * 1024 };

char *textfile_read(const char *path, size_t max, bool regular_only) {
  if (path == NULL) {
    return NULL;
  }

  if (regular_only) {
    struct stat info;
    if (stat(path, &info) != 0 || !S_ISREG(info.st_mode)) {
      return NULL;
    }
  }

  FILE *file = fopen(path, "rb");
  if (file == NULL) {
    return NULL;
  }

  char *text = NULL;
  size_t len = 0;
  size_t cap = 0;

  for (;;) {
    if (cap - len < CHUNK + 1) {
      size_t grown = cap == 0 ? CHUNK + 1 : cap * 2;
      char *bigger = realloc(text, grown);

      if (bigger == NULL) {
        break;
      }

      text = bigger;
      cap = grown;
    }

    size_t got = fread(text + len, 1, CHUNK, file);
    len += got;

    if (len > max) {
      break;
    }

    if (got < CHUNK) {
      bool ok = !ferror(file);
      fclose(file);

      if (!ok) {
        free(text);
        return NULL;
      }

      text[len] = '\0';
      return text;
    }
  }

  fclose(file);
  free(text);

  return NULL;
}
