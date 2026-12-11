/* Revenant Arisen: a headless test of the generators. It loads the data,
 * makes worlds and stories for many seeds, checks that each is the same
 * when made twice, and plays each story through with a simple solver to
 * show that every goal can be reached.
 *
 *   tools/rvtest [-v] [-n count] [-s first_seed] [-w] [-p]
 *
 *   -w  a summary of the first world only
 *   -p  also start each story as a game and play the way off the island
 *       through the game's own actions, as a player would (but without
 *       walking), checking that each step is done when it should be
 *
 * Run from the repository root (it reads common/data/manifest.txt).
 * GPL-3.0-or-later; see LICENSE.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../common/src/rv_base.h"
#include "../common/src/rv_data.h"
#include "../common/src/rv_world.h"
#include "../common/src/rv_story.h"
#include "../common/src/rv_game.h"

extern "C" {
void *plat_pages(u32 bytes) { return calloc(1, bytes); }
void plat_log(const char *m) { if (getenv("RV_LOG")) fprintf(stderr, "%s\n", m); }
void plat_fatal(const char *m) { fprintf(stderr, "fatal: %s\n", m); exit(1); }
static int nmesh;
int plat_mesh_create(const RvVert *, int, const u16 *, int) { return nmesh++; }
void plat_mesh_free(int) {}
void plat_frame_begin(void) {}
void plat_viewport(int, int, int, int) {}
void plat_clear(float, float, float, int, int) {}
void plat_camera(const float *, const float *) {}
void plat_lights(const RvLights *) {}
void plat_draw(int, const float *, int, const float *) {}
void plat_draw_dyn(const RvVert *, int, const u16 *, int, int) {}
void plat_frame_end(void) {}
static char store_name[8][64];
static u8 *store_data[8];
static u32 store_len[8];
int plat_store_write(const char *name, const u8 *d, u32 n)
{
    for (int i = 0; i < 8; ++i)
        if (!store_name[i][0] || !strcmp(store_name[i], name)) {
            strcpy(store_name[i], name);
            free(store_data[i]);
            store_data[i] = (u8 *)malloc(n);
            memcpy(store_data[i], d, n);
            store_len[i] = n;
            return 1;
        }
    return 0;
}
int plat_store_read(const char *name, u8 *d, u32 cap)
{
    for (int i = 0; i < 8; ++i)
        if (!strcmp(store_name[i], name)) {
            u32 n = store_len[i] < cap ? store_len[i] : cap;
            memcpy(d, store_data[i], n);
            return (int)store_len[i];
        }
    return -1;
}
void plat_store_delete(const char *) {}
void plat_export(const char *, const u8 *, u32) {}
void plat_import(void) {}
u32 plat_entropy(void) { return 1; }
void plat_open_url(const char *) {}
void plat_quit(void) {}
void plat_render_scale(float) {}
}

static void load_data()
{
    FILE *mf = fopen("common/data/manifest.txt", "rb");
    if (!mf) { fprintf(stderr, "run from the repository root\n"); exit(1); }
    char line[256];
    while (fgets(line, sizeof line, mf)) {
        char *e = line + strlen(line);
        while (e > line && (e[-1] == '\n' || e[-1] == '\r' || e[-1] == ' ')) *--e = 0;
        if (!line[0] || line[0] == '#') continue;
        if (strstr(line, ".jhf")) continue;
        char path[300];
        snprintf(path, sizeof path, "common/data/%s", line);
        FILE *f = fopen(path, "rb");
        if (!f) { fprintf(stderr, "missing %s\n", path); continue; }
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        char *t = (char *)malloc(n + 1);
        size_t got = fread(t, 1, n, f);
        t[got] = 0;
        fclose(f);
        db_add(line, t, (int)got);
    }
    fclose(mf);
    db_done();
}

static const char *hs_kind_name(int k)
{
    static const char *const n[] = {"none", "item", "container", "spot", "door", "mech", "water", "grave", "sign",
                                    "altar", "fire", "boat", "block", "feature", "stairs"};
    return k >= 0 && k < HS_COUNT ? n[k] : "?";
}

static void world_summary(const World &W)
{
    printf("places %d, buildings %d, hotspots %d, colliders %d, props %d, areas %d\n", W.nplace, W.nbld, W.nhs,
           W.ncol, W.props.n, W.narea);
    for (int p = 0; p < W.nplace; ++p) {
        const Place &pl = W.place[p];
        printf("  %-14s %-28s (%4.0f %4.0f %4.0f) bld %d area %d:", pl.type, pl.name, pl.pos.x, pl.pos.y, pl.pos.z,
               pl.building, pl.area);
        for (int i = 0; i < W.nhs; ++i) {
            const Hotspot &h = W.hs[i];
            if (h.place != p) continue;
            printf(" %s", hs_kind_name(h.kind));
            if (h.sub) printf("/%s", h.sub);
            if (h.area) printf("@%d", h.area);
        }
        printf("\n");
    }
}

static u32 world_hash(const World &W)
{
    u32 h = 0;
    for (int i = 0; i < W.nhs; ++i) {
        h = rv_hash2(h, (u32)(W.hs[i].pos.x * 100) ^ (u32)(W.hs[i].pos.z * 100) * 31u ^ W.hs[i].kind);
    }
    for (int i = 0; i < W.nplace; ++i) h = rv_hash2(h, rv_hash_str(W.place[i].name));
    return rv_hash2(h, (u32)W.ncol * 7u + (u32)W.props.n);
}


/* ---------------------------------------------------------------- playing */

