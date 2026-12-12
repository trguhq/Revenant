/* Revenant Risen: the interface over the world: the clock and the score,
 * the things carried, the tracker and its hints, messages, the words people
 * say, the verb menu, the panels for talking, reading, examining and locks,
 * the map, and the endings.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_app.h"
#include "rv_ui.h"
#include "rv_model.h"
#include "rv_audio.h"
#include "rv_life.h"

namespace {

Game &G = g_game;
Story &S = g_story;
World &W = g_world_data;

enum { CTX_NONE, CTX_WORLD, CTX_ITEM };

struct Hud {
    int ctx;               /* the verb menu */
    float cx, cy;
    int c_hs, c_npc, c_thing;
    int verbs[10], nverbs;
    float idle;            /* since the mouse moved */
    bool map;
    int inv_first;
    float inv_wheel;       /* wheel travel not yet turned into a step */
    float hold_t, repath_t;
    bool hold_walk;
    Pick hover;
    bool hover_ok;
    float spin;
    float trk_scroll;
    /* the map's colours, made once per island */
    u32 map_seed;
    u8 map_rgb[64 * 64][3];
    bool map_ok;
} H;

float SC() { return g_ui.s; }

Col fade(Col c, float a) { c.a *= a; return c; }

/* ------------------------------------------------------------ small parts */

void shadow_text(int font, float x, float y, float size, Col c, const char *s, int align = ALIGN_LEFT)
{
    g_draw.text(font, x + 1.2f, y + 1.5f, size, col(0, 0, 0, c.a * 0.8f), s, align);
    g_draw.text(font, x, y, size, c, s, align);
}

void icons_begin()
{
    g_draw.flush();
    plat_clear(0, 0, 0, 0, 1);
}

void icons_end()
{
    plat_viewport(0, 0, g_app.w, g_app.h);
    plat_camera(M4::identity().m, g_draw.proj.m);
}

const char *thing_model(int t) { return item_def(S.thing[t].def).model; }

/* ----------------------------------------------------------------- clock */

void draw_clock()
{
    float s = SC();
    float R = 50 * s, cx = g_app.w - R - 22 * s, cy = R + 20 * s;
    Col brass = col(0.42f, 0.32f, 0.16f, 1), brass_d = col(0.22f, 0.16f, 0.08f, 1);
    ui_block(cx - R - 8 * s, cy - R - 8 * s, 2 * R + 16 * s, 2 * R + 46 * s);
    g_draw.circle(cx + 3 * s, cy + 4 * s, R + 8 * s, col(0, 0, 0, 0.45f), 40);
    g_draw.circle(cx, cy, R + 7 * s, brass_d, 40);
    g_draw.ring(cx, cy, R + 5 * s, 2.5f * s, brass, 40);
    g_draw.circle(cx, cy, R, col(0.90f, 0.86f, 0.75f, 1), 40);
    g_draw.ring(cx, cy, R - 3 * s, 1, col(0.3f, 0.22f, 0.15f, 0.8f), 40);
    g_draw.ring(cx, cy, R - 15 * s, 0.8f, col(0.3f, 0.22f, 0.15f, 0.5f), 40);
    /* what is coming: a red arc creeping round the bezel */
    float frac = rv_clampf(G.played / rv_max(60.0f, S.limit), 0, 1);
    int segs = (int)(frac * 60);
    for (int i = 0; i < segs; ++i) {
        float a0 = -RV_PI * 0.5f + i / 60.0f * 2 * RV_PI, a1 = a0 + 2 * RV_PI / 60.0f;
        float rr = R + 5 * s;
        g_draw.line(cx + rv_cos(a0) * rr, cy + rv_sin(a0) * rr, cx + rv_cos(a1) * rr, cy + rv_sin(a1) * rr, 2.5f * s,
                    col(0.62f, 0.08f, 0.05f, 0.95f));
    }
    /* the sun or the moon, in its little window */
    float hr = G.clock;
    bool day = hr >= 6.0f && hr < 18.5f;
    float wy = cy - R * 0.42f;
    g_draw.circle(cx, wy, 9 * s, col(0.12f, 0.14f, 0.28f, 1), 20);
    if (day) g_draw.circle(cx, wy, 5 * s, col(0.95f, 0.75f, 0.25f, 1), 16);
    else {
        g_draw.circle(cx, wy, 5 * s, col(0.9f, 0.9f, 0.82f, 1), 16);
        g_draw.circle(cx + 2.5f * s, wy - 1 * s, 4.5f * s, col(0.12f, 0.14f, 0.28f, 1), 16);
    }
    static const char *const NUM[12] = {"XII", "I", "II", "III", "IIII", "V", "VI", "VII", "VIII", "IX", "X", "XI"};
    for (int i = 0; i < 12; ++i) {
        float a = -RV_PI * 0.5f + i / 12.0f * 2 * RV_PI;
        float tx = cx + rv_cos(a) * (R - 9 * s), ty = cy + rv_sin(a) * (R - 9 * s);
        g_draw.text(FONT_ROMAN, tx, ty - 3.5f * s, (i % 3 == 0 ? 8.5f : 6.5f) * s, col(0.12f, 0.09f, 0.07f, 1), NUM[i], ALIGN_CENTER);
    }
    for (int i = 0; i < 60; ++i) {
        float a = i / 60.0f * 2 * RV_PI;
        float r0 = R - 3 * s, r1 = R - (i % 5 == 0 ? 2 : 1) * s - 2 * s;
        (void)r1;
        if (i % 5) g_draw.circle(cx + rv_cos(a) * (r0 - 1.5f * s), cy + rv_sin(a) * (r0 - 1.5f * s), 0.7f * s, col(0.2f, 0.15f, 0.1f, 0.8f), 4);
    }
    /* how long played, small */
    int m = (int)(G.played / 60.0f);
    char pt[16];
    rv_fmt(pt, sizeof pt, "%d:%02d", m / 60, m % 60);
    g_draw.text(FONT_ROMAN, cx, cy + R * 0.32f, 8 * s, col(0.3f, 0.22f, 0.15f, 1), pt, ALIGN_CENTER);
    /* the hands */
    float ha = -RV_PI * 0.5f + (rv_fmod(hr, 12.0f) / 12.0f) * 2 * RV_PI;
    float ma = -RV_PI * 0.5f + (hr - (float)(int)hr) * 2 * RV_PI;
    Col ink = col(0.08f, 0.06f, 0.05f, 1);
    g_draw.line(cx, cy, cx + rv_cos(ha) * R * 0.52f, cy + rv_sin(ha) * R * 0.52f, 3.2f * s, ink);
    g_draw.line(cx, cy, cx + rv_cos(ma) * R * 0.8f, cy + rv_sin(ma) * R * 0.8f, 1.8f * s, ink);
    g_draw.circle(cx + rv_cos(ma) * R * 0.62f, cy + rv_sin(ma) * R * 0.62f, 2.2f * s, ink, 8);
    g_draw.circle(cx, cy, 3.2f * s, brass, 12);
    /* the score: just the number */
    char sc[16];
    rv_fmt(sc, sizeof sc, "%d", G.score);
    shadow_text(FONT_ROMAN, cx, cy + R + 14 * s, 17 * s, UI_GOLD, sc, ALIGN_CENTER);
}

/* --------------------------------------------------------------- tracker */

void draw_tracker()
{
    if (!g_set.tracker) return;
    float s = SC();
    static char lines[24][200];
    int ind[24], steps[24];
    int n = game_tracker(lines, ind, steps, 24);
    float w = 300 * s, x = g_app.w - w - 16 * s, y = 150 * s;
    float maxh = g_app.h - y - 110 * s;
    /* measure */
    float hgt = 10 * s;
    for (int i = 0; i < n; ++i) {
        float sz = ind[i] ? 13 * s : 15 * s;
        hgt += g_draw.wrap_height(ind[i] ? FONT_ROMAN : FONT_BOLD, sz, ind[i] ? w - 40 * s : w - 20 * s, lines[i], 1.45f) + (ind[i] ? 5 : 8) * s;
    }
    if (n == 0) return;
    if (hgt > maxh) hgt = maxh;
    g_draw.rect_grad(x - 8 * s, y - 6 * s, w + 8 * s, hgt, col(0.02f, 0.02f, 0.02f, 0.42f), col(0.02f, 0.02f, 0.02f, 0.18f));
    ui_block(x - 8 * s, y - 6 * s, w + 8 * s, hgt);
    float ty = y;
    for (int i = 0; i < n; ++i) {
        float sz = ind[i] ? 13 * s : 15 * s;
        int font = ind[i] ? FONT_ROMAN : FONT_BOLD;
        float lh = g_draw.wrap_height(font, sz, ind[i] ? w - 40 * s : w - 20 * s, lines[i], 1.45f);
        if (ty + lh > y + maxh) break;
        if (ind[i]) {
            bool done = steps[i] >= 0 && step_is_done(steps[i]);
            g_draw.text_wrap(font, x + 24 * s, ty, sz, w - 40 * s, done ? UI_DIM : UI_INK, lines[i], 1.45f);
            if (steps[i] >= 0) {
                const Step &st = S.step[steps[i]];
                char tip[64];
                if (st.hints < 3) rv_fmt(tip, sizeof tip, "A hint (costs %d)", hint_cost(st.hints));
                else rv_strcpy(tip, "The hint again", sizeof tip);
                int id = UI_ID(steps[i]) + (1 << 24);
                if (ui_button(id, x, ty - 2 * s, 17 * s, 17 * s, "?", BTN_SMALL)) game_hint(steps[i]);
                ui_tooltip(id, tip);
                for (int k = 0; k < st.hints; ++k) g_draw.circle(x + 20 * s, ty + 3 * s + k * 4 * s, 1.3f * s, UI_GOLD, 6);
            }
        } else {
            g_draw.text_wrap(font, x, ty, sz, w - 20 * s, UI_GOLD, lines[i], 1.45f);
        }
        ty += lh + (ind[i] ? 5 : 8) * s;
    }
}

