#include "web.h"

#include <stdio.h>
#include <stdlib.h>

#if WEB_BUILD
#include <emscripten.h>

/* web_init, web_persist, web_request_paste, web_choose_file,
   web_view_width, web_view_height and web_show_canvas are in
   web/library.js. */

static bool storage_ready = false;
static bool pending = false;
static char *pending_text = NULL;
static char pending_name[64];

EMSCRIPTEN_KEEPALIVE void web_storage_ready(void) {
  storage_ready = true;
}

bool web_storage_is_ready(void) {
  return storage_ready;
}

EMSCRIPTEN_KEEPALIVE void web_deliver(char *text, char *name) {
  /* Only the latest paste or file is kept if several arrive in a frame. */
  free(pending_text);
  pending_text = text;
  pending = true;
  snprintf(pending_name, sizeof(pending_name), "%s",
           name != NULL ? name : "Imported");
  free(name);
}

char *web_take_import(char *name, size_t size) {
  if (!pending) {
    return NULL;
  }

  pending = false;
  snprintf(name, size, "%s", pending_name);

  /* A refused clipboard read is reported as empty text, which imports
     nothing and says so. */
  char *text = pending_text != NULL ? pending_text : calloc(1, 1);
  pending_text = NULL;

  return text;
}
#else
void web_init(void) {
}

bool web_storage_is_ready(void) {
  return true;
}

void web_persist(void) {
}

void web_request_paste(void) {
}

void web_choose_file(void) {
}

char *web_take_import(char *name, size_t size) {
  (void)name;
  (void)size;
  return NULL;
}
#endif