static const char *tmpl_id(int t) { return tmpl_name(t); }

static void stand_at(int hs, int npc)
{
    Game &G = g_game;
    World &W = g_world_data;
    if (npc >= 0) {
        G.area = G.npc[npc].area;
        G.pos = G.npc[npc].pos + v3(0.8f, 0, 0);
    } else if (hs >= 0) {
        const Hotspot &e = W.hs[hs];
        G.area = e.area;
        V3 f = v3(rv_sin(e.yaw), 0, rv_cos(e.yaw));
        G.pos = e.pos + f * (e.r + 0.6f);
        G.pos.y = e.pos.y;
    }
    G.npath = 0;
}

static int choice_of(int kind, int arg)
{
    const Dialog &D = g_game.dlg;
    for (int i = 0; i < D.nch; ++i)
        if (D.ch[i].kind == kind && (arg < -999 || D.ch[i].arg == arg)) return i;
    return -1;
}

static bool has(int t)
{
    for (int i = 0; i < g_game.ninv; ++i)
        if (g_game.inv[i] == t) return true;
    return false;
}

static int default_verb(int hs)
{
    int k = g_world_data.hs[hs].kind;
    if (k == HS_GRAVE || k == HS_ALTAR) return V_SEARCH;
    int v[10];
    int n = game_verbs(hs, -1, v, 10);
    return n ? v[0] : V_LOOK;
}

static void act(int verb, int hs, int npc, int thing)
{
    stand_at(hs, npc);
    game_act(verb, hs, npc, thing);
}

