/* Revenant Risen: the application: what the platform calls, the title, the
 * menus (New, Load, Save, Character, Settings, Help, About) and the
 * character designer.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_app.h"
#include "rv_version.h"
#include "rv_life.h"
#include "rv_karma.h"
#include "rv_love.h"
#include "rv_visit.h"
#include "rv_ui.h"
#include "rv_model.h"
#include "rv_audio.h"

App g_app;

namespace {

Sky title_sky;
MB title_mb;
bool title_mb_ok;
CharModel preview;
bool preview_ok;
Character edit;            /* the character being designed */
int design_tab;            /* the look, or the calling and nature */
float preview_yaw;
float set_scroll;
int confirm_slot = -1;
float help_scroll;

const char *const DIFF[] = {"Easy", "Normal", "Hard"};
const char *const SIZE[] = {"Small", "Middling", "Large"};

void seed_to_text()
{
    rv_fmt(g_app.seed_txt, sizeof g_app.seed_txt, "%u", g_app.ng.seed);
}

u32 text_to_seed(const char *s)
{
    u32 v = 0;
    bool any = false;
    for (; *s; ++s) {
        if (rv_isdigit(*s)) { v = v * 10u + (u32)(*s - '0'); any = true; }
    }
    return any ? v : plat_entropy();
}

/* ------------------------------------------------------------ the title */

void draw_title_backdrop(float dt)
{
    int w = g_app.w, h = g_app.h;
    if (!title_mb_ok) { title_mb.init(&g_perm, 3000, 9000); title_mb_ok = true; }
    title_sky.hour = 18.55f + 0.1f * rv_sin(g_app.t * 0.02f);
    title_sky.weather = WX_CLEAR;
    title_sky.fog_scale = 1.0f;
    title_sky.moon_phase = 4;
    title_sky.update(dt, 1887u);
    V3 eye = v3(0, 2, 0);
    float yaw = g_app.t * 0.01f;
    M4 view = M4::lookat(eye, eye + v3(rv_sin(yaw), 0.12f, rv_cos(yaw)), v3(0, 1, 0));
    M4 proj = M4::perspective(55.0f * RV_DEG, (float)w / (float)(h > 0 ? h : 1), 0.5f, 3000.0f);
    plat_viewport(0, 0, w, h);
    plat_clear(title_sky.L.fog[0], title_sky.L.fog[1], title_sky.L.fog[2], 1, 1);
    plat_camera(view.m, proj.m);
    plat_lights(&title_sky.L);
    title_mb.dyn_begin(RV_UNLIT | RV_NOFOG | RV_NODEPTH | RV_BLEND);
    title_sky.draw(title_mb, eye);
    title_mb.dyn_end();
    /* the sea, and an island on it */
    g_draw.begin(w, h);
    float hy = h * 0.5f - h * 0.06f;
    Col sea_top = col(title_sky.L.fog[0] * 0.55f, title_sky.L.fog[1] * 0.6f, title_sky.L.fog[2] * 0.7f, 1);
    g_draw.rect_grad(0, hy, (float)w, h - hy, sea_top, col(0.01f, 0.015f, 0.025f, 1));
    /* glints */
    for (int i = 0; i < 60; ++i) {
        u32 r = rv_hash2(1887u, (u32)i);
        float gx = rv_hashf(r) * w, gy = hy + 4 + rv_hashf(rv_hash32(r)) * (h - hy) * 0.5f;
        float a = 0.08f + 0.12f * rv_sin(g_app.t * (0.5f + rv_hashf(r ^ 77u)) + i);
        if (a > 0) g_draw.rect(gx, gy, 18.0f * g_draw.ui * (0.5f + rv_hashf(r ^ 5u)), 1.2f, col(0.8f, 0.8f, 0.9f, a));
    }
    /* the island's shape, with a broken spire and a lit window */
    Col land = col(0.02f, 0.025f, 0.03f, 1);
    float ix = w * 0.62f, iw = w * 0.42f, ih = h * 0.11f;
    const int N = 24;
    float px = ix - iw * 0.5f, py = hy;
    for (int i = 1; i <= N; ++i) {
        float t = (float)i / N;
        float x = ix - iw * 0.5f + iw * t;
        float bump = rv_sin(t * RV_PI);
        float y = hy - ih * (bump * bump * (0.7f + 0.3f * rv_sin(t * 17.0f)) + (t > 0.55f && t < 0.62f ? 0.35f : 0));
        if (i == N) y = hy;
        g_draw.quad(px, hy + 1, px, py, x, y, x, hy + 1, land);
        px = x; py = y;
    }
    float sx = ix + iw * 0.08f, sy = hy - ih * 1.0f;
    g_draw.rect(sx - 6 * g_draw.ui, sy, 12 * g_draw.ui, ih * 0.5f, land);
    g_draw.tri(sx - 7 * g_draw.ui, sy, sx + 7 * g_draw.ui, sy, sx + 1 * g_draw.ui, sy - ih * 0.7f, land);
    float flick = 0.7f + 0.3f * rv_sin(g_app.t * 3.1f) * rv_sin(g_app.t * 1.7f);
    g_draw.rect(ix - iw * 0.18f, hy - ih * 0.45f, 3 * g_draw.ui, 4 * g_draw.ui, col(1.0f, 0.75f, 0.35f, flick));
    g_draw.flush();
}

/* ------------------------------------------------------------ the pages */

float PW() { return 560 * g_ui.s; }

/* the pause menu put away, back to the island */
void menu_close()
{
    if (g_app.page != MP_NONE && g_app.state == AS_PLAY) ui_sound(UIS_CLOSE);
    g_app.page = MP_NONE;
}

void page_frame(float pw, float ph, float *x, float *y)
{
    *x = (g_app.w - pw) * 0.5f;
    *y = (g_app.h - ph) * 0.5f;
    ui_panel(*x, *y, pw, ph);
}

bool back_button(float x, float y)
{
    float s = g_ui.s;
    return ui_button(UI_ID(0), x, y, 120 * s, 30 * s, "Back") || g_in.pressed[KEY_ESC];
}

void main_page()
{
    float s = g_ui.s;
    bool ingame = g_app.state == AS_PLAY && g_game.active;
    bool can_save = ingame && !g_game.over;
    const char *items[9];
    int ids[9], n = 0;
    if (ingame) { items[n] = "Return to the Island"; ids[n++] = 99; }
    items[n] = "New"; ids[n++] = MP_NEW;
    items[n] = "Load"; ids[n++] = MP_LOAD;
    if (can_save) { items[n] = "Save"; ids[n++] = MP_SAVE; }
    items[n] = "Character"; ids[n++] = MP_CHAR;
    items[n] = "Settings"; ids[n++] = MP_SETTINGS;
    items[n] = "Help"; ids[n++] = MP_HELP;
    items[n] = "About"; ids[n++] = MP_ABOUT;
    bool title = g_app.state == AS_TITLE;
    float head = title ? 30 * s : 150 * s;
    float bh = 44 * s, pw = (title ? 380 : 460) * s, ph = head + n * bh;
    float x = (g_app.w - pw) * 0.5f, y = (g_app.h - ph) * 0.5f;
    if (title) { x = g_app.w * 0.06f + 20 * s; y = g_app.h * 0.5f - ph * 0.5f + 40 * s; }
    ui_panel(x, y, pw, ph);
    if (!title) {
        ui_heading(x + pw * 0.5f, y + 26 * s, 34 * s, "Revenant", ALIGN_CENTER);
        g_draw.text(FONT_ITALIC, x + pw * 0.5f, y + 70 * s, 17 * s, UI_DIM, "Risen", ALIGN_CENTER);
        ui_rule(x + 30 * s, y + 104 * s, pw - 60 * s);
    }
    float by = y + (title ? 14 * s : 120 * s);
    for (int i = 0; i < n; ++i) {
        if (ui_button(UI_ID(i), x + 20 * s, by, pw - 40 * s, bh - 4 * s, items[i], BTN_MENU)) {
            if (ids[i] == 99) menu_close();
            else if (ids[i] == MP_NEW && !g_char_exists) app_open_menu(MP_CHAR), g_app.new_after_char = true;
            else app_open_menu(ids[i]);
        }
        by += bh;
    }
    if (g_in.pressed[KEY_ESC] && ingame && !g_ui.key_used) menu_close();
}

