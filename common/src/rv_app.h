/* Revenant Risen: the application around the game: the title, the menus,
 * the character designer, and the interface laid over the world.
 * GPL-3.0-or-later; see LICENSE.
 */
#ifndef RV_APP_H
#define RV_APP_H

#include "rv_game.h"

enum AppState { AS_TITLE, AS_MAKING, AS_PLAY };
enum MenuPage { MP_NONE, MP_MAIN, MP_NEW, MP_LOAD, MP_SAVE, MP_CHAR, MP_SETTINGS, MP_HELP, MP_ABOUT };

struct App {
    int state;
    int page;              /* the menu page open, or MP_NONE */
    int w, h;
    float t;
    NewGame ng;            /* the new-game page's choices */
    char seed_txt[16];
    bool new_after_char;   /* the designer was opened on the way to a new game */
    int set_tab;
    int load_slot;         /* a load waiting a frame, so "loading" can show */
    const u8 *import_data;
    u32 import_len;
    float fps, fps_t;
    int fps_n;
    char status[160];
};
extern App g_app;

void app_begin_new_game();
void app_open_menu(int page);

/* the interface over the world, while playing */
void hud_frame(float dt);
void hud_reset();
void hud_layout_reset();   /* the windows and tracker back where they began */

/* the menus (title and pause) */
void menu_frame(float dt);

/* project a world point to the screen; false when behind the eye */
bool hud_project(V3 p, float *sx, float *sy);

/* draw a model as an icon between 2D drawing */
void hud_icon(const char *model, float x, float y, float size, float yaw, float alpha = 1.0f);

#endif