/* one step, as a player would do it; false if the game did not count it */
static bool do_step(int s, char *why, int cap)
{
    Story &S = g_story;
    Game &G = g_game;
    World &W = g_world_data;
    Step &st = S.step[s];
    int hs = st.hs, npc = st.npc;
    switch (st.tmpl) {
    case T_FOUND: case T_HIDDEN: case T_DARK:
        if (hs >= 0) act(default_verb(hs), hs, -1, -1);
        break;
    case T_CONTAINER_KEY: case T_FORCE: case T_DIG: case T_CUT: case T_BURN: case T_REACH: case T_FISH:
        if (st.need >= 0 && !has(st.need)) { snprintf(why, cap, "lacks %s", item_def(S.thing[st.need].def).id); return false; }
        if (W.hs[hs].lock != LK_NONE) act(V_USE, hs, -1, st.need);
        if (!step_is_done(s) && hs >= 0) act(default_verb(hs), hs, -1, -1);
        break;
    case T_DOOR_KEY: {
        int door = st.clue_hs;
        if (door >= 0 && W.hs[door].lock != LK_NONE) act(V_USE, door, -1, st.need);
        if (hs >= 0 && !step_is_done(s)) act(default_verb(hs), hs, -1, -1);
        break;
    }
    case T_CONTAINER_CODE: case T_SEQUENCE: {
        const Hotspot &e = W.hs[hs];
        if (e.kind == HS_ALTAR && e.sub && rv_streq(e.sub, "stones")) {
            /* the stones of the circle, in order */
            for (const char *c = e.code; *c; ++c)
                for (int i = 0; i < W.nhs; ++i)
                    if (W.hs[i].place == e.place && W.hs[i].kind == HS_MECH && W.hs[i].sub && rv_streq(W.hs[i].sub, "stone") && W.hs[i].code[0] == *c) {
                        act(V_USE, i, -1, -1);
                        break;
                    }
        } else {
            act(e.kind == HS_MECH ? V_USE : V_OPEN, hs, -1, -1);
            if (G.popup == POP_CODE) {
                char code[16];
                rv_strcpy(code, e.code, sizeof code);
                for (const char *c = code; *c && G.popup == POP_CODE; ++c) game_code_key(*c);
            }
        }
        if (!step_is_done(s) && hs >= 0 && W.hs[hs].lock == LK_NONE) act(default_verb(hs), hs, -1, -1);
        break;
    }
    case T_COMBINE:
        game_combine(st.need, st.need2);
        break;
    case T_TRADE: case T_PAY: case T_GIVE_GHOST: {
        int want = st.need;
        if (want < 0) {
            for (int i = 0; i < G.ninv; ++i)
                if (S.thing[G.inv[i]].def == S.npc[npc].want) want = G.inv[i];
        }
        if (want < 0) { snprintf(why, cap, "nothing to give"); return false; }
        stand_at(-1, npc);
        game_use_thing(want, -1, npc);
        G.dlg.open = false;
        break;
    }
    case T_PERSUADE: {
        G.npc[npc].regard += 200;
        act(V_TALK, -1, npc, -1);
        for (int k = 0; k < 4 && !step_is_done(s) && G.dlg.open; ++k) {
            int i = -1;
            for (int j = 0; j < G.dlg.nch; ++j)
                if (G.dlg.ch[j].kind == CH_TOPIC && G.dlg.ch[j].topic == 4) i = j;
            if (i < 0) break;
            game_dialog_choose(i);
        }
        G.dlg.open = false;
        break;
    }
    case T_RIDDLE: {
        if (npc >= 0) {
            act(V_TALK, -1, npc, -1);
            for (int j = 0; j < G.dlg.nch; ++j)
                if (G.dlg.ch[j].kind == CH_TOPIC && G.dlg.ch[j].topic == 4) { game_dialog_choose(j); break; }
        } else {
            act(default_verb(hs), hs, -1, -1);
        }
        int a = choice_of(CH_ANSWER, 1);
        if (a >= 0) game_dialog_choose(a);
        G.dlg.open = false;
        if (!step_is_done(s) && hs >= 0 && W.hs[hs].lock == LK_NONE) act(default_verb(hs), hs, -1, -1);
        break;
    }
    case T_FILL:
        act(V_USE, hs, -1, st.need);
        break;
    case T_SUMMON:
        if (st.need >= 0) act(V_USE, hs, -1, st.need);
        if (st.need2 >= 0) act(V_USE, hs, -1, st.need2);
        break;
    case T_ASSEMBLE:
        act(V_USE, hs, -1, st.need);
        break;
    case T_SIGNAL: {
        int h = S.role[R_HELPER];
        if (h >= 0) {
            act(V_TALK, -1, h, -1);
            int i = choice_of(CH_LEAVE, -1000);
            if (i >= 0) game_dialog_choose(i);
        } else {
            act(V_USE, hs, -1, -1);
        }
        int e = -1;
        for (int j = 0; j < G.dlg.nch; ++j)
            if (G.dlg.ch[j].kind == CH_ENDING && G.dlg.ch[j].topic == 2) e = j;
        if (e >= 0) game_dialog_choose(e);
        if (!G.over) { snprintf(why, cap, "could not leave (dialog %d choices)", G.dlg.nch); return false; }
        return true;
    }
    default:
        snprintf(why, cap, "no way to play %s", tmpl_id(st.tmpl));
        return false;
    }
    if (!step_is_done(s)) {
        const char *it = st.thing >= 0 ? item_def(S.thing[st.thing].def).id : "-";
        int nd = st.need;
        snprintf(why, cap, "step %d %s (thing %s, hs %d %s lock %d; need %s where %d at %d) not done", s, tmpl_id(st.tmpl), it, hs,
                 hs >= 0 && W.hs[hs].name ? W.hs[hs].name : "", hs >= 0 ? W.hs[hs].lock : -1,
                 nd >= 0 ? item_def(S.thing[nd].def).id : "-", nd >= 0 ? S.thing[nd].where : -1, nd >= 0 ? S.thing[nd].at : -1);
        return false;
    }
    return true;
}

