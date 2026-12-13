/* Revenant Risen: immediate-mode interface widgets over Draw2D.
 * Each widget is drawn and handled in one call; ids tell widgets apart
 * between frames (UI_ID() makes one from the line it is written on).
 * GPL-3.0-or-later; see LICENSE.
 */
#ifndef RV_UI_H
#define RV_UI_H

#include "rv_draw.h"
#include "rv_input.h"

#define UI_ID(i) ((int)(__LINE__ * 256 + (i)))

enum { BTN_NORMAL, BTN_MENU, BTN_SMALL, BTN_CHOICE, BTN_TAB, BTN_ICON };

struct UI {
    int hot, active, focus;      /* under the mouse, being pressed, taking keys */
    int hot_next;
    float s;                     /* scale: 1 at 720 lines */
    bool over, over_next;        /* the mouse is over some panel (the world should not take the click) */
    bool took_click;             /* a widget took this frame's click */
    float time;
    int caret;
    const char *tip;             /* tooltip to show at the end of the frame */
    float tip_t;
    int last_tip_id;
    bool key_used;
    bool mute;                   /* the mouse is over something drawn above: widgets ignore it */
    int hover_snd;               /* the last thing the hover tick sounded for */
    float snd_t;                 /* time of the last interface sound */

    void begin(float dt);
    void end();
};

extern UI g_ui;

/* the interface's small sounds, at their own level */
enum { UIS_HOVER, UIS_PRESS, UIS_TAB, UIS_TOGGLE, UIS_TICK, UIS_KEY, UIS_OPEN, UIS_CLOSE, UIS_PICK, UIS_DROP, UIS_DENY };
void ui_sound(int what);

/* blocks the mouse from the world, and draws an ornate panel */
void ui_panel(float x, float y, float w, float h, bool paper = false);
void ui_block(float x, float y, float w, float h);      /* blocks the mouse, draws nothing */
bool ui_hover(float x, float y, float w, float h);
bool ui_clicked(float x, float y, float w, float h);    /* left button released over it */
void ui_tooltip(int id, const char *text);              /* while hovering the last widget */

bool ui_button(int id, float x, float y, float w, float h, const char *label, int style = BTN_NORMAL, bool enabled = true);
bool ui_check(int id, float x, float y, const char *label, bool *v);
bool ui_slider(int id, float x, float y, float w, const char *label, float *v, float lo, float hi, const char *fmt = "%.0f");
/* "< value >" chooser; returns true when it changed */
bool ui_choice(int id, float x, float y, float w, const char *label, const char *const *names, int n, int *cur);
int ui_tabs(int id, float x, float y, float w, const char *const *labels, int n, int cur);
/* a one-line text field; true when Enter is pressed */
bool ui_field(int id, float x, float y, float w, char *buf, int cap, bool digits_only = false);
/* a colour swatch picker from a palette; returns true when changed */
bool ui_swatches(int id, float x, float y, float size, const u32 *pal, int n, u32 *cur, int per_row = 10);
/* a scroll area: call begin, draw at the y it gives, then end */
float ui_scroll_begin(int id, float x, float y, float w, float h, float content_h, float *scroll);
void ui_scroll_end();

/* a simple heading in the gothic face */
void ui_heading(float x, float y, float size, const char *s, int align = ALIGN_LEFT);
/* a thin decorative rule */
void ui_rule(float x, float y, float w);

#endif
