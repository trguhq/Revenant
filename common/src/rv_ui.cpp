/* Revenant Risen: immediate-mode interface widgets.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_ui.h"
#include "rv_audio.h"

Input g_in;

void Input::end_frame()
{
    for (int i = 0; i < KEY_COUNT; ++i) pressed[i] = false;
    for (int i = 0; i < 3; ++i) { bpress[i] = brelease[i] = false; }
    wheel = 0;
    dmx = dmy = 0;
    nchars = 0;
}

UI g_ui;

void UI::begin(float dt)
{
    time += dt;
    tip_t += dt;
    s = g_draw.ui;
    hot = hot_next;
    hot_next = 0;
    over = over_next;
    over_next = false;
    took_click = false;
    tip = 0;
    key_used = false;
    if (!g_in.btn[MB_LEFT] && !g_in.brelease[MB_LEFT]) active = 0;
    if (g_in.bpress[MB_LEFT]) focus = 0;    /* a click elsewhere takes the keys away */
}

void ui_sound(int what)
{
    static const char *const ID[] = {"ui_hover", "ui_click", "ui_tab", "ui_toggle", "ui_tick", "ui_key",
                                     "ui_open", "ui_close", "ui_pick", "ui_drop", "ui_deny"};
    if (what < 0 || what >= (int)RV_COUNT(ID)) return;
    /* the small ones do not pile up */
    if ((what == UIS_HOVER || what == UIS_TICK) && g_ui.time - g_ui.snd_t < 0.045f) return;
    g_ui.snd_t = g_ui.time;
    snd_play_ui(ID[what], 1.0f, what == UIS_HOVER || what == UIS_TICK ? 0.97f + 0.06f * (float)((int)(g_ui.time * 977.0f) % 7) / 7.0f : 1.0f);
}

void UI::end()
{
    /* a faint tick as the pointer comes onto something new that can be pressed */
    if (hot_next && hot_next != hover_snd && !g_in.btn[MB_LEFT]) ui_sound(UIS_HOVER);
    hover_snd = hot_next;
    if (tip && tip_t > 0.45f) {
        float sz = 13 * s;
        float w = g_draw.text_width(FONT_ROMAN, sz, tip) + 16 * s;
        float x = g_in.mx + 16 * s, y = g_in.my + 22 * s;
        if (x + w > g_draw.w - 4) x = g_draw.w - 4 - w;
        if (y + sz * 2 > g_draw.h) y = g_in.my - sz * 2.4f;
        g_draw.rect(x, y, w, sz * 2.1f, UI_PANEL2);
        g_draw.frame(x, y, w, sz * 2.1f, 1, UI_EDGE);
        g_draw.text(FONT_ROMAN, x + 8 * s, y + sz * 0.55f, sz, UI_INK, tip);
    }
}

bool ui_hover(float x, float y, float w, float h)
{
    if (g_ui.mute) return false;
    return g_in.mx >= x && g_in.mx < x + w && g_in.my >= y && g_in.my < y + h;
}

bool ui_clicked(float x, float y, float w, float h)
{
    return g_in.brelease[MB_LEFT] && ui_hover(x, y, w, h)
        && g_in.press_x[MB_LEFT] >= x && g_in.press_x[MB_LEFT] < x + w
        && g_in.press_y[MB_LEFT] >= y && g_in.press_y[MB_LEFT] < y + h;
}

void ui_block(float x, float y, float w, float h)
{
    if (ui_hover(x, y, w, h)) g_ui.over_next = true;
}

void ui_tooltip(int id, const char *text)
{
    if (g_ui.hot_next == id) {
        if (g_ui.last_tip_id != id) { g_ui.last_tip_id = id; g_ui.tip_t = 0; }
        g_ui.tip = text;
    }
}

static void corner(float x, float y, float sx, float sy, float k)
{
    Col c = UI_EDGE;
    g_draw.line(x, y, x + sx * k, y, 1.5f, c);
    g_draw.line(x, y, x, y + sy * k, 1.5f, c);
    g_draw.circle(x + sx * k * 0.35f, y + sy * k * 0.35f, k * 0.12f, UI_GOLD, 8);
}