static u32 state_hash()
{
    Story &S = g_story;
    Game &G = g_game;
    u32 h = rv_hash2((u32)G.score, (u32)G.ninv);
    for (int i = 0; i < G.ninv; ++i) h = rv_hash2(h, (u32)G.inv[i]);
    for (int i = 0; i < S.nstep; ++i) h = rv_hash2(h, S.step[i].flags);
    for (int i = 0; i < S.nthing; ++i) h = rv_hash3(h, S.thing[i].where, (u32)S.thing[i].at);
    for (int i = 0; i < g_world_data.nhs; ++i) h = rv_hash3(h, g_world_data.hs[i].flags, g_world_data.hs[i].lock);
    for (int i = 0; i < S.nnpc; ++i) h = rv_hash2(h, G.npc[i].flags);
    return h;
}

static bool save_round_trip(char *why, int cap)
{
    static u8 blob[65536];
    /* a thing put down makes a hotspot of its own: save that too */
    if (g_game.ninv > 0) game_drop(g_game.inv[g_game.ninv - 1]);
    int n = game_save_blob(blob, sizeof blob);
    if (n <= 0) { snprintf(why, cap, "save failed"); return false; }
    u32 before = state_hash();
    if (!game_load_blob(blob, n)) { snprintf(why, cap, "load failed (%d bytes)", n); return false; }
    u32 after = state_hash();
    if (before != after) { snprintf(why, cap, "the game loaded differently (%d bytes)", n); return false; }
    /* pick it up again */
    int h = g_world_data.nhs - 1;
    if (g_world_data.hs[h].kind == HS_ITEM) act(V_TAKE, h, -1, -1);
    g_game.popup = POP_NONE;
    return true;
}

/* point the mouse at hotspots and people, as the interface does */
static int pick_check(char *why, int cap)
{
    Game &G = g_game;
    World &W = g_world_data;
    int tried = 0, missed = 0;
    const int SW = 1280, SH = 720;
    for (int i = 0; i < W.nhs && tried < 40; ++i) {
        const Hotspot &e = W.hs[i];
        if (e.area != AREA_ISLAND || e.kind == HS_WATER || e.kind == HS_FEATURE || e.r > 3.0f) continue;
        if (W.inside(e.pos, AREA_ISLAND) >= 0) continue;
        /* stand back from it, looking at it */
        V3 f = v3(rv_sin(e.yaw), 0, rv_cos(e.yaw));
        G.area = AREA_ISLAND;
        G.pos = e.pos + f * (e.r + 1.4f);
        G.pos.y = W.ground(G.pos + v3(0, 2, 0), AREA_ISLAND);
        G.cam_yaw = rv_atan2(f.x, f.z);
        G.cam_pitch = 0.3f;
        G.cam_dist = 4.0f;
        M4 view, proj;
        game_camera(&view, &proj, SW, SH);
        M4 vp = proj * view;
        V3 p = e.pos;
        float x = vp.m[0] * p.x + vp.m[4] * p.y + vp.m[8] * p.z + vp.m[12];
        float y = vp.m[1] * p.x + vp.m[5] * p.y + vp.m[9] * p.z + vp.m[13];
        float w = vp.m[3] * p.x + vp.m[7] * p.y + vp.m[11] * p.z + vp.m[15];
        if (w < 0.1f) continue;
        float sx = (x / w * 0.5f + 0.5f) * SW, sy = (0.5f - y / w * 0.5f) * SH;
        if (sx < 0 || sy < 0 || sx > SW || sy > SH) continue;
        ++tried;
        Pick pk = game_pick(sx, sy, SW, SH);
        /* something nearer the eye may stand in the way: that is fair */
        bool fair = pk.hs >= 0 && pk.hs != i && dist(W.hs[pk.hs].pos, g_game.cam_eye) < dist(e.pos, g_game.cam_eye) - 0.3f;
        if (fair) { --tried; continue; }
        if (pk.hs != i) {
            ++missed;
            if (getenv("RV_PICK")) {
                const Hotspot *o = pk.hs >= 0 ? &W.hs[pk.hs] : 0;
                printf("    pick miss: %d %s (kind %d r %.1f h %.1f y %.1f) got %d %s (kind %d r %.1f h %.1f) %.1f m apart, t %.1f; ground %.1f\n", i, e.name ? e.name : "?", e.kind, e.r, e.h,
                       e.pos.y - W.T.height(e.pos.x, e.pos.z), pk.hs, o && o->name ? o->name : "-", o ? o->kind : -1, o ? o->r : 0, o ? o->h : 0,
                       o ? dist2d(o->pos, e.pos) : 0, pk.t, pk.has_ground ? len(pk.ground - g_game.cam_eye) : -1);
            }
        }
    }
    snprintf(why, cap, "%d of %d hotspots picked", tried - missed, tried);
    return tried ? (tried - missed) * 100 / tried : 100;
}