void new_page()
{
    float s = g_ui.s;
    float pw = PW(), ph = 554 * s, x, y;      /* room for a calling that takes two lines */
    page_frame(pw, ph, &x, &y);
    ui_heading(x + pw * 0.5f, y + 22 * s, 28 * s, "A New Island", ALIGN_CENTER);
    float lx = x + 36 * s, lw = pw - 72 * s, ly = y + 80 * s;
    g_draw.text(FONT_ROMAN, lx, ly + 5 * s, 15 * s, UI_INK, "Seed");
    ui_field(UI_ID(0), lx + lw * 0.42f, ly, lw * 0.58f - 130 * s, g_app.seed_txt, 11, true);
    if (ui_button(UI_ID(1), lx + lw - 120 * s, ly, 120 * s, 26 * s, "Random")) {
        g_app.ng.seed = plat_entropy() % 1000000000u;
        seed_to_text();
    }
    ly += 44 * s;
    ui_choice(UI_ID(2), lx, ly, lw, "Difficulty", DIFF, 3, &g_app.ng.difficulty);
    ly += 34 * s;
    ui_choice(UI_ID(3), lx, ly, lw, "Island", SIZE, 3, &g_app.ng.size);
    ly += 34 * s;
    /* themes and regions: "chosen by the seed" first */
    const Rec *const *th;
    int nth = db_recs("theme", &th);
    const char *tn[40];
    int k = 0;
    tn[k++] = "As the seed wills";
    for (int i = 0; i < nth && k < 40; ++i) tn[k++] = th[i]->get_def("title", th[i]->id);
    int cur = g_app.ng.theme + 1;
    if (ui_choice(UI_ID(4), lx, ly, lw, "Story", tn, k, &cur)) g_app.ng.theme = cur - 1;
    ly += 34 * s;
    const Rec *const *rg;
    int nrg = db_recs("region", &rg);
    /* Europe or North America; a coast chosen below settles it, and the
     * coasts offered are those of the continent chosen here */
    static const char *const CONT[] = {"As the seed wills", "Europe", "North America"};
    cur = g_app.ng.continent >= 0 && g_app.ng.continent <= 1 ? g_app.ng.continent + 1 : 0;
    if (ui_choice(UI_ID(10), lx, ly, lw, "Continent", CONT, 3, &cur)) {
        g_app.ng.continent = cur - 1;
        if (g_app.ng.region >= 0 && g_app.ng.region < nrg && g_app.ng.continent >= 0 &&
            rv_streq(rg[g_app.ng.region]->get_def("continent", "europe"), "america") != (g_app.ng.continent == 1))
            g_app.ng.region = -1;
    }
    ly += 34 * s;
    const char *rn[40];
    int rid[40];
    k = 0;
    rid[k] = -1;
    rn[k++] = "As the seed wills";
    cur = 0;
    for (int i = 0; i < nrg && k < 40; ++i) {
        bool am = rv_streq(rg[i]->get_def("continent", "europe"), "america");
        if (g_app.ng.continent >= 0 && am != (g_app.ng.continent == 1)) continue;
        if (i == g_app.ng.region) cur = k;
        rid[k] = i;
        rn[k++] = rg[i]->get_def("name", rg[i]->id);
    }
    if (ui_choice(UI_ID(5), lx, ly, lw, "Coast", rn, k, &cur)) g_app.ng.region = rid[cur];
    ly += 34 * s;
    static const char *const HRS[] = {"As the seed wills", "2 hours", "3 hours", "4 hours", "5 hours", "6 hours",
                                      "7 hours", "8 hours"};
    cur = g_app.ng.hours ? g_app.ng.hours - 1 : 0;
    if (ui_choice(UI_ID(6), lx, ly, lw, "Time allowed", HRS, 8, &cur)) g_app.ng.hours = cur ? cur + 1 : 0;
    ly += 34 * s;
    static const char *const SEAS[] = {"As the seed wills", "Spring", "Summer", "Autumn", "Winter"};
    cur = g_app.ng.season >= 0 && g_app.ng.season < SEASON_COUNT ? g_app.ng.season + 1 : 0;
    if (ui_choice(UI_ID(9), lx, ly, lw, "Season", SEAS, 5, &cur)) g_app.ng.season = cur - 1;
    ly += 44 * s;
    char who[120];
    rv_fmt(who, sizeof who, "You are %s %s, %s.", g_char.first, g_char.last, calling_name(g_char.calling));
    ly += g_draw.text_wrap(FONT_ITALIC, lx, ly, 14 * s, lw, UI_DIM, who) + 8 * s;
    g_draw.text_wrap(FONT_ROMAN, lx, ly, 13 * s, lw, UI_DIM,
                     "The same seed always makes the same island, people and story. Time on the island is real time, "
                     "and it runs only while you play.");
    if (ui_button(UI_ID(7), x + pw - 36 * s - 200 * s, y + ph - 52 * s, 200 * s, 32 * s, "Make the Island") ||
        (g_in.pressed[KEY_ENTER] && !g_ui.focus)) {
        g_app.ng.seed = text_to_seed(g_app.seed_txt);
        seed_to_text();
        app_begin_new_game();
        return;
    }
    if (ui_button(UI_ID(8), x + 36 * s, y + ph - 52 * s, 140 * s, 32 * s, "Character")) { app_open_menu(MP_CHAR); return; }
    if (back_button(x + 36 * s + 150 * s, y + ph - 52 * s)) app_open_menu(MP_MAIN);
}

void slots_page(bool saving)
{
    float s = g_ui.s;
    float pw = PW(), ph = 380 * s, x, y;
    page_frame(pw, ph, &x, &y);
    ui_heading(x + pw * 0.5f, y + 22 * s, 28 * s, saving ? "Save" : "Load", ALIGN_CENTER);
    float ly = y + 80 * s;
    for (int i = 0; i < 4; ++i) {
        char info[160], label[200];
        bool has = game_slot_info(i, info, sizeof info);
        rv_fmt(label, sizeof label, "%d.  %s", i + 1, has ? info : "(empty)");
        bool click = ui_button(UI_ID(i), x + 30 * s, ly, pw - 60 * s, 34 * s, label, BTN_NORMAL, saving || has);
        if (click) {
            if (saving) {
                if (has && confirm_slot != i) {
                    confirm_slot = i;
                    rv_strcpy(g_app.status, "Click again to save over it.", sizeof g_app.status);
                } else {
                    confirm_slot = -1;
                    if (game_save_slot(i)) { menu_close(); g_app.status[0] = 0; }
                }
            } else {
                g_app.load_slot = i;
                g_app.page = MP_NONE;
            }
        }
        ly += 42 * s;
    }
    ly += 8 * s;
    if (saving) {
        if (ui_button(UI_ID(10), x + 30 * s, ly, pw - 60 * s, 30 * s, "Save to a file on this computer...")) game_export();
    } else {
        if (ui_button(UI_ID(11), x + 30 * s, ly, pw - 60 * s, 30 * s, "Load from a file...")) plat_import();
    }
    if (g_app.status[0]) g_draw.text(FONT_ITALIC, x + pw * 0.5f, y + ph - 84 * s, 13 * s, UI_DIM, g_app.status, ALIGN_CENTER);
    if (back_button(x + 30 * s, y + ph - 50 * s)) { confirm_slot = -1; g_app.status[0] = 0; app_open_menu(MP_MAIN); }
}

/* ----------------------------------------------------------- the designer */

const u32 HAIR_PAL[] = {0x14100c, 0x2b1d12, 0x4a3020, 0x6b4426, 0x8c5a2e, 0xa8742f, 0xc89a5a, 0xd8be84,
                        0x9a3a1c, 0xb85a2a, 0x7a7068, 0xb0aaa2, 0xe0ddd6};
const u32 CLOTH_PAL[] = {0x121212, 0x26221e, 0x3a3530, 0x5a544c, 0x8a8478, 0xc8c0b0, 0xe8e2d4, 0x1c2438, 0x2c3c5c,
                         0x4a5e7e, 0x2a3a26, 0x44583a, 0x6e7a4a, 0x4a1e1a, 0x6e2a22, 0x8e3a2a, 0x5a3a22, 0x7a5432,
                         0x9e7a4a, 0x3a2440, 0x5a3a62, 0x7a2a3a};

void preview_rebuild()
{
    if (preview_ok) char_free(&preview);
    char_set_detail(2);
    edit.look.sex = edit.sex;
    edit.look.age = edit.age;
    char_build(&preview, edit.look);
    char_set_detail(g_set.detail);
    preview_ok = true;
}

