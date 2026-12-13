/* Revenant Risen: 2D drawing for the interface, and Hershey stroke fonts.
 * The fonts are the US National Bureau of Standards' Hershey vector fonts
 * (public domain), the same kind of stroke text XGL draws natively.
 * GPL-3.0-or-later; see LICENSE.
 */
#ifndef RV_DRAW_H
#define RV_DRAW_H

#include "rv_base.h"
#include "rv_mesh.h"

enum Font { FONT_ROMAN, FONT_ITALIC, FONT_BOLD, FONT_GOTHIC, FONT_SCRIPT, FONT_SYMBOL, FONT_COUNT };

/* load a .jhf file (called for each .jhf file in the data) */
void font_load(const char *name, const char *text, int len);
bool font_ready(int font);

enum { ALIGN_LEFT = 0, ALIGN_CENTER = 1, ALIGN_RIGHT = 2 };

struct Draw2D {
    MB b;
    int w, h;
    float ui;              /* interface scale: 1 at 720 lines */
    M4 proj;

    void init();
    void begin(int width, int height);   /* sets camera and starts drawing */
    void flush();                        /* draw what has been queued */
    void end() { flush(); }
    /* draw only inside a box until unclip (the viewport does the cutting,
     * so it works wherever a viewport does) */
    void clip(float x, float y, float cw, float ch);
    void unclip();
    /* draw everything after this reflected about the vertical line x = axis,
     * as writing seen in a looking-glass; mirror(0) ends it */
    void mirror(float axis);
    M4 cur;                /* the projection in force (the screen's, or a clip's) */

    void rect(float x, float y, float rw, float rh, Col c);
    void rect_grad(float x, float y, float rw, float rh, Col top, Col bottom);
    void frame(float x, float y, float rw, float rh, float t, Col c);
    void line(float x0, float y0, float x1, float y1, float t, Col c);
    void tri(float x0, float y0, float x1, float y1, float x2, float y2, Col c);
    void circle(float x, float y, float r, Col c, int segs = 24);
    void ring(float x, float y, float r, float t, Col c, int segs = 32);
    void quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, Col c);

    /* text: size is the height of a capital in pixels; returns the width */
    float text(int font, float x, float y, float size, Col c, const char *s, int align = ALIGN_LEFT);
    float text_n(int font, float x, float y, float size, Col c, const char *s, int n);
    float text_width(int font, float size, const char *s, int n = -1) const;
    /* wrapped text in a column of width maxw; returns the height used */
    float text_wrap(int font, float x, float y, float size, float maxw, Col c, const char *s, float line_gap = 1.55f);
    float wrap_height(int font, float size, float maxw, const char *s, float line_gap = 1.55f) const;
    float glyph(int font, float x, float y, float size, Col c, int ch);
    /* a word that would be too wide is cut with "..." */
    void text_fit(int font, float x, float y, float size, float maxw, Col c, const char *s, int align = ALIGN_LEFT);
};

extern Draw2D g_draw;

/* the interface's colours */
extern const Col UI_INK, UI_DIM, UI_GOLD, UI_PANEL, UI_PANEL2, UI_EDGE, UI_RED, UI_GREEN, UI_PAPER, UI_PAPER_INK, UI_SHADOW;

#endif