/* ---------------------------------------------------------------- the bag */

const float SLOT = 52;

void open_item_menu(int t, float x, float y)
{
    H.ctx = CTX_ITEM;
    H.c_thing = t;
    H.c_hs = H.c_npc = -1;
    H.cx = x;
    H.cy = y;
}

void draw_inventory(float *top)
{
    float s = SC();
    float sl = SLOT * s, gap = 6 * s;
    int fit = (int)((g_app.w - 300 * s - gap) / (sl + gap));
    if (fit < 4) fit = 4;
    if (fit > 14) fit = 14;
    int shown = rv_min(fit, G.ninv - H.inv_first);
    if (H.inv_first > 0 && H.inv_first >= G.ninv) H.inv_first = rv_max(0, G.ninv - fit);
    int cells = rv_max(shown, 8 < fit ? 8 : fit);
    float bw = cells * (sl + gap) + gap + 40 * s, bh = sl + 2 * gap;
    /* centred, unless that would run under the Menu / Map / Tasks buttons */
    float bx = rv_max(8 * s, rv_min((g_app.w - bw) * 0.5f, g_app.w - 232 * s - bw)), by = g_app.h - bh - 8 * s;
    *top = by;
    ui_panel(bx, by, bw, bh);
    float x0 = bx + 20 * s + gap;
    /* the frames first */
    int hot = -1;
    for (int i = 0; i < cells; ++i) {
        float x = x0 + i * (sl + gap), y = by + gap;
        int idx = H.inv_first + i;
        bool has = idx < G.ninv;
        bool over = ui_hover(x, y, sl, sl);
        if (over && has) hot = idx;
        Col bg = has && G.inv[idx] == G.held ? col(0.45f, 0.32f, 0.12f, 0.9f) : over && has ? col(0.25f, 0.2f, 0.14f, 0.9f) : col(0.06f, 0.05f, 0.04f, 0.85f);
        g_draw.rect(x, y, sl, sl, bg);
        g_draw.frame(x, y, sl, sl, 1, over && has ? UI_GOLD : UI_EDGE);
    }
    /* scroll: the buttons, or the wheel over the bar (a notch a step) */
    if (G.ninv > fit && ui_hover(bx, by, bw, bh) && g_in.wheel != 0) {
        H.inv_wheel += g_in.wheel;
        while (H.inv_wheel >= 60) { H.inv_wheel -= 60; if (H.inv_first + fit < G.ninv) ++H.inv_first; }
        while (H.inv_wheel <= -60) { H.inv_wheel += 60; if (H.inv_first > 0) --H.inv_first; }
    } else if (g_in.wheel == 0) {
        H.inv_wheel *= 0.8f;
    }
    if (G.ninv > fit) {
        char cnt[32];
        rv_fmt(cnt, sizeof cnt, "%d-%d of %d", H.inv_first + 1, H.inv_first + shown, G.ninv);
        shadow_text(FONT_ROMAN, bx + bw * 0.5f, by - 12 * s, 7.5f * s, UI_DIM, cnt, ALIGN_CENTER);
    }
    if (H.inv_first > 0 && ui_button(UI_ID(0) + (1 << 24), bx + 4 * s, by + bh * 0.5f - 10 * s, 14 * s, 20 * s, "<", BTN_SMALL)) --H.inv_first;
    if (H.inv_first + fit < G.ninv && ui_button(UI_ID(1) + (1 << 24), bx + bw - 18 * s, by + bh * 0.5f - 10 * s, 14 * s, 20 * s, ">", BTN_SMALL)) ++H.inv_first;
    /* the things */
    icons_begin();
    for (int i = 0; i < shown; ++i) {
        int t = G.inv[H.inv_first + i];
        float x = x0 + i * (sl + gap), y = by + gap;
        float yaw = 0.6f + (H.inv_first + i == hot ? H.spin : 0);
        model_icon(thing_model(t), x + 2 * s, y + 2 * s, sl - 4 * s, yaw, g_app.w, g_app.h, t == G.held ? 0.55f : 1.0f);
    }
    icons_end();
    /* quest things wear a small mark */
    for (int i = 0; i < shown; ++i) {
        int t = G.inv[H.inv_first + i];
        if (S.thing[t].quest && S.thing[t].step >= 0) {
            float x = x0 + i * (sl + gap), y = by + gap;
            g_draw.quad(x + sl - 7 * s, y + 3 * s, x + sl - 3 * s, y + 7 * s, x + sl - 7 * s, y + 11 * s, x + sl - 11 * s, y + 7 * s, col(0.8f, 0.65f, 0.3f, 0.8f));
        }
    }
    if (hot >= 0) {
        int t = G.inv[hot];
        static char tip[120];
        rv_strcpy(tip, thing_name(t), sizeof tip);
        text_cap(tip);
        g_ui.hot_next = UI_ID(5) + (1 << 24) + hot;
        ui_tooltip(UI_ID(5) + (1 << 24) + hot, tip);
        if (G.held >= 0 && G.held != t) {
            char b[200];
            rv_fmt(b, sizeof b, "Use %s with %s", thing_name(G.held), thing_name(t));
            shadow_text(FONT_ITALIC, g_app.w * 0.5f, by - 22 * s, 14 * s, UI_INK, b, ALIGN_CENTER);
        }
        float x = x0 + (hot - H.inv_first) * (sl + gap), y = by + gap;
        if (ui_clicked(x, y, sl, sl)) {
            g_ui.took_click = true;
            if (G.held < 0) G.held = t;
            else if (G.held == t) G.held = -1;
            else game_combine(G.held, t);
            snd_play("ui_click", 0.5f, 0, 1);
        }
        if (g_in.brelease[MB_RIGHT] && !g_in.dragged[MB_RIGHT]) {
            G.held = -1;
            open_item_menu(t, g_in.mx, g_in.my - 10 * s);
        }
    }
}

/* ------------------------------------------------------------- messages */

void draw_messages(float bottom)
{
    float s = SC();
    float y = bottom - 14 * s;
    float w = rv_min(g_app.w * 0.45f, 560 * s);
    for (int i = G.nmsg - 1; i >= 0; --i) {
        const Msg &m = G.msg[i];
        float a = rv_clampf(m.t / 1.2f, 0, 1);
        float hh = g_draw.wrap_height(FONT_ROMAN, 14 * s, w, m.text, 1.4f);
        y -= hh + 6 * s;
        if (y < g_app.h * 0.35f) break;
        g_draw.rect(16 * s, y - 4 * s, w + 16 * s, hh + 6 * s, col(0, 0, 0, 0.32f * a));
        g_draw.text_wrap(FONT_ROMAN, 24 * s, y, 14 * s, w, fade(m.col, a), m.text, 1.4f);
    }
}

/* ----------------------------------------------------------------- words */

/* A speech bubble, as in a comic: a rounded box with a tail to the one
 * speaking. Said plainly it has an ink edge; shouted, it bristles; said
 * low, its edge is broken; a ghost's wavers. */
enum { BB_SAY, BB_SHOUT, BB_WHISPER, BB_GHOST, BB_BEAST };

struct BarkBox {
    float x, y, w, h;      /* the box */
    float ax, ay;          /* the speaker's head, where the tail points */
    const char *text;
    int style;
    float a, d;
};

/* a filled rounded box, of pieces that do not overlap (so it fades evenly) */
void rrect(float x, float y, float w, float h, float r, Col c)
{
    r = rv_min(r, rv_min(w, h) * 0.5f);
    g_draw.rect(x + r, y, w - 2 * r, h, c);
    g_draw.rect(x, y + r, r, h - 2 * r, c);
    g_draw.rect(x + w - r, y + r, r, h - 2 * r, c);
    const float cx[4] = {x + r, x + w - r, x + w - r, x + r}, cy[4] = {y + r, y + r, y + h - r, y + h - r};
    for (int k = 0; k < 4; ++k) {
        float a0 = RV_PI + k * (RV_PI * 0.5f);
        const int SEG = 4;
        for (int i = 0; i < SEG; ++i) {
            float t0 = a0 + i * (RV_PI * 0.5f / SEG), t1 = a0 + (i + 1) * (RV_PI * 0.5f / SEG);
            g_draw.tri(cx[k], cy[k], cx[k] + rv_cos(t0) * r, cy[k] + rv_sin(t0) * r, cx[k] + rv_cos(t1) * r, cy[k] + rv_sin(t1) * r, c);
        }
    }
}

