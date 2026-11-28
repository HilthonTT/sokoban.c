#ifndef SOKOBANI_CAPTURE_H
#define SOKOBANI_CAPTURE_H

/* Scripted input and screen capture for recording the README media. Only
   built with `make CAPTURE=1`; `make media` runs the scripts. */

#include <stdbool.h>

bool capture_start(const char *script_path);

/* Runs script commands up to the next wait and injects their input. Sets
 *dt to a fixed frame time. Returns false when the script has finished. */
bool capture_step(float *dt);

/* Grabs the frame being drawn, if a screenshot or recording wants it. Call
   just before EndDrawing. */
void capture_frame(void);

#endif