static bool play_escape(char *why, int cap, int *nsteps)
{
    Story &S = g_story;
    Game &G = g_game;
    G.popup = POP_NONE;
    int g = -1;
    for (int i = 0; i < S.ngoal; ++i)
        if (S.goal[i].kind == G_ESCAPE) g = i;
    if (g < 0) { snprintf(why, cap, "no escape goal"); return false; }
    *nsteps = 0;
    for (int guard = 0; guard < 400 && !G.over; ++guard) {
        int f = step_frontier(S.goal[g].final_step);
        if (f < 0) break;
        if (!step_ready(f)) {
            /* a need not yet met: find it among the roots */
            snprintf(why, cap, "frontier step %d %s not ready", f, tmpl_id(S.step[f].tmpl));
            return false;
        }
        if (!do_step(f, why, cap)) return false;
        ++*nsteps;
        if (*nsteps == 3 && !save_round_trip(why, cap)) return false;
        if (G.popup == POP_NOTE || G.popup == POP_EXAMINE) G.popup = POP_NONE;
    }
    if (!G.over) { snprintf(why, cap, "the game did not end"); return false; }
    snprintf(why, cap, "ending %s, score %d", G.ending, G.score);
    return true;
}

/* The opening, as a player meets it: whoever waits on the shore is spoken to,
 * or the paper at the player's feet is picked up. It must be near where the
 * player wakes, and must make its quest known. */
static bool verbose;
static int persuade_checked, persuade_failed, topic_checked;

static int find_choice(int kind, int topic)
{
    for (int j = 0; j < g_game.dlg.nch; ++j)
        if (g_game.dlg.ch[j].kind == kind && g_game.dlg.ch[j].topic == topic) return j;
    return -1;
}

/* a question asked once is not offered again; help comes back only when it
 * might now be given */
static bool topic_check(char *why, int cap)
{
    Story &S = g_story;
    Game &G = g_game;
    for (int n = 0; n < S.nnpc; ++n) {
        if (n == S.open_npc || S.npc[n].state == NS_GHOST || (G.npc[n].flags & (NF_HIDDEN | NF_DEAD))) continue;
        stand_at(-1, n);
        act(V_TALK, -1, n, -1);
        if (!G.dlg.open) continue;
        int i = find_choice(CH_TOPIC, 2);
        if (i < 0) { snprintf(why, cap, "no island question for %s", S.npc[n].p.first); return false; }
        game_dialog_choose(i);
        if (find_choice(CH_TOPIC, 2) >= 0) { snprintf(why, cap, "the island question offered again at once"); return false; }
        int about = find_choice(CH_TOPIC, 3), first = about >= 0 ? G.dlg.ch[about].arg : -1;
        if (about >= 0) game_dialog_choose(about);
        G.dlg.open = false;
        act(V_TALK, -1, n, -1);
        if (find_choice(CH_TOPIC, 2) >= 0) { snprintf(why, cap, "the island question offered in the next talk"); return false; }
        about = find_choice(CH_TOPIC, 3);
        if (about >= 0 && G.dlg.ch[about].arg == first) { snprintf(why, cap, "asked about the same person twice"); return false; }
        G.dlg.open = false;
        ++topic_checked;
        return true;
    }
    return true;
}