void ui_panel(float x, float y, float w, float h, bool paper)
{
    ui_block(x, y, w, h);
    float s = g_ui.s;
    g_draw.rect(x + 4 * s, y + 5 * s, w, h, UI_SHADOW);
    if (paper) {
        g_draw.rect_grad(x, y, w, h, UI_PAPER, colscale(UI_PAPER, 0.88f));
        g_draw.frame(x + 3 * s, y + 3 * s, w - 6 * s, h - 6 * s, 1, col(0.45f, 0.33f, 0.2f, 0.6f));
    } else {
        g_draw.rect_grad(x, y, w, h, UI_PANEL2, UI_PANEL);
        g_draw.frame(x, y, w, h, rv_max(1.0f, 1.5f * s), UI_EDGE);
        g_draw.frame(x + 4 * s, y + 4 * s, w - 8 * s, h - 8 * s, 1, col(UI_EDGE.r, UI_EDGE.g, UI_EDGE.b, 0.35f));
        float k = 14 * s;
        corner(x + 6 * s, y + 6 * s, 1, 1, k);
        corner(x + w - 6 * s, y + 6 * s, -1, 1, k);
        corner(x + 6 * s, y + h - 6 * s, 1, -1, k);
        corner(x + w - 6 * s, y + h - 6 * s, -1, -1, k);
    }
}

void ui_heading(float x, float y, float size, const char *s, int align)
{
    g_draw.text(FONT_GOTHIC, x + 1, y + 2, size, UI_SHADOW, s, align);
    g_draw.text(FONT_GOTHIC, x, y, size, UI_GOLD, s, align);
}

void ui_rule(float x, float y, float w)
{
    float s = g_ui.s;
    g_draw.rect(x, y, w, rv_max(1.0f, s), col(UI_EDGE.r, UI_EDGE.g, UI_EDGE.b, 0.7f));
    float cx = x + w * 0.5f;
    g_draw.quad(cx, y - 4 * s, cx + 6 * s, y + 0.5f * s, cx, y + 5 * s, cx - 6 * s, y + 0.5f * s, UI_GOLD);
}

static bool press_logic(int id, bool inside, bool enabled)
{
    if (!enabled) return false;
    if (inside) { g_ui.hot_next = id; g_ui.over_next = true; }
    if (inside && g_in.bpress[MB_LEFT]) { g_ui.active = id; g_ui.took_click = true; }
    bool fire = g_ui.active == id && g_in.brelease[MB_LEFT] && inside;
    if (fire) { g_ui.active = 0; g_ui.took_click = true; }
    return fire;
}