/* a point u of the way round a rounded box (0..1, clockwise from the top
 * left), and the way out from it */
void rr_point(float x, float y, float w, float h, float r, float u, float *px, float *py, float *nx, float *ny)
{
    float sw = w - 2 * r, sh = h - 2 * r, arc = r * RV_PI * 0.5f;
    float L = 2 * sw + 2 * sh + 4 * arc, d = rv_fmod(u, 1.0f) * L;
    const float segs[8] = {sw, arc, sh, arc, sw, arc, sh, arc};
    int k = 0;
    while (k < 7 && d > segs[k]) d -= segs[k++];
    float t = segs[k] > 0 ? d / segs[k] : 0;
    float ang = 0, cx = 0, cy = 0;
    switch (k) {
    case 0: *px = x + r + sw * t; *py = y; *nx = 0; *ny = -1; return;
    case 2: *px = x + w; *py = y + r + sh * t; *nx = 1; *ny = 0; return;
    case 4: *px = x + w - r - sw * t; *py = y + h; *nx = 0; *ny = 1; return;
    case 6: *px = x; *py = y + h - r - sh * t; *nx = -1; *ny = 0; return;
    case 1: cx = x + w - r; cy = y + r; ang = -RV_PI * 0.5f; break;
    case 3: cx = x + w - r; cy = y + h - r; ang = 0; break;
    case 5: cx = x + r; cy = y + h - r; ang = RV_PI * 0.5f; break;
    default: cx = x + r; cy = y + r; ang = RV_PI; break;
    }
    ang += t * RV_PI * 0.5f;
    *nx = rv_cos(ang); *ny = rv_sin(ang);
    *px = cx + *nx * r; *py = cy + *ny * r;
}

void draw_bubble(const BarkBox &k)
{
    float s = SC();
    float a = k.a;
    Col fill, ink, txt;
    int font = FONT_ITALIC;
    switch (k.style) {
    case BB_SHOUT: fill = col(1.0f, 0.95f, 0.86f, 0.96f * a); ink = col(0.36f, 0.07f, 0.04f, a); txt = col(0.25f, 0.05f, 0.03f, a); font = FONT_BOLD; break;
    case BB_WHISPER: fill = col(0.88f, 0.86f, 0.80f, 0.82f * a); ink = col(0.30f, 0.28f, 0.25f, 0.9f * a); txt = col(0.22f, 0.2f, 0.18f, a); break;
    case BB_GHOST: fill = col(0.80f, 0.87f, 0.98f, 0.72f * a); ink = col(0.36f, 0.48f, 0.70f, 0.9f * a); txt = col(0.12f, 0.17f, 0.32f, a); break;
    case BB_BEAST: fill = col(0.96f, 0.91f, 0.74f, 0.95f * a); ink = col(0.45f, 0.32f, 0.10f, a); txt = col(0.18f, 0.12f, 0.04f, a); break;
    default: fill = col(0.95f, 0.92f, 0.84f, 0.95f * a); ink = col(0.12f, 0.10f, 0.08f, a); txt = col(0.10f, 0.08f, 0.06f, a); break;
    }
    float x = k.x, y = k.y, w = k.w, h = k.h, r = rv_min(12 * s, h * 0.5f), t = 1.6f * s;
    /* the tail: from the bottom edge, near above the speaker, down to them */
    float bx = rv_clampf(k.ax, x + r + 8 * s, x + w - r - 8 * s), half = 7 * s;
    float tx = k.ax, ty = rv_max(k.ay, y + h + 8 * s);
    bool solid = k.style == BB_SAY || k.style == BB_SHOUT || k.style == BB_BEAST;
    if (k.style == BB_SHOUT) {
        /* it bristles: teeth all round */
        const int N = 26;
        for (int i = 0; i < N; ++i) {
            float px, py, nx, ny, qx, qy, mx, my;
            rr_point(x, y, w, h, r, (float)i / N, &px, &py, &nx, &ny);
            rr_point(x, y, w, h, r, (i + 1.0f) / N, &qx, &qy, &mx, &my);
            float cx = (px + qx) * 0.5f + (nx + mx) * 4.5f * s, cy = (py + qy) * 0.5f + (ny + my) * 4.5f * s;
            g_draw.tri(px, py, cx, cy, qx, qy, ink);
        }
    }
    if (solid) {
        rrect(x - t, y - t, w + 2 * t, h + 2 * t, r + t, ink);
        g_draw.tri(bx - half - t, y + h, bx + half + t, y + h, tx, ty + t, ink);
    }
    rrect(x, y, w, h, r, fill);
    if (!solid) {
        /* an edge of strokes: broken for a whisper, wavering for a ghost */
        const int N = 48;
        float wob = k.style == BB_GHOST ? 2.2f * s : 0;
        for (int i = 0; i < N; ++i) {
            if (k.style == BB_WHISPER && (i & 1)) continue;
            float px, py, nx, ny, qx, qy, mx, my;
            rr_point(x, y, w, h, r, (float)i / N, &px, &py, &nx, &ny);
            rr_point(x, y, w, h, r, (i + 1.0f) / N, &qx, &qy, &mx, &my);
            float o0 = wob * rv_sin(i * 1.6f + g_app.t * 2.3f), o1 = wob * rv_sin((i + 1) * 1.6f + g_app.t * 2.3f);
            g_draw.line(px + nx * o0, py + ny * o0, qx + mx * o1, qy + my * o1, 1.4f * s, ink);
        }
    }
    g_draw.tri(bx - half, y + h - 2.5f * s, bx + half, y + h - 2.5f * s, tx, ty, fill);
    if (!solid) {
        g_draw.line(bx - half, y + h, tx, ty, 1.4f * s, ink);
        g_draw.line(bx + half, y + h, tx, ty, 1.4f * s, ink);
    }
    g_draw.text_wrap(font, x + 10 * s, y + 6 * s, 13 * s, w - 20 * s, txt, k.text, 1.35f);
}

void draw_barks()
{
    float s = SC();
    BarkBox b[MAX_NPCS + 8];
    int nb = 0;
    float w = 280 * s;
    for (int n = 0; n < S.nnpc; ++n) {
        const NpcRt &r = G.npc[n];
        if (r.bark_t <= 0 || !r.bark || r.area != G.area || (r.flags & NF_HIDDEN)) continue;
        float d = dist(r.pos, G.pos);
        if (d > 22.0f) continue;
        float sx, sy;
        V3 head = r.pos + v3(0, S.npc[n].look.height + 0.15f, 0);
        if (!hud_project(head, &sx, &sy)) continue;
        BarkBox &k = b[nb++];
        int st = life_bark_style(n);
        k.style = S.npc[n].state == NS_GHOST ? BB_GHOST : st == BS_SHOUT ? BB_SHOUT : st == BS_WHISPER ? BB_WHISPER : BB_SAY;
        int font = k.style == BB_SHOUT ? FONT_BOLD : FONT_ITALIC;
        float tw = rv_min(w, g_draw.text_width(font, 13 * s, r.bark) + 2 * s);
        float hh = g_draw.wrap_height(font, 13 * s, tw, r.bark, 1.35f);
        k.w = tw + 20 * s;
        k.h = hh + 12 * s;
        k.ax = sx;
        k.ay = sy;
        k.x = sx - k.w * 0.5f;
        k.y = sy - k.h - 22 * s;
        k.text = r.bark;
        k.a = rv_clampf(r.bark_t / 0.8f, 0, 1);
        k.d = d;
    }
    /* what a crow or the cat says */
    V3 ap[8];
    const char *at[8];
    float aa[8];
    int na = life_barks(ap, at, aa, 8);
    for (int i = 0; i < na; ++i) {
        float sx, sy;
        if (!hud_project(ap[i], &sx, &sy)) continue;
        BarkBox &k = b[nb++];
        float aw = rv_min(260 * s, g_draw.text_width(FONT_ITALIC, 13 * s, at[i]) + 2 * s);
        float hh = g_draw.wrap_height(FONT_ITALIC, 13 * s, aw, at[i], 1.35f);
        k.w = aw + 20 * s;
        k.h = hh + 12 * s;
        k.ax = sx;
        k.ay = sy;
        k.x = sx - k.w * 0.5f;
        k.y = sy - k.h - 18 * s;
        k.text = at[i];
        k.style = BB_BEAST;
        k.a = aa[i];
        k.d = dist(ap[i], G.pos);
    }
    /* kept on the screen */
    for (int i = 0; i < nb; ++i) {
        b[i].x = rv_clampf(b[i].x, 8 * s, g_app.w - b[i].w - 8 * s);
        if (b[i].y < 8 * s) b[i].y = 8 * s;
    }
    /* the nearest speaker keeps their place; the rest stand aside upward */
    for (int i = 1; i < nb; ++i)
        for (int j = i; j > 0 && b[j].d < b[j - 1].d; --j) { BarkBox t = b[j]; b[j] = b[j - 1]; b[j - 1] = t; }
    for (int i = 1; i < nb; ++i) {
        for (int pass = 0; pass < nb; ++pass) {
            bool moved = false;
            for (int j = 0; j < i; ++j) {
                BarkBox &p = b[j], &q = b[i];
                bool ox = q.x < p.x + p.w && p.x < q.x + q.w, oy = q.y < p.y + p.h + 3 * s && p.y < q.y + q.h + 3 * s;
                if (ox && oy) { q.y = p.y - q.h - 4 * s; moved = true; }
            }
            if (!moved) break;
        }
    }
    for (int i = nb - 1; i >= 0; --i) draw_bubble(b[i]);
}