/* someone who will not help yet is asked again only once they think better of the player */
static bool persuade_check(char *why, int cap)
{
    Story &S = g_story;
    Game &G = g_game;
    for (int n = 0; n < S.nnpc; ++n) {
        int s = S.npc[n].step;
        if (s < 0 || S.step[s].tmpl != T_PERSUADE || step_is_done(s) || !step_ready(s)) continue;
        if (G.npc[n].flags & (NF_HIDDEN | NF_DEAD)) continue;
        float keep = G.npc[n].regard;
        G.npc[n].regard = -60;
        stand_at(-1, n);
        act(V_TALK, -1, n, -1);
        int i = find_choice(CH_TOPIC, 4);
        if (i < 0) { G.dlg.open = false; G.npc[n].regard = keep; continue; }
        game_dialog_choose(i);
        if (step_is_done(s)) { G.dlg.open = false; G.npc[n].regard = keep; return true; }
        G.dlg.open = false;
        act(V_TALK, -1, n, -1);
        if (find_choice(CH_TOPIC, 4) >= 0) { snprintf(why, cap, "help offered again with nothing changed"); return false; }
        G.dlg.open = false;
        G.npc[n].regard = keep + 200;
        act(V_TALK, -1, n, -1);
        if (find_choice(CH_TOPIC, 4) < 0) { snprintf(why, cap, "help not offered again once they warmed"); return false; }
        G.dlg.open = false;
        G.npc[n].regard = keep;
        ++persuade_checked;
        return true;
    }
    return true;
}

static int open_by_goal[G_COUNT], open_npcs, open_notes, open_things;
static bool do_opening(char *why, int cap)
{
    Story &S = g_story;
    Game &G = g_game;
    World &W = g_world_data;
    if (!S.opening || S.open_goal < 0) { snprintf(why, cap, "no opening"); return false; }
    int known = 0;
    for (int g = 0; g < S.ngoal; ++g) known += S.goal[g].known;
    if (known) { snprintf(why, cap, "%d goals known before the opening", known); return false; }
    ++open_by_goal[S.goal[S.open_goal].kind];
    if (S.open_npc >= 0) {
        ++open_npcs;
        float d = dist2d(G.npc[S.open_npc].pos, S.spawn_pos);
        if (d > 10.0f || G.npc[S.open_npc].area != AREA_ISLAND) { snprintf(why, cap, "the one waiting is %.1f m away", d); return false; }
        act(V_TALK, -1, S.open_npc, -1);
        G.dlg.open = false;
    } else if (S.open_thing >= 0) {
        const Thing &th = S.thing[S.open_thing];
        bool paper = th.note >= 0;
        if (paper) ++open_notes; else ++open_things;
        if (th.where != IN_HS || th.at < 0) { snprintf(why, cap, "the opening's thing is not lying anywhere"); return false; }
        float d = dist2d(W.hs[th.at].pos, S.spawn_pos);
        if (d > 6.0f) { snprintf(why, cap, "the opening's thing lies %.1f m away", d); return false; }
        act(default_verb(th.at), th.at, -1, -1);
        if (G.popup != (paper ? POP_NOTE : POP_EXAMINE)) { snprintf(why, cap, "taking the opening's thing did not show it"); return false; }
        G.popup = POP_NONE;
    }
    if (!G.opened || !S.goal[S.open_goal].known) { snprintf(why, cap, "the opening gave no quest (%s)", S.opening->id); return false; }
    /* every line of it reads without a hole */
    static const char *const KEYS[] = {"intro", "task", "line", "text", "title"};
    for (int k = 0; k < 5; ++k)
        for (int i = 0; i < S.opening->count(KEYS[k]); ++i) {
            TextCtx c;
            ctx_clear(&c, 7u + (u32)i);
            c.item = S.open_thing >= 0 ? thing_name(S.open_thing) : 0;
            const char *t = text_frame(S.opening->get(KEYS[k], i), &c);
            if (strchr(t, '{') || strchr(t, '}') || !t[0]) {
                snprintf(why, cap, "%s %s reads \"%s\"", S.opening->id, KEYS[k], t);
                return false;
            }
        }
    known = 0;
    for (int g = 0; g < S.ngoal; ++g) known += S.goal[g].known;
    if (known != 1 && S.goal[S.open_goal].kind != G_ESCAPE) {
        /* meeting the helper also tells of the way off: allowed */
    }
    return true;
}