void draw_preview(float x, float y, float w, float h)
{
    g_draw.flush();
    int sw = g_app.w, sh = g_app.h;
    plat_clear(0, 0, 0, 0, 1);
    plat_viewport((int)x, sh - (int)(y + h), (int)w, (int)h);
    float H = rv_max(1.2f, preview.height);
    M4 view = M4::lookat(v3(0, H * 0.55f, 3.6f * H / 1.8f), v3(0, H * 0.5f, 0), v3(0, 1, 0));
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
    L.pcol[0][0] = 0.6f; L.pcol[0][1] = 0.45f; L.pcol[0][2] = 0.3f;
    L.prange[0] = 6;
    L.fog_near = 100; L.fog_far = 200;
    plat_lights(&L);
    Pose p;
    p.act = ACT_IDLE;
    p.t = g_app.t;
    p.phase = 0;
    char_draw(&preview, M4::rot_y(preview_yaw), p, 0, 0);
    plat_viewport(0, 0, sw, sh);
    plat_camera(M4::identity().m, g_draw.proj.m);
}

int idx_of(const u32 *pal, int n, u32 v)
{
    for (int i = 0; i < n; ++i)
        if (pal[i] == v) return i;
    return -1;
}

/* the calling, and the five points the player spends on their own
 * nature, beside the ten the calling gives */
void nature_fields(float lx, float ly, float lw)
{
    float s = g_ui.s, row = 30 * s;
    const char *cn[CALL_COUNT];
    u8 keep = g_char.sex;
    g_char.sex = edit.sex;
    for (int i = 0; i < CALL_COUNT; ++i) cn[i] = calling_name(i);
    int call = edit.calling;
    if (ui_choice(UI_ID(4), lx, ly, lw, "Calling", cn, CALL_COUNT, &call)) edit.calling = (u8)call;
    g_char.sex = keep;
    ly += row - 4 * s;
    float dh = g_draw.text_wrap(FONT_ITALIC, lx, ly, 13 * s, lw, UI_DIM, calling_desc(edit.calling));
    ly += dh + 10 * s;
    int left = FREE_POINTS - char_spent(edit);
    char b[120];
    rv_fmt(b, sizeof b, left == 1 ? "Ten points from your calling; 1 of your own to spend." :
                        left ? "Ten points from your calling; %d of your own to spend." :
                               "Ten points from your calling, and your own five spent.", left);
    g_draw.text_fit(FONT_ROMAN, lx, ly, 13.5f * s, lw, left ? UI_GOLD : UI_DIM, b);
    ly += 24 * s;
    static char tip[200];
    for (int k = 0; k < N_SHOWN; ++k) {
        int m = SHOWN_TRAIT[k];
        int base = calling_trait(edit.calling, m), mine = edit.spend[k];
        float rh = 27 * s;
        bool over = ui_hover(lx - 4 * s, ly - 3 * s, lw + 8 * s, rh);
        if (over) {
            g_draw.rect(lx - 4 * s, ly - 3 * s, lw + 8 * s, rh, col(0.25f, 0.2f, 0.14f, 0.5f));
            u32 id = UI_ID(60 + k);
            g_ui.hot_next = id;
            rv_strcpy(tip, trait_about(m), sizeof tip);
            ui_tooltip(id, tip);
        }
        g_draw.text(FONT_ROMAN, lx, ly + 3 * s, 14 * s, UI_INK, trait_label(m));
        /* the points: the calling's in gold, the player's in green */
        float px = lx + lw * 0.30f;
        for (int p = 0; p < 9; ++p) {
            float qx = px + p * 12 * s;
            Col c = p < base ? UI_GOLD : p < base + mine ? UI_GREEN : col(0, 0, 0, 0);
            if (c.a > 0) g_draw.rect(qx, ly + 6 * s, 9 * s, 9 * s, c);
            g_draw.frame(qx, ly + 6 * s, 9 * s, 9 * s, 1, col(UI_EDGE.r, UI_EDGE.g, UI_EDGE.b, 0.7f));
        }
        float bx = px + 9 * 12 * s + 8 * s;
        if (ui_button(UI_ID(70 + k), bx, ly, 22 * s, 22 * s, "-", BTN_SMALL, mine > 0)) --edit.spend[k];
        if (ui_button(UI_ID(80 + k), bx + 26 * s, ly, 22 * s, 22 * s, "+", BTN_SMALL, left > 0)) ++edit.spend[k];
        int lv = trait_level((float)(base + mine));
        char w[24];
        rv_strcpy(w, trait_word(lv), sizeof w);
        text_cap(w);
        g_draw.text(FONT_ITALIC, lx + lw, ly + 3 * s, 13 * s, lv >= 2 ? UI_GOLD : lv == 0 ? UI_DIM : UI_INK, w, ALIGN_RIGHT);
        ly += rh;
    }
    ly += 6 * s;
    g_draw.text_wrap(FONT_ITALIC, lx, ly, 11.5f * s, lw, UI_DIM,
                     "Traits grow, or wither, with what you do on the island. The people there will weigh them; some "
                     "will be tried against what you attempt. Other things about you are weighed too, unshown.", 1.3f);
}