/* -------------------------------------------------------- the verb menu */

void draw_context()
{
    if (H.ctx == CTX_NONE) return;
    float s = SC();
    char head[96];
    const char *labels[12];
    int acts[12];
    int n = 0;
    if (H.ctx == CTX_WORLD) {
        if (H.c_npc >= 0) game_npc_label(H.c_npc, head, sizeof head);
        else game_hs_label(H.c_hs, head, sizeof head);
        for (int i = 0; i < H.nverbs; ++i) { labels[n] = verb_label(H.verbs[i]); acts[n++] = H.verbs[i]; }
    } else {
        rv_strcpy(head, thing_name(H.c_thing), sizeof head);
        text_cap(head);
        bool note = S.thing[H.c_thing].note >= 0;
        labels[n] = note ? "Read" : "Examine"; acts[n++] = 100;
        labels[n] = "Hold, to use"; acts[n++] = 101;
        labels[n] = "Put down"; acts[n++] = 102;
    }
    float w = rv_max(170 * s, g_draw.text_width(FONT_BOLD, 14 * s, head) + 30 * s);
    float bh = 26 * s;
    float ph = 34 * s + n * (bh + 3 * s) + 6 * s;
    float x = rv_min(H.cx, g_app.w - w - 6 * s), y = rv_min(H.cy, g_app.h - ph - 6 * s);
    ui_panel(x, y, w, ph);
    g_draw.text_fit(FONT_BOLD, x + w * 0.5f, y + 11 * s, 14 * s, w - 16 * s, UI_GOLD, head, ALIGN_CENTER);
    float by = y + 32 * s;
    for (int i = 0; i < n; ++i) {
        if (ui_button(UI_ID(i) + (2 << 24), x + 8 * s, by, w - 16 * s, bh, labels[i])) {
            int a = acts[i];
            int t = H.c_thing, hs = H.c_hs, np = H.c_npc;
            H.ctx = CTX_NONE;
            if (a == 100) game_examine(t);
            else if (a == 101) G.held = t;
            else if (a == 102) game_drop(t);
            else game_act(a, hs, np, -1);
            return;
        }
        by += bh + 3 * s;
    }
    /* a click anywhere else closes it */
    if ((g_in.bpress[MB_LEFT] || g_in.bpress[MB_RIGHT]) && !ui_hover(x, y, w, ph)) H.ctx = CTX_NONE;
}

/* --------------------------------------------------------------- talking */

/* the one who is speaking, head and shoulders, in a frame above the words:
 * they talk while their line is being said, then listen */
struct Portrait {
    int npc;
    u32 line;
    float speak, last_t, turn;
} PT;

/* The mouth, on the portrait only: a dark opening at the lips that opens
 * and shuts in syllables, with a pause now and then between words, while
 * the line is being said; a closed line of the lips otherwise. It lies
 * just proud of the face, so a helm or a veil drawn over it hides it. */
MB pmb;
bool pmb_ok;

void draw_mouth(const CharModel &cm, const M4 &world, const Pose &p, bool talking, bool ghost)
{
    if (!pmb_ok) { pmb.init(&g_perm, 256, 768); pmb_ok = true; }
    float k = rv_clampf(cm.height / 1.75f, 0.6f, 1.15f);      /* a child's mouth is smaller */
    float t = p.t, open = 0;
    if (talking) {
        float syl = 0.55f + 0.45f * rv_sin(t * 13.0f) * rv_sin(t * 5.3f + 0.7f);
        float word = rv_sin(t * 2.1f) + 0.6f * rv_sin(t * 3.7f + 1.3f);
        open = word > -0.9f ? rv_clampf(syl, 0, 1) : 0;
    }
    float wd = 0.021f * k * (1.0f - 0.18f * open);             /* half the width: rounder when open */
    float ht = (0.0016f + 0.0125f * open) * k;                 /* half the height */
    pmb.dyn_begin(RV_UNLIT | RV_TWOSIDED | (ghost ? RV_BLEND : 0));
    pmb.mul(char_mouth(&cm, world, p));
    Col in = ghost ? col(0.08f, 0.10f, 0.16f, 0.75f) : col(0.16f, 0.05f, 0.05f, 1);
    V3 n = v3(0, 0, 1);
    int c = pmb.vert(v3(0, -ht * 0.15f, 0), n, in);
    const int SEG = 10;
    for (int i = 0; i < SEG; ++i) {
        float a = i * (RV_TAU / SEG);
        /* the upper lip flatter than the lower */
        float yy = rv_sin(a) * ht * (rv_sin(a) > 0 ? 0.7f : 1.0f);
        pmb.vert(v3(rv_cos(a) * wd, yy, 0), n, in);
    }
    for (int i = 0; i < SEG; ++i) pmb.tri(c, c + 1 + i, c + 1 + (i + 1) % SEG);
    pmb.dyn_end();
}

/* a soft round glow facing the portrait's camera, added to what is behind */
void portrait_halo(V3 c, float r, const float *rgb, float a)
{
    const int SEG = 14;
    V3 nrm = v3(0, 0, 1);
    int ci = pmb.vert(c, nrm, col(rgb[0], rgb[1], rgb[2], a));
    for (int i = 0; i < SEG; ++i) {
        float t = i * (RV_TAU / SEG);
        pmb.vert(c + v3(rv_cos(t) * r, rv_sin(t) * r, 0), nrm, col(rgb[0], rgb[1], rgb[2], 0));
    }
    for (int i = 0; i < SEG; ++i) pmb.tri(ci, ci + 1 + i, ci + 1 + (i + 1) % SEG);
}

/* a ghost with no body to show: its light, bright or faint, brighter as it
 * speaks */
void portrait_bodiless(int n, int gf, float cy, float speak)
{
    if (!pmb_ok) { pmb.init(&g_perm, 256, 768); pmb_ok = true; }
    float rgb[3];
    ghost_colour(n, rgb);
    float t = g_app.t;
    float voice = speak > 0 ? 0.75f + 0.25f * rv_sin(t * 13.0f) * rv_sin(t * 5.3f + 0.7f) : 0.6f;
    pmb.dyn_begin(RV_UNLIT | RV_ADDITIVE | RV_TWOSIDED | RV_NOFOG);
    /* a light with no body; dimmer and smaller for one that is barely
     * seen at all */
    float k = gf == GF_LIGHT ? 1.0f : 0.55f;
    V3 c = v3(0.02f * rv_sin(t * 0.7f), cy + 0.05f + 0.02f * rv_sin(t * 1.3f), 0);
    float white[3] = {0.6f + 0.4f * rgb[0], 0.6f + 0.4f * rgb[1], 0.6f + 0.4f * rgb[2]};
    portrait_halo(c, (0.05f + 0.01f * voice) * (0.6f + 0.4f * k), white, 0.95f * k);
    portrait_halo(c, 0.16f * (0.7f + 0.3f * k), rgb, 0.55f * voice * k);
    portrait_halo(c, 0.36f, rgb, 0.22f * voice * k);
    pmb.dyn_end();
}