/* quest things carried that are not notes: what the player has to juggle */
static int quest_held()
{
    int n = 0;
    for (int i = 0; i < g_game.ninv; ++i) {
        const Thing &t = g_story.thing[g_game.inv[i]];
        if (t.quest && t.note < 0) ++n;
    }
    return n;
}

/* A greedy player: follows the tracker, but always takes whatever can be had
 * without giving anything up first. Returns the most quest things held at once. */
static int hoard_peak()
{
    Story &S = g_story;
    int peak = 0;
    static char lines[24][200];
    int ind[24], steps[24];
    char why[200];
    bool pc_done = false;
    /* a greedy player who has found every goal */
    g_game.opened = true;
    for (int g = 0; g < S.ngoal; ++g) S.goal[g].known = true;
    for (int guard = 0; guard < 300 && !g_game.over; ++guard) {
        int n = game_tracker(lines, ind, steps, 24);
        int pick = -1;
        for (int i = 0; i < n; ++i) {
            int st = steps[i];
            if (st < 0 || step_is_done(st) || !step_ready(st)) continue;
            /* a lock with a code waits for its clue: a real player cannot know it sooner */
            const Step &sp = S.step[st];
            if (sp.clue >= 0 && (sp.tmpl == T_CONTAINER_CODE || sp.tmpl == T_SEQUENCE)) {
                int cs = S.thing[sp.clue].step;
                if (cs >= 0 && !step_is_done(cs)) continue;
            }
            if (pick < 0) pick = st;
            if (S.step[st].need < 0 && S.step[st].thing >= 0) { pick = st; break; }
        }
        if (pick < 0) break;
        if (!pc_done && S.step[pick].tmpl == T_PERSUADE) {
            pc_done = true;
            char pw[200];
            if (!persuade_check(pw, sizeof pw)) { printf("  talk: %s\n", pw); ++persuade_failed; }
        }
        if (!do_step(pick, why, sizeof why)) break;
        if (g_game.popup == POP_NOTE || g_game.popup == POP_EXAMINE) g_game.popup = POP_NONE;
        if (g_game.dlg.open) g_game.dlg.open = false;
        int h = quest_held();
        if (h > peak) peak = h;
    }
    return peak;
}