void char_page(float dt)
{
    float s = g_ui.s;
    float pw = rv_min(g_app.w - 20.0f, 900 * s), ph = rv_min(g_app.h - 20.0f, 640 * s), x, y;
    page_frame(pw, ph, &x, &y);
    ui_heading(x + pw * 0.5f, y + 18 * s, 26 * s, "Who You Are", ALIGN_CENTER);
    if (!preview_ok) preview_rebuild();
    bool changed = false;
    /* the figure */
    float fx = x + 20 * s, fy = y + 60 * s, fw = pw * 0.34f, fh = ph - 130 * s;
    g_draw.rect(fx, fy, fw, fh, col(0.05f, 0.04f, 0.04f, 0.9f));
    g_draw.frame(fx, fy, fw, fh, 1, UI_EDGE);
    if (ui_hover(fx, fy, fw, fh) && g_in.btn[MB_LEFT]) preview_yaw += g_in.dmx * 0.01f;
    else preview_yaw += dt * 0.25f;
    /* the fields */
    float lx = fx + fw + 24 * s, lw = x + pw - 24 * s - lx, ly = y + 62 * s;
    float row = 30 * s;
    int left = FREE_POINTS - char_spent(edit);
    char natl[40];
    rv_fmt(natl, sizeof natl, left > 0 ? "Calling & Nature (%d to spend)" : "Calling & Nature", left);
    const char *DTABS[2] = {"Appearance", natl};
    design_tab = ui_tabs(UI_ID(30), lx, ly, lw, DTABS, 2, design_tab);
    ly += 38 * s;
    if (design_tab == 1) {
        nature_fields(lx, ly, lw);
    } else {
    g_draw.text(FONT_ROMAN, lx, ly + 5 * s, 15 * s, UI_INK, "Name");
    ui_field(UI_ID(0), lx + lw * 0.30f, ly, lw * 0.33f, edit.first, sizeof edit.first);
    ui_field(UI_ID(1), lx + lw * 0.65f, ly, lw * 0.35f, edit.last, sizeof edit.last);
    ly += row + 4 * s;
    static const char *const SEX[] = {"A man", "A woman"};
    int sx = edit.sex;
    if (ui_choice(UI_ID(2), lx, ly, lw * 0.5f - 8 * s, 0, SEX, 2, &sx)) {
        edit.sex = (u8)sx;
        Rng r;
        r.seed(plat_entropy(), "look");
        look_random(&edit.look, r, edit.sex, edit.age, -1, -1);
        changed = true;
    }
    float age = edit.age;
    if (ui_slider(UI_ID(3), lx + lw * 0.5f, ly, lw * 0.5f, "Age", &age, 18, 75)) {
        edit.age = (u8)(age + 0.5f);
        edit.look.age = edit.age;
    }
    if (g_in.brelease[MB_LEFT] && g_ui.hot == UI_ID(3)) changed = true;
    ly += row + 6 * s;
    static const char *const BUILD[] = {"Slight", "Average", "Stout"};
    int b = rv_min((int)edit.look.build, 2);
    if (ui_choice(UI_ID(5), lx, ly, lw * 0.5f - 8 * s, "Build", BUILD, 3, &b)) { edit.look.build = (u8)b; changed = true; }
    float hgt = edit.look.height;
    if (ui_slider(UI_ID(6), lx + lw * 0.5f, ly, lw * 0.5f, "Height", &hgt, 1.45f, 1.98f, "%.2f m")) edit.look.height = hgt;
    if (g_in.brelease[MB_LEFT] && g_ui.hot == UI_ID(6)) changed = true;
    ly += row;
    /* dress and hat */
    const char *dn[DR_COUNT];
    int dmap[DR_COUNT], nd = 0;
    static const int MEN[] = {DR_FROCK_COAT, DR_GENTLEMAN, DR_DOCTOR, DR_CASSOCK, DR_SAILOR, DR_FISHER, DR_WORKMAN,
                              DR_KEEPER, DR_CLOAK, DR_MOURNING, DR_RAGS};
    static const int WOMEN[] = {DR_DRESS, DR_LADY, DR_MOURNING, DR_SERVANT, DR_APRON, DR_CLOAK, DR_DOCTOR, DR_NUN_HABIT,
                                DR_KEEPER, DR_RAGS};
    const int *dl = edit.sex ? WOMEN : MEN;
    int ndl = edit.sex ? RV_COUNT(WOMEN) : RV_COUNT(MEN);
    int dcur = 0;
    for (int i = 0; i < ndl; ++i) {
        dmap[nd] = dl[i];
        static char names[DR_COUNT][32];
        rv_strcpy(names[nd], dress_name(dl[i]), 32);
        for (char *c = names[nd]; *c; ++c) if (*c == '_') *c = ' ';
        text_cap(names[nd]);
        dn[nd] = names[nd];
        if (dl[i] == edit.look.dress) dcur = nd;
        ++nd;
    }
    if (ui_choice(UI_ID(7), lx, ly, lw, "Dress", dn, nd, &dcur)) { edit.look.dress = (u8)dmap[dcur]; changed = true; }
    ly += row;
    static char hn[HAT_COUNT][24];
    const char *hp[HAT_COUNT];
    for (int i = 0; i < HAT_COUNT; ++i) {
        rv_strcpy(hn[i], i == HAT_NONE ? "none" : hat_name(i), 24);
        for (char *c = hn[i]; *c; ++c) if (*c == '_') *c = ' ';
        text_cap(hn[i]);
        hp[i] = hn[i];
    }
    int hat = edit.look.hat;
    if (ui_choice(UI_ID(8), lx, ly, lw * 0.5f - 8 * s, "Hat", hp, HAT_COUNT, &hat)) { edit.look.hat = (u8)hat; changed = true; }
    static char hrn[HAIR_COUNT][24];
    const char *hrp[HAIR_COUNT];
    for (int i = 0; i < HAIR_COUNT; ++i) {
        rv_strcpy(hrn[i], hair_name(i), 24);
        text_cap(hrn[i]);
        hrp[i] = hrn[i];
    }
    int hair = edit.look.hair;
    if (ui_choice(UI_ID(9), lx + lw * 0.5f, ly, lw * 0.5f, "Hair", hrp, HAIR_COUNT, &hair)) { edit.look.hair = (u8)hair; changed = true; }
    ly += row;
    if (!edit.sex) {
        static char bn[BEARD_COUNT][24];
        const char *bp[BEARD_COUNT];
        for (int i = 0; i < BEARD_COUNT; ++i) {
            rv_strcpy(bn[i], i == 0 ? "clean-shaven" : beard_name(i), 24);
            text_cap(bn[i]);
            bp[i] = bn[i];
        }
        int bd = edit.look.beard;
        if (ui_choice(UI_ID(10), lx, ly, lw * 0.5f - 8 * s, "Beard", bp, BEARD_COUNT, &bd)) { edit.look.beard = (u8)bd; changed = true; }
    }
    bool spec = edit.look.spectacles != 0;
    if (ui_check(UI_ID(11), lx + lw * 0.5f + 4 * s, ly + 3 * s, "Spectacles", &spec)) { edit.look.spectacles = spec; changed = true; }
    ly += row + 4 * s;
    /* colours */
    float sw = 16 * s;
    u32 skins[16];
    int ns = rv_min(16, skin_tone_count());
    for (int i = 0; i < ns; ++i) skins[i] = skin_tone(i);
    g_draw.text(FONT_ROMAN, lx, ly + 2 * s, 14 * s, UI_INK, "Skin");
    if (ui_swatches(UI_ID(12), lx + lw * 0.22f, ly, sw, skins, ns, &edit.look.skin, 16)) changed = true;
    ly += sw + 10 * s;
    g_draw.text(FONT_ROMAN, lx, ly + 2 * s, 14 * s, UI_INK, "Hair");
    if (ui_swatches(UI_ID(13), lx + lw * 0.22f, ly, sw, HAIR_PAL, RV_COUNT(HAIR_PAL), &edit.look.hair_col, 16)) changed = true;
    ly += sw + 10 * s;
    static const char *const CL[] = {"Coat", "Trim", "Under"};
    u32 *cv[3] = {&edit.look.main_col, &edit.look.trim_col, &edit.look.lower_col};
    for (int k = 0; k < 3; ++k) {
        g_draw.text(FONT_ROMAN, lx, ly + 2 * s, 14 * s, UI_INK, CL[k]);
        if (ui_swatches(UI_ID(14 + k * 32), lx + lw * 0.22f, ly, sw, CLOTH_PAL, RV_COUNT(CLOTH_PAL), cv[k], 11)) changed = true;
        ly += 2 * (sw + 4 * s) + 6 * s;
    }
    }
    (void)idx_of;
    if (changed) preview_rebuild();
    /* buttons */
    float by = y + ph - 52 * s;
    if (ui_button(UI_ID(20), x + 20 * s, by, 150 * s, 32 * s, "Randomise")) {
        u32 sd = plat_entropy();
        Character c;
        char_defaults(&c, sd);
        edit = c;
        preview_rebuild();
    }
    bool done = ui_button(UI_ID(21), x + pw - 20 * s - 220 * s, by, 220 * s, 32 * s, g_app.new_after_char ? "On to the Island" : "Done");
    bool back = ui_button(UI_ID(22), x + pw - 20 * s - 360 * s, by, 130 * s, 32 * s, "Cancel") || (g_in.pressed[KEY_ESC] && !g_ui.key_used);
    if (done) {
        if (!edit.first[0]) rv_strcpy(edit.first, edit.sex ? "Eleanor" : "Arthur", sizeof edit.first);
        if (!edit.last[0]) rv_strcpy(edit.last, "Pendleton", sizeof edit.last);
        edit.look.sex = edit.sex;
        edit.look.age = edit.age;
        g_char = edit;
        char_save();
        g_char_exists = true;
        bool on = g_app.new_after_char;
        g_app.new_after_char = false;
        app_open_menu(on ? MP_NEW : MP_MAIN);
        return;
    }
    if (back) {
        g_app.new_after_char = false;
        app_open_menu(MP_MAIN);
        return;
    }
    draw_preview(fx + 2, fy + 2, fw - 4, fh - 4);
}

/* -------------------------------------------------------------- settings */

/* what the Data tab is about to clear, waiting for "are you sure" */
enum { CLR_NONE, CLR_SETTINGS, CLR_SAVES, CLR_CHAR, CLR_ALL };
int clr_ask = CLR_NONE;
float clr_said_t;              /* when the last clearing was done, for its message */
char clr_said[96];
/* settings as they stood just after being cleared: Back saves them only if changed since */
Settings set_cleared;
bool set_was_cleared;

bool bytes_differ(const void *a, const void *b, u32 n)
{
    const u8 *p = (const u8 *)a, *q = (const u8 *)b;
    for (u32 i = 0; i < n; ++i)
        if (p[i] != q[i]) return true;
    return false;
}

void settings_apply()
{
    audio_levels(g_set.master, g_set.sfx, g_set.music, g_set.music_on);
    audio_ui_level(g_set.ui_vol);
    plat_render_scale(g_set.render_scale);
    g_sky.fog_scale = g_set.fog == 0 ? 0.6f : g_set.fog == 2 ? 1.5f : 1.0f;
    char_set_detail(g_set.detail);
}

/* ---- graphics settings show at once, and are kept or put back ----
 * A change on the Graphics page takes effect when it is made (a slider's
 * when it is let go), on the island being played too: that is made again at
 * the new quality with the game going on. A window then asks whether to
 * keep the change, for five seconds; no answer puts the old settings back,
 * as a setting that has made the game unusable must. */
struct Gfx {
    int detail, fog;
    float view, flora, scale;
    bool refl;
};
const float GFX_ASK = 5.0f;
Gfx gfx_kept;                  /* the last settings accepted: what Reject goes back to */
Gfx gfx_shown;                 /* what the screen is drawn with now */
bool gfx_known;                /* those two have been read from the settings */
float gfx_ask;                 /* seconds left to answer in; 0 when nothing is asked */
int gfx_remake;                /* frames until the island is made again (its notice is drawn first) */
bool gfx_stuck;                /* the island would not be made again: the change waits for the next */

Gfx gfx_get()
{
    Gfx g;
    g.detail = g_set.detail; g.fog = g_set.fog; g.view = g_set.view; g.flora = g_set.flora;
    g.scale = g_set.render_scale; g.refl = g_set.reflections;
    return g;
}

void gfx_put(const Gfx &g)
{
    g_set.detail = g.detail; g_set.fog = g.fog; g_set.view = g.view; g_set.flora = g.flora;
    g_set.render_scale = g.scale; g_set.reflections = g.refl;
}

