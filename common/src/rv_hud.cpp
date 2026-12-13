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
#include "rv_karma.h"
#include "rv_love.h"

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
    /* the character (C), inventory (I) and journal (J) windows */
    bool win_char, win_inv, win_journal;
    int ctab;              /* the character window: what is worn, or the player's nature */
    int jtab;              /* Quests, Places, Lore, People */
    int jsel[4];           /* the entry chosen on each tab, by its id */
    float jlist_scroll[4], jlist_h;
    float jtext_scroll, jtext_h;
    int jtext_for;         /* the entry the text is scrolled for */
    int inv2_first;
    float inv2_wheel;
    /* the Examine window for fixed things: stepped back from a painting */
    int scene_hs;
    bool scene_back;
    /* the map's colours, made once per island */
    u32 map_seed;
    u8 map_rgb[64 * 64][3];
    bool map_ok;
    /* a thing being dragged: from the bar or the bag, to the bar, the bag,
     * the character's places, or something in the world */
    int drag_cand, drag_from, drag_slot;   /* pressed on, not yet moved */
    int drag_thing;                        /* moving with the pointer, or -1 */
    /* the bar's places as drawn this frame, for dropping on */
    float bar_x0, bar_y, bar_step, bar_sl;
    int bar_first, bar_shown;
    bool bar_drawn;
    /* the character window's places as drawn this frame */
    float cslot_x[6], cslot_y[6], cslot_sl;
    bool cslots_drawn;
    float trk_h;           /* the tracker's height last frame */
} H;

float SC() { return g_ui.s; }

Col fade(Col c, float a) { c.a *= a; return c; }

/* ------------------------------------------------------------ the windows */

/* The character, inventory, journal and map windows can be moved by their
 * title bars and lie over one another; a click brings one to the front,
 * and only the front one under the pointer answers it. The tracker moves
 * too. Where they were put is kept (in "ui") between games and visits,
 * and Settings can put them back. Places are kept in interface units (a
 * pixel at 720 lines), so they follow the window's size. */

enum { WIN_CHAR, WIN_INV, WIN_JOURNAL, WIN_MAP, WIN_NWIN, WIN_TRACKER = WIN_NWIN, WIN_COUNT };
enum { DRAG_BAR, DRAG_BAG };
const u32 UI_MAGIC = 0x52565532u;      /* RVU2 */
const float TITLE_H = 36;              /* the strip a window is dragged by */

struct Layout {
    bool set[WIN_COUNT];
    float x[WIN_COUNT], y[WIN_COUNT];
    int filter, sort;                  /* the inventory window's */
};
Layout L;
bool L_loaded;

struct Box { float x, y, w, h; bool on; };
Box wb[WIN_COUNT];
int zord[WIN_NWIN] = {WIN_CHAR, WIN_INV, WIN_JOURNAL, WIN_MAP};   /* back to front */
int mouse_win = -1;                    /* the front window under the pointer; -2 for something drawn over them all */
int drag_win = -1;
float drag_dx, drag_dy;
/* panels drawn over the windows (the dialogue, the verb menu, the buttons):
 * collected each frame, and used the next to keep clicks from the windows
 * beneath */
Box ov[8], ov_prev[8];
int nov, nov_prev;
int inv_hover = -1;                    /* the thing under the pointer in the bag window this frame */

void overlay(float x, float y, float w, float h)
{
    if (nov < 8) { Box b = {x, y, w, h, true}; ov[nov++] = b; }
}

/* a window's ground, solid, so the windows behind it do not show through */
void win_panel(float x, float y, float w, float h, bool paper = false)
{
    Col c = paper ? UI_PAPER : UI_PANEL;
    c.a = 1;
    g_draw.rect(x, y, w, h, c);
    ui_panel(x, y, w, h, paper);
}

bool in_box(const Box &b, float x, float y) { return b.on && x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h; }

void layout_save()
{
    u8 buf[128];
    int n = 0;
    u32 m = UI_MAGIC;
    rv_memcpy(buf + n, &m, 4); n += 4;
    for (int k = 0; k < WIN_COUNT; ++k) {
        buf[n++] = L.set[k] ? 1 : 0;
        rv_memcpy(buf + n, &L.x[k], 4); n += 4;
        rv_memcpy(buf + n, &L.y[k], 4); n += 4;
    }
    buf[n++] = (u8)L.filter;
    buf[n++] = (u8)L.sort;
    plat_store_write("ui", buf, (u32)n);
}

void layout_load()
{
    L_loaded = true;
    rv_memset(&L, 0, sizeof L);
    u8 buf[128];
    int n = plat_store_read("ui", buf, sizeof buf);
    if (n != 4 + WIN_COUNT * 9 + 2) return;
    u32 m;
    rv_memcpy(&m, buf, 4);
    if (m != UI_MAGIC) return;
    int i = 4;
    for (int k = 0; k < WIN_COUNT; ++k) {
        L.set[k] = buf[i++] != 0;
        rv_memcpy(&L.x[k], buf + i, 4); i += 4;
        rv_memcpy(&L.y[k], buf + i, 4); i += 4;
        if (!(L.x[k] > -10000.0f && L.x[k] < 10000.0f) || !(L.y[k] > -10000.0f && L.y[k] < 10000.0f)) L.set[k] = false;
    }
    L.filter = buf[i++];
    L.sort = buf[i++];
}

bool win_is_open(int k)
{
    switch (k) {
    case WIN_CHAR: return H.win_char;
    case WIN_INV: return H.win_inv;
    case WIN_JOURNAL: return H.win_journal;
    case WIN_MAP: return H.map;
    default: return g_set.tracker;
    }
}

void win_front(int k)
{
    int at = -1;
    for (int i = 0; i < WIN_NWIN; ++i)
        if (zord[i] == k) at = i;
    if (at < 0) return;
    for (int i = at; i < WIN_NWIN - 1; ++i) zord[i] = zord[i + 1];
    zord[WIN_NWIN - 1] = k;
}

void win_show(int k, bool on)
{
    if (win_is_open(k) == on) return;
    switch (k) {
    case WIN_CHAR: H.win_char = on; break;
    case WIN_INV: H.win_inv = on; break;
    case WIN_JOURNAL: H.win_journal = on; break;
    case WIN_MAP: H.map = on; break;
    default: g_set.tracker = on; break;
    }
    if (on) win_front(k);
    ui_sound(on ? UIS_OPEN : UIS_CLOSE);
}

void win_toggle(int k) { win_show(k, !win_is_open(k)); }

/* a window's place: where it was put, or where it goes first; always all
 * on the screen */
void win_place(int k, float w, float h, float dx, float dy)
{
    float s = SC();
    float x = L.set[k] ? L.x[k] * s : dx, y = L.set[k] ? L.y[k] * s : dy;
    x = rv_clampf(x, 0, rv_max(0.0f, g_app.w - w));
    y = rv_clampf(y, 0, rv_max(0.0f, g_app.h - h));
    Box b = {x, y, w, h, win_is_open(k)};
    wb[k] = b;
}

/* only the front window under the pointer hears it; while one is dragged,
 * none does */
void win_mute(int k) { g_ui.mute = drag_win >= 0 || mouse_win != k; }

/* a press on a thing carried: it may become a drag */
void drag_press(int t, int from, int slot)
{
    if (g_in.bpress[MB_LEFT] && H.drag_thing < 0) { H.drag_cand = t; H.drag_from = from; H.drag_slot = slot; }
}

/* a window's title strip: dragged by, faintly lit under the pointer */
void win_title_hint(int k)
{
    float s = SC();
    const Box &b = wb[k];
    bool over = (mouse_win == k && g_in.my < b.y + TITLE_H * s && g_in.mx < b.x + b.w - 40 * s) || drag_win == k;
    if (over) g_draw.rect(b.x + 6 * s, b.y + 6 * s, b.w - 12 * s, TITLE_H * s - 6 * s, col(1, 0.9f, 0.6f, drag_win == k ? 0.07f : 0.04f));
}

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
    bool day = hr >= g_sky.sunrise() && hr < g_sky.sunset() + 0.5f;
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

const float TRK_HEAD = 22;     /* the tracker's title strip */

