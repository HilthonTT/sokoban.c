#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "textfile.h"

#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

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

FILE *textfile_begin(const char *path, char *tmp, size_t tmp_size) {
  if (path == NULL || tmp == NULL ||
      (size_t)snprintf(tmp, tmp_size, "%s.tmp", path) >= tmp_size) {
    return NULL;
  }

  return fopen(tmp, "wb");
}

/* Pushes the file's data past the operating system's cache to the disk. */
static bool sync_file(FILE *file) {
  if (fflush(file) != 0) {
    return false;
  }

#if defined(_WIN32)
  return _commit(_fileno(file)) == 0;
#else
  return fsync(fileno(file)) == 0;
#endif
}

/* Replaces path with tmp in one step. Plain rename does that on POSIX, but
   on Windows it refuses to replace an existing file. */
static bool replace_file(const char *tmp, const char *path) {
#if defined(_WIN32)
  return MoveFileExA(tmp, path,
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
  return rename(tmp, path) == 0;
#endif
}

bool textfile_commit(FILE *file, const char *tmp, const char *path, bool ok) {
  ok = sync_file(file) && ok;
  ok = fclose(file) == 0 && ok;

  if (!ok || !replace_file(tmp, path)) {
    remove(tmp);
    return false;
  }

  return true;
}