bool gfx_same(const Gfx &a, const Gfx &b)
{
    return a.detail == b.detail && a.fog == b.fog && a.view == b.view && a.flora == b.flora && a.scale == b.scale &&
           a.refl == b.refl;
}

void gfx_sync()
{
    gfx_kept = gfx_shown = gfx_get();
    gfx_known = true;
    gfx_ask = 0;
}

/* the settings as they now stand go to the screen; the island in play is
 * made again if they ask for another make of it */
void gfx_show()
{
    settings_apply();
    gfx_shown = gfx_get();
    gfx_stuck = false;
    if (g_app.state != AS_PLAY || !g_game.active) return;
    Quality q = settings_quality();
    const Quality &was = g_game.quality;
    if (q.detail != was.detail || q.flora != was.flora || q.terrain_step != was.terrain_step) {
        if (g_game.over) gfx_stuck = true;       /* a finished game is not made again */
        else gfx_remake = 2;
    } else {
        g_world_data.q.view = g_game.quality.view = q.view;
    }
}

/* at the end of a frame: the island made again, once its notice has been seen */
void gfx_remake_frame()
{
    if (gfx_remake <= 0 || --gfx_remake > 0) return;
    if (g_app.state != AS_PLAY || !g_game.active) return;
    snd_stop_all();
    if (!game_regrade(settings_quality())) {
        gfx_stuck = true;
        if (!g_game.active) {
            /* (the game itself would not come back: nothing to go on with) */
            g_app.state = AS_TITLE;
            g_app.page = MP_MAIN;
            rv_strcpy(g_app.status, "That island could not be made.", sizeof g_app.status);
            gfx_ask = 0;
            return;
        }
    }
    /* one still step, so that the people stand where they stood and the
     * camera looks where it looked, with nothing pressed */
    Input keep = g_in;
    rv_memset(&g_in, 0, sizeof g_in);
    g_in.mx = keep.mx; g_in.my = keep.my;
    game_update(1.0f / 120.0f);
    g_in = keep;
}

/* the question, over the Settings page; true while it is being asked */
bool gfx_question(float x, float y, float pw, float ph, float dt)
{
    if (gfx_ask <= 0 && gfx_remake <= 0) return false;
    float s = g_ui.s;
    float w = rv_min(pw - 40 * s, 440 * s), h = 132 * s;
    float qx = x + (pw - w) * 0.5f, qy = y + ph - h - 16 * s;
    ui_panel(qx, qy, w, h);
    if (gfx_remake > 0) {
        ui_heading(qx + w * 0.5f, qy + 30 * s, 20 * s, "The island is made again...", ALIGN_CENTER);
        g_draw.text(FONT_ITALIC, qx + w * 0.5f, qy + 72 * s, 13 * s, UI_DIM, "the game goes on where it was", ALIGN_CENTER);
        return true;
    }
    gfx_ask -= dt;
    int left = (int)gfx_ask + 1;
    ui_heading(qx + w * 0.5f, qy + 14 * s, 20 * s, "Keep these settings?", ALIGN_CENTER);
    char line[96];
    rv_fmt(line, sizeof line, left == 1 ? "The old ones come back in %d second." : "The old ones come back in %d seconds.", left);
    g_draw.text(FONT_ITALIC, qx + w * 0.5f, qy + 46 * s, 13 * s, UI_DIM, line, ALIGN_CENTER);
    if (gfx_stuck)
        g_draw.text(FONT_ITALIC, qx + w * 0.5f, qy + 63 * s, 12 * s, UI_DIM, "(this island stays as it is: they will show on the next)", ALIGN_CENTER);
    /* the time left, running down */
    float bw = w - 60 * s, k = rv_clampf(gfx_ask / GFX_ASK, 0, 1);
    g_draw.rect(qx + 30 * s, qy + 82 * s, bw, 3 * s, col(0.08f, 0.06f, 0.05f, 1));
    g_draw.rect(qx + 30 * s, qy + 82 * s, bw * k, 3 * s, UI_GOLD);
    float bbw = 130 * s, bh = 28 * s, by = qy + h - bh - 10 * s;
    bool yes = ui_button(UI_ID(0), qx + w * 0.5f - bbw - 8 * s, by, bbw, bh, "Accept") || g_in.pressed[KEY_ENTER];
    bool no = ui_button(UI_ID(1), qx + w * 0.5f + 8 * s, by, bbw, bh, "Reject") || g_in.pressed[KEY_ESC];
    if (yes || no) g_ui.key_used = true;
    if (yes) {
        gfx_kept = gfx_shown;
        gfx_ask = 0;
        settings_save();
    } else if (no || gfx_ask <= 0) {
        gfx_ask = 0;
        gfx_put(gfx_kept);
        gfx_show();
        if (!no) ui_sound(UIS_CLOSE);
    }
    return true;
}

void do_clear(int what)
{
    switch (what) {
    case CLR_SETTINGS:
        plat_store_delete("settings");
        settings_defaults();
        gfx_show();              /* at once, and with nothing asked: this was asked already */
        gfx_kept = gfx_shown;
        rv_memcpy(&set_cleared, &g_set, sizeof g_set);
        set_was_cleared = true;
        rv_strcpy(clr_said, "Settings are back as they began.", sizeof clr_said);
        break;
    case CLR_SAVES:
        game_slots_clear();
        rv_strcpy(clr_said, "The saved games are gone.", sizeof clr_said);
        break;
    case CLR_CHAR:
        /* the game being played keeps its traveller; the next new game asks for one */
        plat_store_delete("character");
        g_char_exists = false;
        rv_strcpy(clr_said, "Your traveller is forgotten; you will make another.", sizeof clr_said);
        break;
    case CLR_ALL:
        plat_store_clear();
        settings_defaults();
        gfx_show();              /* at once, and with nothing asked: this was asked already */
        gfx_kept = gfx_shown;
        rv_memcpy(&set_cleared, &g_set, sizeof g_set);
        set_was_cleared = true;
        g_char_exists = false;
        hud_layout_reset();
        plat_store_delete("ui");
        rv_strcpy(clr_said, "Everything the game kept here is gone.", sizeof clr_said);
        break;
    }
    clr_said_t = g_app.t;
}