bool ui_button(int id, float x, float y, float w, float h, const char *label, int style, bool enabled)
{
    float s = g_ui.s;
    bool inside = ui_hover(x, y, w, h);
    bool fire = press_logic(id, inside, enabled);
    bool hot = inside && enabled, down = g_ui.active == id && inside;
    if (fire) ui_sound(style == BTN_TAB ? UIS_TAB : UIS_PRESS);
    float sz = (style == BTN_MENU ? 24 : style == BTN_SMALL ? 13 : 15) * s;
    Col ink = !enabled ? colscale(UI_DIM, 0.6f) : hot ? UI_GOLD : UI_INK;
    if (style == BTN_MENU) {
        /* a word on its own, with flourishes when hovered */
        float tw = g_draw.text_width(FONT_ROMAN, sz, label);
        float cx = x + w * 0.5f, cy = y + (h - sz) * 0.5f;
        if (hot) {
            g_draw.rect(x, y, w, h, col(0.5f, 0.35f, 0.15f, 0.12f));
            g_draw.line(cx - tw * 0.5f - 34 * s, cy + sz * 0.5f, cx - tw * 0.5f - 12 * s, cy + sz * 0.5f, 1.5f * s, UI_GOLD);
            g_draw.line(cx + tw * 0.5f + 12 * s, cy + sz * 0.5f, cx + tw * 0.5f + 34 * s, cy + sz * 0.5f, 1.5f * s, UI_GOLD);
        }
        g_draw.text(FONT_ROMAN, cx + 1, cy + (down ? 2 : 1), sz, UI_SHADOW, label, ALIGN_CENTER);
        g_draw.text(FONT_ROMAN, cx, cy + (down ? 1 : 0), sz, ink, label, ALIGN_CENTER);
    } else if (style == BTN_TAB) {
        Col bg = hot ? col(0.30f, 0.22f, 0.14f, 0.95f) : col(0.16f, 0.12f, 0.09f, 0.95f);
        g_draw.rect(x, y, w, h, bg);
        g_draw.frame(x, y, w, h, 1, UI_EDGE);
        g_draw.text_fit(FONT_ROMAN, x + w * 0.5f, y + (h - sz) * 0.5f, sz, w - 8 * s, ink, label, ALIGN_CENTER);
    } else {
        Col top = down ? col(0.12f, 0.09f, 0.07f, 0.95f) : hot ? col(0.36f, 0.27f, 0.17f, 0.95f) : col(0.25f, 0.19f, 0.13f, 0.95f);
        Col bot = down ? col(0.20f, 0.15f, 0.10f, 0.95f) : col(0.13f, 0.10f, 0.07f, 0.95f);
        if (!enabled) { top = colscale(top, 0.6f); bot = colscale(bot, 0.6f); }
        g_draw.rect_grad(x, y, w, h, top, bot);
        g_draw.frame(x, y, w, h, 1, hot ? UI_GOLD : UI_EDGE);
        if (label && rv_strlen(label) <= 2)
            g_draw.text(FONT_ROMAN, x + w * 0.5f, y + (h - sz) * 0.5f + (down ? 1 : 0), sz, ink, label, ALIGN_CENTER);
        else if (label)
            g_draw.text_fit(FONT_ROMAN, x + w * 0.5f, y + (h - sz) * 0.5f + (down ? 1 : 0), sz, w - 8 * s, ink, label, ALIGN_CENTER);
    }
    return fire;
}

bool ui_check(int id, float x, float y, const char *label, bool *v)
{
    float s = g_ui.s, b = 16 * s, sz = 15 * s;
    float w = b + 10 * s + g_draw.text_width(FONT_ROMAN, sz, label);
    bool inside = ui_hover(x, y, w, b);
    bool fire = press_logic(id, inside, true);
    if (fire) { *v = !*v; ui_sound(UIS_TOGGLE); }
    g_draw.rect(x, y, b, b, col(0.08f, 0.06f, 0.05f, 0.95f));
    g_draw.frame(x, y, b, b, 1, inside ? UI_GOLD : UI_EDGE);
    if (*v) {
        g_draw.line(x + 3 * s, y + b * 0.55f, x + b * 0.42f, y + b - 3 * s, 2.2f * s, UI_GOLD);
        g_draw.line(x + b * 0.42f, y + b - 3 * s, x + b - 3 * s, y + 3 * s, 2.2f * s, UI_GOLD);
    }
    g_draw.text(FONT_ROMAN, x + b + 10 * s, y + (b - sz) * 0.5f, sz, inside ? UI_GOLD : UI_INK, label);
    return fire;
}

bool ui_slider(int id, float x, float y, float w, const char *label, float *v, float lo, float hi, const char *fmt)
{
    float s = g_ui.s, sz = 15 * s;
    float lw = w * 0.42f;
    /* the track stops short of the value, with room for the knob at its end */
    float tx = x + lw, tw = w - lw - 72 * s, th = 18 * s;
    g_draw.text_fit(FONT_ROMAN, x, y + (th - sz) * 0.5f, sz, lw - 12 * s, UI_INK, label);
    bool inside = ui_hover(tx - 6 * s, y, tw + 12 * s, th);
    if (inside) { g_ui.hot_next = id; g_ui.over_next = true; }
    if (inside && g_in.bpress[MB_LEFT]) { g_ui.active = id; g_ui.took_click = true; }
    float old = *v;
    if (g_ui.active == id && g_in.btn[MB_LEFT]) {
        float t = rv_clampf((g_in.mx - tx) / tw, 0, 1);
        *v = lo + (hi - lo) * t;
    }
    float t = (hi > lo) ? rv_clampf((*v - lo) / (hi - lo), 0, 1) : 0;
    g_draw.rect(tx, y + th * 0.5f - 2 * s, tw, 4 * s, col(0.08f, 0.06f, 0.05f, 1));
    g_draw.rect(tx, y + th * 0.5f - 2 * s, tw * t, 4 * s, UI_EDGE);
    float kx = tx + tw * t;
    g_draw.quad(kx, y + 1 * s, kx + 7 * s, y + th * 0.5f, kx, y + th - 1 * s, kx - 7 * s, y + th * 0.5f,
                (inside || g_ui.active == id) ? UI_GOLD : UI_INK);
    /* a tick each twentieth of the way */
    if (g_ui.active == id && hi > lo && (int)((old - lo) / (hi - lo) * 20.0f) != (int)((*v - lo) / (hi - lo) * 20.0f)) ui_sound(UIS_TICK);
    char buf[32];
    rv_fmt(buf, sizeof buf, fmt, *v);
    g_draw.text(FONT_ROMAN, x + w, y + (th - sz) * 0.5f, sz, UI_DIM, buf, ALIGN_RIGHT);
    return *v != old;
}

