#ifndef SOKOBANI_MENUS_H
#define SOKOBANI_MENUS_H

#include "app.h"

void menu_screen(App *app, bool interactive);

void levels_screen(App *app, bool interactive);

void custom_screen(App *app, bool interactive);

/* Finds the XSB files in the levels folders. */
void custom_scan(App *app);

void help_overlay(App *app);

#endif