void settings_page(float dt)
{
    float s = g_ui.s;
    float pw = PW(), ph = rv_min(g_app.h - 20.0f, 520 * s), x, y;
    page_frame(pw, ph, &x, &y);
    ui_heading(x + pw * 0.5f, y + 20 * s, 28 * s, "Settings", ALIGN_CENTER);
    if (!gfx_known) gfx_sync();
    /* while the graphics question is up, or the island is being made again,
     * the page under it takes no clicks */
    bool asking = gfx_ask > 0 || gfx_remake > 0;
    g_ui.mute = asking;
    static const char *const TABS[] = {"Graphics", "Input", "Gameplay", "Sound", "Data"};
    int was = g_app.set_tab;
    g_app.set_tab = ui_tabs(UI_ID(0), x + 24 * s, y + 62 * s, pw - 48 * s, TABS, 5, g_app.set_tab);
    if (g_app.set_tab != was) clr_ask = CLR_NONE;
    float lx = x + 40 * s, lw = pw - 80 * s, ly = y + 108 * s, row = 34 * s;
    bool audio = false;
    switch (g_app.set_tab) {
    case 0: {
        static const char *const DET[] = {"Lowest (Sun ZX)", "Low", "Medium", "High", "Finest (Elite3D)"};
        ui_choice(UI_ID(1), lx, ly, lw, "Detail", DET, DETAIL_MAX + 1, &g_set.detail);
        ly += row;
        ui_slider(UI_ID(2), lx, ly, lw, "View distance", &g_set.view, 80, 600, "%.0f m");
        ly += row;
        ui_slider(UI_ID(3), lx, ly, lw, "Trees and plants", &g_set.flora, 0.2f, 1.5f, "%.1f");
        ly += row;
        if (ui_slider(UI_ID(4), lx, ly, lw, "Resolution", &g_set.render_scale, 0.25f, 1.0f, "%.2f")) plat_render_scale(g_set.render_scale);
        ly += row;
        static const char *const FOG[] = {"Thin", "Normal", "Thick"};
        if (ui_choice(UI_ID(5), lx, ly, lw, "Fog", FOG, 3, &g_set.fog)) g_sky.fog_scale = g_set.fog == 0 ? 0.6f : g_set.fog == 2 ? 1.5f : 1.0f;
        ly += row;
        ui_check(UI_ID(7), lx, ly, "Reflections in mirrors", &g_set.reflections);
        ly += row;
        ui_check(UI_ID(6), lx, ly, "Show frames per second", &g_set.show_fps);
        ly += row + 4 * s;
        if (!asking)
            g_draw.text_wrap(FONT_ITALIC, lx, ly, 13 * s, lw, UI_DIM,
                             "A change shows at once, on the island you are on too. Accept it within five seconds, or the old settings come back.");
        /* the view reaches as far as the slider says while it is dragged */
        if (g_app.state == AS_PLAY && g_game.active) g_world_data.q.view = g_set.view;
        /* a change made (a slider let go) goes to the screen, and is asked about */
        if (!asking && !g_in.btn[MB_LEFT] && !gfx_same(gfx_get(), gfx_shown)) {
            gfx_show();
            gfx_ask = GFX_ASK;
            asking = true;
        }
        break;
    }
    case 1:
        ui_slider(UI_ID(10), lx, ly, lw, "Mouse speed", &g_set.mouse_sens, 0.3f, 2.5f, "%.1f");
        ly += row;
        ui_check(UI_ID(11), lx, ly, "Invert the camera's up and down", &g_set.invert_y);
        ly += row;
        ui_check(UI_ID(12), lx, ly, "Click the ground to walk there", &g_set.click_move);
        ly += row;
        ui_check(UI_ID(13), lx, ly, "Hold the button to keep walking", &g_set.edge_hold);
        ly += row + 4 * s;
        g_draw.text_wrap(FONT_ITALIC, lx, ly, 13 * s, lw, UI_DIM,
                         "W and S walk forward and back, A and D step sideways; Shift runs, Z creeps, Space jumps. Q and E, or the right button dragged, turn the view, and dragging up and down tilts it; the wheel draws it nearer.");
        break;
    case 2: {
        ui_choice(UI_ID(23), lx, ly, lw, "New islands are", DIFF, 3, &g_set.difficulty);
        ly += row;
        ui_choice(UI_ID(24), lx, ly, lw, "and", SIZE, 3, &g_set.size);
        ly += row;
        ui_check(UI_ID(25), lx, ly, "Sparkles over things lying in the open", &g_set.glints);
        ly += row;
        ui_check(UI_ID(21), lx, ly, "Show what to do next (T)", &g_set.tracker);
        ly += row;
        ui_check(UI_ID(22), lx, ly, "Keep messages up longer", &g_set.subtitles_slow);
        ly += row;
        ui_check(UI_ID(20), lx, ly, "Fade the interface when the mouse is still", &g_set.autohide);
        ly += row + 6 * s;
        if (ui_button(UI_ID(26), lx, ly, 260 * s, 28 * s, "Put the windows back")) {
            hud_layout_reset();
            clr_said_t = g_app.t;
            rv_strcpy(clr_said, "The windows and the tracker are back where they began.", sizeof clr_said);
        }
        if (clr_said[0] && g_app.t - clr_said_t < 4.0f)
            g_draw.text_fit(FONT_ITALIC, lx, ly + 36 * s, 13 * s, lw, UI_DIM, clr_said);
        break;
    }
    case 3:
        audio |= ui_slider(UI_ID(30), lx, ly, lw, "All sound", &g_set.master, 0, 1, "%.2f");
        ly += row;
        audio |= ui_slider(UI_ID(31), lx, ly, lw, "Effects", &g_set.sfx, 0, 1, "%.2f");
        ly += row;
        audio |= ui_slider(UI_ID(32), lx, ly, lw, "Music", &g_set.music, 0, 1, "%.2f");
        ly += row;
        audio |= ui_slider(UI_ID(34), lx, ly, lw, "Buttons and windows", &g_set.ui_vol, 0, 1, "%.2f");
        ly += row;
        audio |= ui_check(UI_ID(33), lx, ly, "Play music", &g_set.music_on);
        break;
    case 4: {
        static const char *const ABOUT_DATA =
            "Kept in this browser: your settings, your traveller, your saved games and where you put the windows. "
            "Clearing cannot be undone; a game being played goes on.";
        g_draw.text_wrap(FONT_ITALIC, lx, ly, 13 * s, lw, UI_DIM, ABOUT_DATA);
        ly += g_draw.wrap_height(FONT_ITALIC, 13 * s, lw, ABOUT_DATA) + 14 * s;
        int nsaves = 0;
        for (int i = 0; i < 4; ++i) {
            char info[160];
            if (game_slot_info(i, info, sizeof info)) ++nsaves;
        }
        char sv[48];
        rv_fmt(sv, sizeof sv, nsaves == 1 ? "Clear the saved game (1)" : "Clear the saved games (%d)", nsaves);
        static const char *const ASK[] = {0, "Put every setting back?", "Throw away every saved game?",
                                          "Forget the traveller you made?", "Clear everything kept here?"};
        float bw = 320 * s, bh = 28 * s, gap = 36 * s;
        struct { int what; const char *label; bool on; } B[4] = {
            {CLR_SETTINGS, "Clear the settings", true},
            {CLR_SAVES, sv, nsaves > 0},
            {CLR_CHAR, "Clear your traveller", g_char_exists},
            {CLR_ALL, "Clear all the game's data", true},
        };
        for (int k = 0; k < 4; ++k) {
            bool asking = clr_ask == B[k].what;
            if (asking) g_draw.frame(lx - 3 * s, ly - 3 * s, bw + 6 * s, bh + 6 * s, 1, UI_GOLD);
            if (ui_button(UI_ID(40 + k), lx, ly, bw, bh, B[k].label, BTN_NORMAL, B[k].on && clr_ask == CLR_NONE))
                clr_ask = B[k].what;
            ly += gap;
        }
        ly += 4 * s;
        if (clr_ask != CLR_NONE) {
            /* are you sure: the question, and the answers beside it */
            float qw = lw - 190 * s;
            g_draw.text_fit(FONT_ITALIC, lx, ly + 5 * s, 14 * s, qw, UI_GOLD, ASK[clr_ask]);
            if (ui_button(UI_ID(50), lx + lw - 180 * s, ly, 84 * s, 26 * s, "Yes")) { do_clear(clr_ask); clr_ask = CLR_NONE; }
            if (ui_button(UI_ID(51), lx + lw - 88 * s, ly, 84 * s, 26 * s, "No")) clr_ask = CLR_NONE;
        } else if (clr_said[0] && g_app.t - clr_said_t < 5.0f) {
            g_draw.text_fit(FONT_ITALIC, lx, ly + 5 * s, 14 * s, lw, UI_DIM, clr_said);
        }
        break;
    }
    }
    if (audio) {
        audio_levels(g_set.master, g_set.sfx, g_set.music, g_set.music_on);
        audio_ui_level(g_set.ui_vol);
    }
    if (asking) {
        /* the Back button is drawn, but the question is answered first */
        ui_button(UI_ID(60), x + 40 * s, y + ph - 52 * s, 120 * s, 30 * s, "Back");
        g_ui.mute = false;
        gfx_question(x, y, pw, ph, dt);
        return;
    }
    g_ui.mute = false;
    bool esc = clr_ask != CLR_NONE && g_in.pressed[KEY_ESC];
    if (esc) { clr_ask = CLR_NONE; g_ui.key_used = true; }
    else if (back_button(x + 40 * s, y + ph - 52 * s)) {
        clr_ask = CLR_NONE;
        if (!set_was_cleared || bytes_differ(&set_cleared, &g_set, sizeof g_set)) settings_save();
        set_was_cleared = false;
        app_open_menu(MP_MAIN);
    }
}

/* ------------------------------------------------------------ help, about */

