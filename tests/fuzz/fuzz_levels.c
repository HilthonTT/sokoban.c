/* Imports the input as an XSB level collection. */
#include "fuzz_common.h"
#include "levels.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  char *text = fuzz_string(data, size);
  if (text == NULL) {
    return 0;
  }

  int first = -1;
  int counted = levels_count_text(text);
  int added = levels_import(text, "fuzz", &first);

  /* Import skips levels already in the list, built-in ones included, and
     repeats within the text, so it can add fewer than it counts, never
     more. */
  if (added > counted || (counted > 0) != (first >= 0)) {
    abort();
  }

  for (int i = 0; i < levels_count(); i++) {
    levels_get(i);
    levels_title(i);
    levels_pack_name(levels_pack(i));
  }

  levels_free();
  free(text);
  return 0;
}