void draw_tracker()
{
    if (!g_set.tracker) return;
    float s = SC();
    static char lines[24][200];
    int ind[24], steps[24];
    int n = game_tracker(lines, ind, steps, 24);
    if (n == 0) { H.trk_h = 0; return; }
    const Box &bx = wb[WIN_TRACKER];
    float w = 300 * s;
    float x = bx.x + 8 * s, y = bx.y + TRK_HEAD * s + 6 * s;
    /* no taller than the room below it */
    float maxh = g_app.h - y - 90 * s;
    if (maxh < 120 * s) maxh = 120 * s;
    /* measure */
    float hgt = 10 * s;
    for (int i = 0; i < n; ++i) {
        float sz = ind[i] ? 13 * s : 15 * s;
        hgt += g_draw.wrap_height(ind[i] ? FONT_ROMAN : FONT_BOLD, sz, ind[i] ? w - 40 * s : w - 20 * s, lines[i], 1.45f) + (ind[i] ? 5 : 8) * s;
    }
    if (hgt > maxh) hgt = maxh;
    H.trk_h = hgt + TRK_HEAD * s + 6 * s;
    float bxw = w + 8 * s;
    bool head_over = ui_hover(bx.x, bx.y, bxw, TRK_HEAD * s) || drag_win == WIN_TRACKER;
    g_draw.rect_grad(bx.x, bx.y, bxw, TRK_HEAD * s, col(0.02f, 0.02f, 0.02f, head_over ? 0.6f : 0.48f), col(0.02f, 0.02f, 0.02f, head_over ? 0.55f : 0.42f));
    g_draw.rect(bx.x, bx.y + TRK_HEAD * s - 1 * s, bxw, rv_max(1.0f, s), col(UI_EDGE.r, UI_EDGE.g, UI_EDGE.b, 0.5f));
    g_draw.text(FONT_GOTHIC, bx.x + 8 * s, bx.y + 4 * s, 14 * s, fade(UI_GOLD, 0.9f), "Tasks");
    /* the grip: drag here */
    for (int k = 0; k < 3; ++k)
        g_draw.rect(bx.x + bxw * 0.5f - 9 * s, bx.y + 7 * s + k * 3.5f * s, 18 * s, 1.2f * s, fade(UI_DIM, head_over ? 0.9f : 0.5f));
    if (ui_button(UI_ID(50) + (1 << 24), bx.x + bxw - 22 * s, bx.y + 3 * s, 16 * s, 16 * s, "x", BTN_SMALL)) win_show(WIN_TRACKER, false);
    ui_tooltip(UI_ID(50) + (1 << 24), "Hide the tasks (T shows them again)");
    g_draw.rect_grad(bx.x, y - 6 * s, bxw, hgt, col(0.02f, 0.02f, 0.02f, 0.42f), col(0.02f, 0.02f, 0.02f, 0.18f));
    ui_block(bx.x, bx.y, bxw, hgt + TRK_HEAD * s + 6 * s);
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
const float TB_GAP = 6;
const int TB_N = 6;
const float TB_W[TB_N] = {92, 92, 76, 60, 60, 60};
float toolbar_w()
{
    float w = 0;
    for (int i = 0; i < TB_N; ++i) w += TB_W[i] + TB_GAP;
    return (w + 10) * SC();
}
const float CHARWIN_W = 330, INVWIN_COLS = 6;
float invwin_w() { return (INVWIN_COLS * (SLOT + 6) - 6 + 36) * SC(); }


void open_item_menu(int t, float x, float y)
{
    H.ctx = CTX_ITEM;
    H.c_thing = t;
    H.c_hs = H.c_npc = -1;
    H.cx = x;
    H.cy = y;
}

/* the small marks on a thing's frame: a diamond for a quest thing, a dot
 * for one in hand, worn, or lit */
void thing_marks(int t, float x, float y, float sl)
{
    float s = SC();
    if (S.thing[t].quest && S.thing[t].step >= 0)
        g_draw.quad(x + sl - 7 * s, y + 3 * s, x + sl - 3 * s, y + 7 * s, x + sl - 7 * s, y + 11 * s, x + sl - 11 * s, y + 7 * s, col(0.8f, 0.65f, 0.3f, 0.8f));
    bool used = t == G.wield || t == G.charm || (t == game_lamp() && !G.lamp_shut);
    if (used) {
        g_draw.circle(x + 7 * s, y + sl - 7 * s, 3.2f * s, col(0.95f, 0.85f, 0.55f, 0.9f));
        g_draw.circle(x + 7 * s, y + sl - 7 * s, 1.6f * s, col(0.35f, 0.25f, 0.1f, 0.9f));
    }
}

/* the bar along the bottom: the things kept to hand, in the places the
 * player chose (the first things found go on it by themselves; drag them
 * on and off from the inventory window, or about along it) */
void draw_inventory(float *top)
{
    float s = SC();
    float sl = SLOT * s, gap = 6 * s;
    int fit = (int)((g_app.w - 300 * s - gap) / (sl + gap));
    fit = rv_clamp(fit, 4, (int)BAR_N);
    if (H.inv_first > BAR_N - fit) H.inv_first = BAR_N - fit;
    if (H.inv_first < 0) H.inv_first = 0;
    int cells = fit;
    float arrows = fit < BAR_N ? 40 * s : 16 * s;
    float bw = cells * (sl + gap) + gap + arrows, bh = sl + 2 * gap;
    /* centred, unless that would run under the buttons at the right */
    float bx = rv_max(8 * s, rv_min((g_app.w - bw) * 0.5f, g_app.w - toolbar_w() - 4 * s - bw)), by = g_app.h - bh - 8 * s;
    *top = by;
    ui_panel(bx, by, bw, bh);
    float x0 = bx + arrows * 0.5f + gap;
    H.bar_x0 = x0; H.bar_y = by + gap; H.bar_step = sl + gap; H.bar_sl = sl;
    H.bar_first = H.inv_first; H.bar_shown = cells; H.bar_drawn = true;
    bool dropping = H.drag_thing >= 0 && mouse_win == -1;
    /* the frames first */
    int hot = -1, hot_slot = -1;
    for (int i = 0; i < cells; ++i) {
        float x = x0 + i * (sl + gap), y = by + gap;
        int k = H.inv_first + i;
        int t = G.bar[k];
        bool has = t >= 0;
        bool over = ui_hover(x, y, sl, sl);
        if (over) hot_slot = k;
        if (over && has) hot = k;
        bool lifted = has && t == H.drag_thing;
        Col bg = has && t == G.held ? col(0.45f, 0.32f, 0.12f, 0.9f) : over && (has || dropping) && !lifted ? col(0.25f, 0.2f, 0.14f, 0.9f) : col(0.06f, 0.05f, 0.04f, 0.85f);
        g_draw.rect(x, y, sl, sl, bg);
        g_draw.frame(x, y, sl, sl, 1, over && (has || dropping) ? UI_GOLD : UI_EDGE);
    }
    /* scroll, when the screen is too narrow for all of it: the buttons, or
     * the wheel over the bar (a notch a step) */
    if (fit < BAR_N && ui_hover(bx, by, bw, bh) && g_in.wheel != 0) {
        H.inv_wheel += g_in.wheel;
        while (H.inv_wheel >= 60) { H.inv_wheel -= 60; if (H.inv_first + fit < BAR_N) ++H.inv_first; }
        while (H.inv_wheel <= -60) { H.inv_wheel += 60; if (H.inv_first > 0) --H.inv_first; }
    } else if (g_in.wheel == 0) {
        H.inv_wheel *= 0.8f;
    }
    if (fit < BAR_N) {
        if (H.inv_first > 0 && ui_button(UI_ID(0) + (1 << 24), bx + 4 * s, by + bh * 0.5f - 10 * s, 14 * s, 20 * s, "<", BTN_SMALL)) --H.inv_first;
        if (H.inv_first + fit < BAR_N && ui_button(UI_ID(1) + (1 << 24), bx + bw - 18 * s, by + bh * 0.5f - 10 * s, 14 * s, 20 * s, ">", BTN_SMALL)) ++H.inv_first;
    }
    /* the things */
    icons_begin();
    for (int i = 0; i < cells; ++i) {
        int t = G.bar[H.inv_first + i];
        if (t < 0) continue;
        float x = x0 + i * (sl + gap), y = by + gap;
        float yaw = 0.6f + (H.inv_first + i == hot ? H.spin : 0);
        model_icon(thing_model(t), x + 2 * s, y + 2 * s, sl - 4 * s, yaw, g_app.w, g_app.h, t == H.drag_thing ? 0.3f : t == G.held ? 0.55f : 1.0f);
    }
    icons_end();
    /* quest things wear a small mark, and things in use another */
    for (int i = 0; i < cells; ++i) {
        int t = G.bar[H.inv_first + i];
        if (t >= 0) thing_marks(t, x0 + i * (sl + gap), by + gap, sl);
    }
    /* more carried than shown on the bar: the window has the rest */
    int off = 0;
    for (int i = 0; i < G.ninv; ++i)
        if (game_bar_slot(G.inv[i]) < 0) ++off;
    if (off > 0) {
        char cnt[48];
        rv_fmt(cnt, sizeof cnt, off == 1 ? "and 1 more in your bag (I)" : "and %d more in your bag (I)", off);
        shadow_text(FONT_ITALIC, bx + bw * 0.5f, by - 13 * s, 9 * s, UI_DIM, cnt, ALIGN_CENTER);
    }
    if (hot_slot >= 0 && hot < 0 && dropping) {
        g_ui.hot_next = UI_ID(6) + (1 << 24) + hot_slot;
    }
    if (hot >= 0) {
        int t = G.bar[hot];
        static char tip[120];
        rv_strcpy(tip, thing_name(t), sizeof tip);
        text_cap(tip);
        g_ui.hot_next = UI_ID(5) + (1 << 24) + hot;
        ui_tooltip(UI_ID(5) + (1 << 24) + hot, tip);
        if (G.held >= 0 && G.held != t) {
            char b[200];
            rv_fmt(b, sizeof b, "Use %s with %s", thing_name(G.held), thing_name(t));
            shadow_text(FONT_ITALIC, g_app.w * 0.5f, by - 26 * s, 14 * s, UI_INK, b, ALIGN_CENTER);
        }
        float x = x0 + (hot - H.inv_first) * (sl + gap), y = by + gap;
        drag_press(t, DRAG_BAR, hot);
        if (ui_clicked(x, y, sl, sl) && !g_in.dragged[MB_LEFT]) {
            g_ui.took_click = true;
            if (G.held < 0) G.held = t;
            else if (G.held == t) G.held = -1;
            else game_combine(G.held, t);
            ui_sound(UIS_PICK);
        }
        if (g_in.brelease[MB_RIGHT] && !g_in.dragged[MB_RIGHT]) {
            G.held = -1;
            open_item_menu(t, g_in.mx, g_in.my - 10 * s);
        }
    }
}

/* ------------------------------------------------------------- windows */

/* a thing's name without its article, capitalised: "Top hat" */
const char *bare_name(const char *n, char *buf, int cap)
{
    if (!n) { buf[0] = 0; return buf; }
    if (n[0] == 'a' && n[1] == ' ') n += 2;
    else if (n[0] == 'a' && n[1] == 'n' && n[2] == ' ') n += 3;
    else if (!rv_strncmp(n, "the ", 4)) n += 4;
    rv_strcpy(buf, n, cap);
    text_cap(buf);
    return buf;
}

/* the player, full length, turning a little this way and that */
void draw_figure(float x, float y, float w, float h)
{
    if (!G.model_ok) return;
    g_draw.flush();
    int sw = g_app.w, sh = g_app.h;
    plat_clear(0, 0, 0, 0, 1);
    plat_viewport((int)x, sh - (int)(y + h), (int)w, (int)h);
    float Ht = rv_max(1.2f, G.model.height);
    M4 view = M4::lookat(v3(0, Ht * 0.55f, 3.5f * Ht / 1.8f), v3(0, Ht * 0.5f, 0), v3(0, 1, 0));
    M4 proj = M4::perspective(32.0f * RV_DEG, w / h, 0.2f, 50.0f);
    plat_camera(view.m, proj.m);
    RvLights L;
    rv_memset(&L, 0, sizeof L);
    L.sky[0] = 0.42f; L.sky[1] = 0.40f; L.sky[2] = 0.40f;
    L.ground[0] = 0.16f; L.ground[1] = 0.13f; L.ground[2] = 0.11f;
    L.sun_dir[0] = -0.5f; L.sun_dir[1] = 0.7f; L.sun_dir[2] = 0.6f;
    L.sun[0] = 0.9f; L.sun[1] = 0.82f; L.sun[2] = 0.68f;
    L.npoint = 1;
    L.ppos[0][0] = 1.5f; L.ppos[0][1] = 1.4f; L.ppos[0][2] = 1.2f;
    bool lit = game_lamp_lit();
    L.pcol[0][0] = lit ? 0.9f : 0.6f; L.pcol[0][1] = lit ? 0.62f : 0.45f; L.pcol[0][2] = lit ? 0.3f : 0.3f;
    L.prange[0] = 6;
    L.fog_near = 100; L.fog_far = 200;
    plat_lights(&L);
    Pose p;
    p.act = G.sneak ? ACT_SNEAK : ACT_IDLE;
    p.t = g_app.t;
    p.phase = 0;
    char_draw(&G.model, M4::rot_y(0.45f * rv_sin(g_app.t * 0.35f)), p, 0, 0);
    plat_viewport(0, 0, sw, sh);
    plat_camera(M4::identity().m, g_draw.proj.m);
}

/* One slot of the character window: what is in it, and a click to take it
 * off or put it away, or to put there what the cursor holds. */
/* a thing put in one of the character's places, held there or dropped on
 * it; false if it does not go there */
bool slot_put(int slot, int t)
{
    bool fits = (slot == SLOT_HAND && game_can_wield(t)) || (slot == SLOT_WORN && game_can_wear(t));
    if (fits && slot == SLOT_HAND) game_wield(t);
    else if (fits) game_wear(t);
    else game_message(slot == SLOT_HAND ? "That is no weapon." : slot == SLOT_WORN ? "That is not something to wear." : "That does not go there.", UI_DIM);
    ui_sound(fits ? UIS_DROP : UIS_DENY);
    return fits;
}

void char_slot(int slot, float x, float y, float sl)
{
    float s = SC();
    int t = -1;
    const char *cloth = 0;
    bool off = false;
    switch (slot) {
    case SLOT_HEAD: cloth = game_clothes(SLOT_HEAD); off = G.hat_off; break;
    case SLOT_EYES: cloth = game_clothes(SLOT_EYES); off = G.specs_off; break;
    case SLOT_BODY: cloth = game_clothes(SLOT_BODY); break;
    case SLOT_HAND: t = G.wield; break;
    case SLOT_LIGHT: t = game_lamp(); off = G.lamp_shut; break;
    case SLOT_WORN: t = G.charm; break;
    }
    bool over = ui_hover(x, y, sl, sl);
    int want = G.held >= 0 ? G.held : H.drag_thing;
    bool fits = want >= 0 && ((slot == SLOT_HAND && game_can_wield(want)) || (slot == SLOT_WORN && game_can_wear(want)));
    Col bg = fits ? col(0.30f, 0.24f, 0.10f, 0.92f) : over ? col(0.22f, 0.18f, 0.13f, 0.92f) : col(0.06f, 0.05f, 0.04f, 0.88f);
    g_draw.rect(x, y, sl, sl, bg);
    g_draw.frame(x, y, sl, sl, 1, over || fits ? UI_GOLD : UI_EDGE);
    shadow_text(FONT_ITALIC, x + sl * 0.5f, y + sl + 3 * s, 8.5f * s, UI_DIM, slot_name(slot), ALIGN_CENTER);
    char nb[80];
    if (cloth) {
        bare_name(cloth, nb, sizeof nb);
        /* a word a line, each fitted to the frame */
        const char *wd[4];
        int nw = 0;
        for (char *c = nb; *c && nw < 4;) {
            while (*c == ' ') *c++ = 0;
            if (!*c) break;
            wd[nw++] = c;
            while (*c && *c != ' ') ++c;
        }
        float lh = 11 * s, ty = y + (sl - nw * lh) * 0.5f - (off ? 4 * s : 0);
        for (int k = 0; k < nw; ++k) {
            float fs = 10 * s, ww = g_draw.text_width(FONT_ITALIC, fs, wd[k]);
            if (ww > sl - 6 * s) fs *= (sl - 6 * s) / ww;
            g_draw.text(FONT_ITALIC, x + sl * 0.5f, ty + k * lh + (10 * s - fs) * 0.5f, fs, off ? fade(UI_DIM, 0.6f) : UI_INK, wd[k], ALIGN_CENTER);
        }
        if (off) shadow_text(FONT_ROMAN, x + sl * 0.5f, y + sl - 11 * s, 7.5f * s, UI_DIM, "(off)", ALIGN_CENTER);
    } else if (t < 0) {
        static const char *const EMPTY[SLOT_COUNT] = {"none", "none", "", "fists", "none", "nothing"};
        shadow_text(FONT_ITALIC, x + sl * 0.5f, y + sl * 0.5f - 5 * s, 9 * s, fade(UI_DIM, 0.7f), EMPTY[slot], ALIGN_CENTER);
    }
    if (over) {
        static char tip[200];
        const char *nm = t >= 0 ? thing_name(t) : cloth;
        if (fits) rv_fmt(tip, sizeof tip, slot == SLOT_HAND ? "Take %s in hand" : "Wear %s", thing_name(want));
        else if (slot == SLOT_BODY) rv_fmt(tip, sizeof tip, "%s", nm ? nm : "");
        else if (slot == SLOT_HEAD || slot == SLOT_EYES) rv_fmt(tip, sizeof tip, cloth ? (off ? "%s: click to put it on" : "%s: click to take it off") : "%s", cloth ? cloth : "nothing");
        else if (slot == SLOT_HAND) rv_fmt(tip, sizeof tip, t >= 0 ? "%s: click to put it away" : "Bare hands. Hold a weapon and click here to take it in hand", t >= 0 ? nm : "");
        else if (slot == SLOT_LIGHT) rv_fmt(tip, sizeof tip, t >= 0 ? (off ? "%s, shuttered: click to open it" : "%s: click to close the shutter (no light, but harder to see)") : "No light. Carry a lit lamp or candle", t >= 0 ? nm : "");
        else rv_fmt(tip, sizeof tip, t >= 0 ? (game_charm_holy() || !item_tag(S.thing[t].def, "holy") ? "%s: click to take it off" : "%s (spent): click to take it off") : "Nothing. Hold a charm or a ring and click here to wear it", t >= 0 ? nm : "");
        text_cap(tip);
        u32 id = UI_ID(slot) + (9 << 24);
        g_ui.hot_next = id;
        ui_tooltip(id, tip);
        if (ui_clicked(x, y, sl, sl) && !g_in.dragged[MB_LEFT]) {
            g_ui.took_click = true;
            ui_sound(UIS_PRESS);
            if (G.held >= 0) {
                if (slot_put(slot, G.held)) G.held = -1;
            } else {
                switch (slot) {
                case SLOT_HEAD: game_hat_toggle(); break;
                case SLOT_EYES: game_specs_toggle(); break;
                case SLOT_BODY: game_message("You keep your clothes on. The night air on this island is no friend.", UI_DIM); break;
                case SLOT_HAND: if (t >= 0) game_wield(-1); break;
                case SLOT_LIGHT: if (t >= 0) game_lamp_toggle(); break;
                case SLOT_WORN: if (t >= 0) game_wear(-1); break;
                }
            }
        }
        if (t >= 0 && g_in.brelease[MB_RIGHT] && !g_in.dragged[MB_RIGHT]) open_item_menu(t, g_in.mx, g_in.my - 10 * s);
    }
}

/* colours for the words */
Col trait_col(int lv) { return lv == 0 ? fade(UI_DIM, 0.85f) : lv >= 3 ? UI_GOLD : UI_INK; }
Col stand_col(int lv) { return lv <= 1 ? UI_RED : lv == 2 ? col(0.85f, 0.62f, 0.45f, 1) : lv == 3 ? UI_DIM : lv == 6 ? UI_GOLD : UI_GREEN; }

Col love_col(int lv) { return lv == LV_ESTRANGED ? UI_RED : lv >= LV_FOND && lv <= LV_BETROTHED ? UI_GOLD : UI_DIM; }

/* a row of pips: how far along a scale a word is */
void pips(float x, float y, float s, int n, int on, Col c)
{
    for (int k = 0; k < n; ++k) {
        float px = x + k * 9 * s;
        if (k < on) g_draw.rect(px, y, 7 * s, 7 * s, c);
        g_draw.frame(px, y, 7 * s, 7 * s, 1, fade(UI_EDGE, 0.8f));
    }
}

/* the Nature tab: the traits shown, in words, and the standing with each
 * kind of being */
void char_nature(float x, float y, float cw, float ch)
{
    float s = SC();
    float lx = x + 20 * s, rx = x + cw - 20 * s, ly = y;
    ui_heading(x + cw * 0.5f, ly, 15 * s, "Nature", ALIGN_CENTER);
    ly += 22 * s;
    static char tip[200];
    for (int k = 0; k < N_SHOWN; ++k) {
        int m = SHOWN_TRAIT[k];
        int lv = trait_lv(m);
        float rh = 18 * s;
        bool over = ui_hover(lx - 4 * s, ly - 2 * s, rx - lx + 8 * s, rh);
        if (over) g_draw.rect(lx - 4 * s, ly - 2 * s, rx - lx + 8 * s, rh, col(0.25f, 0.2f, 0.14f, 0.5f));
        g_draw.text(FONT_ROMAN, lx, ly, 13 * s, UI_INK, trait_label(m));
        pips(lx + 134 * s, ly + 4 * s, s, 5, lv + 1, trait_col(lv));
        char w[24];
        rv_strcpy(w, trait_word(lv), sizeof w);
        text_cap(w);
        g_draw.text(FONT_ITALIC, rx, ly, 13 * s, trait_col(lv), w, ALIGN_RIGHT);
        if (over) {
            u32 id = UI_ID(40 + k) + (9 << 24);
            g_ui.hot_next = id;
            rv_strcpy(tip, trait_about(m), sizeof tip);
            ui_tooltip(id, tip);
        }
        ly += rh;
    }
    ly += 8 * s;
    ui_heading(x + cw * 0.5f, ly, 15 * s, "Standing", ALIGN_CENTER);
    ly += 22 * s;
    for (int f = 0; f < FA_COUNT; ++f) {
        int lv = stand_level(G.stand[f]);
        g_draw.text(FONT_ROMAN, lx, ly, 13 * s, UI_INK, fac_label(f));
        char w[24];
        rv_strcpy(w, stand_word(lv), sizeof w);
        text_cap(w);
        g_draw.text(FONT_ITALIC, rx, ly, 13 * s, stand_col(lv), w, ALIGN_RIGHT);
        ly += 17 * s;
    }
    /* the player's heart, if it is given */
    int beloved = -1;
    for (int n = 0; n < S.nnpc; ++n) {
        int l = love_of(n);
        if (l < LV_COURTING || l > LV_BETROTHED || (G.npc[n].flags & NF_DEAD)) continue;
        if (beloved < 0 || l > love_of(beloved)) beloved = n;
    }
    if (beloved >= 0) {
        char nm[80];
        game_npc_label(beloved, nm, sizeof nm);
        text_cap(nm);
        ly += 4 * s;
        g_draw.text_fit(FONT_ITALIC, lx, ly, 13 * s, rx - lx, UI_GOLD, love_word(beloved));
        ly += 16 * s;
        g_draw.text_fit(FONT_ROMAN, lx + 10 * s, ly, 13 * s, rx - lx - 10 * s, UI_INK, nm);
        ly += 17 * s;
    }
    ly += 6 * s;
    if (ly < y + ch - 30 * s)
        g_draw.text_wrap(FONT_ITALIC, lx, ly, 10.5f * s, rx - lx, UI_DIM,
                         "What you do here changes these. Hover over a trait to see what it is good for.", 1.3f);
}

/* C: who you are, what you wear, and what you have ready */
void draw_charwin()
{
    if (!H.win_char) return;
    float s = SC();
    float cw = wb[WIN_CHAR].w, ch = wb[WIN_CHAR].h;
    float x = wb[WIN_CHAR].x, y = wb[WIN_CHAR].y;
    win_panel(x, y, cw, ch);
    win_title_hint(WIN_CHAR);
    char nm[80];
    rv_fmt(nm, sizeof nm, "%s %s", G.who.first, G.who.last);
    float hs = 22 * s, hw = g_draw.text_width(FONT_GOTHIC, hs, nm);
    if (hw > cw - 76 * s) hs *= (cw - 76 * s) / hw;
    ui_heading(x + cw * 0.5f, y + 14 * s + (22 * s - hs) * 0.5f, hs, nm, ALIGN_CENTER);
    char sub[80];
    rv_fmt(sub, sizeof sub, "%s, %d", calling_name(G.who.calling), (int)G.who.age);
    text_cap(sub);
    g_draw.text_fit(FONT_ITALIC, x + cw * 0.5f, y + 46 * s, 12 * s, cw - 30 * s, UI_DIM, sub, ALIGN_CENTER);
    if (ui_button(UI_ID(20) + (9 << 24), x + cw - 30 * s, y + 8 * s, 20 * s, 20 * s, "x", BTN_SMALL)) win_show(WIN_CHAR, false);
    static const char *const CTABS[2] = {"Dress", "Nature"};
    H.ctab = ui_tabs(UI_ID(22) + (9 << 24), x + 16 * s, y + 66 * s, cw - 32 * s, CTABS, 2, H.ctab);
    if (H.ctab == 1) {
        char_nature(x, y + 104 * s, cw, ch - 104 * s);
        return;
    }
    /* the figure between the slots */
    float sl = SLOT * s;
    float fx = x + 22 * s + sl, fw = cw - 2 * (22 * s + sl), fy = y + 100 * s, fh = 268 * s;
    g_draw.rect(fx, fy, fw, fh, col(0.03f, 0.03f, 0.03f, 0.6f));
    g_draw.frame(fx, fy, fw, fh, 1, col(UI_EDGE.r, UI_EDGE.g, UI_EDGE.b, 0.5f));
    draw_figure(fx + 2 * s, fy + 2 * s, fw - 4 * s, fh - 4 * s);
    static const int LEFT[3] = {SLOT_HEAD, SLOT_EYES, SLOT_BODY}, RIGHT[3] = {SLOT_HAND, SLOT_LIGHT, SLOT_WORN};
    for (int i = 0; i < 3; ++i) {
        float sy = fy + 6 * s + i * (sl + 32 * s);
        char_slot(LEFT[i], x + 14 * s, sy, sl);
        char_slot(RIGHT[i], x + cw - 14 * s - sl, sy, sl);
        H.cslot_x[LEFT[i]] = x + 14 * s; H.cslot_y[LEFT[i]] = sy;
        H.cslot_x[RIGHT[i]] = x + cw - 14 * s - sl; H.cslot_y[RIGHT[i]] = sy;
    }
    H.cslot_sl = sl;
    H.cslots_drawn = true;
    icons_begin();
    for (int i = 0; i < 3; ++i) {
        int t = RIGHT[i] == SLOT_HAND ? G.wield : RIGHT[i] == SLOT_LIGHT ? game_lamp() : G.charm;
        if (t < 0) continue;
        float sy = fy + 6 * s + i * (sl + 32 * s), sx = x + cw - 14 * s - sl;
        bool dim = (RIGHT[i] == SLOT_LIGHT && G.lamp_shut) || (RIGHT[i] == SLOT_WORN && item_tag(S.thing[t].def, "holy") && G.charm_spent);
        model_icon(thing_model(t), sx + 2 * s, sy + 2 * s, sl - 4 * s, 0.6f + (ui_hover(sx, sy, sl, sl) ? H.spin : 0), g_app.w, g_app.h, dim ? 0.5f : 1.0f);
    }
    icons_end();
    /* how they are */
    float ly = fy + fh + 14 * s;
    float k = G.hp_max > 0 ? G.hp / G.hp_max : 1;
    const char *cond = k > 0.85f ? "Hale" : k > 0.6f ? "Bruised" : k > 0.35f ? "Hurt" : "Badly hurt";
    char line[160];
    rv_fmt(line, sizeof line, "%s%s%s", cond, G.sneak ? "; going carefully" : "", G.run ? "; in a hurry" : "");
    g_draw.text(FONT_ROMAN, x + 18 * s, ly, 13 * s, k > 0.6f ? UI_INK : UI_RED, line);
    ly += 20 * s;
    int hand = G.wield >= 0 ? G.wield : -1;
    rv_fmt(line, sizeof line, "You would fight with %s.", hand >= 0 ? thing_name(hand) : "your fists");
    ly += g_draw.text_wrap(FONT_ITALIC, x + 18 * s, ly, 11.5f * s, cw - 36 * s, UI_DIM, line, 1.35f) + 2 * s;
    rv_fmt(line, sizeof line, "You carry %d %s.", G.ninv, G.ninv == 1 ? "thing" : "things");
    g_draw.text(FONT_ITALIC, x + 18 * s, ly, 11.5f * s, UI_DIM, line);
}

/* I: all that is carried, in a grid, shown by sort and in an order */

struct InvGroup { const char *name; u32 cls; };
const InvGroup GROUPS[] = {
    {"Everything", 0},
    {"Wanted for a task", IC_QUEST},
    {"Keys", IC_KEY},
    {"Tools and parts", IC_TOOL | IC_PART},
    {"Lights and fire", IC_LIGHT},
    {"Papers and books", IC_PAPER | IC_BOOK},
    {"Food and drink", IC_FOOD | IC_DRINK},
    {"Clothes and jewels", IC_CLOTHING | IC_JEWELLERY},
    {"Weapons", IC_WEAPON},
    {"Keepsakes and toys", IC_KEEPSAKE | IC_TOY},
    {"Trinkets and treasure", IC_TRINKET | IC_TREASURE | IC_MONEY},
    {"Gifts and flowers", IC_GIFT | IC_FLOWER},
    {"Holy things", IC_HOLY},
    {"Witchery", IC_MAGIC},
    {"Physic and poison", IC_REMEDY | IC_POISON},
};
const int NGROUPS = RV_COUNT(GROUPS);
const char *const SORTS[] = {"Found", "Name", "Kind", "Worth"};
const int NSORTS = RV_COUNT(SORTS);

int group_count(int g)
{
    int n = 0;
    for (int i = 0; i < G.ninv; ++i)
        if (!GROUPS[g].cls || (game_thing_classes(G.inv[i]) & GROUPS[g].cls)) ++n;
    return n;
}

int thing_group(int t)
{
    u32 c = game_thing_classes(t);
    for (int g = 2; g < NGROUPS; ++g)
        if (c & GROUPS[g].cls) return g;
    return NGROUPS;
}

const char *sort_name(int t)
{
    static char b[2][96];
    static int k;
    k ^= 1;
    return bare_name(thing_name(t), b[k], sizeof b[k]);
}

/* the things shown: those of the chosen sort, in the chosen order */
int inv_list(int *out)
{
    int g = rv_clamp(L.filter, 0, NGROUPS - 1);
    int n = 0;
    for (int i = 0; i < G.ninv; ++i)
        if (!GROUPS[g].cls || (game_thing_classes(G.inv[i]) & GROUPS[g].cls)) out[n++] = G.inv[i];
    int mode = rv_clamp(L.sort, 0, NSORTS - 1);
    if (mode == 0) return n;
    /* a small insertion sort: there are never many */
    for (int i = 1; i < n; ++i) {
        int t = out[i], j = i - 1;
        for (; j >= 0; --j) {
            int u = out[j];
            int c;
            if (mode == 2 && thing_group(u) != thing_group(t)) c = thing_group(u) - thing_group(t);
            else if (mode == 3 && item_def(S.thing[u].def).points != item_def(S.thing[t].def).points)
                c = item_def(S.thing[t].def).points - item_def(S.thing[u].def).points;
            else c = rv_strcmp(sort_name(u), sort_name(t));
            if (c <= 0) break;
            out[j + 1] = u;
        }
        out[j + 1] = t;
    }
    return n;
}

const int INV_COLS = 6;

void invwin_size(float *w, float *h)
{
    float s = SC();
    int shown[MAX_INV];
    int n = inv_list(shown);
    int rows = rv_clamp((n + INV_COLS - 1) / INV_COLS, 4, 6);
    *w = invwin_w();
    *h = 84 * s + rows * (SLOT + 6) * s + 18 * s;
}

void draw_invwin()
{
    if (!H.win_inv) return;
    float s = SC();
    float sl = SLOT * s, gap = 6 * s;
    static int shown[MAX_INV];
    int n = inv_list(shown);
    int rows_all = rv_max(4, (n + INV_COLS - 1) / INV_COLS);
    int rows = rv_min(rows_all, 6);
    float iw = wb[WIN_INV].w, ih = wb[WIN_INV].h;
    float x = wb[WIN_INV].x, y = wb[WIN_INV].y;
    win_panel(x, y, iw, ih);
    win_title_hint(WIN_INV);
    ui_heading(x + iw * 0.5f, y + 12 * s, 20 * s, "What you carry", ALIGN_CENTER);
    if (ui_button(UI_ID(21) + (9 << 24), x + iw - 30 * s, y + 8 * s, 20 * s, 20 * s, "x", BTN_SMALL)) win_show(WIN_INV, false);
    /* the sort shown, stepping over sorts there are none of, and the order */
    {
        float fy = y + 42 * s, fw = (iw - 36 * s) * 0.6f, ow = iw - 36 * s - fw - 8 * s, bh = 22 * s;
        int g = rv_clamp(L.filter, 0, NGROUPS - 1);
        char lab[64];
        rv_fmt(lab, sizeof lab, g ? "%s (%d)" : "%s", GROUPS[g].name, group_count(g));
        int step = 0;
        if (ui_button(UI_ID(40) + (9 << 24), x + 18 * s, fy, bh, bh, "<", BTN_SMALL)) step = -1;
        if (ui_button(UI_ID(41) + (9 << 24), x + 18 * s + fw - bh, fy, bh, bh, ">", BTN_SMALL)) step = 1;
        bool over = ui_hover(x + 18 * s + bh, fy, fw - 2 * bh, bh);
        if (over && g_in.wheel != 0) { step = g_in.wheel > 0 ? 1 : -1; g_in.wheel = 0; ui_sound(UIS_TICK); }
        if (over) { g_ui.hot_next = UI_ID(42) + (9 << 24); ui_tooltip(UI_ID(42) + (9 << 24), "Which things to show: the arrows or the wheel"); }
        for (int k = 0; step && k < NGROUPS; ++k) {
            g = (g + step + NGROUPS) % NGROUPS;
            if (g == 0 || group_count(g) > 0) break;
        }
        if (step) { L.filter = g; H.inv2_first = 0; layout_save(); }
        g_draw.rect(x + 18 * s + bh + 2 * s, fy, fw - 2 * bh - 4 * s, bh, col(0.08f, 0.06f, 0.05f, 0.9f));
        g_draw.text_fit(FONT_ROMAN, x + 18 * s + fw * 0.5f, fy + (bh - 14 * s) * 0.5f, 14 * s, fw - 2 * bh - 10 * s, UI_GOLD, lab, ALIGN_CENTER);
        int so = rv_clamp(L.sort, 0, NSORTS - 1);
        if (ui_choice(UI_ID(43) + (9 << 24), x + 18 * s + fw + 8 * s, fy, ow, 0, SORTS, NSORTS, &so)) { L.sort = so; layout_save(); }
    }
    int maxfirst = rv_max(0, (rows_all - rows) * INV_COLS);
    if (H.inv2_first > maxfirst) H.inv2_first = maxfirst;
    if (rows_all > rows && ui_hover(x, y + 70 * s, iw, ih - 70 * s) && g_in.wheel != 0) {
        H.inv2_wheel += g_in.wheel;
        while (H.inv2_wheel >= 60) { H.inv2_wheel -= 60; if (H.inv2_first < maxfirst) H.inv2_first += INV_COLS; }
        while (H.inv2_wheel <= -60) { H.inv2_wheel += 60; if (H.inv2_first > 0) H.inv2_first -= INV_COLS; }
    } else if (g_in.wheel == 0) {
        H.inv2_wheel *= 0.8f;
    }
    float gx = x + 18 * s, gy = y + 74 * s;
    int hot = -1;
    inv_hover = -1;
    bool drop_here = H.drag_thing >= 0 && mouse_win == WIN_INV;
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < INV_COLS; ++c) {
            int idx = H.inv2_first + r * INV_COLS + c;
            float cx = gx + c * (sl + gap), cy = gy + r * (sl + gap);
            bool has = idx < n;
            bool over = has && ui_hover(cx, cy, sl, sl);
            if (over) hot = idx;
            bool lifted = has && shown[idx] == H.drag_thing;
            Col bg = has && shown[idx] == G.held ? col(0.45f, 0.32f, 0.12f, 0.9f) : over && !lifted ? col(0.25f, 0.2f, 0.14f, 0.9f) : col(0.06f, 0.05f, 0.04f, 0.85f);
            g_draw.rect(cx, cy, sl, sl, bg);
            g_draw.frame(cx, cy, sl, sl, 1, over || (drop_here && H.drag_from == DRAG_BAR) ? UI_GOLD : UI_EDGE);
        }
    icons_begin();
    for (int k = 0; k < rows * INV_COLS; ++k) {
        int idx = H.inv2_first + k;
        if (idx >= n) break;
        int t = shown[idx];
        float cx = gx + (k % INV_COLS) * (sl + gap), cy = gy + (k / INV_COLS) * (sl + gap);
        float a = t == H.drag_thing ? 0.3f : t == G.held ? 0.55f : 1.0f;
        model_icon(thing_model(t), cx + 2 * s, cy + 2 * s, sl - 4 * s, 0.6f + (idx == hot ? H.spin : 0), g_app.w, g_app.h, a);
    }
    icons_end();
    for (int k = 0; k < rows * INV_COLS; ++k) {
        int idx = H.inv2_first + k;
        if (idx >= n) break;
        float cx = gx + (k % INV_COLS) * (sl + gap), cy = gy + (k / INV_COLS) * (sl + gap);
        thing_marks(shown[idx], cx, cy, sl);
        /* on the bar too: a small bar beneath */
        if (game_bar_slot(shown[idx]) >= 0) g_draw.rect(cx + sl * 0.3f, cy + sl - 4 * s, sl * 0.4f, 2 * s, col(0.85f, 0.7f, 0.35f, 0.7f));
    }
    char cnt[80];
    if (rows_all > rows)
        rv_fmt(cnt, sizeof cnt, "%d-%d of %d; the wheel scrolls", H.inv2_first + 1, rv_min(n, H.inv2_first + rows * INV_COLS), n);
    else if (n == 0 && G.ninv > 0)
        rv_strcpy(cnt, "None of those", sizeof cnt);
    else
        rv_fmt(cnt, sizeof cnt, n == 1 ? "%d thing" : n ? "%d things" : "Nothing yet", n);
    if (n < G.ninv) rv_fmt(cnt + rv_strlen(cnt), (int)sizeof cnt - rv_strlen(cnt), " (of %d)", G.ninv);
    g_draw.text(FONT_ITALIC, x + iw * 0.5f, y + ih - 17 * s, 10 * s, UI_DIM, cnt, ALIGN_CENTER);
    if (hot >= 0) {
        int t = shown[hot];
        inv_hover = t;
        static char tip[160];
        rv_strcpy(tip, thing_name(t), sizeof tip);
        text_cap(tip);
        if (game_bar_slot(t) < 0) rv_strcat(tip, " (drag it to the bar to keep it to hand)", sizeof tip);
        u32 id = UI_ID(30) + (9 << 24) + hot;
        g_ui.hot_next = id;
        ui_tooltip(id, tip);
        float cx = gx + ((hot - H.inv2_first) % INV_COLS) * (sl + gap), cy = gy + ((hot - H.inv2_first) / INV_COLS) * (sl + gap);
        if (ui_hover(cx, cy, sl, sl)) drag_press(t, DRAG_BAG, -1);
        if (ui_clicked(cx, cy, sl, sl) && !g_in.dragged[MB_LEFT]) {
            g_ui.took_click = true;
            if (G.held < 0) G.held = t;
            else if (G.held == t) G.held = -1;
            else game_combine(G.held, t);
            ui_sound(UIS_PICK);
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
    float x0 = H.win_char ? (16 + CHARWIN_W + 12) * s : 16 * s;
    float right = H.win_inv ? g_app.w - invwin_w() - 28 * s : g_app.w;
    float w = rv_min(rv_min(g_app.w * 0.45f, 560 * s), right - x0 - 24 * s);
    if (w < 160 * s) { x0 = 16 * s; w = rv_min(g_app.w * 0.45f, 560 * s); }
    for (int i = G.nmsg - 1; i >= 0; --i) {
        const Msg &m = G.msg[i];
        float a = rv_clampf(m.t / 1.2f, 0, 1);
        float hh = g_draw.wrap_height(FONT_ROMAN, 14 * s, w, m.text, 1.4f);
        y -= hh + 6 * s;
        if (y < g_app.h * 0.35f) break;
        g_draw.rect(x0, y - 4 * s, w + 16 * s, hh + 6 * s, col(0, 0, 0, 0.32f * a));
        g_draw.text_wrap(FONT_ROMAN, x0 + 8 * s, y, 14 * s, w, fade(m.col, a), m.text, 1.4f);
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
        if (G.dlg.open && G.dlg.npc == n) continue;   /* their words are in the dialogue */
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
        if (game_can_wield(H.c_thing)) { labels[n] = G.wield == H.c_thing ? "Put it away" : "Take in hand"; acts[n++] = 103; }
        if (game_can_wear(H.c_thing)) { labels[n] = G.charm == H.c_thing ? "Take it off" : "Wear"; acts[n++] = 104; }
        if (H.c_thing == game_lamp()) { labels[n] = G.lamp_shut ? "Open the shutter" : "Close the shutter"; acts[n++] = 105; }
        if (game_is_glass(H.c_thing)) { labels[n] = "Look into it"; acts[n++] = 106; }
        labels[n] = "Put down"; acts[n++] = 102;
    }
    float w = rv_max(170 * s, g_draw.text_width(FONT_BOLD, 14 * s, head) + 30 * s);
    float bh = 26 * s;
    float ph = 34 * s + n * (bh + 3 * s) + 6 * s;
    float x = rv_min(H.cx, g_app.w - w - 6 * s), y = rv_min(H.cy, g_app.h - ph - 6 * s);
    overlay(x, y, w, ph);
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
            else if (a == 103) game_wield(G.wield == t ? -1 : t);
            else if (a == 104) game_wear(G.charm == t ? -1 : t);
            else if (a == 105) game_lamp_toggle();
            else if (a == 106) game_look_glass(t);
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
void portrait_bodiless(int n, int gf, float cy, float speak, float t)
{
    if (!pmb_ok) { pmb.init(&g_perm, 256, 768); pmb_ok = true; }
    float rgb[3];
    ghost_colour(n, rgb);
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

/* still: a likeness for the journal, not someone talking now. It holds
 * one pose, and shows a ghost who passes for the living as one of the
 * living until it has been found out. */
void draw_portrait(int n, float x, float y, float w, float h, bool still = false)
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
    if (still) {
        ghost = gf >= 0 && (gf != GF_SEEMING || (G.npc[n].flags & (NF_INTRO | NF_GLASS)));
        bodiless = gf == GF_LIGHT || gf == GF_UNSEEN;
    }
    bool dead = (G.npc[n].flags & NF_DEAD) != 0;
    Col ctop = ghost ? col(0.10f, 0.13f, 0.17f, 1) : col(0.22f, 0.16f, 0.11f, 1);
    Col cbot = ghost ? col(0.03f, 0.04f, 0.06f, 1) : col(0.07f, 0.05f, 0.04f, 1);
    for (int k = 0; k < 8; ++k) {
        float f = k / 8.0f;
        Col c = col(ctop.r + (cbot.r - ctop.r) * f, ctop.g + (cbot.g - ctop.g) * f, ctop.b + (cbot.b - ctop.b) * f, 1);
        g_draw.rect(ix, iy + ih * f, iw, ih / 8.0f + 1, c);
    }
    /* their talking: begun when the line changes, as long as it takes to say */
    float now = g_app.t, turn = 0.0f, speak = 0.0f;
    bool talking = false;
    if (still) {
        now = 0.0f;
    } else {
        u32 lh = rv_hash_str(G.dlg.line);
        float dt = rv_clampf(now - PT.last_t, 0, 0.1f);
        PT.last_t = now;
        if (PT.npc != n || PT.line != lh) {
            PT.npc = n;
            PT.line = lh;
            PT.speak = rv_clampf(0.045f * (float)rv_strlen(G.dlg.line), 1.2f, 7.0f);
        }
        PT.speak -= dt;
        talking = PT.speak > 0;
        PT.turn += ((talking ? 0.05f * rv_sin(now * 0.9f) : 0.12f * rv_sin(now * 0.35f)) - PT.turn) * rv_clampf(dt * 2.0f, 0, 1);
        turn = PT.turn;
        speak = PT.speak;
    }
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
        portrait_bodiless(n, gf, neck + 0.1f, speak, now);
    } else {
        float rgb[3];
        ghost_colour(n, rgb);
        float tint[4] = {0.75f + 0.35f * rgb[0], 0.75f + 0.35f * rgb[1], 0.75f + 0.35f * rgb[2], 0.85f};
        if (gf == GF_FAINT) tint[3] = 0.4f;
        else if (gf == GF_SEEMING || gf == GF_FITFUL) { tint[0] = tint[1] = tint[2] = 1.0f; tint[3] = still ? 0.8f : rv_max(0.3f, G.npc[n].alpha); }
        /* the dead are remembered greyer */
        float grey[4] = {0.62f, 0.62f, 0.68f, 1.0f};
        M4 world = M4::rot_y(0.32f + turn);
        char_draw(&cm, world, p, ghost ? RV_BLEND : 0, ghost ? tint : dead ? grey : 0);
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
        if (px >= 4 * s && py >= 4 * s) { draw_portrait(D.npc, px, py, pw, phh); overlay(px, py, pw, phh); }
    }
    overlay(x, y, w, ph);
    ui_panel(x, y, w, ph);
    ui_heading(x + 30 * s, y + 16 * s, 20 * s, D.who);
    /* how they stand towards the player, and any love between them */
    if (D.npc >= 0 && D.npc < S.nnpc && !(G.npc[D.npc].flags & NF_DEAD)) {
        int lv = npc_stand_level(D.npc);
        char aw[24];
        rv_strcpy(aw, stand_word(lv), sizeof aw);
        text_cap(aw);
        g_draw.text(FONT_ITALIC, x + w - 46 * s, y + 12 * s, 13 * s, stand_col(lv), aw, ALIGN_RIGHT);
        const char *lw = love_word(D.npc);
        if (lw && love_of(D.npc) != LV_NONE) g_draw.text(FONT_ITALIC, x + w - 46 * s, y + 29 * s, 13 * s, love_col(love_of(D.npc)), lw, ALIGN_RIGHT);
    }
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
    if (S.season_line) paras[np++] = text_frame(S.season_line, &c);   /* the time of year */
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

/* the gilt of a frame: a few bands from bright to dark */
void gilt_frame(float x, float y, float w, float h, float fw)
{
    static const Col G[4] = {{0.78f, 0.62f, 0.30f, 1}, {0.55f, 0.40f, 0.16f, 1}, {0.86f, 0.71f, 0.38f, 1}, {0.36f, 0.25f, 0.10f, 1}};
    float b = fw / 4.0f;
    for (int k = 0; k < 4; ++k) {
        float o = b * k;
        g_draw.rect(x + o, y + o, w - 2 * o, b, G[k]);
        g_draw.rect(x + o, y + h - o - b, w - 2 * o, b, G[(k + 1) & 3]);
        g_draw.rect(x + o, y + o, b, h - 2 * o, G[k]);
        g_draw.rect(x + w - o - b, y + o, b, h - 2 * o, G[(k + 1) & 3]);
    }
}

/* a fixed thing looked at closely: drawn where it stands (or, for a
 * painting, its picture close to), what is to be said of it, and what can be
 * done with it */
/* a glass held up: the view in it, and what the player makes of it */
void popup_hand_glass()
{
    float s = SC();
    int t = G.pop_glass;
    if (t < 0 || t >= S.nthing) { G.popup = POP_NONE; return; }
    float w = rv_min(g_app.w - 40 * s, 760 * s);
    float vw = rv_min(w * 0.48f, 360 * s), vh = vw;
    float tw = w - vw - 72 * s;
    float th = 0;
    for (int i = 0; i < G.pop_ntext; ++i)
        th += g_draw.wrap_height(i ? FONT_ITALIC : FONT_ROMAN, 14 * s, tw, G.pop_text[i], 1.45f) + 8 * s;
    float ph = rv_min(g_app.h - 30 * s, rv_max(vh + 96 * s, 70 * s + th + 70 * s));
    float x = (g_app.w - w) * 0.5f, y = (g_app.h - ph) * 0.45f;
    ui_panel(x, y, w, ph);
    char head[96];
    rv_strcpy(head, thing_name(t), sizeof head);
    text_cap(head);
    ui_heading(x + 24 * s, y + 14 * s, 20 * s, head);
    float vx = x + 24 * s, vy = y + 52 * s;
    g_draw.rect(vx, vy, vw, vh, col(0.03f, 0.03f, 0.03f, 1));
    g_draw.flush();
    game_draw_hand_glass((int)vx, (int)vy, (int)vw, (int)vh, g_app.h);
    plat_viewport(0, 0, g_app.w, g_app.h);
    plat_camera(M4::identity().m, g_draw.proj.m);
    g_draw.frame(vx, vy, vw, vh, 1, UI_EDGE);
    float tx = vx + vw + 24 * s, ty = vy;
    for (int i = 0; i < G.pop_ntext && ty < y + ph - 60 * s; ++i)
        ty += g_draw.text_wrap(i ? FONT_ITALIC : FONT_ROMAN, tx, ty, 14 * s, tw, i ? G.pop_col[i] : UI_INK, G.pop_text[i], 1.45f) + 8 * s;
    float bw = 104 * s;
    if (ui_button(UI_ID(10) + (15 << 24), x + w - 24 * s - bw, y + ph - 44 * s, bw, 30 * s, "Close") || g_in.pressed[KEY_ESC]) G.popup = POP_NONE;
}

void popup_scene()
{
    float s = SC();
    int h = G.pop_hs;
    if (h == HS_HAND_GLASS) { popup_hand_glass(); return; }
    if (h < 0 || h >= W.nhs) { G.popup = POP_NONE; return; }
    if (H.scene_hs != h) { H.scene_hs = h; H.scene_back = false; }
    const Hotspot &e = W.hs[h];
    const Painting *pt = e.prop == P_PAINTING ? story_painting(h) : 0;
    bool close = pt && !H.scene_back;
    float w = rv_min(g_app.w - 40 * s, 800 * s);
    float vw = rv_min(w * 0.5f, 400 * s), vh = vw * 0.78f;
    float aspect = 0.78f;
    if (close) {
        int kind;
        float pw, ph;
        painting_shape(e.seed, &kind, &pw, &ph);
        aspect = rv_clampf(ph / pw, 0.55f, 1.5f);
        vh = rv_min(vw * aspect, g_app.h - 200 * s);
        vw = vh / aspect;
    }
    float tw = w - vw - 72 * s;
    float th = 0;
    for (int i = 0; i < G.pop_ntext; ++i)
        th += g_draw.wrap_height(i ? FONT_ITALIC : FONT_ROMAN, 14 * s, tw, G.pop_text[i], 1.45f) + 8 * s;
    float plate_h = close ? 30 * s : 0;
    float ph = rv_min(g_app.h - 30 * s, rv_max(vh + plate_h + 96 * s, 70 * s + th + 70 * s));
    float x = (g_app.w - w) * 0.5f, y = (g_app.h - ph) * 0.45f;
    ui_panel(x, y, w, ph);
    char head[96];
    if (pt) rv_strcpy(head, pt->title, sizeof head);
    else game_hs_label(h, head, sizeof head);
    text_cap(head);
    float vx = x + 24 * s, vy = y + 52 * s;
    ui_heading(x + 24 * s, y + 14 * s, 20 * s, head);
    if (close) {
        /* the picture in its frame, its plate beneath */
        float fw = rv_clampf(vw * 0.07f, 10 * s, 26 * s);
        float ix = vx + fw, iy = vy + fw, iw = vw - 2 * fw, ih = vh - 2 * fw;
        if (pt->kind == PK_LANDSCAPE || pt->kind == PK_SEA) {
            float top[3], bot[3];
            painting_sky(pt->light, top, bot);
            g_draw.rect_grad(ix, iy, iw, ih, col(top[0], top[1], top[2], 1), col(bot[0], bot[1], bot[2], 1));
        } else if (pt->kind == PK_STILL) {
            g_draw.rect_grad(ix, iy, iw, ih * 0.62f, col(0.10f, 0.08f, 0.06f, 1), col(0.16f, 0.12f, 0.08f, 1));
            g_draw.rect_grad(ix, iy + ih * 0.62f, iw, ih * 0.38f, col(0.24f, 0.16f, 0.09f, 1), col(0.12f, 0.08f, 0.05f, 1));
        } else {
            g_draw.rect_grad(ix, iy, iw, ih, col(0.20f, 0.15f, 0.10f, 1), col(0.06f, 0.05f, 0.04f, 1));
        }
        g_draw.flush();
        game_draw_painting(h, (int)ix, (int)iy, (int)iw, (int)ih, g_app.w, g_app.h);
        plat_viewport(0, 0, g_app.w, g_app.h);
        plat_camera(M4::identity().m, g_draw.proj.m);
        /* old varnish: warm, and darker toward the edges */
        g_draw.rect(ix, iy, iw, ih, col(0.42f, 0.28f, 0.08f, 0.16f));
        float vg = rv_min(iw, ih) * 0.16f;
        g_draw.rect_grad(ix, iy, iw, vg, col(0, 0, 0, 0.35f), col(0, 0, 0, 0));
        g_draw.rect_grad(ix, iy + ih - vg, iw, vg, col(0, 0, 0, 0), col(0, 0, 0, 0.35f));
        gilt_frame(vx, vy, vw, vh, fw);
        char plate[128];
        painting_plate(h, plate, sizeof plate);
        float pw2 = rv_min(vw, g_draw.text_width(FONT_ROMAN, 12 * s, plate) + 28 * s);
        float px = vx + (vw - pw2) * 0.5f, py = vy + vh + 6 * s;
        g_draw.rect_grad(px, py, pw2, 20 * s, col(0.80f, 0.66f, 0.36f, 1), col(0.52f, 0.40f, 0.18f, 1));
        g_draw.frame(px, py, pw2, 20 * s, 1, col(0.30f, 0.22f, 0.10f, 1));
        g_draw.text_fit(FONT_ROMAN, px + pw2 * 0.5f, py + 4 * s, 12 * s, pw2 - 10 * s, col(0.16f, 0.11f, 0.05f, 1), plate, ALIGN_CENTER);
    } else {
        g_draw.rect(vx, vy, vw, vh, col(0.03f, 0.03f, 0.03f, 1));
        g_draw.flush();
        game_draw_spot(h, (int)vx, (int)vy, (int)vw, (int)vh, g_app.w, g_app.h);
        plat_viewport(0, 0, g_app.w, g_app.h);
        plat_camera(M4::identity().m, g_draw.proj.m);
        g_draw.frame(vx, vy, vw, vh, 1, UI_EDGE);
    }
    /* what is said of it */
    float tx = vx + vw + 24 * s, ty = vy;
    for (int i = 0; i < G.pop_ntext && ty < y + ph - 60 * s; ++i)
        ty += g_draw.text_wrap(i ? FONT_ITALIC : FONT_ROMAN, tx, ty, 14 * s, tw, i ? G.pop_col[i] : UI_INK, G.pop_text[i], 1.45f) + 8 * s;
    /* what else can be done with it */
    int v[10];
    int nv = game_verbs(h, -1, v, 10);
    float bx = tx, by = y + ph - 44 * s, bw = 104 * s;
    int ib = 0;
    for (int i = 0; i < nv; ++i) {
        if (v[i] == V_LOOK || v[i] == V_EXAMINE) continue;
        if (bx + bw > x + w - 24 * s - bw) break;
        if (ui_button(UI_ID(ib++) + (14 << 24), bx, by, bw, 30 * s, verb_label(v[i]))) {
            G.popup = POP_NONE;
            game_act(v[i], h, -1, -1);
            return;
        }
        bx += bw + 8 * s;
    }
    if (pt && bx + bw <= x + w - 24 * s - bw) {
        if (ui_button(UI_ID(9) + (14 << 24), bx, by, bw, 30 * s, H.scene_back ? "Look closer" : "Step back")) H.scene_back = !H.scene_back;
    }
    if (ui_button(UI_ID(10) + (14 << 24), x + w - 24 * s - bw, by, bw, 30 * s, "Close") || g_in.pressed[KEY_ESC]) G.popup = POP_NONE;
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
    float top = (nt.mirror ? 82 : 66) * s;   /* where the writing starts, below the title */
    float ph = rv_min(g_app.h - 30 * s, th + 84 * s + top);
    float x = (g_app.w - w) * 0.5f, y = (g_app.h - ph) * 0.45f;
    ui_panel(x, y, w, ph, true);
    g_draw.text_fit(FONT_ITALIC, x + w * 0.5f, y + 26 * s, 18 * s, tw, UI_PAPER_INK, title, ALIGN_CENTER);
    bool backwards = nt.mirror && G.pop_mirrored;
    if (nt.mirror)
        g_draw.text_fit(FONT_ITALIC, x + w * 0.5f, y + 54 * s, 12 * s, tw, UI_DIM,
                        backwards ? "written backwards, as if for a looking-glass" : "read in the glass", ALIGN_CENTER);
    static float scroll;
    float area = ph - 64 * s - top;
    float ty = ui_scroll_begin(UI_ID(3) + (4 << 24), x + 40 * s, y + top, tw + 10 * s, area, th, &scroll);
    (void)ty;
    /* a long note is shown from where it is scrolled to */
    if (backwards) g_draw.mirror(x + 40 * s + tw * 0.5f);
    g_draw.text_wrap(font, x + 40 * s, y + top - scroll, sz, tw, UI_PAPER_INK, body, 1.55f);
    if (backwards) g_draw.mirror(0);
    ui_scroll_end();
    /* cover what runs past the page */
    if (th > area) {
        g_draw.rect(x, y + 4 * s, w, top - 6 * s, col(0, 0, 0, 0));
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
    float bw = rv_min(200 * s, (w - 60 * s) / 3.0f), gap = 10 * s;
    float bx = x + w * 0.5f - (bw * 3 + gap * 2) * 0.5f;
    /* the same island from the start: the same seed, size, difficulty and
     * time, and the same player */
    if (ui_button(UI_ID(2) + (6 << 24), bx, by, bw, 30 * s, "Try Again")) {
        NewGame ng = S.ng;
        game_free();
        g_app.ng = ng;
        rv_fmt(g_app.seed_txt, sizeof g_app.seed_txt, "%u", ng.seed);
        app_begin_new_game();
        return;
    }
    if (ui_button(UI_ID(0) + (6 << 24), bx + bw + gap, by, bw, 30 * s, "Another Island")) {
        game_free();
        g_app.state = AS_TITLE;
        g_app.seed_txt[0] = 0;
        app_open_menu(MP_NEW);
        return;
    }
    if (ui_button(UI_ID(1) + (6 << 24), bx + (bw + gap) * 2, by, bw, 30 * s, "The Menu")) {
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

void map_size(float *w, float *h)
{
    float s = SC();
    float side = rv_min(rv_min(g_app.w - 64 * s, g_app.h - 102 * s), 500 * s);
    *w = side + 32 * s;
    *h = side + 70 * s;
}

/* the places' names, set where they do not cover one another or a mark:
 * right of the mark, then left, above, below; one that fits nowhere is
 * shown only while the pointer is near its mark */
struct MapLabel { float x, y, w, h; };

bool label_clear(const MapLabel &r, const MapLabel *done, int n, const float *mk, int nmk, float mx0, float my0, float mx1, float my1)
{
    if (r.x < mx0 || r.y < my0 || r.x + r.w > mx1 || r.y + r.h > my1) return false;
    for (int i = 0; i < n; ++i)
        if (r.x < done[i].x + done[i].w && done[i].x < r.x + r.w && r.y < done[i].y + done[i].h && done[i].y < r.y + r.h) return false;
    for (int i = 0; i < nmk; ++i) {
        float px = mk[i * 2], py = mk[i * 2 + 1];
        if (px > r.x - 2 && px < r.x + r.w + 2 && py > r.y - 2 && py < r.y + r.h + 2) return false;
    }
    return true;
}

void draw_map()
{
    if (!H.map) return;
    if (!H.map_ok || H.map_seed != S.ng.seed) build_map();
    float s = SC();
    const Box &b = wb[WIN_MAP];
    float side = b.w - 32 * s;
    float x = b.x + 16 * s, y = b.y + 50 * s;
    win_panel(b.x, b.y, b.w, b.h, true);
    win_title_hint(WIN_MAP);
    float tsz = 22 * s, tw = g_draw.text_width(FONT_GOTHIC, tsz, S.island);
    if (tw > side - 60 * s) tsz *= (side - 60 * s) / tw;
    g_draw.text(FONT_GOTHIC, x + side * 0.5f, b.y + 12 * s + (22 * s - tsz) * 0.5f, tsz, UI_PAPER_INK, S.island, ALIGN_CENTER);
    if (ui_button(UI_ID(0) + (12 << 24), b.x + b.w - 30 * s, b.y + 10 * s, 20 * s, 20 * s, "x", BTN_SMALL)) { win_show(WIN_MAP, false); return; }
    float c = side / 64.0f;
    for (int j = 0; j < 64; ++j)
        for (int i = 0; i < 64; ++i) {
            const u8 *p = H.map_rgb[j * 64 + i];
            if (p[0] == 107 && p[1] == 102 && p[2] == 91) continue;
            g_draw.rect(x + i * c, y + j * c, c + 0.6f, c + 0.6f, col(p[0] / 255.0f, p[1] / 255.0f, p[2] / 255.0f, 0.9f));
        }
    float R = W.T.radius * 1.15f;
    /* the marks */
    static float mk[2 * 64];
    static int mkp[64];
    int nmk = 0;
    for (int i = 0; i < W.nplace && nmk < 64; ++i) {
        const Place &pl = W.place[i];
        if (!pl.placed) continue;
        float px = x + (pl.pos.x + R) / (2 * R) * side, py = y + (pl.pos.z + R) / (2 * R) * side;
        bool seen = G.visited[i] != 0;
        g_draw.circle(px, py, (seen ? 3.5f : 2.0f) * s, seen ? col(0.35f, 0.12f, 0.08f, 1) : col(0.2f, 0.15f, 0.1f, 0.6f), 10);
        mk[nmk * 2] = px; mk[nmk * 2 + 1] = py; mkp[nmk++] = i;
    }
    /* the names: nearest the middle first, so the crowded heart of the
     * island is named before its edges */
    static MapLabel done[64];
    int nd = 0;
    float fs = 10 * s;
    int hover_mk = -1;
    float hd = 10 * s;
    for (int k = 0; k < nmk; ++k) {
        float d = rv_fabs(g_in.mx - mk[k * 2]) + rv_fabs(g_in.my - mk[k * 2 + 1]);
        if (mouse_win == WIN_MAP && d < hd) { hd = d; hover_mk = k; }
    }
    int order[64];
    for (int k = 0; k < nmk; ++k) order[k] = k;
    for (int i = 1; i < nmk; ++i) {
        int t = order[i], j = i - 1;
        float dt = rv_fabs(mk[t * 2] - (x + side * 0.5f)) + rv_fabs(mk[t * 2 + 1] - (y + side * 0.5f));
        for (; j >= 0; --j) {
            int u = order[j];
            float du = rv_fabs(mk[u * 2] - (x + side * 0.5f)) + rv_fabs(mk[u * 2 + 1] - (y + side * 0.5f));
            if (du <= dt) break;
            order[j + 1] = u;
        }
        order[j + 1] = t;
    }
    for (int q = 0; q < nmk; ++q) {
        int k = order[q];
        const Place &pl = W.place[mkp[k]];
        if (!G.visited[mkp[k]] || !pl.name[0]) continue;
        float px = mk[k * 2], py = mk[k * 2 + 1];
        float lw = g_draw.text_width(FONT_ITALIC, fs, pl.name), lh = fs * 1.15f;
        MapLabel tries[4] = {{px + 6 * s, py - lh * 0.5f, lw, lh}, {px - 6 * s - lw, py - lh * 0.5f, lw, lh},
                             {px - lw * 0.5f, py - 6 * s - lh, lw, lh}, {px - lw * 0.5f, py + 5 * s, lw, lh}};
        int ok = -1;
        for (int t = 0; t < 4 && ok < 0; ++t)
            if (label_clear(tries[t], done, nd, mk, nmk, x - 12 * s, y - 4 * s, x + side + 12 * s, y + side + 2 * s)) ok = t;
        if (ok < 0 && k != hover_mk) continue;
        MapLabel r = ok >= 0 ? tries[ok] : tries[0];
        if (ok >= 0 && nd < 64) done[nd++] = r;
        if (ok < 0) g_draw.rect(r.x - 2 * s, r.y - 1 * s, r.w + 4 * s, r.h + 2 * s, col(0.93f, 0.88f, 0.76f, 0.9f));
        g_draw.text(FONT_ITALIC, r.x, r.y + (lh - fs) * 0.5f, fs, UI_PAPER_INK, pl.name);
    }
    /* any place still unnamed for want of room, under the pointer */
    if (hover_mk >= 0 && G.visited[mkp[hover_mk]] && W.place[mkp[hover_mk]].name[0]) {
        static char tip[96];
        rv_strcpy(tip, W.place[mkp[hover_mk]].name, sizeof tip);
        g_ui.hot_next = UI_ID(1) + (12 << 24) + hover_mk;
        ui_tooltip(UI_ID(1) + (12 << 24) + hover_mk, tip);
    }
    if (G.area == AREA_ISLAND) {
        float px = x + (G.pos.x + R) / (2 * R) * side, py = y + (G.pos.z + R) / (2 * R) * side;
        float a = G.yaw;
        float fx = rv_sin(a), fz = rv_cos(a);
        float k = 8 * s;
        g_draw.tri(px + fx * k, py + fz * k, px - fx * k * 0.6f - fz * k * 0.5f, py - fz * k * 0.6f + fx * k * 0.5f,
                   px - fx * k * 0.6f + fz * k * 0.5f, py - fz * k * 0.6f - fx * k * 0.5f, col(0.75f, 0.05f, 0.05f, 1));
    }
    g_draw.text(FONT_ITALIC, x + side * 0.5f, y + side + 4 * s, 11 * s, colscale(UI_PAPER_INK, 1.4f), "M closes the map; drag its top to move it", ALIGN_CENTER);
}

/* ------------------------------------------------------------ the journal */

/* J: what the player has done (the quests and the steps of them), the
 * places they have been (with a still likeness of each), what they have
 * learned (the island's past as told, and every note read), and the people
 * they have met or heard named (a still portrait of each they have met).
 * Everything in it comes from what the game already keeps and saves. */

enum { JT_QUESTS, JT_PLACES, JT_LORE, JT_PEOPLE, JT_COUNT };
const int JL_WHY = 1000, JL_PAST = 1001, JL_NOTE = 2000;

void journal_size(float *w, float *h)
{
    float s = SC();
    *w = rv_min(780 * s, g_app.w - 32 * s);
    *h = rv_min(520 * s, g_app.h - 60 * s);
}

struct JEntry {
    int id;
    const char *label, *tag;
    bool dim;
};
const int JMAX = 128;
JEntry jent[JMAX];
int njent;

void jadd(int id, const char *label, const char *tag, bool dim)
{
    if (njent >= JMAX) return;
    JEntry &e = jent[njent++];
    e.id = id;
    e.label = g_frame.dup(label);
    e.tag = tag;
    e.dim = dim;
}

/* the detail: paragraphs, measured and drawn in a scrolled, clipped box */
struct JPara {
    int font;
    float size, before;
    Col c;
    const char *text;
    bool mirror;           /* drawn backwards, as mirror-writing */
};
const int JPMAX = 96;
JPara jpar[JPMAX];
int njpar;

void jp(int font, float size, Col c, const char *text, float before = 6)
{
    if (njpar >= JPMAX || !text || !text[0]) return;
    JPara &p = jpar[njpar++];
    p.font = font;
    p.size = size;
    p.c = c;
    p.text = g_frame.dup(text);
    p.before = before;
    p.mirror = false;
}

void jpf(int font, float size, Col c, float before, const char *fmt, ...)
{
    char buf[600];
    va_list ap;
    va_start(ap, fmt);
    rv_vfmt(buf, sizeof buf, fmt, ap);
    va_end(ap);
    jp(font, size, c, buf, before);
}

int note_font(const Note &nt)
{
    const char *fn = nt.rec->get_def("font", "roman");
    return rv_streq(fn, "script") ? FONT_SCRIPT : rv_streq(fn, "italic") ? FONT_ITALIC : rv_streq(fn, "gothic") ? FONT_GOTHIC : FONT_ROMAN;
}

const char *journal_who(int n, char *buf, int cap)
{
    if (game_knows(n)) {
        person_name(&S.npc[n].p, buf, cap);
        text_cap(buf);
        return buf;
    }
    return game_npc_label(n, buf, cap);
}

const char *opening_title(char *buf, int cap)
{
    TextCtx c;
    ctx_clear(&c, rv_hash2(S.ng.seed, 0x0be7u));
    if (S.open_thing >= 0) c.item = thing_name(S.open_thing);
    text_expand(buf, cap, "{Ashore|Come ashore|Cast up} on {island}", &c);
    text_cap(buf);
    return buf;
}

/* a ghost who passes for one of the living is not called a ghost here
 * until it has been found out */
bool journal_ghost(int n)
{
    int gf = ghost_form(n);
    return gf >= 0 && (gf != GF_SEEMING || (G.npc[n].flags & (NF_INTRO | NF_GLASS)));
}

void journal_list(int tab)
{
    njent = 0;
    char buf[240];
    switch (tab) {
    case JT_QUESTS:
        if (S.opening && S.open_goal >= 0) jadd(-1, opening_title(buf, sizeof buf), G.opened ? "done" : 0, false);
        for (int g = 0; g < S.ngoal; ++g) {
            const Goal &gl = S.goal[g];
            if (!gl.known) continue;
            jadd(g, goal_title(gl, buf, sizeof buf), gl.done ? "done" : 0, false);
        }
        break;
    case JT_PLACES:
        for (int i = 0; i < W.nplace && i < MAX_PLACES; ++i) {
            if (!G.visited[i]) continue;
            const Place &pl = W.place[i];
            rv_strcpy(buf, pl.name[0] ? pl.name : pl.type, sizeof buf);
            text_cap(buf);
            jadd(i, buf, pl.area > AREA_ISLAND ? "below" : 0, false);
        }
        break;
    case JT_LORE: {
        if (S.intro || S.motive) jadd(JL_WHY, "Why you came", 0, false);
        if (S.backstory[0] && S.backstory[0][0]) {
            int more = 0;
            for (int b = 1 + G.told; b < 3; ++b) more += S.backstory[b] && S.backstory[b][0];
            jadd(JL_PAST, "The island's past", more ? "more to learn" : 0, false);
        }
        for (int i = 0; i < S.nnote && i < MAX_NOTES; ++i) {
            if (!G.note_read[i]) continue;
            TextCtx c;
            note_ctx(i, &c);
            text_expand(buf, sizeof buf, S.note[i].rec->get_def("title", "A note"), &c);
            text_cap(buf);
            jadd(JL_NOTE + i, buf, 0, false);
        }
        break;
    }
    case JT_PEOPLE:
        for (int pass = 0; pass < 2; ++pass)
            for (int n = 0; n < S.nnpc; ++n) {
                bool met = (G.npc[n].flags & NF_MET) != 0;
                if (pass == 0 ? !met : (met || !game_knows(n))) continue;
                bool dead = (G.npc[n].flags & NF_DEAD) != 0;
                if (game_knows(n)) person_name(&S.npc[n].p, buf, sizeof buf);
                else rv_strcpy(buf, S.npc[n].arch->get_def("title", "a stranger"), sizeof buf);
                if (!game_knows(n) && ghost_hidden(n)) rv_strcpy(buf, "a faint light", sizeof buf);
                text_cap(buf);
                jadd(n, buf, dead ? "dead" : !met ? "not met" : 0, !met);
            }
        break;
    }
}

void journal_quest_detail(int id)
{
    char buf[240];
    if (id < 0) {
        jp(FONT_GOTHIC, 20, UI_GOLD, opening_title(buf, sizeof buf), 0);
        TextCtx c;
        ctx_clear(&c, rv_hash2(S.ng.seed, 0x0be7u));
        if (S.open_thing >= 0) c.item = thing_name(S.open_thing);
        if (S.opening) {
            text_expand(buf, sizeof buf, S.opening->get_def("task", "Look about you."), &c);
            text_cap(buf);
            jp(FONT_ROMAN, 14, UI_INK, buf, 10);
        }
        jp(FONT_ITALIC, 13, G.opened ? UI_GOLD : UI_DIM, G.opened ? "Done: it set you on your way." : "Under way.", 8);
        return;
    }
    if (id >= S.ngoal) return;
    const Goal &gl = S.goal[id];
    jp(FONT_GOTHIC, 20, UI_GOLD, goal_title(gl, buf, sizeof buf), 0);
    if (gl.done) {
        const char *t = gl.kind == G_LOVER ? "Speak with {lover.first}." :
                        gl.kind == G_BARGAIN ? "Go back and close the bargain." :
                        gl.kind == G_KEEPER ? "Go to the boat, and choose to stay." :
                        gl.kind == G_RESURRECT ? "Take {lover.first} with you, off the island." :
                        gl.kind == G_REST ? "Leave the island in peace." : 0;
        jp(FONT_ITALIC, 13, UI_GOLD, "Done.", 6);
        if (t) {
            TextCtx c;
            ctx_clear(&c, 1);
            text_expand(buf, sizeof buf, t, &c);
            jpf(FONT_ROMAN, 13, UI_INK, 4, "All that is left: %s", buf);
        }
    } else {
        jp(FONT_ITALIC, 13, UI_DIM, "Under way.", 6);
    }
    /* the steps done, the first done first (they lie deepest in the story) */
    int done[64], nd = 0;
    for (int d = 15; d >= 0; --d)
        for (int i = 0; i < S.nstep && nd < 64; ++i)
            if (S.step[i].goal == id && S.step[i].depth == d && step_is_done(i)) done[nd++] = i;
    jp(FONT_BOLD, 14, UI_INK, "What you have done", 14);
    if (!nd) jp(FONT_ITALIC, 13, UI_DIM, "Nothing yet.", 4);
    for (int k = 0; k < nd; ++k) {
        step_task(done[k], buf, sizeof buf);
        text_cap(buf);
        int pts = S.step[done[k]].points;
        if (pts > 0) jpf(FONT_ROMAN, 13, UI_INK, 4, "%s  (+%d)", buf, pts);
        else jp(FONT_ROMAN, 13, UI_INK, buf, 4);
    }
    if (gl.done) return;
    /* and what is next along each of its needs, as the tracker has it */
    int roots[9], nr = 0, shown[9], ns = 0;
    for (int i = 0; i < gl.nroot && nr < 8; ++i) roots[nr++] = gl.root[i];
    if (gl.final_step >= 0) {
        bool in = false;
        for (int i = 0; i < nr; ++i) in = in || roots[i] == gl.final_step;
        if (!in) roots[nr++] = gl.final_step;
    }
    for (int i = 0; i < nr; ++i) {
        int f = step_frontier(roots[i]);
        if (f < 0) continue;
        bool dup = false;
        for (int k = 0; k < ns; ++k) dup = dup || shown[k] == f;
        if (dup || (f == gl.final_step && ns > 0)) continue;
        if (!ns) jp(FONT_BOLD, 14, UI_INK, "What is still to do", 14);
        shown[ns++] = f;
        step_task(f, buf, sizeof buf);
        text_cap(buf);
        jp(FONT_ROMAN, 13, UI_DIM, buf, 4);
    }
}

void journal_place_detail(int i)
{
    if (i < 0 || i >= W.nplace) return;
    const Place &pl = W.place[i];
    char buf[240];
    rv_strcpy(buf, pl.name[0] ? pl.name : pl.type, sizeof buf);
    text_cap(buf);
    jp(FONT_GOTHIC, 20, UI_GOLD, buf, 0);
    if (pl.rec) {
        TextCtx c;
        ctx_clear(&c, rv_hash2(S.ng.seed, (u32)i * 13u));
        if (pl.rec->has("look")) jp(FONT_ROMAN, 14, UI_INK, rec_text(pl.rec, "look", &c), 8);
    }
    int k = 0;
    for (int n = 0; n < S.nnpc; ++n) {
        if (S.npc[n].place != i || !(G.npc[n].flags & NF_MET)) continue;
        if (!k++) jp(FONT_BOLD, 14, UI_INK, "Who keeps to it", 14);
        journal_who(n, buf, sizeof buf);
        jp(FONT_ROMAN, 13, UI_INK, buf, 4);
    }
}

void journal_lore_detail(int id)
{
    TextCtx c;
    if (id == JL_WHY) {
        jp(FONT_GOTHIC, 20, UI_GOLD, "Why you came", 0);
        char sub[160];
        rv_fmt(sub, sizeof sub, "%s, %s %d", S.island, S.month, S.year);
        text_cap(sub);
        jp(FONT_ITALIC, 13, UI_DIM, sub, 4);
        ctx_clear(&c, rv_hash2(S.ng.seed, 0x1a7u));
        if (S.open_thing >= 0) c.item = thing_name(S.open_thing);
        if (S.intro) jp(FONT_ROMAN, 14, UI_INK, text_frame(S.intro, &c), 10);
        if (S.season_line) jp(FONT_ROMAN, 14, UI_INK, text_frame(S.season_line, &c), 10);
        if (S.motive) jp(FONT_ROMAN, 14, UI_INK, text_frame(S.motive, &c), 10);
        return;
    }
    if (id == JL_PAST) {
        jp(FONT_GOTHIC, 20, UI_GOLD, "The island's past", 0);
        ctx_clear(&c, rv_hash2(S.ng.seed, 0x1a7u));
        if (S.backstory[0]) jp(FONT_ROMAN, 14, UI_INK, text_frame(S.backstory[0], &c), 10);
        for (int b = 1; b <= G.told && b < 3; ++b)
            if (S.backstory[b] && S.backstory[b][0]) jp(FONT_ROMAN, 14, UI_INK, text_frame(S.backstory[b], &c), 10);
        if (G.told < 2 && S.backstory[1 + G.told] && S.backstory[1 + G.told][0])
            jp(FONT_ITALIC, 13, UI_DIM, "The islanders know more of it, if you ask them about the island.", 12);
        return;
    }
    int ni = id - JL_NOTE;
    if (ni < 0 || ni >= S.nnote) return;
    const Note &nt = S.note[ni];
    note_ctx(ni, &c);
    char title[200];
    text_expand(title, sizeof title, nt.rec->get_def("title", ""), &c);
    jp(FONT_ITALIC, 17, UI_GOLD, title, 0);
    bool backwards = nt.mirror && !(G.note_read[ni] & 2);
    if (nt.mirror)
        jp(FONT_ITALIC, 13, UI_DIM, backwards ? "Written backwards, right to left. You have not yet read it in a glass."
                                              : "Written backwards; read in the glass.", 6);
    int font = note_font(nt);
    int nl = nt.rec->count("text");
    for (int i = 0; i < nl; ++i) {
        char p[800];
        text_expand(p, sizeof p, nt.rec->get("text", i), &c);
        jp(font, font == FONT_SCRIPT ? 16 : 14, UI_INK, p, i ? 10 : 12);
        if (backwards && njpar > 0) jpar[njpar - 1].mirror = true;
    }
}

void journal_person_detail(int n)
{
    if (n < 0 || n >= S.nnpc) return;
    const Npc &np = S.npc[n];
    const NpcRt &r = G.npc[n];
    bool met = (r.flags & NF_MET) != 0, dead = (r.flags & NF_DEAD) != 0;
    char buf[240];
    journal_who(n, buf, sizeof buf);
    char *paren = 0;
    for (char *q = buf; *q; ++q) if (q[0] == ' ' && q[1] == '(') paren = q;
    if (paren) *paren = 0;      /* "(dead)" is said below */
    jp(FONT_GOTHIC, 18, UI_GOLD, buf, 0);
    if (game_knows(n) && met) {
        rv_strcpy(buf, np.arch->get_def("title", ""), sizeof buf);
        text_cap(buf);
        jp(FONT_ITALIC, 13, UI_DIM, buf, 4);
    }
    if (!met) {
        jp(FONT_ITALIC, 13, UI_DIM, "You have heard the name, but not met them.", 10);
    }
    bool ghost = journal_ghost(n);
    if (dead) jp(FONT_ROMAN, 13, UI_RED, "Dead.", 10);
    else if (met && ghost) {
        if (np.p.died > 0 && game_knows(n)) jpf(FONT_ROMAN, 13, UI_INK, 10, "A ghost: in life, %d to %d.", np.p.born, np.p.died);
        else jp(FONT_ROMAN, 13, UI_INK, "A ghost.", 10);
    } else if (met && np.state == NS_UNDEAD) jp(FONT_ROMAN, 13, UI_INK, "Neither living nor dead.", 10);
    else if (met && np.p.age > 0 && np.state == NS_LIVING) jpf(FONT_ROMAN, 13, UI_INK, 10, "About %d years old.", ((np.p.age + 2) / 5) * 5);
    if (met && !dead) {
        /* where the player stands with them, as the console last told it */
        int lv = npc_stand_level(n);
        static const char *const HOW[7] = {
            "They count you an enemy.", "They bear you ill will.", "They do not trust you.", "Civil to you, and no more.",
            "Cordial towards you.", "Well disposed towards you.", "Firmly on your side.",
        };
        char w[24];
        rv_strcpy(w, stand_word(lv), sizeof w);
        text_cap(w);
        jpf(FONT_ROMAN, 13, stand_col(lv), 6, "Standing: %s. %s", w, HOW[lv]);
        const char *lw = love_word(n);
        if (lw) jpf(FONT_ROMAN, 13, love_col(love_of(n)), 2, "Love: %s.", lw);
        if (lv >= 5 && npc_attitude(n) == ATT_AFFECTION && !(r.flags & NF_ANGRY) && love_of(n) < LV_FOND) jp(FONT_ITALIC, 13, UI_GOLD, "Fond of you.", 2);
        if (r.flags & NF_WARY) jp(FONT_ITALIC, 13, UI_DIM, "They have you down for a trickster.", 2);
        int f = npc_fac(n);
        if (f >= 0) {
            int fl = stand_level(G.stand[f]);
            if (fl != 3) {
                char fl_[40];
                rv_strcpy(fl_, fac_label(f), sizeof fl_);
                if (fl_[0] >= 'A' && fl_[0] <= 'Z') fl_[0] = (char)(fl_[0] + 32);
                jpf(FONT_ITALIC, 12, UI_DIM, 2, "(With %s as a whole, your standing is %s.)", fl_, stand_word(fl));
            }
        }
    }
    int home = np.place;
    if (home >= 0 && home < W.nplace && home < MAX_PLACES && G.visited[home] && met) {
        const Place &pl = W.place[home];
        jpf(FONT_ROMAN, 13, UI_INK, 6, "%s %s.", ghost ? "Haunts" : dead ? "Was to be found at" : "Keeps to", pl.name[0] ? pl.name : pl.type);
    }
}

/* the still likeness of a place, framed */
void journal_place_view(int i, float x, float y, float w, float h)
{
    bool below = W.place[i].area > AREA_ISLAND;
    if (below) g_draw.rect(x, y, w, h, col(0.02f, 0.02f, 0.02f, 1));
    else g_draw.rect_grad(x, y, w, h, col(0.50f, 0.58f, 0.70f, 1), col(0.72f, 0.71f, 0.66f, 1));
    g_draw.flush();
    plat_clear(0, 0, 0, 0, 1);
    game_draw_place(i, (int)x, (int)y, (int)w, (int)h, g_app.w, g_app.h);
    plat_viewport(0, 0, g_app.w, g_app.h);
    plat_camera(M4::identity().m, g_draw.proj.m);
    g_draw.frame(x, y, w, h, 1, UI_EDGE);
}

void draw_journal()
{
    if (!H.win_journal) return;
    float s = SC();
    float x = wb[WIN_JOURNAL].x, y = wb[WIN_JOURNAL].y, jw = wb[WIN_JOURNAL].w, jh = wb[WIN_JOURNAL].h;
    win_panel(x, y, jw, jh);
    win_title_hint(WIN_JOURNAL);
    ui_heading(x + jw * 0.5f, y + 12 * s, 22 * s, "Journal", ALIGN_CENTER);
    if (ui_button(UI_ID(0) + (11 << 24), x + jw - 30 * s, y + 8 * s, 20 * s, 20 * s, "x", BTN_SMALL)) {
        win_show(WIN_JOURNAL, false);
        return;
    }
    static const char *const TABS[JT_COUNT] = {"Quests", "Places", "Lore", "People"};
    int tab = ui_tabs(UI_ID(1) + (11 << 24), x + 16 * s, y + 44 * s, jw - 32 * s, TABS, JT_COUNT, H.jtab);
    if (tab != H.jtab) H.jtab = tab;
    tab = H.jtab < 0 || H.jtab >= JT_COUNT ? 0 : H.jtab;
    journal_list(tab);
    /* the chosen entry, kept by its id; the first when it is gone */
    int sel = -1;
    for (int i = 0; i < njent; ++i)
        if (jent[i].id == H.jsel[tab]) sel = i;
    if (sel < 0 && njent) { sel = 0; H.jsel[tab] = jent[0].id; }
    float top = y + 82 * s, bottom = y + jh - 16 * s;
    float lx = x + 16 * s, lw = rv_clampf(jw * 0.36f, 180 * s, 280 * s);
    float dx = lx + lw + 14 * s, dw = x + jw - 16 * s - dx;
    g_draw.rect(dx - 8 * s, top, 1, bottom - top, col(UI_EDGE.r, UI_EDGE.g, UI_EDGE.b, 0.6f));
    /* the list */
    float row = 24 * s, lh = bottom - top;
    if (!njent) {
        static const char *const NONE[JT_COUNT] = {"No quests yet.", "Nowhere yet.", "Nothing learned yet.", "No one yet."};
        g_draw.text(FONT_ITALIC, lx + 4 * s, top + 4 * s, 13 * s, UI_DIM, NONE[tab]);
        return;
    }
    float *ls = &H.jlist_scroll[tab];
    float ly = ui_scroll_begin(UI_ID(2) + (11 << 24), lx, top, lw, lh, njent * row, ls);
    g_draw.clip(lx, top, lw - 8 * s, lh);
    for (int i = 0; i < njent; ++i) {
        float ry = ly + i * row;
        if (ry + row < top || ry > bottom) continue;
        const JEntry &e = jent[i];
        bool over = ui_hover(lx, rv_max(ry, top), lw - 8 * s, rv_min(ry + row, bottom) - rv_max(ry, top));
        if (i == sel) g_draw.rect(lx, ry + 1 * s, lw - 8 * s, row - 2 * s, col(0.40f, 0.30f, 0.16f, 0.75f));
        else if (over) g_draw.rect(lx, ry + 1 * s, lw - 8 * s, row - 2 * s, col(0.25f, 0.20f, 0.14f, 0.6f));
        float tagw = 0;
        if (e.tag) {
            tagw = g_draw.text_width(FONT_ITALIC, 10 * s, e.tag) + 8 * s;
            g_draw.text(FONT_ITALIC, lx + lw - 14 * s, ry + 7 * s, 10 * s, rv_streq(e.tag, "dead") ? UI_RED : UI_GOLD, e.tag, ALIGN_RIGHT);
        }
        Col c = e.dim ? UI_DIM : i == sel ? UI_GOLD : UI_INK;
        g_draw.text_fit(FONT_ROMAN, lx + 6 * s, ry + 5 * s, 13 * s, lw - 24 * s - tagw, c, e.label);
        if (over && i != sel && ui_clicked(lx, rv_max(ry, top), lw - 8 * s, rv_min(ry + row, bottom) - rv_max(ry, top))) {
            H.jsel[tab] = e.id;
            sel = i;
            g_ui.took_click = true;
            ui_sound(UIS_PRESS);
        }
    }
    g_draw.unclip();
    ui_scroll_end();
    if (sel < 0) return;
    int id = jent[sel].id;
    int key = tab * 100000 + id;
    if (H.jtext_for != key) { H.jtext_for = key; H.jtext_scroll = 0; }
    /* the likeness above the text, for a place or a person */
    njpar = 0;
    float tx = dx, ty = top, tw = dw, th = bottom - top;
    if (tab == JT_PLACES) {
        float ph = rv_min(th * 0.5f, dw * 0.56f);
        journal_place_view(id, dx, top, dw, ph);
        ty = top + ph + 10 * s;
        th = bottom - ty;
        journal_place_detail(id);
    } else if (tab == JT_PEOPLE) {
        float pw = rv_min(150 * s, dw * 0.42f), ph = pw * 1.2f;
        if (G.npc[id].flags & NF_MET) draw_portrait(id, dx, top, pw, ph, true);
        else {
            g_draw.rect(dx, top, pw, ph, col(0.04f, 0.035f, 0.03f, 0.9f));
            g_draw.frame(dx, top, pw, ph, 1, UI_EDGE);
            g_draw.text(FONT_GOTHIC, dx + pw * 0.5f, top + ph * 0.5f - 16 * s, 32 * s, UI_DIM, "?", ALIGN_CENTER);
        }
        tx = dx + pw + 14 * s;
        tw = dx + dw - tx;
        journal_person_detail(id);
    } else if (tab == JT_QUESTS) {
        journal_quest_detail(id);
    } else {
        journal_lore_detail(id);
    }
    /* the text, scrolled when it runs long */
    float tot = 0;
    for (int i = 0; i < njpar; ++i)
        tot += (i ? jpar[i].before * s : 0) + g_draw.wrap_height(jpar[i].font, jpar[i].size * s, tw - 12 * s, jpar[i].text, 1.45f);
    float yy = ui_scroll_begin(UI_ID(3) + (11 << 24), tx, ty, tw, th, tot + 6 * s, &H.jtext_scroll);
    g_draw.clip(tx, ty, tw - 8 * s, th);
    for (int i = 0; i < njpar; ++i) {
        const JPara &p = jpar[i];
        if (i) yy += p.before * s;
        float hh = g_draw.wrap_height(p.font, p.size * s, tw - 12 * s, p.text, 1.45f);
        if (yy + hh >= ty && yy <= ty + th) {
            if (p.mirror) g_draw.mirror(tx + (tw - 12 * s) * 0.5f);
            g_draw.text_wrap(p.font, tx, yy, p.size * s, tw - 12 * s, p.c, p.text, 1.45f);
            if (p.mirror) g_draw.mirror(0);
        }
        yy += hh;
    }
    g_draw.unclip();
    ui_scroll_end();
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
        G.cam_pitch += g_in.dmy * 0.005f * sens * (g_set.invert_y ? -1.0f : 1.0f);
    }
    G.cam_pitch = rv_clampf(G.cam_pitch, -0.5f, 1.35f);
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
    float tw = toolbar_w();
    float near = (g_in.mx > g_app.w - tw - 20 * s && g_in.my > g_app.h - 120 * s) ? 1.0f : 0.0f;
    if (g_set.autohide && H.idle > 5.0f && near < 0.5f && !H.win_char && !H.win_inv && !H.win_journal) return;
    float bh = 24 * s, x = g_app.w - tw, y = g_app.h - bh - 10 * s;
    (void)bottom;
    overlay(x, y, tw, bh);
    static const char *const LABEL[TB_N] = {"Character", "Inventory", "Journal", "Map", "Tasks", "Menu"};
    static const char *const TIP[TB_N] = {"C: who you are, and what you wear and carry ready", "I: everything you carry",
                                          "J: what you have done, the places you have been, what you have learned, and whom you have met",
                                          "M", "T: show or hide what must be done", "Escape"};
    bool on[TB_N] = {H.win_char, H.win_inv, H.win_journal, H.map, g_set.tracker, false};
    float bx = x;
    for (int i = 0; i < TB_N; ++i) {
        u32 id = UI_ID(i) + (7 << 24);
        float bw = TB_W[i] * s;
        if (on[i]) g_draw.rect(bx - 1 * s, y + bh + 1 * s, bw + 2 * s, 2 * s, col(0.85f, 0.7f, 0.35f, 0.85f));
        if (ui_button(id, bx, y, bw, bh, LABEL[i], BTN_SMALL)) {
            switch (i) {
            case 0: win_toggle(WIN_CHAR); break;
            case 1: win_toggle(WIN_INV); break;
            case 2: win_toggle(WIN_JOURNAL); break;
            case 3: win_toggle(WIN_MAP); break;
            case 4: win_toggle(WIN_TRACKER); break;
            default: app_open_menu(MP_MAIN); break;
            }
        }
        ui_tooltip(id, TIP[i]);
        bx += bw + TB_GAP * s;
    }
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

/* each frame, before anything is drawn: where the windows are, which is
 * in front under the pointer, and a window being dragged */
void windows_begin()
{
    float s = SC();
    if (!L_loaded) layout_load();
    for (int i = 0; i < nov; ++i) ov_prev[i] = ov[i];
    nov_prev = nov;
    nov = 0;
    float cw = CHARWIN_W * s, ch = 500 * s;
    float cy = rv_max(64 * s, (g_app.h - ch) * 0.5f - 24 * s);
    if (cy + ch > g_app.h - 80 * s) cy = rv_max(8 * s, g_app.h - 80 * s - ch);
    win_place(WIN_CHAR, cw, ch, 16 * s, cy);
    float iw, ih;
    invwin_size(&iw, &ih);
    win_place(WIN_INV, iw, ih, g_app.w - iw - 16 * s, rv_max(8 * s, g_app.h - ih - 48 * s));
    float jw, jh;
    journal_size(&jw, &jh);
    /* between the other two when there is room, else across the middle */
    float jx0 = (16 + CHARWIN_W + 12) * s, jx1 = g_app.w - iw - 28 * s;
    float jx = jx1 - jx0 >= jw ? jx0 + (jx1 - jx0 - jw) * 0.5f : (g_app.w - jw) * 0.5f;
    win_place(WIN_JOURNAL, jw, jh, jx, rv_max(12 * s, (g_app.h - jh) * 0.5f - 24 * s));
    float mw, mh;
    map_size(&mw, &mh);
    win_place(WIN_MAP, mw, mh, (g_app.w - mw) * 0.5f, (g_app.h - mh) * 0.5f);
    float tw = 308 * s, th = rv_max(TRK_HEAD * s + 30 * s, H.trk_h);
    win_place(WIN_TRACKER, tw, th, g_app.w - tw - 8 * s, 144 * s);
    if (!H.trk_h) wb[WIN_TRACKER].on = false;
    /* the front window under the pointer, unless something is drawn over it */
    float mx = g_in.mx, my = g_in.my;
    mouse_win = -1;
    bool covered = G.popup != POP_NONE;
    for (int i = 0; i < nov_prev; ++i)
        if (in_box(ov_prev[i], mx, my)) covered = true;
    if (covered) mouse_win = -2;
    else
        for (int i = WIN_NWIN - 1; i >= 0 && mouse_win == -1; --i)
            if (in_box(wb[zord[i]], mx, my)) mouse_win = zord[i];
    /* a window being dragged by its title */
    if (drag_win >= 0) {
        if (g_in.btn[MB_LEFT]) {
            Box &b = wb[drag_win];
            b.x = rv_clampf(mx - drag_dx, 0, rv_max(0.0f, g_app.w - b.w));
            b.y = rv_clampf(my - drag_dy, 0, rv_max(0.0f, g_app.h - b.h));
            L.x[drag_win] = b.x / s;
            L.y[drag_win] = b.y / s;
            L.set[drag_win] = true;
        } else {
            drag_win = -1;
            layout_save();
        }
        g_ui.over_next = true;
    } else if (g_in.bpress[MB_LEFT] && G.popup == POP_NONE) {
        int k = mouse_win;
        if (k >= 0) {
            win_front(k);
            const Box &b = wb[k];
            if (my < b.y + TITLE_H * s && mx < b.x + b.w - 40 * s) drag_win = k;
        } else if (k == -1 && wb[WIN_TRACKER].on) {
            const Box &b = wb[WIN_TRACKER];
            if (mx >= b.x && mx < b.x + b.w - 26 * s && my >= b.y && my < b.y + TRK_HEAD * s) drag_win = WIN_TRACKER;
        }
        if (drag_win >= 0) {
            drag_dx = mx - wb[drag_win].x;
            drag_dy = my - wb[drag_win].y;
            g_ui.took_click = true;
            g_ui.over_next = true;
        }
    }
    /* a press on a thing becomes a drag once the pointer moves */
    if (!g_in.btn[MB_LEFT] && !g_in.brelease[MB_LEFT]) H.drag_cand = -1;
    if (H.drag_thing < 0 && H.drag_cand >= 0 && g_in.btn[MB_LEFT] && g_in.dragged[MB_LEFT] && G.popup == POP_NONE) {
        H.drag_thing = H.drag_cand;
        H.drag_cand = -1;
        G.held = -1;
        ui_sound(UIS_PICK);
    }
    if (H.drag_thing >= 0 && !game_has_thing(H.drag_thing)) H.drag_thing = -1;
    game_bar_fix();
}

/* a thing let go: on the bar (put there, or moved along it), in the bag
 * window (taken off the bar, or used with the thing it falls on), on one
 * of the character's places, or on something in the world (used on it) */
void drag_finish()
{
    if (H.drag_thing < 0 || !g_in.brelease[MB_LEFT]) return;
    int t = H.drag_thing;
    H.drag_thing = -1;
    float mx = g_in.mx, my = g_in.my;
    g_ui.took_click = true;
    if (mouse_win == WIN_INV) {
        /* from the bar: off it, back in the bag; from the bag onto another
         * thing there: the two used together */
        if (H.drag_from == DRAG_BAR) { game_bar_take(t); ui_sound(UIS_DROP); }
        else if (inv_hover >= 0 && inv_hover != t) { game_combine(t, inv_hover); ui_sound(UIS_DROP); }
        return;
    }
    if (mouse_win == WIN_CHAR) {
        for (int k = 0; k < SLOT_COUNT && H.cslots_drawn; ++k) {
            if (k != SLOT_HAND && k != SLOT_WORN) continue;
            if (mx >= H.cslot_x[k] && mx < H.cslot_x[k] + H.cslot_sl && my >= H.cslot_y[k] && my < H.cslot_y[k] + H.cslot_sl) {
                slot_put(k, t);
                return;
            }
        }
        ui_sound(UIS_DENY);
        return;
    }
    if (mouse_win != -1) { ui_sound(UIS_DENY); return; }
    if (H.bar_drawn && my >= H.bar_y && my < H.bar_y + H.bar_sl) {
        for (int i = 0; i < H.bar_shown; ++i) {
            float x = H.bar_x0 + i * H.bar_step;
            if (mx >= x && mx < x + H.bar_sl) {
                game_bar_put(t, H.bar_first + i);
                ui_sound(UIS_DROP);
                return;
            }
        }
    }
    if (g_ui.over) return;     /* let go over some other panel: nothing */
    /* on something in the world: use it there */
    Pick p = game_pick(mx, my, g_app.w, g_app.h);
    if (p.hs >= 0 || p.npc >= 0) game_act(V_USE, p.hs, p.npc, t);
}

void hud_layout_reset()
{
    rv_memset(&L, 0, sizeof L);
    L_loaded = true;
    plat_store_delete("ui");
    static const int Z0[WIN_NWIN] = {WIN_CHAR, WIN_INV, WIN_JOURNAL, WIN_MAP};
    for (int k = 0; k < WIN_NWIN; ++k) zord[k] = Z0[k];
    drag_win = -1;
    H.inv2_first = 0;
    g_set.tracker = true;
}

void hud_reset()
{
    rv_memset(&H, 0, sizeof H);
    H.ctx = CTX_NONE;
    H.c_hs = H.c_npc = H.c_thing = -1;
    H.drag_cand = H.drag_thing = -1;
    drag_win = -1;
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
            int front = -1;
            for (int i = 0; i < WIN_NWIN; ++i)
                if (win_is_open(zord[i])) front = zord[i];
            if (H.drag_thing >= 0) { H.drag_thing = H.drag_cand = -1; }
            else if (H.ctx != CTX_NONE) H.ctx = CTX_NONE;
            else if (front >= 0) win_show(front, false);     /* the front window first */
            else if (G.held >= 0) G.held = -1;
            else if (G.dlg.open) G.dlg.open = false;
            else if (G.popup == POP_EXAMINE || G.popup == POP_NOTE || G.popup == POP_CODE || G.popup == POP_SCENE) { /* the panel's own button */ }
            else if (G.popup == POP_NONE) app_open_menu(MP_MAIN);
            g_ui.key_used = true;
        }
        if (G.popup == POP_NONE && !G.dlg.open) {
            if (g_in.pressed['T']) win_toggle(WIN_TRACKER);
            if (g_in.pressed['M']) win_toggle(WIN_MAP);
            if (g_in.pressed['C']) win_toggle(WIN_CHAR);
            if (g_in.pressed['I']) win_toggle(WIN_INV);
            if (g_in.pressed['J']) win_toggle(WIN_JOURNAL);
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
    windows_begin();
    world_input(dt);
    draw_barks();
    float inv_top;
    draw_effects();
    /* under the windows: hears the pointer only where no window is */
    g_ui.mute = mouse_win != -1 || drag_win >= 0;
    H.bar_drawn = H.cslots_drawn = false;
    draw_inventory(&inv_top);
    draw_messages(inv_top);
    draw_tracker();
    draw_clock();
    /* the windows, back to front */
    for (int i = 0; i < WIN_NWIN; ++i) {
        int k = zord[i];
        if (!win_is_open(k)) continue;
        win_mute(k);
        switch (k) {
        case WIN_CHAR: draw_charwin(); break;
        case WIN_INV: draw_invwin(); break;
        case WIN_JOURNAL: draw_journal(); break;
        default: draw_map(); break;
        }
        g_draw.flush();
    }
    g_ui.mute = drag_win >= 0;
    draw_toolbar(inv_top);
    g_ui.mute = false;
    draw_dialog();
    switch (G.popup) {
    case POP_INTRO: popup_intro(); break;
    case POP_EXAMINE: popup_examine(); break;
    case POP_SCENE: popup_scene(); break;
    case POP_NOTE: popup_note(); break;
    case POP_CODE: popup_code(); break;
    case POP_ENDING: popup_ending(); break;
    default: break;
    }
    draw_context();
    draw_hover();
    drag_finish();
    if (G.held >= 0 && G.popup == POP_NONE) {
        hud_icon(thing_model(G.held), g_in.mx + 6 * s, g_in.my + 6 * s, 40 * s, H.spin, 0.85f);
    }
    if (H.drag_thing >= 0) hud_icon(thing_model(H.drag_thing), g_in.mx - 20 * s, g_in.my - 20 * s, 44 * s, H.spin, 0.9f);
}