void help_page()
{
    float s = g_ui.s;
    float pw = rv_min(g_app.w - 20.0f, 700 * s), ph = rv_min(g_app.h - 20.0f, 560 * s), x, y;
    page_frame(pw, ph, &x, &y);
    ui_heading(x + pw * 0.5f, y + 20 * s, 28 * s, "Help", ALIGN_CENTER);
    static const char *const H[] = {
        "You have come ashore on an island, and you cannot swim off it: something in the water sees to that. There is always a way to leave. There are other ways for your story to end.",
        "WALKING. Click the ground to walk there, or use W and S to go forward and back and A and D to step sideways (Shift to run, Z to creep quietly, Space to jump over a fallen stone). Drag with the right button, or use Q and E, to turn the view; drag up and down to tilt it, to look up at a tower or down into a room. The wheel brings it nearer or further.",
        "DOING THINGS. Point at something and its name appears. Click it to do the obvious thing -- take, open, talk. Right-click it for everything you might do: look, search, read, pray, use, attack. F does the obvious thing with whatever, or whoever, is nearest.",
        "THINGS YOU CARRY sit along the bottom of the screen. Click one to hold it, then click something in the world to use it there, or another thing you carry to put the two together. Right-click one to examine or read it. Escape lets go. I opens a window of everything you carry.",
        "YOURSELF. C opens your character: the clothes you came in (a hat and spectacles come off and go back on), the weapon in your hand, your light, which can be shuttered (no light, but harder to see at night), and a charm or ring worn. Hold a weapon or a charm and click its place to take it up. A holy charm worn blunts the blows of the dead, and turns death aside once.",
        "PEOPLE remember how you treat them. Kindness, wit, honesty, courage and the rest all count for something with someone -- and against you with someone else. Some will help you only when they like you.",
        "THE TRACKER on the right lists what you know needs doing. The ? beside a line gives a hint, then a plainer one, then the answer; each costs a little of your score. T hides the tracker; M shows a map.",
        "THE CLOCK in the corner keeps the island's time, which passes as yours does. The small figures are how long you have played. Something is coming for the island. When its hour arrives, the game ends.",
        "THE NUMBER below the clock is your score: for each thing done, each trinket and treasure found, each secret uncovered and each note read, and most of all for how your story ends.",
        "Escape opens the menu, and the game waits while it is open. Save as often as you like; your time on the island stops while you are away.",
    };
    float ax = x + 30 * s, ay = y + 64 * s, aw = pw - 60 * s, ah = ph - 130 * s, tw = aw - 16 * s;
    float total = 0;
    for (int i = 0; i < RV_COUNT(H); ++i) total += g_draw.wrap_height(FONT_ROMAN, 14 * s, tw, H[i]) + 12 * s;
    float ty = ui_scroll_begin(UI_ID(1), ax, ay, aw, ah, total, &help_scroll);
    for (int i = 0; i < RV_COUNT(H); ++i) {
        float hh = g_draw.wrap_height(FONT_ROMAN, 14 * s, tw, H[i]);
        if (ty + hh > ay && ty < ay + ah) g_draw.text_wrap(FONT_ROMAN, ax, ty, 14 * s, tw, UI_INK, H[i]);
        ty += hh + 12 * s;
    }
    ui_scroll_end();
    if (total > ah)
        g_draw.text(FONT_ITALIC, x + pw - 30 * s, y + ph - 44 * s, 12 * s, UI_DIM, "the wheel scrolls", ALIGN_RIGHT);
    if (back_button(x + 30 * s, y + ph - 52 * s)) app_open_menu(MP_MAIN);
}

void about_page()
{
    float s = g_ui.s;
    static const char *const BY = "by trguhq, https://github.com/trguhq/Revenant";
    float pw = rv_min(g_app.w - 20.0f, rv_max(PW(), g_draw.text_width(FONT_ROMAN, 16 * s, BY) + 80 * s)), x, y;
    float tw = pw - 80 * s;
    static const char *const BLURB =
        "Free software under the GNU General Public License, version 3 or later. "
        "Lettering from the Hershey fonts of the U.S. National Bureau of Standards, in the public domain. "
        "Songs are old airs long out of copyright; all sound is made by FM synthesis as the game plays.";
    float bh = g_draw.wrap_height(FONT_ITALIC, 13 * s, tw, BLURB);
    float ph = rv_min(g_app.h - 20.0f, 240 * s + bh + 70 * s);
    page_frame(pw, ph, &x, &y);
    ui_heading(x + pw * 0.5f, y + 24 * s, 34 * s, "Revenant Risen", ALIGN_CENTER);
    g_draw.text_fit(FONT_ROMAN, x + pw * 0.5f, y + 92 * s, 16 * s, tw, UI_INK, BY, ALIGN_CENTER);
    char ver[48];
    rv_fmt(ver, sizeof ver, "version %s", RV_VERSION);
    g_draw.text_fit(FONT_ITALIC, x + pw * 0.5f, y + 124 * s, 13 * s, tw, UI_DIM, ver, ALIGN_CENTER);
    if (ui_button(UI_ID(1), x + pw * 0.5f - 110 * s, y + 158 * s, 220 * s, 28 * s, "Open the project page"))
        plat_open_url("https://github.com/trguhq/Revenant");
    g_draw.text_wrap(FONT_ITALIC, x + 40 * s, y + 206 * s, 13 * s, tw, UI_DIM, BLURB);
    if (back_button(x + 40 * s, y + ph - 52 * s)) app_open_menu(MP_MAIN);
}

}  // namespace

/* ------------------------------------------------------------- the menus */

void app_open_menu(int page)
{
    if (g_app.page == MP_NONE && page != MP_NONE && g_app.state == AS_PLAY) ui_sound(UIS_OPEN);
    g_app.page = page;
    g_ui.focus = 0;
    if (page == MP_NEW) {
        if (!g_app.seed_txt[0]) {
            newgame_defaults(&g_app.ng);
            g_app.ng.difficulty = g_set.difficulty;
            g_app.ng.size = g_set.size;
            g_app.ng.seed = plat_entropy() % 1000000000u;
            seed_to_text();
        }
    }
    if (page == MP_CHAR) {
        edit = g_char;
        if (!g_char_exists) char_defaults(&edit, plat_entropy());
        if (preview_ok) { char_free(&preview); preview_ok = false; }
        preview_yaw = 0.4f;
    }
    if (page == MP_LOAD || page == MP_SAVE) g_app.status[0] = 0;
    (void)set_scroll;
}

void menu_frame(float dt)
{
    if (g_app.page == MP_NONE) return;
    /* the game behind the menu is dimmed, but not while a change to the
     * graphics is being looked at */
    bool looking = g_app.page == MP_SETTINGS && g_app.set_tab == 0;
    if (g_app.state == AS_PLAY && !looking) g_draw.rect(0, 0, (float)g_app.w, (float)g_app.h, col(0, 0, 0, 0.45f));
    switch (g_app.page) {
    case MP_MAIN: main_page(); break;
    case MP_NEW: new_page(); break;
    case MP_LOAD: slots_page(false); break;
    case MP_SAVE: slots_page(true); break;
    case MP_CHAR: char_page(dt); break;
    case MP_SETTINGS: settings_page(dt); break;
    case MP_HELP: help_page(); break;
    case MP_ABOUT: about_page(); break;
    default: break;
    }
}

void app_begin_new_game()
{
    g_app.state = AS_MAKING;
    g_app.page = MP_NONE;
    g_app.load_slot = -1;
}

/* -------------------------------------------------------- platform calls */

extern "C" void rv_boot(void)
{
    g_perm.init(28u << 20, "perm");
    g_world.init(112u << 20, "world");
    g_frame.init(16u << 20, "frame");
    db_init();
}

extern "C" void rv_data_file(const char *name, const char *text, int len)
{
    int n = rv_strlen(name);
    if (n > 4 && rv_streq(name + n - 4, ".jhf")) font_load(name, text, len);
    else db_add(name, text, len);
}

extern "C" void rv_start(int w, int h)
{
    db_done();
    items_init();
    g_draw.init();
    settings_load();
    if (!char_load()) char_defaults(&g_char, plat_entropy());
    char_set_detail(g_set.detail);
    plat_render_scale(g_set.render_scale);
    audio_init(24);
    audio_levels(g_set.master, g_set.sfx, g_set.music, g_set.music_on);
    audio_ui_level(g_set.ui_vol);
    g_app.w = w;
    g_app.h = h;
    g_app.state = AS_TITLE;
    g_app.page = MP_MAIN;
    g_app.load_slot = -1;
    music_play(music_for("title", plat_entropy(), true));
}