void draw_portrait(int n, float x, float y, float w, float h)
{
    NpcRt &r = G.npc[n];
    const Npc &np = S.npc[n];
    if (!r.model_ok) { char_build(&r.model, np.look); r.model_ok = true; }
    const CharModel &cm = r.model;
    float s = SC();
    /* the frame, and a dim painted ground behind them */
    ui_panel(x, y, w, h);
    float ix = x + 7 * s, iy = y + 7 * s, iw = w - 14 * s, ih = h - 14 * s;
    /* a ghost that passes for one of the living is shown as one, unless it
     * is flickering just now; one with no body shows its light or nothing */
    int gf = ghost_form(n);
    bool ghost = gf >= 0 && !((gf == GF_SEEMING || gf == GF_FITFUL) && G.npc[n].alpha > 0.9f);
    bool bodiless = gf == GF_LIGHT || ghost_hidden(n);
    Col ctop = ghost ? col(0.10f, 0.13f, 0.17f, 1) : col(0.22f, 0.16f, 0.11f, 1);
    Col cbot = ghost ? col(0.03f, 0.04f, 0.06f, 1) : col(0.07f, 0.05f, 0.04f, 1);
    for (int k = 0; k < 8; ++k) {
        float f = k / 8.0f;
        Col c = col(ctop.r + (cbot.r - ctop.r) * f, ctop.g + (cbot.g - ctop.g) * f, ctop.b + (cbot.b - ctop.b) * f, 1);
        g_draw.rect(ix, iy + ih * f, iw, ih / 8.0f + 1, c);
    }
    /* their talking: begun when the line changes, as long as it takes to say */
    u32 lh = rv_hash_str(G.dlg.line);
    float now = g_app.t, dt = rv_clampf(now - PT.last_t, 0, 0.1f);
    PT.last_t = now;
    if (PT.npc != n || PT.line != lh) {
        PT.npc = n;
        PT.line = lh;
        PT.speak = rv_clampf(0.045f * (float)rv_strlen(G.dlg.line), 1.2f, 7.0f);
    }
    PT.speak -= dt;
    bool talking = PT.speak > 0;
    PT.turn += ((talking ? 0.05f * rv_sin(now * 0.9f) : 0.12f * rv_sin(now * 0.35f)) - PT.turn) * rv_clampf(dt * 2.0f, 0, 1);
    g_draw.flush();
    int sw = g_app.w, sh = g_app.h;
    plat_clear(0, 0, 0, 0, 1);
    plat_viewport((int)ix, sh - (int)(iy + ih), (int)iw, (int)ih);
    /* frame from the shoulders to the top of the head or hat */
    float neck = cm.pivot[PART_HEAD].y;
    float top = rv_max(neck + 0.26f, cm.height + 0.02f), bottom = neck - 0.15f;
    float cy = (top + bottom) * 0.5f, half = (top - bottom) * 0.5f;
    float fov = 26.0f * RV_DEG;
    float aspect = iw / ih;
    float d = half / rv_tan(fov * 0.5f) * 1.05f;
    if (aspect < 1.0f) d /= aspect * 1.1f;
    M4 view = M4::lookat(v3(0.02f, cy + 0.04f, d), v3(0, cy, 0), v3(0, 1, 0));
    M4 proj = M4::perspective(fov, aspect, 0.05f, 20.0f);
    plat_camera(view.m, proj.m);
    RvLights L;
    rv_memset(&L, 0, sizeof L);
    if (ghost) {
        L.sky[0] = 0.48f; L.sky[1] = 0.56f; L.sky[2] = 0.70f;
        L.ground[0] = 0.12f; L.ground[1] = 0.14f; L.ground[2] = 0.20f;
        L.sun[0] = 0.62f; L.sun[1] = 0.74f; L.sun[2] = 0.95f;
    } else {
        /* candle-warm from the front and one side */
        L.sky[0] = 0.42f; L.sky[1] = 0.39f; L.sky[2] = 0.37f;
        L.ground[0] = 0.20f; L.ground[1] = 0.16f; L.ground[2] = 0.13f;
        L.sun[0] = 0.95f; L.sun[1] = 0.84f; L.sun[2] = 0.66f;
    }
    L.sun_dir[0] = -0.45f; L.sun_dir[1] = 0.30f; L.sun_dir[2] = 0.85f;
    L.npoint = 1;
    L.ppos[0][0] = 0.9f; L.ppos[0][1] = cy + 0.5f; L.ppos[0][2] = -0.6f;     /* a rim from behind */
    L.pcol[0][0] = ghost ? 0.3f : 0.5f; L.pcol[0][1] = ghost ? 0.45f : 0.38f; L.pcol[0][2] = ghost ? 0.7f : 0.25f;
    L.prange[0] = 3;
    L.fog_near = 100; L.fog_far = 200;
    plat_lights(&L);
    Pose p;
    p.act = talking ? ACT_TALK : ACT_IDLE;
    p.t = now;
    p.phase = 0;
    if (bodiless) {
        portrait_bodiless(n, gf, neck + 0.1f, PT.speak);
    } else {
        float rgb[3];
        ghost_colour(n, rgb);
        float tint[4] = {0.75f + 0.35f * rgb[0], 0.75f + 0.35f * rgb[1], 0.75f + 0.35f * rgb[2], 0.85f};
        if (gf == GF_FAINT) tint[3] = 0.4f;
        else if (gf == GF_SEEMING || gf == GF_FITFUL) { tint[0] = tint[1] = tint[2] = 1.0f; tint[3] = rv_max(0.3f, G.npc[n].alpha); }
        M4 world = M4::rot_y(0.32f + PT.turn);
        char_draw(&cm, world, p, ghost ? RV_BLEND : 0, ghost ? tint : 0);
        draw_mouth(cm, world, p, talking, ghost);
    }
    plat_viewport(0, 0, sw, sh);
    plat_camera(M4::identity().m, g_draw.proj.m);
}

void draw_dialog()
{
    Dialog &D = G.dlg;
    if (!D.open) { PT.npc = -1; return; }
    float s = SC();
    float w = rv_min(g_app.w - 40 * s, 780 * s);
    float tw = w - 60 * s;
    float lh = g_draw.wrap_height(FONT_ITALIC, 16 * s, tw, D.line, 1.45f);
    float ch_h[10];
    float chs = 0;
    const float numw = 26 * s;   /* the choice number sits in its own column */
    for (int i = 0; i < D.nch; ++i) {
        ch_h[i] = g_draw.wrap_height(FONT_ROMAN, 14 * s, tw - 20 * s - numw, D.ch[i].text, 1.35f) + 8 * s;
        chs += ch_h[i];
    }
    float ph = 60 * s + lh + 14 * s + chs + 16 * s;
    float x = (g_app.w - w) * 0.5f, y = g_app.h - ph - SLOT * s - 40 * s;
    if (y < 10 * s) y = 10 * s;
    /* the speaker's likeness, above the words, or beside them if there is
     * no room above */
    if (D.npc >= 0 && D.npc < S.nnpc && !(G.npc[D.npc].flags & NF_DEAD)) {
        float pw = 176 * s, phh = 212 * s;
        float px = x + 20 * s, py = y - phh + 6 * s;
        if (py < 8 * s) { px = x - pw - 10 * s; py = y; }
        if (px >= 4 * s && py >= 4 * s) draw_portrait(D.npc, px, py, pw, phh);
    }
    ui_panel(x, y, w, ph);
    ui_heading(x + 30 * s, y + 16 * s, 20 * s, D.who);
    if (ui_button(UI_ID(0) + (3 << 24), x + w - 34 * s, y + 12 * s, 20 * s, 20 * s, "x", BTN_SMALL)) { D.open = false; return; }
    g_draw.text_wrap(FONT_ITALIC, x + 30 * s, y + 52 * s, 16 * s, tw, UI_INK, D.line, 1.45f);
    float cy = y + 52 * s + lh + 14 * s;
    ui_rule(x + 30 * s, cy - 6 * s, tw);
    int chosen = -1;
    for (int i = 0; i < D.nch; ++i) {
        char num[8];
        rv_fmt(num, sizeof num, "%d.", i + 1);
        bool over = ui_hover(x + 20 * s, cy, w - 40 * s, ch_h[i]);
        if (over) {
            g_draw.rect(x + 20 * s, cy, w - 40 * s, ch_h[i], col(0.5f, 0.36f, 0.15f, 0.18f));
            g_ui.over_next = true;
        }
        g_draw.text(FONT_ROMAN, x + 40 * s, cy + 4 * s, 14 * s, over ? UI_GOLD : UI_DIM, num);
        g_draw.text_wrap(FONT_ROMAN, x + 40 * s + numw, cy + 4 * s, 14 * s, tw - 20 * s - numw, over ? UI_GOLD : UI_INK, D.ch[i].text, 1.35f);
        if (ui_clicked(x + 20 * s, cy, w - 40 * s, ch_h[i])) chosen = i;
        cy += ch_h[i];
    }
    if (!g_ui.focus)
        for (int k = 0; k < D.nch && k < 9; ++k)
            if (g_in.pressed['1' + k]) chosen = k;
    if (chosen >= 0) {
        g_ui.took_click = true;
        game_dialog_choose(chosen);
    }
}

/* ---------------------------------------------------------------- panels */

void popup_intro()
{
    float s = SC();
    float w = rv_min(g_app.w - 40 * s, 680 * s);
    float tw = w - 80 * s;
    char sub[160];
    rv_fmt(sub, sizeof sub, "%s, %s %d", S.island, S.month, S.year);
    text_cap(sub);
    const char *paras[6];
    int np = 0;
    TextCtx c;
    ctx_clear(&c, rv_hash2(S.ng.seed, 0x1a7u));
    if (S.open_thing >= 0) c.item = thing_name(S.open_thing);
    if (S.intro) paras[np++] = text_frame(S.intro, &c);
    /* the first of the island's past; the islanders tell the rest */
    if (S.backstory[0] && S.backstory[0][0]) paras[np++] = text_frame(S.backstory[0], &c);
    if (S.motive) paras[np++] = text_frame(S.motive, &c);
    /* and what meets you on the shore */
    if (S.opening && S.opening->has("intro")) {
        Rng r;
        r.seed(S.ng.seed, "opening.intro");
        paras[np++] = text_frame(S.opening->pick("intro", r), &c);
    }
    float th = 0;
    for (int i = 0; i < np; ++i) th += g_draw.wrap_height(FONT_ROMAN, 15 * s, tw, paras[i], 1.5f) + 12 * s;
    float ph = rv_min(g_app.h - 30 * s, 150 * s + th + 60 * s);
    float x = (g_app.w - w) * 0.5f, y = (g_app.h - ph) * 0.5f;
    ui_panel(x, y, w, ph, true);
    g_draw.text(FONT_GOTHIC, x + w * 0.5f, y + 24 * s, 30 * s, UI_PAPER_INK, S.title ? S.title : "Revenant", ALIGN_CENTER);
    g_draw.text(FONT_ITALIC, x + w * 0.5f, y + 74 * s, 15 * s, colscale(UI_PAPER_INK, 1.3f), sub, ALIGN_CENTER);
    float ty = y + 112 * s;
    for (int i = 0; i < np; ++i) {
        if (ty > y + ph - 70 * s) break;
        ty += g_draw.text_wrap(FONT_ROMAN, x + 40 * s, ty, 15 * s, tw, UI_PAPER_INK, paras[i], 1.5f) + 12 * s;
    }
    if (ui_button(UI_ID(0) + (4 << 24), x + w * 0.5f - 80 * s, y + ph - 52 * s, 160 * s, 32 * s, "Begin") || g_in.pressed[KEY_ENTER] ||
        g_in.pressed[KEY_SPACE]) {
        G.popup = POP_NONE;
        game_message("Point at things to learn what they are. Click to act; right-click for more.", UI_DIM);
    }
}