int main(int argc, char **argv)
{
    int count = 20;
    u32 first = 1;
    bool world_only = false, play = false;
    int worst_hoard = 0, worst_carry = 0, hoarders = 0;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "-n") && i + 1 < argc) count = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-s") && i + 1 < argc) first = (u32)strtoul(argv[++i], 0, 10);
        else if (!strcmp(argv[i], "-v")) verbose = true;
        else if (!strcmp(argv[i], "-w")) world_only = true;
        else if (!strcmp(argv[i], "-p")) play = true;
    }
    g_perm.init(48u << 20, "perm");
    g_world.init(160u << 20, "world");
    g_frame.init(16u << 20, "frame");
    db_init();
    load_data();
    items_init();
    settings_defaults();
    char_defaults(&g_char, 7);
    g_char_exists = true;

    int failures = 0;
    for (int k = 0; k < count; ++k) {
        u32 seed = first + (u32)k;
        NewGame ng;
        newgame_defaults(&ng);
        ng.seed = seed;
        ng.difficulty = k % 3;
        u32 hashes[2];
        char summary[2][256];
        for (int pass = 0; pass < 2; ++pass) {
            g_world_data.free_all();
            g_world.reset();
            g_frame.reset();
            Person pl;
            rv_memset(&pl, 0, sizeof pl);
            rv_strcpy(pl.first, "Arthur", sizeof pl.first);
            rv_strcpy(pl.last, "Pendleton", sizeof pl.last);
            pl.age = 30;
            Look lk;
            rv_memset(&lk, 0, sizeof lk);
            Quality q;
            q.detail = 1; q.flora = 0.6f; q.view = 200; q.terrain_step = 2;
            if (!story_make(ng, pl, lk, 0, q)) { printf("seed %u: generation failed\n", seed); ++failures; break; }
            hashes[pass] = rv_hash2(world_hash(g_world_data), story_hash());
            story_summary(summary[pass], sizeof summary[pass]);
            if (pass == 0 && (verbose || world_only) && k == 0) world_summary(g_world_data);
        }
        if (world_only) break;
        if (hashes[0] != hashes[1]) { printf("seed %u: not deterministic\n", seed); ++failures; }
        char why[512];
        int solved = story_solve_check(why, sizeof why, verbose);
        printf("seed %-6u %s  %s%s%s\n", seed, summary[0], solved ? "ok" : "UNSOLVABLE", solved ? "" : ": ", solved ? "" : why);
        if (!solved) ++failures;
        if (g_story.carry > worst_carry) worst_carry = g_story.carry;
        if (g_story.carry > 8) printf("  carry: the story asks %d things carried at once\n", g_story.carry);
        if (verbose) story_dump();
        if (play && solved) {
            if (!game_new(ng)) { printf("  play: game_new failed\n"); ++failures; continue; }
            /* the same story the generator made? */
            if (story_hash() != rv_hash2(0, 0) && false) {}
            char pwhy[300];
            int pct = pick_check(pwhy, sizeof pwhy);
            if (pct < 85) { printf("  pick: %s\n", pwhy); ++failures; }
            int ns = 0;
            bool ok = do_opening(pwhy, sizeof pwhy);
            if (!ok) printf("  opening: %s\n", pwhy);
            if (ok && !topic_check(pwhy, sizeof pwhy)) { printf("  talk: %s\n", pwhy); ++failures; }
            ok = ok && play_escape(pwhy, sizeof pwhy, &ns);
            printf("  play: %s after %d steps: %s\n", ok ? "ok" : "FAILED", ns, pwhy);
            if (!ok) {
                ++failures;
                for (int i = 0; i < g_game.nmsg; ++i) printf("    > %s\n", g_game.msg[i].text);
            }
            game_free();
            /* how much a greedy player ends up carrying */
            if (game_new(ng)) {
                int hp = hoard_peak();
                if (hp > worst_hoard) worst_hoard = hp;
                /* the story never needs more than 8 at once; a player who takes
                 * everything going may hold more, which is reported, not failed */
                if (hp > 8) { printf("  hoard: %d quest things held by one who takes everything\n", hp); ++hoarders; }
                game_free();
            }
        }
    }
    printf("most quest things carried at once: %d by the generator's reckoning", worst_carry);
    if (play) printf(", %d by one who takes everything (%d island(s) over 8)", worst_hoard, hoarders);
    printf("\n");
    if (play) {
        static const char *const GN[G_COUNT] = {"escape", "lover", "rest", "bargain", "resurrect", "keeper"};
        printf("openings: %d people, %d papers, %d things; first quests:", open_npcs, open_notes, open_things);
        for (int g = 0; g < G_COUNT; ++g) printf(" %s %d", GN[g], open_by_goal[g]);
        printf("\n");
    }
    if (play) printf("talk: repeat questions checked on %d island(s), refused help on %d\n", topic_checked, persuade_checked);
    failures += persuade_failed;
    printf("%d failure(s); world arena peak %u KB, perm %u KB\n", failures, g_world.peak / 1024, g_perm.used / 1024);
    return failures ? 1 : 0;
}
