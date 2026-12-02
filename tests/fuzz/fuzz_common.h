#ifndef SOKOBANI_FUZZ_COMMON_H
#define SOKOBANI_FUZZ_COMMON_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

/* The input as a NUL-terminated string the caller frees. */
static char *fuzz_string(const uint8_t *data, size_t size) {
  char *text = malloc(size + 1);
  if (text != NULL) {
    memcpy(text, data, size);
    text[size] = '\0';
  }

  return text;
}

/* Writes the input to a file of the fuzzer's own, for parsers that read a
   path. Returns the path, or NULL if the file cannot be written. */
static const char *fuzz_file(const uint8_t *data, size_t size) {
  static char path[64];
  if (path[0] == '\0') {
    snprintf(path, sizeof(path), "fuzz-input-%ld.tmp", (long)rand());
  }

  FILE *file = fopen(path, "wb");
  if (file == NULL) {
    return NULL;
  }

  size_t written = fwrite(data, 1, size, file);
  fclose(file);

  return written == size ? path : NULL;
}

#endif