void popup_examine()
{
    float s = SC();
    int t = G.pop_thing;
    if (t < 0) { G.popup = POP_NONE; return; }
    const ItemDef &d = item_def(S.thing[t].def);
    float w = rv_min(g_app.w - 40 * s, 640 * s);
    float isz = 200 * s;
    float tw = w - isz - 64 * s;
    /* what is written of it: the opening's object says what it means, which
     * is the first quest; anything else, what it is */
    TextCtx c;
    ctx_clear(&c, rv_hash2(S.ng.seed, (u32)t));
    c.item = thing_name(t);
    const char *para[8];
    int np = 0;
    if (t == S.open_thing && S.opening && S.opening->has("text")) {
        for (int i = 0; i < S.opening->count("text") && np < 8; ++i) para[np++] = text_frame(S.opening->get("text", i), &c);
    } else {
        para[np++] = d.desc ? text_frame(d.desc, &c) : "";
        if (d.examine && d.examine[0] && d.examine != d.desc) para[np++] = text_frame(d.examine, &c);
    }
    float th = 0;
    for (int i = 0; i < np; ++i) th += g_draw.wrap_height(i ? FONT_ITALIC : FONT_ROMAN, 14 * s, tw, para[i], 1.45f) + 8 * s;
    float ph = rv_min(g_app.h - 30 * s, rv_max(300 * s, 62 * s + th + 60 * s));
    float x = (g_app.w - w) * 0.5f, y = (g_app.h - ph) * 0.45f;
    ui_panel(x, y, w, ph);
    g_draw.rect(x + 20 * s, y + 30 * s, isz, isz, col(0.05f, 0.04f, 0.035f, 0.9f));
    char nm[96];
    rv_strcpy(nm, thing_name(t), sizeof nm);
    text_cap(nm);
    float tx = x + 40 * s + isz;
    ui_heading(tx, y + 26 * s, 20 * s, nm);
    float ty = y + 62 * s;
    for (int i = 0; i < np && ty < y + ph - 60 * s; ++i)
        ty += g_draw.text_wrap(i ? FONT_ITALIC : FONT_ROMAN, tx, ty, 14 * s, tw, i ? UI_DIM : UI_INK, para[i], 1.45f) + 8 * s;
    float by = y + ph - 46 * s;
    if (ui_button(UI_ID(0) + (4 << 24), tx, by, 110 * s, 30 * s, "Hold it")) { G.held = t; G.popup = POP_NONE; }
    if (ui_button(UI_ID(1) + (4 << 24), tx + 120 * s, by, 110 * s, 30 * s, "Close") || g_in.pressed[KEY_ESC]) G.popup = POP_NONE;
    icons_begin();
    model_icon(d.model, x + 20 * s, y + 30 * s, isz, H.spin * 0.6f + 0.5f, g_app.w, g_app.h, 1);
    icons_end();
}

void popup_note()
{
    float s = SC();
    int ni = G.pop_note;
    if (ni < 0 || ni >= S.nnote) { G.popup = POP_NONE; return; }
    const Note &nt = S.note[ni];
    TextCtx c;
    note_ctx(ni, &c);
    char title[160];
    text_expand(title, sizeof title, nt.rec->get_def("title", ""), &c);
    static char body[2400];
    body[0] = 0;
    int nl = nt.rec->count("text");
    for (int i = 0; i < nl; ++i) {
        char p[700];
        text_expand(p, sizeof p, nt.rec->get("text", i), &c);
        if (i) rv_strcat(body, "\n\n", sizeof body);
        rv_strcat(body, p, sizeof body);
    }
    const char *fn = nt.rec->get_def("font", "roman");
    int font = rv_streq(fn, "script") ? FONT_SCRIPT : rv_streq(fn, "italic") ? FONT_ITALIC : rv_streq(fn, "gothic") ? FONT_GOTHIC : FONT_ROMAN;
    float sz = (font == FONT_SCRIPT ? 17 : font == FONT_GOTHIC ? 15 : 15) * s;
    float w = rv_min(g_app.w - 40 * s, 640 * s), tw = w - 80 * s;
    float th = g_draw.wrap_height(font, sz, tw, body, 1.55f);
    float ph = rv_min(g_app.h - 30 * s, th + 150 * s);
    float x = (g_app.w - w) * 0.5f, y = (g_app.h - ph) * 0.45f;
    ui_panel(x, y, w, ph, true);
    g_draw.text_fit(FONT_ITALIC, x + w * 0.5f, y + 26 * s, 18 * s, tw, UI_PAPER_INK, title, ALIGN_CENTER);
    static float scroll;
    float area = ph - 130 * s;
    float ty = ui_scroll_begin(UI_ID(3) + (4 << 24), x + 40 * s, y + 66 * s, tw + 10 * s, area, th, &scroll);
    (void)ty;
    /* a long note is shown from where it is scrolled to */
    g_draw.text_wrap(font, x + 40 * s, y + 66 * s - scroll, sz, tw, UI_PAPER_INK, body, 1.55f);
    ui_scroll_end();
    /* cover what runs past the page */
    if (th > area) {
        g_draw.rect(x, y + 4 * s, w, 60 * s, col(0, 0, 0, 0));
    }
    if (ui_button(UI_ID(1) + (4 << 24), x + w * 0.5f - 60 * s, y + ph - 50 * s, 120 * s, 30 * s, "Put it away") || g_in.pressed[KEY_ESC] || g_in.pressed[KEY_ENTER])
        G.popup = POP_NONE;
}

void popup_code()
{
    float s = SC();
    int h = G.pop_hs;
    if (h < 0) { G.popup = POP_NONE; return; }
    const Hotspot &e = W.hs[h];
    bool letters = e.sub && (rv_streq(e.sub, "organ") || rv_streq(e.sub, "piano"));
    int len = rv_strlen(e.code);
    float w = 400 * s, ph = letters ? 280 * s : 330 * s;
    float x = (g_app.w - w) * 0.5f, y = (g_app.h - ph) * 0.45f;
    ui_panel(x, y, w, ph);
    char nm[96];
    rv_strcpy(nm, e.name ? e.name : "A lock", sizeof nm);
    text_cap(nm);
    ui_heading(x + w * 0.5f, y + 18 * s, 19 * s, nm, ALIGN_CENTER);
    /* the dials */
    float dw = 30 * s, dx = x + (w - len * (dw + 6 * s)) * 0.5f, dy = y + 58 * s;
    for (int i = 0; i < len; ++i) {
        float bx = dx + i * (dw + 6 * s);
        g_draw.rect_grad(bx, dy, dw, 40 * s, col(0.32f, 0.25f, 0.13f, 1), col(0.14f, 0.1f, 0.05f, 1));
        g_draw.frame(bx, dy, dw, 40 * s, 1, UI_EDGE);
        char c[2] = {i < G.code_len ? G.code_buf[i] : '-', 0};
        g_draw.text(FONT_BOLD, bx + dw * 0.5f, dy + 11 * s, 18 * s, UI_GOLD, c, ALIGN_CENTER);
    }
    /* the keys */
    const char *keys = letters ? "ABCDEFG" : "1234567890";
    int nk = rv_strlen(keys);
    int per = letters ? 7 : 5;
    float kw = 50 * s, kh = 36 * s, kx0 = x + (w - per * (kw + 6 * s) + 6 * s) * 0.5f, ky = y + 118 * s;
    for (int i = 0; i < nk; ++i) {
        char k[2] = {keys[i], 0};
        float kx = kx0 + (i % per) * (kw + 6 * s), kyy = ky + (i / per) * (kh + 6 * s);
        if (ui_button(UI_ID(i) + (5 << 24), kx, kyy, kw, kh, k)) game_code_key(keys[i]);
    }
    for (int i = 0; i < g_in.nchars; ++i) {
        int c = rv_toupper(g_in.chars[i]);
        for (int k = 0; k < nk; ++k)
            if (keys[k] == c) game_code_key(c);
    }
    if (g_in.pressed[KEY_BACKSPACE]) game_code_key(8);
    float by = y + ph - 50 * s;
    if (ui_button(UI_ID(20) + (5 << 24), x + 24 * s, by, 110 * s, 30 * s, "Clear")) { G.code_len = 0; G.code_buf[0] = 0; }
    if (ui_button(UI_ID(21) + (5 << 24), x + w - 134 * s, by, 110 * s, 30 * s, "Step back") || g_in.pressed[KEY_ESC]) game_close_popup();
}