extern "C" void rv_frame(float dt, int w, int h)
{
    if (dt > 0.25f) dt = 0.25f;
    g_app.w = w;
    g_app.h = h;
    g_app.t += dt;
    g_frame.reset();
    g_app.fps_t += dt;
    ++g_app.fps_n;
    if (g_app.fps_t >= 1.0f) { g_app.fps = g_app.fps_n / g_app.fps_t; g_app.fps_t = 0; g_app.fps_n = 0; }
    plat_frame_begin();
    if (g_app.state == AS_MAKING) {
        /* one frame to say so, then the work */
        static int shown;
        draw_title_backdrop(dt);
        g_draw.begin(w, h);
        g_ui.begin(dt);
        ui_heading(w * 0.5f, h * 0.42f, 30 * g_ui.s, g_app.load_slot >= 0 || g_app.import_data ? "Returning to the island..." : "The island rises from the sea...", ALIGN_CENTER);
        g_ui.end();
        g_draw.end();
        plat_frame_end();
        g_in.end_frame();
        if (++shown < 2) return;
        shown = 0;
        bool ok;
        snd_stop_all();
        if (g_app.import_data) {
            ok = game_load_blob(g_app.import_data, (int)g_app.import_len);
            g_app.import_data = 0;
        } else if (g_app.load_slot >= 0) {
            ok = game_load_slot(g_app.load_slot);
            g_app.load_slot = -1;
        } else {
            ok = game_new(g_app.ng);
        }
        hud_reset();
        if (ok) {
            g_app.state = AS_PLAY;
            g_app.page = MP_NONE;
        } else {
            g_app.state = AS_TITLE;
            g_app.page = MP_MAIN;
            rv_strcpy(g_app.status, "That island could not be made.", sizeof g_app.status);
        }
        return;
    }
    if (g_app.load_slot >= 0) { g_app.state = AS_MAKING; plat_frame_end(); g_in.end_frame(); return; }
    bool menu = g_app.page != MP_NONE;
    if (g_app.state == AS_PLAY && g_game.active) {
        if (!menu) game_update(dt);
        else game_hush(dt);
        game_draw(w, h);
        g_draw.begin(w, h);
        g_ui.begin(dt);
        if (!menu) hud_frame(dt);
        else { float z = 0; (void)z; }
    } else {
        draw_title_backdrop(dt);
        g_draw.begin(w, h);
        g_ui.begin(dt);
        if (g_app.page == MP_NONE) g_app.page = MP_MAIN;
        float s = g_ui.s;
        float tx = g_app.w * 0.66f, ty = g_app.h * 0.10f;
        if (g_app.page == MP_MAIN) g_draw.text(FONT_GOTHIC, tx + 2, ty + 3, 60 * s, col(0, 0, 0, 0.6f), "Revenant Risen", ALIGN_CENTER);
        if (g_app.page == MP_MAIN) g_draw.text(FONT_GOTHIC, tx, ty, 60 * s, col(0.88f, 0.80f, 0.62f, 0.95f), "Revenant Risen", ALIGN_CENTER);
        if (g_app.page == MP_MAIN) g_draw.text(FONT_ITALIC, tx, ty + 84 * s, 15 * s, col(0.75f, 0.70f, 0.60f, 0.8f), "an island, a story, and a way off it", ALIGN_CENTER);
        if (g_app.status[0]) g_draw.text(FONT_ITALIC, tx, ty + 112 * s, 14 * s, UI_RED, g_app.status, ALIGN_CENTER);
        /* the version, in the corner */
        g_draw.text(FONT_ROMAN, g_app.w - 14 * s, g_app.h - 22 * s, 14 * s, col(0.75f, 0.70f, 0.60f, 0.7f),
                    "version " RV_VERSION, ALIGN_RIGHT);
    }
    menu_frame(dt);
    if (g_set.show_fps) {
        char b[32];
        rv_fmt(b, sizeof b, "%.0f fps", g_app.fps);
        g_draw.text(FONT_ROMAN, 8, 8, 12 * g_ui.s, UI_DIM, b);
    }
    g_ui.end();
    g_draw.end();
    plat_frame_end();
    gfx_remake_frame();
    g_in.end_frame();
}

extern "C" void rv_key(int code, int down)
{
    if (code < 0 || code >= KEY_COUNT) return;
    if (down && !g_in.down[code]) g_in.pressed[code] = true;
    g_in.down[code] = down != 0;
}

extern "C" void rv_char(int c) { if (g_in.nchars < RV_COUNT(g_in.chars)) g_in.chars[g_in.nchars++] = c; }

extern "C" void rv_mouse(float x, float y)
{
    g_in.dmx += x - g_in.mx;
    g_in.dmy += y - g_in.my;
    g_in.mx = x;
    g_in.my = y;
    for (int b = 0; b < 3; ++b)
        if (g_in.btn[b] && (rv_fabs(x - g_in.press_x[b]) > 5 || rv_fabs(y - g_in.press_y[b]) > 5)) g_in.dragged[b] = true;
}

extern "C" void rv_button(int b, int down)
{
    if (b < 0 || b > 2) return;
    if (down) { g_in.bpress[b] = true; g_in.press_x[b] = g_in.mx; g_in.press_y[b] = g_in.my; g_in.dragged[b] = false; }
    else g_in.brelease[b] = true;
    g_in.btn[b] = down != 0;
}

extern "C" void rv_wheel(float d) { g_in.wheel += d; }
/* testing from the browser's console: into the n-th building */
extern "C" int rv_dev_visit(int n) { return game_dev_visit(n); }
extern "C" int rv_dev_give(int n) { return game_dev_give(n); }
extern "C" int rv_dev_thing(int k) { return game_dev_thing(k); }
extern "C" int rv_dev_examine(int k) { return game_dev_examine(k); }
extern "C" int rv_dev_bkind(int b) { return game_dev_bkind(b); }
extern "C" int rv_dev_stairs(int k) { return game_dev_stairs(k); }
extern "C" int rv_dev_die(void) { return game_dev_die(); }
/* testing: person n warm towards the player and at a given stage of love */
extern "C" int rv_dev_love(int n, int lv)
{
    if (n < 0 || n >= g_story.nnpc) return 0;
    g_game.npc[n].flags |= NF_MET;
    g_game.npc[n].regard += 75.0f - npc_regard(n);
    love_set(n, lv);
    return 1;
}
/* testing: the visitor from the mainland lands now, with the player close
 * by; murder=1 has them see the player do murder first. The visitor, or -1 */
extern "C" int rv_dev_arrive(int murder)
{
    int v = g_story.visitor;
    if (v < 0 || !g_game.active) return -1;
    visit_arrive_now();
    g_game.npc[v].flags |= NF_MET;
    g_game.pos = g_game.npc[v].pos + v3(1.6f, 0, 0.6f);
    g_game.area = g_game.npc[v].area;
    if (murder) {
        int victim = -1;
        for (int n = 0; n < g_story.nnpc && victim < 0; ++n)
            if (n != v && g_story.npc[n].state == NS_LIVING) victim = n;
        life_deed(D_MURDER, g_game.pos, victim);
    }
    return v;
}
extern "C" int rv_dev_near(int kind, int i) { return life_dev_near(kind, i) ? 1 : 0; }
/* testing: every ghost in one form (a GhostForm), or -1 for each its own */
extern "C" int rv_dev_ghost(int f) { g_dev_ghost_form = f; return 1; }
/* testing: set the clock to an hour of the day (the sun and the people follow) */
extern "C" int rv_dev_hour(int h)
{
    g_story.start_hour = (float)(h % 24) - g_game.played / 3600.0f;
    while (g_story.start_hour < 0) g_story.start_hour += 24.0f;
    return 1;
}
/* testing: turn the camera to the sun (0) or the moon (1), looking up as far
 * as it goes; returns how high it stands, in hundredths (1.00 overhead) */
extern "C" int rv_dev_look(int which)
{
    V3 d = which ? g_sky.moon_dir : g_sky.sun_dir;
    g_sky.weather = WX_CLEAR;
    if (which >= 10) { g_sky.moon_phase = which - 10; d = g_sky.moon_dir; }   /* 10..17: that phase of the moon */
    g_game.cam_yaw = rv_atan2(-d.x, -d.z) + 0.3f;   /* a little aside, clear of the player's head */
    g_game.cam_pitch = -0.5f;
    return (int)(d.y * 100.0f);
}
/* testing: the seed the New Island page will use */
extern "C" int rv_dev_seed(int seed)
{
    if (!g_app.seed_txt[0]) {
        newgame_defaults(&g_app.ng);
        g_app.ng.difficulty = g_set.difficulty;
        g_app.ng.size = g_set.size;
    }
    g_app.ng.seed = (u32)seed;
    rv_fmt(g_app.seed_txt, sizeof g_app.seed_txt, "%u", (u32)seed);
    return 1;
}

extern "C" void rv_focus(int has)
{
    g_in.focus = has != 0;
    if (!has) {
        for (int i = 0; i < KEY_COUNT; ++i) g_in.down[i] = false;
        if (g_app.state == AS_PLAY && g_game.active && !g_game.over && g_app.page == MP_NONE) g_app.page = MP_MAIN;
    }
}

extern "C" void rv_audio(short *out, int frames, int rate) { audio_mix(out, frames, rate); }

extern "C" void rv_import(const u8 *data, u32 len)
{
    /* keep a copy: the platform's buffer is not ours */
    static u8 *buf;
    static u32 cap;
    if (len > cap) { buf = (u8 *)g_perm.alloc(len); cap = len; }
    if (!buf) return;
    rv_memcpy(buf, data, len);
    g_app.import_data = buf;
    g_app.import_len = len;
    g_app.state = AS_MAKING;
    g_app.page = MP_NONE;
}
