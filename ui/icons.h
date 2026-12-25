#ifndef ATOM_ICONS_H
#define ATOM_ICONS_H

#include "fb.h"

/* Sleek vector-drawn icons matching Atomic OS aesthetic */
void icon_draw_start(int cx, int cy, int s, uint32_t accent);
void icon_draw_search(int cx, int cy, int s, uint32_t col);
void icon_draw_folder(int x, int y, int w, int h, uint32_t col);
void icon_draw_browser(int cx, int cy, int s);
void icon_draw_mail(int cx, int cy, int s);
void icon_draw_terminal(int cx, int cy, int s);
void icon_draw_settings(int cx, int cy, int s);
void icon_draw_photos(int cx, int cy, int s);
void icon_draw_media(int cx, int cy, int s);
void icon_draw_calendar(int cx, int cy, int s);
void icon_draw_store(int cx, int cy, int s);
void icon_draw_music(int cx, int cy, int s);
void icon_draw_notes(int cx, int cy, int s);
void icon_draw_security(int cx, int cy, int s);
void icon_draw_calc(int cx, int cy, int s);
void icon_draw_wifi(int cx, int cy, uint32_t col);
void icon_draw_volume(int cx, int cy, uint32_t col);
void icon_draw_battery(int cx, int cy, uint32_t col);
void icon_draw_atom_mark(int cx, int cy, int r);
void icon_draw_cursor(int x, int y);

#endif