void popup_ending()
{
    float s = SC();
    float w = rv_min(g_app.w - 40 * s, 700 * s), tw = w - 90 * s;
    float th = g_draw.wrap_height(FONT_ROMAN, 15 * s, tw, G.ending_text, 1.55f);
    float ph = rv_min(g_app.h - 20 * s, th + 220 * s);
    float x = (g_app.w - w) * 0.5f, y = (g_app.h - ph) * 0.5f;
    g_draw.rect(0, 0, (float)g_app.w, (float)g_app.h, col(0, 0, 0, 0.55f));
    ui_panel(x, y, w, ph, true);
    g_draw.text(FONT_GOTHIC, x + w * 0.5f, y + 26 * s, 32 * s, UI_PAPER_INK, G.ending_title, ALIGN_CENTER);
    g_draw.text_wrap(FONT_ROMAN, x + 45 * s, y + 90 * s, 15 * s, tw, UI_PAPER_INK, G.ending_text, 1.55f);
    char sc[64];
    rv_fmt(sc, sizeof sc, "%d", G.score);
    float sy = y + ph - 110 * s;
    g_draw.rect(x + w * 0.3f, sy, w * 0.4f, 1, colscale(UI_PAPER_INK, 1.5f));
    g_draw.text(FONT_BOLD, x + w * 0.5f, sy + 12 * s, 22 * s, UI_PAPER_INK, sc, ALIGN_CENTER);
    int m = (int)(G.played / 60.0f);
    char pt[64];
    rv_fmt(pt, sizeof pt, "%d:%02d upon the island", m / 60, m % 60);
    g_draw.text(FONT_ITALIC, x + w * 0.5f, sy + 42 * s, 12 * s, colscale(UI_PAPER_INK, 1.4f), pt, ALIGN_CENTER);
    float by = y + ph - 46 * s;
    if (ui_button(UI_ID(0) + (6 << 24), x + w * 0.5f - 230 * s, by, 220 * s, 30 * s, "Another Island")) {
        game_free();
        g_app.state = AS_TITLE;
        g_app.seed_txt[0] = 0;
        app_open_menu(MP_NEW);
    }
    if (ui_button(UI_ID(1) + (6 << 24), x + w * 0.5f + 10 * s, by, 220 * s, 30 * s, "The Menu")) {
        game_free();
        g_app.state = AS_TITLE;
        app_open_menu(MP_MAIN);
        music_play(music_for("title", plat_entropy(), true));
    }
}

/* ----------------------------------------------------------------- map */

void build_map()
{
    const Terrain &T = W.T;
    float R = T.radius * 1.15f;
    for (int j = 0; j < 64; ++j)
        for (int i = 0; i < 64; ++i) {
            float x = -R + (i + 0.5f) / 64.0f * 2 * R, z = -R + (j + 0.5f) / 64.0f * 2 * R;
            float hh = T.height(x, z);
            int b = T.biome(x, z);
            float r, g, bb;
            if (hh < -0.4f) { r = 0.42f; g = 0.40f; bb = 0.36f; }
            else if (b == BIO_SAND || b == BIO_SHINGLE) { r = 0.80f; g = 0.72f; bb = 0.55f; }
            else if (b == BIO_PATH) { r = 0.55f; g = 0.42f; bb = 0.30f; }
            else if (b == BIO_MARSH) { r = 0.45f; g = 0.50f; bb = 0.38f; }
            else {
                float k = rv_clampf(hh / rv_max(10.0f, T.hmax), 0, 1);
                r = 0.62f - k * 0.18f; g = 0.60f - k * 0.10f; bb = 0.42f - k * 0.08f;
            }
            u8 *c = H.map_rgb[j * 64 + i];
            c[0] = (u8)(r * 255); c[1] = (u8)(g * 255); c[2] = (u8)(bb * 255);
        }
    H.map_seed = S.ng.seed;
    H.map_ok = true;
}

void draw_map()
{
    if (!H.map) return;
    if (!H.map_ok || H.map_seed != S.ng.seed) build_map();
    float s = SC();
    float side = rv_min(g_app.w - 60 * s, g_app.h - 170 * s);
    float x = (g_app.w - side) * 0.5f, y = (g_app.h - side) * 0.5f + 6 * s;
    ui_panel(x - 16 * s, y - 50 * s, side + 32 * s, side + 70 * s, true);
    g_draw.text(FONT_GOTHIC, x + side * 0.5f, y - 38 * s, 22 * s, UI_PAPER_INK, S.island, ALIGN_CENTER);
    float c = side / 64.0f;
    for (int j = 0; j < 64; ++j)
        for (int i = 0; i < 64; ++i) {
            const u8 *p = H.map_rgb[j * 64 + i];
            if (p[0] == 107 && p[1] == 102 && p[2] == 91) continue;
            g_draw.rect(x + i * c, y + j * c, c + 0.6f, c + 0.6f, col(p[0] / 255.0f, p[1] / 255.0f, p[2] / 255.0f, 0.9f));
        }
    float R = W.T.radius * 1.15f;
    for (int i = 0; i < W.nplace; ++i) {
        const Place &pl = W.place[i];
        if (!pl.placed) continue;
        float px = x + (pl.pos.x + R) / (2 * R) * side, py = y + (pl.pos.z + R) / (2 * R) * side;
        bool seen = G.visited[i] != 0;
        g_draw.circle(px, py, (seen ? 3.5f : 2.0f) * s, seen ? col(0.35f, 0.12f, 0.08f, 1) : col(0.2f, 0.15f, 0.1f, 0.6f), 10);
        if (seen && pl.name[0]) g_draw.text(FONT_ITALIC, px + 6 * s, py - 5 * s, 10 * s, UI_PAPER_INK, pl.name);
    }
    if (G.area == AREA_ISLAND) {
        float px = x + (G.pos.x + R) / (2 * R) * side, py = y + (G.pos.z + R) / (2 * R) * side;
        float a = G.yaw;
        float fx = rv_sin(a), fz = rv_cos(a);
        float k = 8 * s;
        g_draw.tri(px + fx * k, py + fz * k, px - fx * k * 0.6f - fz * k * 0.5f, py - fz * k * 0.6f + fx * k * 0.5f,
                   px - fx * k * 0.6f + fz * k * 0.5f, py - fz * k * 0.6f - fx * k * 0.5f, col(0.75f, 0.05f, 0.05f, 1));
    }
    g_draw.text(FONT_ITALIC, x + side * 0.5f, y + side + 4 * s, 11 * s, colscale(UI_PAPER_INK, 1.4f), "M closes the map", ALIGN_CENTER);
}

/* ---------------------------------------------------------- the world */

void world_input(float dt)
{
    float s = SC();
    (void)s;
    bool modal = G.popup != POP_NONE || G.over;
    bool over_ui = g_ui.over || g_ui.took_click;
    H.hover_ok = false;
    if (modal) return;
    /* the view */
    float sens = g_set.mouse_sens;
    if (g_in.btn[MB_RIGHT] && g_in.dragged[MB_RIGHT]) {
        G.cam_yaw -= g_in.dmx * 0.006f * sens;
        G.cam_pitch += g_in.dmy * 0.004f * sens * (g_set.invert_y ? -1.0f : 1.0f);
    }
    G.cam_pitch = rv_clampf(G.cam_pitch, -0.15f, 1.25f);
    if (!over_ui && g_in.wheel != 0) G.cam_dist = rv_clampf(G.cam_dist * (1.0f - g_in.wheel * 0.0011f), 2.2f, 16.0f);
    if (over_ui) return;
    H.hover = game_pick(g_in.mx, g_in.my, g_app.w, g_app.h);
    H.hover_ok = true;
    const Pick &p = H.hover;
    bool target = p.hs >= 0 || p.npc >= 0;
    /* left */
    if (g_in.bpress[MB_LEFT]) { H.hold_t = 0; H.hold_walk = !target && G.held < 0; }
    if (g_in.btn[MB_LEFT] && H.hold_walk && g_set.edge_hold) {
        H.hold_t += dt;
        H.repath_t -= dt;
        if (H.hold_t > 0.35f && H.repath_t <= 0 && p.has_ground && !G.dlg.open) {
            game_walk_to(p.ground);
            H.repath_t = 0.25f;
        }
    }
    if (g_in.brelease[MB_LEFT] && !g_in.dragged[MB_LEFT] && H.hold_t <= 0.35f) {
        if (G.dlg.open) G.dlg.open = false;
        if (G.held >= 0) {
            if (target) game_act(V_USE, p.hs, p.npc, G.held);
            G.held = -1;
        } else if (target) {
            int v[10];
            int n = game_verbs(p.hs, p.npc, v, 10);
            if (n) game_act(v[0], p.hs, p.npc, -1);
        } else if (p.has_ground && g_set.click_move) {
            game_walk_to(p.ground);
        }
    }
    /* right: the verbs */
    if (g_in.brelease[MB_RIGHT] && !g_in.dragged[MB_RIGHT]) {
        if (G.held >= 0) G.held = -1;
        else if (target) {
            H.ctx = CTX_WORLD;
            H.c_hs = p.hs;
            H.c_npc = p.npc;
            H.c_thing = -1;
            H.nverbs = game_verbs(p.hs, p.npc, H.verbs, 10);
            H.cx = g_in.mx + 8;
            H.cy = g_in.my - 8;
        }
    }
}

