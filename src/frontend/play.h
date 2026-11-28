#ifndef SOKOBANI_PLAY_H
#define SOKOBANI_PLAY_H

#include "app.h"

void play_load_level(App *app, int level);

/* Updates and draws the level, its HUD and the level-complete dialog. Input
   is ignored unless interactive, for when an overlay is open. */
void play_frame(App *app, float dt, bool interactive);

/* Stops any queued moves, for when play is paused or left. */
void play_stop(App *app);

void play_restart(App *app);

void pause_overlay(App *app);

#endif