bool ui_choice(int id, float x, float y, float w, const char *label, const char *const *names, int n, int *cur)
{
    float s = g_ui.s, sz = 15 * s, h = 22 * s;
    float lw = label ? w * 0.42f : 0;
    if (label) g_draw.text(FONT_ROMAN, x, y + (h - sz) * 0.5f, sz, UI_INK, label);
    float cx = x + lw, cw = w - lw;
    bool changed = false;
    if (ui_button(id * 2 + 1, cx, y, h, h, "<", BTN_SMALL)) { *cur = (*cur + n - 1) % n; changed = true; }
    if (ui_button(id * 2 + 2, cx + cw - h, y, h, h, ">", BTN_SMALL)) { *cur = (*cur + 1) % n; changed = true; }
    bool inside = ui_hover(cx + h, y, cw - 2 * h, h);
    if (inside) { g_ui.over_next = true; g_ui.hot_next = id; }
    if (inside && g_in.wheel != 0) { *cur = (*cur + (g_in.wheel > 0 ? 1 : n - 1)) % n; changed = true; ui_sound(UIS_TICK); }
    g_draw.rect(cx + h + 2 * s, y, cw - 2 * h - 4 * s, h, col(0.08f, 0.06f, 0.05f, 0.9f));
    if (*cur >= 0 && *cur < n)
        g_draw.text_fit(FONT_ROMAN, cx + cw * 0.5f, y + (h - sz) * 0.5f, sz, cw - 2 * h - 10 * s, UI_GOLD, names[*cur], ALIGN_CENTER);
    return changed;
}

int ui_tabs(int id, float x, float y, float w, const char *const *labels, int n, int cur)
{
    float s = g_ui.s, h = 26 * s, tw = w / n;
    for (int i = 0; i < n; ++i) {
        float tx = x + tw * i;
        if (i == cur) {
            g_draw.rect_grad(tx, y, tw, h, col(0.40f, 0.30f, 0.17f, 0.98f), col(0.22f, 0.16f, 0.10f, 0.98f));
            g_draw.frame(tx, y, tw, h, 1, UI_GOLD);
            g_draw.text_fit(FONT_ROMAN, tx + tw * 0.5f, y + (h - 15 * s) * 0.5f, 15 * s, tw - 8 * s, UI_GOLD, labels[i], ALIGN_CENTER);
            ui_block(tx, y, tw, h);
        } else if (ui_button(id + i, tx, y, tw, h, labels[i], BTN_TAB)) {
            cur = i;
        }
    }
    g_draw.rect(x, y + h, w, rv_max(1.0f, s), UI_GOLD);
    return cur;
}

