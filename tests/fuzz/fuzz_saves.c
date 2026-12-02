/* Reads the input as a progress file and as a settings file, then saves
   and reloads what was read. */
#include "fuzz_common.h"
#include "progress.h"
#include "settings.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  const char *path = fuzz_file(data, size);
  if (path == NULL) {
    return 0;
  }

  progress_load(path);
  int count = progress_count();
  if (progress_save(path) &&
      (!progress_load(path) || progress_count() != count)) {
    abort(); /* Saved progress must load back the same. */
  }

  progress_clear();

  static const KeyBindings no_keys;
  Settings settings;
  settings_reset(&settings, &no_keys[0][0]);
  if (fuzz_file(data, size) != NULL) {
    settings_load(&settings, path);
    settings_save(&settings, path);
  }

  remove(path);
  return 0;
}