void draw_hover()
{
    if (!H.hover_ok || g_ui.over || H.ctx != CTX_NONE) return;
    const Pick &p = H.hover;
    if (p.hs < 0 && p.npc < 0) return;
    float s = SC();
    char nm[120], b[240];
    if (p.npc >= 0) game_npc_label(p.npc, nm, sizeof nm);
    else game_hs_label(p.hs, nm, sizeof nm);
    if (G.held >= 0) rv_fmt(b, sizeof b, "Use %s on %s", thing_name(G.held), nm);
    else {
        int v[10];
        int n = game_verbs(p.hs, p.npc, v, 10);
        rv_fmt(b, sizeof b, "%s", nm);
        if (n) {
            char vb[160];
            rv_fmt(vb, sizeof vb, "%s", verb_label(v[0]));
            shadow_text(FONT_ITALIC, g_in.mx + 18 * s, g_in.my + 26 * s, 11 * s, UI_DIM, vb);
        }
    }
    shadow_text(FONT_ROMAN, g_in.mx + 18 * s, g_in.my + 6 * s, 15 * s, UI_INK, b);
    /* the mood of someone pointed at */
    if (p.npc >= 0 && p.npc < MAX_NPCS && (G.npc[p.npc].flags & NF_MET)) {
        static const char *const MOOD[] = {"hostile", "wary", "friendly", "fond of you"};
        int a = npc_attitude(p.npc);
        Col mc = a == ATT_HOSTILE ? UI_RED : a == ATT_NEUTRAL ? UI_DIM : a == ATT_FRIENDLY ? UI_GREEN : UI_GOLD;
        shadow_text(FONT_ITALIC, g_in.mx + 18 * s, g_in.my + 40 * s, 11 * s, mc, MOOD[a]);
    }
}

void draw_toolbar(float bottom)
{
    float s = SC();
    float near = (g_in.mx > g_app.w - 260 * s && g_in.my > g_app.h - 120 * s) ? 1.0f : 0.0f;
    if (g_set.autohide && H.idle > 5.0f && near < 0.5f) return;
    float bw = 64 * s, bh = 24 * s, x = g_app.w - 3 * (bw + 6 * s) - 10 * s, y = g_app.h - bh - 10 * s;
    (void)bottom;
    if (ui_button(UI_ID(0) + (7 << 24), x, y, bw, bh, "Menu", BTN_SMALL)) app_open_menu(MP_MAIN);
    ui_tooltip(UI_ID(0) + (7 << 24), "Escape");
    if (ui_button(UI_ID(1) + (7 << 24), x + bw + 6 * s, y, bw, bh, "Map", BTN_SMALL)) H.map = !H.map;
    ui_tooltip(UI_ID(1) + (7 << 24), "M");
    if (ui_button(UI_ID(2) + (7 << 24), x + 2 * (bw + 6 * s), y, bw, bh, "Tasks", BTN_SMALL)) g_set.tracker = !g_set.tracker;
    ui_tooltip(UI_ID(2) + (7 << 24), "T: show or hide what must be done");
}

void draw_effects()
{
    /* hurt: red at the edges */
    float hurt = 1.0f - G.hp / rv_max(1.0f, G.hp_max);
    if (hurt > 0.15f) {
        float a = rv_clampf(hurt * 0.55f, 0, 0.5f);
        float e = g_app.h * 0.18f;
        g_draw.rect_grad(0, 0, (float)g_app.w, e, col(0.4f, 0, 0, a), col(0.4f, 0, 0, 0));
        g_draw.rect_grad(0, g_app.h - e, (float)g_app.w, e, col(0.4f, 0, 0, 0), col(0.4f, 0, 0, a));
    }
    if (G.pending_ending) {
        float a = rv_clampf(1.0f - G.death_t / 3.5f, 0, 1);
        g_draw.rect(0, 0, (float)g_app.w, (float)g_app.h, col(0, 0, 0, a * 0.85f));
    }
    if (G.sneak) shadow_text(FONT_ITALIC, 20 * SC(), 16 * SC(), 13 * SC(), UI_DIM, "creeping");
}

}  // namespace

/* ------------------------------------------------------------- shared */

bool hud_project(V3 p, float *sx, float *sy)
{
    M4 view, proj;
    game_camera(&view, &proj, g_app.w, g_app.h);
    M4 vp = proj * view;
    float x = vp.m[0] * p.x + vp.m[4] * p.y + vp.m[8] * p.z + vp.m[12];
    float y = vp.m[1] * p.x + vp.m[5] * p.y + vp.m[9] * p.z + vp.m[13];
    float w = vp.m[3] * p.x + vp.m[7] * p.y + vp.m[11] * p.z + vp.m[15];
    if (w < 0.1f) return false;
    *sx = (x / w * 0.5f + 0.5f) * g_app.w;
    *sy = (0.5f - y / w * 0.5f) * g_app.h;
    return true;
}

void hud_icon(const char *model, float x, float y, float size, float yaw, float alpha)
{
    icons_begin();
    model_icon(model, x, y, size, yaw, g_app.w, g_app.h, alpha);
    icons_end();
}

void hud_reset()
{
    rv_memset(&H, 0, sizeof H);
    H.ctx = CTX_NONE;
    H.c_hs = H.c_npc = H.c_thing = -1;
}

void hud_frame(float dt)
{
    float s = SC();
    if (g_in.dmx != 0 || g_in.dmy != 0) H.idle = 0;
    else H.idle += dt;
    H.spin += dt * 1.6f;
    /* keys */
    if (!g_ui.focus) {
        if (g_in.pressed[KEY_ESC]) {
            if (H.ctx != CTX_NONE) H.ctx = CTX_NONE;
            else if (H.map) H.map = false;
            else if (G.held >= 0) G.held = -1;
            else if (G.dlg.open) G.dlg.open = false;
            else if (G.popup == POP_EXAMINE || G.popup == POP_NOTE || G.popup == POP_CODE) { /* the panel's own button */ }
            else if (G.popup == POP_NONE) app_open_menu(MP_MAIN);
            g_ui.key_used = true;
        }
        if (G.popup == POP_NONE && !G.dlg.open) {
            if (g_in.pressed['T']) g_set.tracker = !g_set.tracker;
            if (g_in.pressed['M']) H.map = !H.map;
            if (g_in.pressed['F']) {
                /* the nearest thing in reach */
                int best = -1;
                float bd = 2.6f;
                for (int i = 0; i < W.nhs; ++i) {
                    const Hotspot &e = W.hs[i];
                    if (e.area != G.area || e.kind == HS_WATER || e.kind == HS_FEATURE) continue;
                    if (e.kind == HS_ITEM && (e.flags & HF_TAKEN)) continue;
                    float d = dist2d(e.pos, G.pos) - e.r;
                    /* until the first quest is found, what gives it comes first */
                    if (!G.opened && S.open_thing >= 0 && S.thing[S.open_thing].at == i) d -= 1.5f;
                    if (d < bd && rv_fabs(e.pos.y - G.pos.y) < 2.5f) { bd = d; best = i; }
                }
                /* people are spoken to from a little further off */
                int bn = -1;
                for (int n = 0; n < S.nnpc; ++n) {
                    if (!npc_visible(n) || (G.npc[n].flags & NF_DEAD)) continue;
                    float d = dist2d(G.npc[n].pos, G.pos) - 1.2f - (!G.opened && n == S.open_npc ? 1.5f : 0.0f);
                    if (d < bd) { bd = d; bn = n; best = -1; }
                }
                int v[10];
                if (bn >= 0) {
                    if (game_verbs(-1, bn, v, 10)) game_act(v[0], -1, bn, -1);
                } else if (best >= 0) {
                    if (game_verbs(best, -1, v, 10)) game_act(v[0], best, -1, -1);
                }
            }
        }
    }
    world_input(dt);
    draw_barks();
    float inv_top;
    draw_effects();
    draw_inventory(&inv_top);
    draw_messages(inv_top);
    draw_tracker();
    draw_clock();
    draw_toolbar(inv_top);
    draw_map();
    draw_dialog();
    switch (G.popup) {
    case POP_INTRO: popup_intro(); break;
    case POP_EXAMINE: popup_examine(); break;
    case POP_NOTE: popup_note(); break;
    case POP_CODE: popup_code(); break;
    case POP_ENDING: popup_ending(); break;
    default: break;
    }
    draw_context();
    draw_hover();
    if (G.held >= 0 && G.popup == POP_NONE) {
        hud_icon(thing_model(G.held), g_in.mx + 6 * s, g_in.my + 6 * s, 40 * s, H.spin, 0.85f);
    }
}