bool ui_field(int id, float x, float y, float w, char *buf, int cap, bool digits_only)
{
    float s = g_ui.s, sz = 16 * s, h = 26 * s;
    bool inside = ui_hover(x, y, w, h);
    if (inside) { g_ui.over_next = true; g_ui.hot_next = id; }
    if (inside && g_in.bpress[MB_LEFT]) { g_ui.focus = id; g_ui.took_click = true; }
    bool focused = g_ui.focus == id;
    bool enter = false;
    if (focused) {
        int n = rv_strlen(buf);
        for (int i = 0; i < g_in.nchars; ++i) {
            int c = g_in.chars[i];
            if (c < 32 || c > 126) continue;
            if (digits_only && !rv_isdigit(c)) continue;
            if (n < cap - 1) { buf[n++] = (char)c; buf[n] = 0; ui_sound(UIS_KEY); }
        }
        if (g_in.pressed[KEY_BACKSPACE] && n > 0) { buf[--n] = 0; ui_sound(UIS_KEY); }
        if (g_in.pressed[KEY_ENTER]) { enter = true; g_ui.focus = 0; }
        if (g_in.pressed[KEY_ESC]) g_ui.focus = 0;
        g_ui.key_used = true;
    }
    g_draw.rect(x, y, w, h, col(0.06f, 0.05f, 0.04f, 0.95f));
    g_draw.frame(x, y, w, h, 1, focused ? UI_GOLD : inside ? UI_INK : UI_EDGE);
    float tw = g_draw.text_width(FONT_ROMAN, sz, buf);
    float tx = x + 8 * s;
    if (tw > w - 20 * s) tx -= tw - (w - 20 * s);
    g_draw.text(FONT_ROMAN, tx, y + (h - sz) * 0.5f, sz, UI_INK, buf);
    if (focused && ((int)(g_ui.time * 2.0f) & 1) == 0)
        g_draw.rect(tx + tw + 2 * s, y + 4 * s, 1.5f * s, h - 8 * s, UI_GOLD);
    return enter;
}

bool ui_swatches(int id, float x, float y, float size, const u32 *pal, int n, u32 *cur, int per_row)
{
    float s = g_ui.s, gap = 4 * s;
    bool changed = false;
    for (int i = 0; i < n; ++i) {
        float sx = x + (i % per_row) * (size + gap), sy = y + (i / per_row) * (size + gap);
        bool inside = ui_hover(sx, sy, size, size);
        if (press_logic(id + i, inside, true)) { *cur = pal[i]; changed = true; ui_sound(UIS_PRESS); }
        g_draw.rect(sx, sy, size, size, hexcol(pal[i]));
        bool sel = *cur == pal[i];
        g_draw.frame(sx - (sel ? 2 * s : 0), sy - (sel ? 2 * s : 0), size + (sel ? 4 * s : 0), size + (sel ? 4 * s : 0),
                     sel ? 2 * s : 1, sel ? UI_GOLD : inside ? UI_INK : col(0, 0, 0, 0.6f));
    }
    return changed;
}

namespace {
float scr_x, scr_y, scr_w, scr_h;
}

float ui_scroll_begin(int id, float x, float y, float w, float h, float content_h, float *scroll)
{
    float s = g_ui.s;
    bool inside = ui_hover(x, y, w, h);
    if (inside) { g_ui.over_next = true; *scroll += g_in.wheel * 0.5f * s; }   /* the wheel turned down reads on */
    float maxs = content_h - h;
    if (maxs < 0) maxs = 0;
    *scroll = rv_clampf(*scroll, 0, maxs);
    if (maxs > 0) {
        float bar_h = h * h / content_h;
        float by = y + (h - bar_h) * (*scroll / maxs);
        g_draw.rect(x + w - 5 * s, y, 3 * s, h, col(0, 0, 0, 0.4f));
        g_draw.rect(x + w - 5 * s, by, 3 * s, bar_h, UI_EDGE);
        /* drag the bar */
        if (ui_hover(x + w - 12 * s, y, 12 * s, h) && g_in.bpress[MB_LEFT]) { g_ui.active = id; g_ui.took_click = true; }
        if (g_ui.active == id && g_in.btn[MB_LEFT]) *scroll = rv_clampf((g_in.my - y - bar_h * 0.5f) / (h - bar_h) * maxs, 0, maxs);
    }
    scr_x = x; scr_y = y; scr_w = w; scr_h = h;
    /* what runs past the area is cut off at its edges */
    g_draw.clip(x, y, maxs > 0 ? w - 8 * s : w, h);
    return y - *scroll;
}

void ui_scroll_end() { g_draw.unclip(); }
