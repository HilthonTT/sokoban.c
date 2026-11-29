#ifndef SOKOBANI_INPUT_H
#define SOKOBANI_INPUT_H

/* Bindable actions for play, read from the keyboard through the player's
   key bindings. Menus keep fixed keys (arrows, Enter, Escape). */

#include "settings.h"

#include <stdbool.h>

/* The default key bindings, in raylib key codes. */
void input_defaults(KeyBindings out);

/* A short name for a key such as "W", "Up" or "Tab", or "" for none. */
const char *input_key_name(int key);

/* Keys that cannot be bound because menus and dialogs rely on them. */
bool input_key_reserved(int key);

/* What the action does, for the settings screen. */
const char *input_action_label(Action action);

/* The name of the first key bound to action, or "" if none is. */
const char *input_action_key(const Settings *settings, Action action);

/* True if a bound key triggered action this frame. Moves,
   undo, redo and zoom repeat while held. Never true while Ctrl is down, so
   Ctrl shortcuts do not also trigger the plain key's action. */
bool input_action(const Settings *settings, Action action);

#endif
