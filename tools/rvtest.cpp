/* Revenant Risen: a headless test of the generators. It loads the data,
 * makes worlds and stories for many seeds, checks that each is the same
 * when made twice, and plays each story through with a simple solver to
 * show that every goal can be reached.
 *
 *   tools/rvtest [-v] [-n count] [-s first_seed] [-w] [-p] [-d] [-l] [-a file.wav]
 *
 *   -w  a summary of the first world only
 *   -d  walk through every door with the game's own movement, by the keys
 *       and by clicking, and report the doorways that stop the player
 *   -p  also start each story as a game and play the way off the island
 *       through the game's own actions, as a player would (but without
 *       walking), checking that each step is done when it should be
 *   -l  an hour of island life on each: people's days, nudges and lies,
 *       gossip, the animals, and the ghosts
 *   -a file.wav  a minute of the first island's sound on the strand in
 *       fair weather and a minute in a storm, with its level printed
 *
 * Run from the repository root (it reads common/data/manifest.txt).
 * GPL-3.0-or-later; see LICENSE.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include "../common/src/rv_base.h"
#include "../common/src/rv_data.h"
#include "../common/src/rv_world.h"
#include "../common/src/rv_story.h"
#include "../common/src/rv_game.h"
#include "../common/src/rv_input.h"
#include "../common/src/rv_life.h"
#include "../common/src/rv_karma.h"
#include "../common/src/rv_love.h"
#include "../common/src/rv_visit.h"
#include "../common/src/rv_audio.h"
#include "../common/src/rv_sky.h"

extern "C" {
void *plat_pages(u32 bytes) { return calloc(1, bytes); }
void plat_log(const char *m) { if (getenv("RV_LOG")) fprintf(stderr, "%s\n", m); }
void plat_fatal(const char *m) { fprintf(stderr, "fatal: %s\n", m); exit(1); }
static int nmesh;
int plat_mesh_create(const RvVert *, int, const u16 *, int) { return nmesh++; }
void plat_mesh_free(int) {}
void plat_frame_begin(void) {}
void plat_viewport(int, int, int, int) {}
void plat_scissor(int, int, int, int) {}
void plat_winding(int) {}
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
void plat_store_clear() {}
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

/* which building a hotspot belongs to, as the game reckons it (a thing set
 * into a wall counts as in the room it opens on) */
static int hs_side(int hs)
{
    World &W = g_world_data;
    const Hotspot &e = W.hs[hs];
    int b = W.inside(e.pos + v3(0, 0.3f, 0), e.area, 0);
    if (b >= 0 || e.building < 0 || W.bld[e.building].nsec == 0) return b;
    for (float r = 0.5f; r <= 1.3f; r += 0.4f)
        for (int k = 0; k < 8; ++k) {
            float a = k * (RV_TAU / 8.0f);
            if (W.inside(e.pos + v3(rv_sin(a) * r, 0.3f, rv_cos(a) * r), e.area, 0) == e.building) return e.building;
        }
    return -1;
}

/* a clear place to stand rmin..rmax from p, in building `side` (or out of
 * doors), on ground within 1.5 m of base, nearest pref */
static bool near_spot(V3 p, float base, int area, int side, float rmin, float rmax, V3 pref, V3 *out)
{
    World &W = g_world_data;
    float bestd = 1e9f;
    bool any = false;
    for (float r = rmin; r <= rmax; r += 0.4f)
        for (int k = 0; k < 16; ++k) {
            float a = k * (RV_TAU / 16.0f);
            V3 c = p + v3(rv_sin(a), 0, rv_cos(a)) * r;
            c.y = W.ground(v3(c.x, base + 1.5f, c.z), area);
            if (rv_fabs(c.y - base) > 1.5f || W.blocked(c, 0.34f, area) || W.inside(c + v3(0, 0.5f, 0), area, 0) != side) continue;
            if (area == AREA_ISLAND && W.deep_water(c, area)) continue;
            float sc = dist2d(c, pref) + r * 0.3f;
            if (sc < bestd) { bestd = sc; *out = c; any = true; }
        }
    return any;
}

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
        /* on the thing's own side of any wall, and clear */
        V3 c;
        if (near_spot(e.pos, e.pos.y - e.h * 0.5f, e.area, hs_side(hs), e.r + 0.5f, e.r + 2.5f, G.pos, &c)) G.pos = c;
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

/* stand near it, then do it as a player would: if the game walks there
 * first (round a wall, to a clear spot), let it */
static int g_portrait_codes = 0;   /* code locks whose number a portrait kept */

static void act(int verb, int hs, int npc, int thing)
{
    Game &G = g_game;
    stand_at(hs, npc);
    game_act(verb, hs, npc, thing);
    rv_memset(&g_in, 0, sizeof g_in);
    for (int i = 0; i < 30 * 40 && (G.go_hs >= 0 || G.go_npc >= 0) && !G.over; ++i) {
        game_update(1.0f / 30.0f);
    }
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
    case T_FOUND: case T_HIDDEN: case T_DARK: {
        /* a friendly cat or crow may have brought it to the player (in the
         * checks before this one): it lies where they put it down, and is
         * picked up there; one still carrying it is let finish */
        int at = hs;
        if (st.thing >= 0 && S.thing[st.thing].where == IN_HS && S.thing[st.thing].at >= 0) at = S.thing[st.thing].at;
        for (int i = 0; i < 30 * 60 && at != hs && (W.hs[at].flags & HF_TAKEN) && !G.over; ++i) game_update(1.0f / 30.0f);
        if (at >= 0) act(default_verb(at), at, -1, -1);
        break;
    }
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
            /* a code kept by a portrait: look at it closely first, and see
             * that its plate gives the number */
            if (st.tmpl == T_CONTAINER_CODE && st.clue < 0 && st.clue_hs >= 0) {
                act(V_EXAMINE, st.clue_hs, -1, -1);
                if (G.popup != POP_SCENE) { snprintf(why, cap, "examining the portrait did not open its window"); return false; }
                char want[24], seen[600] = "";
                const Painting *pt = story_painting(st.clue_hs);
                if (pt && pt->roman) roman_year(rv_atoi(st.code), want, sizeof want);
                else rv_strcpy(want, st.code, sizeof want);
                for (int i = 0; i < G.pop_ntext; ++i) { rv_strcat(seen, G.pop_text[i], sizeof seen); rv_strcat(seen, " ", sizeof seen); }
                if (!strstr(seen, want)) { snprintf(why, cap, "the portrait does not show %s: %.200s", want, seen); return false; }
                G.popup = POP_NONE;
                ++g_portrait_codes;
            }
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
        /* they stand by a wall and the place beside them is on its other
         * side: the game walks round to them first, so let it, and offer again */
        if (!step_is_done(s) && (G.go_hs >= 0 || G.go_npc >= 0)) {
            rv_memset(&g_in, 0, sizeof g_in);
            for (int i = 0; i < 30 * 40 && (G.go_hs >= 0 || G.go_npc >= 0) && !G.over; ++i) game_update(1.0f / 30.0f);
            game_use_thing(want, -1, npc);
        }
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
    if (!step_is_done(s) && getenv("RV_STEP") && hs >= 0) {
        const Hotspot &e = W.hs[hs];
        printf("    hs at (%.1f %.1f %.1f) r %.2f yaw %.2f bld %d inside %d; player at (%.1f %.1f %.1f) inside %d area %d; go_hs %d npath %d; door hs %d lock %d\n",
               e.pos.x, e.pos.y, e.pos.z, e.r, e.yaw, e.building, W.inside(e.pos + v3(0, 0.3f, 0), e.area, 0), G.pos.x, G.pos.y, G.pos.z,
               W.inside(G.pos + v3(0, 0.5f, 0), G.area, 0), G.area, G.go_hs, G.npath, st.clue_hs, st.clue_hs >= 0 ? W.hs[st.clue_hs].lock : -1);
        printf("    path (ipath %d):", G.ipath);
        for (int q = 0; q < G.npath; ++q) printf(" (%.2f %.2f %.2f)", G.path[q].x, G.path[q].y, G.path[q].z);
        printf("\n");
        for (int q = 0; q < W.nway; ++q)
            if (dist2d(W.way[q].c, e.pos) < 8) printf("    doorway c (%.2f %.2f %.2f) n (%.2f %.2f) hw %.2f\n", W.way[q].c.x, W.way[q].c.y, W.way[q].c.z, W.way[q].n.x, W.way[q].n.z, W.way[q].hw);
        for (int q = 0; q < W.ndoor; ++q)
            if (dist2d(W.door[q].hinge, e.pos) < 8) printf("    door hinge (%.2f %.2f) open %.2f target %.2f col off %d\n", W.door[q].hinge.x, W.door[q].hinge.z, W.door[q].open, W.door[q].target, W.door[q].col >= 0 ? W.col[W.door[q].col].off : -1);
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

/* what makes an island this island whatever its quality: its places, its
 * buildings, and every thing to act on, where it is and what it is */
static int regrade_tries, regrade_fails;
static u32 world_identity()
{
    World &W = g_world_data;
    Story &S = g_story;
    u32 h = rv_hash3((u32)W.nplace, (u32)W.nbld, (u32)g_game.base_nhs);
    h = rv_hash3(h, (u32)W.ndoor, (u32)W.nlight);
    h = rv_hash3(h, (u32)S.nstep, (u32)S.nnpc);
    for (int i = 0; i < g_game.base_nhs; ++i) {
        const Hotspot &e = W.hs[i];
        h = rv_hash3(h, (u32)e.kind, (u32)(e.place + 1));
        h = rv_hash3(h, (u32)e.area, (u32)(e.building + 1));
        h = rv_hash3(h, (u32)(int)floorf(e.pos.x * 4.0f + 0.5f), (u32)(int)floorf(e.pos.z * 4.0f + 0.5f));
    }
    for (int i = 0; i < W.nbld; ++i) h = rv_hash3(h, (u32)W.bld[i].kind, (u32)(int)floorf(W.bld[i].pos.x * 4.0f + 0.5f));
    for (int i = 0; i < S.nnpc; ++i) h = rv_hash3(h, (u32)(int)floorf(S.npc[i].home_pos.x * 4.0f + 0.5f), (u32)(int)floorf(S.npc[i].home_pos.z * 4.0f + 0.5f));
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
    /* and the island made again at another quality (as the Settings page
     * does, mid-game): the same game on the same island, finer or coarser */
    {
        static const Quality ALT[4] = {{0, 0.2f, 120, 2}, {4, 1.5f, 400, 1}, {2, 1.0f, 220, 1}, {1, 0.4f, 160, 1}};
        const Quality &q = ALT[g_world_data.seed % 4u];
        u32 wi = world_identity();
        /* for saying what changed, should it come back different */
        static Hotspot hs0[MAX_HOTSPOTS];
        static V3 bld0[64], home0[64];
        int nhs0 = g_game.base_nhs, nbld0 = g_world_data.nbld, nnpc0 = g_story.nnpc;
        int cnt0[6] = {g_world_data.nplace, g_world_data.nbld, g_game.base_nhs, g_world_data.ndoor, g_world_data.nlight, g_story.nstep};
        for (int i = 0; i < nhs0 && i < MAX_HOTSPOTS; ++i) hs0[i] = g_world_data.hs[i];
        for (int i = 0; i < nbld0 && i < 64; ++i) bld0[i] = g_world_data.bld[i].pos;
        for (int i = 0; i < nnpc0 && i < 64; ++i) home0[i] = g_story.npc[i].home_pos;
        V3 was = g_game.pos;
        int nm = g_game.nmsg;
        ++regrade_tries;
        if (!game_regrade(q)) { ++regrade_fails; snprintf(why, cap, "the island would not be made again at detail %d, plants %.1f", q.detail, q.flora); return false; }
        if (state_hash() != before) { ++regrade_fails; snprintf(why, cap, "the game came back differently at detail %d, plants %.1f", q.detail, q.flora); return false; }
        if (world_identity() != wi) {
            ++regrade_fails;
            const World &W2 = g_world_data;
            int cnt1[6] = {W2.nplace, W2.nbld, g_game.base_nhs, W2.ndoor, W2.nlight, g_story.nstep};
            static const char *const CN[6] = {"places", "buildings", "hotspots", "doors", "lights", "steps"};
            for (int i = 0; i < 6; ++i)
                if (cnt0[i] != cnt1[i]) printf("    made again: %d %s, were %d\n", cnt1[i], CN[i], cnt0[i]);
            int shown = 0;
            for (int i = 0; i < nhs0 && i < g_game.base_nhs && shown < 8; ++i) {
                const Hotspot &a0 = hs0[i], &a1 = W2.hs[i];
                if (a0.kind != a1.kind || a0.place != a1.place || a0.area != a1.area || a0.building != a1.building || dist2d(a0.pos, a1.pos) > 0.12f) {
                    printf("    made again: hotspot %d \"%s\" kind %d place %d bld %d at (%.2f %.2f %.2f), was \"%s\" kind %d place %d bld %d at (%.2f %.2f %.2f)\n", i,
                           a1.name ? a1.name : "", a1.kind, a1.place, a1.building, a1.pos.x, a1.pos.y, a1.pos.z, a0.name ? a0.name : "", a0.kind, a0.place, a0.building,
                           a0.pos.x, a0.pos.y, a0.pos.z);
                    ++shown;
                }
            }
            for (int i = 0; i < nbld0 && i < W2.nbld && i < 64; ++i)
                if (dist2d(bld0[i], W2.bld[i].pos) > 0.12f) printf("    made again: building %d (kind %d) moved %.2f m\n", i, W2.bld[i].kind, dist2d(bld0[i], W2.bld[i].pos));
            for (int i = 0; i < nnpc0 && i < g_story.nnpc && i < 64; ++i)
                if (dist2d(home0[i], g_story.npc[i].home_pos) > 0.12f) printf("    made again: person %d's home spot moved %.2f m\n", i, dist2d(home0[i], g_story.npc[i].home_pos));
            snprintf(why, cap, "the island came back a different island at detail %d, plants %.1f", q.detail, q.flora);
            return false;
        }
        if (g_game.quality.detail != q.detail || g_world_data.q.flora != q.flora || g_game.nmsg != nm) {
            ++regrade_fails; snprintf(why, cap, "the quality asked for was not the one made"); return false;
        }
        if (dist2d(g_game.pos, was) > 0.01f) { ++regrade_fails; snprintf(why, cap, "the player moved %.2f m when the island was made again", dist2d(g_game.pos, was)); return false; }
    }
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
static int force_diff = -1;
static bool verbose;
static int persuade_checked, persuade_failed, topic_checked, heard_named;

/* a choice of words that names someone the player has not heard of */
static int names_unknown(const char *t)
{
    Story &S = g_story;
    for (int i = 0; i < S.nnpc; ++i) {
        if (game_knows(i)) continue;
        /* a first name shared with someone known names that one, unless
         * the surname follows */
        const char *f = S.npc[i].p.first, *ln = S.npc[i].p.last;
        bool namesake = false;
        for (int j = 0; j < S.nnpc; ++j) namesake = namesake || (j != i && game_knows(j) && strcmp(S.npc[j].p.first, f) == 0);
        int fl = (int)strlen(f), ll = (int)strlen(ln);
        if (fl < 2) continue;
        for (const char *q = strstr(t, f); q; q = strstr(q + 1, f)) {
            bool l = q == t || !isalpha((unsigned char)q[-1]);
            bool r = !isalpha((unsigned char)q[fl]);
            if (!l || !r) continue;
            if (!namesake || (q[fl] == ' ' && strncmp(q + fl + 1, ln, ll) == 0 && !isalpha((unsigned char)q[fl + 1 + ll]))) return i;
        }
    }
    return -1;
}

/* every choice offered speaks only of people the player has heard of */
static bool choices_known(char *why, int cap)
{
    Game &G = g_game;
    for (int j = 0; j < G.dlg.nch; ++j) {
        int u = names_unknown(G.dlg.ch[j].text);
        if (u >= 0) {
            int same = -1;
            for (int i = 0; i < g_story.nnpc; ++i) if (i != u && strcmp(g_story.npc[i].p.first, g_story.npc[u].p.first) == 0) same = i;
            snprintf(why, cap, "offered to speak of %.40s %.40s (known %d; namesake %d known %d), never heard of: %.80s", g_story.npc[u].p.first, g_story.npc[u].p.last,
                     game_knows(u), same, same >= 0 ? game_knows(same) : -1, G.dlg.ch[j].text);
            return false;
        }
        if (G.dlg.ch[j].kind == CH_TOPIC && G.dlg.ch[j].topic == 3 && !game_knows(G.dlg.ch[j].arg)) {
            snprintf(why, cap, "offered to ask about someone never heard of"); return false;
        }
    }
    return true;
}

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
        if (!choices_known(why, cap)) return false;
        int i = find_choice(CH_TOPIC, 2);
        if (i < 0) { snprintf(why, cap, "no island question for %s", S.npc[n].p.first); return false; }
        u32 before = G.known;
        game_dialog_choose(i);
        if (G.known & ~before) ++heard_named;
        if (!choices_known(why, cap)) return false;
        if (find_choice(CH_TOPIC, 2) >= 0) { snprintf(why, cap, "the island question offered again at once"); return false; }
        int about = find_choice(CH_TOPIC, 3), first = about >= 0 ? G.dlg.ch[about].arg : -1;
        if (about >= 0) game_dialog_choose(about);
        G.dlg.open = false;
        act(V_TALK, -1, n, -1);
        if (!choices_known(why, cap)) return false;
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

/* ---- walking through doors ---- */

static int door_tries, door_fails, click_tries, click_fails, stair_tries, stair_fails, spawn_fails;
static int door_talk;    /* dialogues that opened on the player mid-walk */

static void tick(int frames)
{
    for (int i = 0; i < frames; ++i) game_update(1.0f / 30.0f);
}

/* the player at from, walking with W held toward to; true if they get within
 * 0.5 m of it */
static bool key_walk(V3 from, V3 to, int area, float *got)
{
    Game &G = g_game;
    G.area = area;
    G.pos = from;
    G.pos.y = g_world_data.ground(from + v3(0, 1.0f, 0), area);
    G.npath = 0;
    G.go_hs = G.go_npc = -1;
    G.popup = POP_NONE;
    G.dlg.open = false;
    V3 d = norm(flat(to - from));
    G.cam_yaw = rv_atan2(-d.x, -d.z);
    G.yaw = rv_atan2(d.x, d.z);
    rv_memset(&g_in, 0, sizeof g_in);
    g_in.down['W'] = true;
    float L = dist2d(from, to);
    int frames = (int)(L / 1.4f * 30.0f * 1.6f) + 30;
    /* through when the walker is as far along as the mark, near enough
     * its line: a jamb may nudge it sideways on the way */
    for (int i = 0; i < frames && dist2d(G.pos, to) > 0.4f && dot(flat(G.pos - from), d) < L - 0.3f && G.area == area; ++i) {
        tick(1);
        /* someone came over to demand an answer, or a ghost spoke: the
         * player waves them off and walks on (this is a test of doors) */
        if (G.dlg.open) { G.dlg.open = false; ++door_talk; }
    }
    g_in.down['W'] = false;
    *got = dot(flat(G.pos - from), d);
    V3 side = flat(G.pos - from) - d * *got;
    return dist2d(G.pos, to) <= 0.5f || (*got >= L - 0.5f && len(side) < 1.6f);
}

/* the player at from, clicking at to and walking there by the game's paths */
static bool click_walk(V3 from, V3 to, int area)
{
    Game &G = g_game;
    G.area = area;
    G.pos = from;
    G.pos.y = g_world_data.ground(from + v3(0, 1.0f, 0), area);
    rv_memset(&g_in, 0, sizeof g_in);
    game_walk_to(to);
    for (int i = 0; i < 30 * 30 && G.npath > 0 && G.area == area; ++i) tick(1);
    return dist2d(G.pos, to) <= 0.8f;
}

static void door_walk(u32 seed)
{
    World &W = g_world_data;
    Game &G = g_game;
    for (int di = 0; di < W.ndoor; ++di) {
        Door &dr = W.door[di];
        if (dr.building < 0) continue;
        V3 ax = v3(rv_sin(dr.yaw + RV_PI * 0.5f), 0, rv_cos(dr.yaw + RV_PI * 0.5f));
        V3 n = v3(rv_sin(dr.yaw), 0, rv_cos(dr.yaw));
        V3 c = dr.hinge + ax * (dr.width * 0.5f);
        /* which side is in */
        V3 pa = c + n * 1.4f, pb = c - n * 1.4f;
        pa.y = pb.y = c.y + 1.0f;
        int ia = W.inside(pa, dr.area, 0), ib = W.inside(pb, dr.area, 0);
        V3 in = ia == dr.building ? n : ib == dr.building ? n * -1.0f : v3(0, 0, 0);
        if (len(in) < 0.5f) { printf("  door %d (bld %d kind %d): neither side is inside\n", di, dr.building, W.bld[dr.building].kind); ++door_fails; continue; }
        int h = dr.hs;
        u8 lock = h >= 0 ? W.hs[h].lock : 0;
        if (h >= 0) W.hs[h].lock = LK_NONE;
        static const float OFF[] = {0.0f, -0.2f, 0.2f, -0.35f, 0.35f};
        int bad = 0;
        float worst = 9;
        for (int k = 0; k < 5; ++k) {
            /* in, from 3 m out and a little to one side, and out again */
            for (int dir = 0; dir < 2; ++dir) {
                dr.open = dr.target = 0;
                if (dr.col >= 0) W.col[dr.col].off = false;
                V3 out = c - in * 3.0f + ax * OFF[k], inn = c + in * 1.6f + ax * OFF[k] * 0.5f;
                float got;
                bool ok = dir == 0 ? key_walk(out, inn, dr.area, &got) : key_walk(inn, out, dr.area, &got);
                ++door_tries;
                if (!ok) {
                    ++bad; ++door_fails;
                    if (got < worst) worst = got;
                    if (getenv("RV_DOORS")) {
                        V3 r = G.pos - c;
                        printf("    door %d %s off %.2f: stopped at depth %.2f across %.2f height %.2f (door floor %.2f)\n", di, dir ? "out" : "in",
                               OFF[k], dot(flat(r), in), dot(flat(r), ax), G.pos.y, c.y);
                    }
                }
            }
        }
        if (bad && verbose)
            printf("  door %d (bld %d kind %d, %.2f m wide): %d of 10 walks stopped (worst %.1f m along)\n", di, dr.building,
                   W.bld[dr.building].kind, dr.width, bad, worst);
        if (bad && getenv("RV_DOORS")) {
            /* what stands within 2.5 m of the doorway */
            for (int k = 0; k < W.ncol; ++k) {
                const Collider &cl = W.col[k];
                if (cl.area != dr.area) continue;
                V3 r = v3(cl.x, 0, cl.z) - flat(c);
                float dep = dot(r, in), acr = dot(r, ax);
                if (rv_fabs(dep) > 2.5f || rv_fabs(acr) > 2.5f) continue;
                printf("      col %d %s at depth %.2f across %.2f size %.2f x %.2f yaw-c %.2f y %.2f..%.2f%s%s\n", k, cl.kind ? "circle" : "box", dep, acr,
                       cl.hx, cl.hz, cl.c, cl.y0, cl.y1, cl.door >= 0 ? " (door)" : "", cl.off ? " off" : "");
            }
        }
        /* clicking a spot inside from out in the open */
        dr.open = dr.target = 0;
        if (dr.col >= 0) W.col[dr.col].off = false;
        ++click_tries;
        if (!click_walk(c - in * 6.0f, c + in * 1.6f, dr.area)) {
            ++click_fails;
            if (verbose) printf("  door %d (bld %d kind %d): clicking inside did not get there (stopped %.1f m short)\n", di, dr.building,
                                W.bld[dr.building].kind, dist2d(G.pos, c + in * 1.6f));
            if (getenv("RV_DOORS")) {
                V3 r = G.pos - c;
                printf("    stopped at depth %.2f across %.2f height %.2f (door floor %.2f); path was:", dot(flat(r), in), dot(flat(r), ax), G.pos.y, c.y);
                V3 pts[64];
                int np = W.find_path(c - in * 6.0f, c + in * 1.6f, dr.area, pts, 64);
                for (int q = 0; q < np; ++q) { V3 rr = pts[q] - c; printf(" (%.2f, %.2f, y %.2f)", dot(flat(rr), in), dot(flat(rr), ax), pts[q].y); }
                printf("\n");
            }
        }
        if (h >= 0) W.hs[h].lock = lock;
    }
    /* every flight of stairs, both ways: the walker gets there, goes, and
     * arrives somewhere clear */
    for (int h = 0; h < W.nhs; ++h) {
        Hotspot &e = W.hs[h];
        if (e.kind != HS_STAIRS || e.target < 0) continue;
        u8 lock = e.lock;
        e.lock = LK_NONE;
        ++stair_tries;
        V3 f = v3(rv_sin(e.yaw), 0, rv_cos(e.yaw));
        G.area = e.area;
        /* start a few metres off, on its own side of any wall, on ground a
         * walker could climb to it from */
        {
            int side = W.inside(e.pos + v3(0, 0.3f, 0), e.area, 0);
            float base = e.pos.y - e.h * 0.5f, bestd = 1e9f;
            bool any = false;
            for (float r = e.r + 3.0f; r >= e.r + 0.8f; r -= 0.5f)
                for (int k = 0; k < 16; ++k) {
                    float a = k * (RV_TAU / 16.0f);
                    V3 c = e.pos + v3(rv_sin(a), 0, rv_cos(a)) * r;
                    c.y = W.ground(v3(c.x, base + 1.5f, c.z), e.area);
                    if (rv_fabs(c.y - base) > 1.5f || W.blocked(c, 0.34f, e.area) || W.inside(c + v3(0, 0.5f, 0), e.area, 0) != side) continue;
                    if (e.area == AREA_ISLAND && W.deep_water(c, e.area)) continue;
                    float sc = dist2d(c, e.pos + f * (e.r + 3.0f));
                    if (sc < bestd) { bestd = sc; G.pos = c; any = true; }
                }
            if (!any) {
                ++stair_fails;
                if (verbose) printf("  stairs %d \"%s\": nowhere to stand near it\n", h, e.name ? e.name : "");
                e.lock = lock;
                continue;
            }
        }
        G.npath = 0;
        rv_memset(&g_in, 0, sizeof g_in);
        int from_area = G.area;
        V3 before = G.pos;
        game_act(V_GO, h, -1, -1);
        if (getenv("RV_DOORS")) {
            printf("    stairs %d path from (%.2f %.2f) inside %d:", h, G.pos.x - e.pos.x, G.pos.z - e.pos.z, W.inside(G.pos + v3(0, 0.5f, 0), G.area, 0));
            for (int q = 0; q < G.npath; ++q) printf(" (%.2f %.2f in %d)", G.path[q].x - e.pos.x, G.path[q].z - e.pos.z, W.inside(G.path[q] + v3(0, 0.5f, 0), G.area, 0));
            printf("\n");
            if (e.building >= 0) {
                /* the same in the building's own space */
                const Building &bb = W.bld[e.building];
                float c = rv_cos(bb.yaw), sn = rv_sin(bb.yaw);
                V3 pts[66];
                int np = 0;
                pts[np++] = e.pos;
                pts[np++] = G.pos;
                for (int q = 0; q < G.npath && np < 66; ++q) pts[np++] = G.path[q];
                if (getenv("RV_NAVMAP")) {
                    /* the path grid round the building, north up, with the walker's start (S) and the hotspot (H) */
                    int ci = (int)(bb.pos.x + W.nav_half), cj = (int)(bb.pos.z + W.nav_half);
                    int si2 = (int)(G.pos.x + W.nav_half), sj2 = (int)(G.pos.z + W.nav_half);
                    int hi2 = (int)(e.pos.x + W.nav_half), hj2 = (int)(e.pos.z + W.nav_half);
                    for (int j = cj - 13; j <= cj + 13; ++j) {
                        printf("      ");
                        for (int i = ci - 13; i <= ci + 13; ++i) {
                            char ch = W.nav[j * W.nav_n + i] ? '#' : '.';
                            if (i == si2 && j == sj2) ch = 'S';
                            if (i == hi2 && j == hj2) ch = 'H';
                            printf("%c", ch);
                        }
                        printf("\n");
                    }
                }
                if (getenv("RV_NAVMAP")) {
                    for (int k = 0; k < W.ncol; ++k) {
                        const Collider &cl = W.col[k];
                        if (cl.area != e.area || dist2d(v3(cl.x, 0, cl.z), bb.pos) > 9.0f) continue;
                        float dx = cl.x - bb.pos.x, dz = cl.z - bb.pos.z;
                        printf("      col at (%.2f %.2f) %.2f x %.2f, y0 %.2f over the ground (terrain %.2f, floor %.2f)%s\n", dx * c - dz * sn, dx * sn + dz * c, cl.hx, cl.hz,
                               cl.y0 - W.T.height(cl.x, cl.z), W.T.height(cl.x, cl.z), bb.floor_y, cl.door >= 0 ? " door" : "");
                    }
                }
                printf("    in the building (%d): hotspot, start, path:", bb.kind);
                for (int q = 0; q < np; ++q) {
                    float dx = pts[q].x - bb.pos.x, dz = pts[q].z - bb.pos.z;
                    printf(" (%.2f %.2f %.2f)", dx * c - dz * sn, pts[q].y - bb.floor_y, dx * sn + dz * c);
                }
                printf("\n");
            }
        }
        for (int i = 0; i < 30 * 30 && (G.go_hs >= 0) && G.area == from_area && dist2d(G.pos, before) < 1e3f; ++i) tick(1);
        const Hotspot &to = W.hs[e.target];
        /* at the far end, and at its height: not on the ground below a
         * gallery, nor up on one */
        bool to_floor = false;
        float to_y = W.ground(to.pos + v3(0, 0.3f, 0), to.area, &to_floor);
        /* (a cave mouth in a hillside leaves the walker on the slope below
         * it: only a floor's height is held to) */
        bool arrived = G.area == to.area && dist2d(G.pos, to.pos) < to.r + 3.0f && (!to_floor || rv_fabs(G.pos.y - to_y) < 2.0f);
        if (getenv("RV_DOORS")) printf("    stairs %d arrived at height %.2f, the far end stands at %.2f\n", h, G.pos.y, W.ground(to.pos + v3(0, 0.3f, 0), to.area));
        if (!arrived && getenv("RV_DOORS")) {
            V3 r = G.pos - e.pos;
            printf("    stairs %d at (%.1f %.1f %.1f) r %.2f facing (%.2f %.2f): walker ended at offset (%.2f %.2f %.2f), dist %.2f; started at offset (%.2f %.2f)\n",
                   h, e.pos.x, e.pos.y, e.pos.z, e.r, f.x, f.z, r.x, r.y, r.z, dist2d(G.pos, e.pos), before.x - e.pos.x, before.z - e.pos.z);
            for (int k = 0; k < W.ncol; ++k) {
                const Collider &cl = W.col[k];
                if (cl.area != e.area || dist2d(v3(cl.x, 0, cl.z), e.pos) > 3.0f) continue;
                printf("      col %s at (%.2f %.2f) size %.2f x %.2f y %.2f..%.2f%s\n", cl.kind ? "circle" : "box", cl.x - e.pos.x, cl.z - e.pos.z, cl.hx, cl.hz, cl.y0, cl.y1, cl.off ? " off" : "");
            }
        }
        bool clear = !W.blocked(G.pos, 0.3f, G.area);
        /* down into a crypt or a cave: the player is left inside its walls,
         * and can walk on into the room from there */
        if (arrived && clear && to.area != AREA_ISLAND && e.area == AREA_ISLAND) {
            const Area &A = W.area[to.area];
            V3 inf = v3(rv_sin(A.spawn_yaw), 0, rv_cos(A.spawn_yaw));
            V3 room = A.spawn + inf * 4.0f, was = G.pos;
            bool walked = click_walk(was, room, to.area);
            if (!walked) {
                ++stair_fails;
                printf("  seed %u stairs %d \"%s\": left the player at (%.1f %.1f) from the way in, and they could not walk into the room (stopped %.1f m short)\n", seed, h,
                       e.name ? e.name : "", was.x - A.spawn.x, was.z - A.spawn.z, dist2d(G.pos, room));
            }
            G.area = to.area;
            G.pos = was;
            G.npath = 0;
        }
        /* and back again from where the stairs left the player, as a player
         * standing there would: walk to the far end's own stairs and take them */
        bool back = true;
        if (arrived && clear && W.hs[e.target].target == h) {
            Hotspot &te = W.hs[e.target];
            u8 tl = te.lock;
            te.lock = LK_NONE;
            G.npath = 0;
            rv_memset(&g_in, 0, sizeof g_in);
            int a2 = G.area;
            V3 b2 = G.pos;
            game_act(V_GO, e.target, -1, -1);
            for (int i = 0; i < 30 * 30 && (G.go_hs >= 0) && G.area == a2 && dist2d(G.pos, b2) < 1e3f; ++i) tick(1);
            bool e_floor = false;
            float e_y = W.ground(e.pos + v3(0, 0.3f, 0), e.area, &e_floor);
            back = G.area == e.area && dist2d(G.pos, e.pos) < e.r + 3.0f && (!e_floor || rv_fabs(G.pos.y - e_y) < 2.0f);
            te.lock = tl;
            if (!back && verbose)
                printf("  stairs %d \"%s\": could not come back by \"%s\" from where they left the player (now area %d, %.1f m away, height %.1f; last: %s)\n", h, e.name ? e.name : "",
                       te.name ? te.name : "", G.area, dist2d(G.pos, e.pos), G.pos.y, G.nmsg > 0 ? G.msg[G.nmsg - 1].text : "-");
        }
        if (!back) ++stair_fails;
        if (!arrived || !clear) {
            ++stair_fails;
            if (verbose) printf("  stairs %d \"%s\" (area %d -> %d): %s (now area %d, %.1f m from the far end, %.1f from the start; last: %s)\n", h, e.name ? e.name : "", e.area, to.area,
                                !arrived ? "did not get there" : "arrived inside something", G.area, dist2d(G.pos, to.pos), dist2d(G.pos, before),
                                G.nmsg > 0 ? G.msg[G.nmsg - 1].text : "-");
        }
        e.lock = lock;
    }
    /* where the player wakes */
    {
        Story &S = g_story;
        if (W.blocked(S.spawn_pos, 0.3f, AREA_ISLAND)) { ++spawn_fails; printf("  the player wakes inside something\n"); }
    }
    (void)seed;
}

/* ------------------------------------------------- the island's life */

static int life_far, life_fails, life_people_bad, life_animals_bad, life_samples, life_at, life_ppl;
static int life_animals[AN_COUNT], life_messengers, life_familiars, life_islands;
static int life_spread, life_nudged, life_lied, life_said, life_brought, life_led, life_gossip, life_tries_nudge, life_tries_lie;
static int life_overlaps, life_pairs;
static int life_tries_lead, life_lead_began, life_lead_arrived;
static int life_gforms[GF_COUNT], life_ghost_tries, life_ghost_spoke, life_ghost_pointed, life_ghost_screened, life_ghost_missed;

/* a line on the console now */
static bool msg_has(const char *needle)
{
    for (int i = 0; i < g_game.nmsg; ++i)
        if (strstr(g_game.msg[i].text, needle)) return true;
    return false;
}

static void life_ticks(float seconds)
{
    int n = (int)(seconds * 10.0f);
    for (int i = 0; i < n && !g_game.over && !g_game.pending_ending; ++i) game_update(0.1f);
}

/* the player a few steps from someone, facing them */
static bool beside(int n, float d)
{
    Game &G = g_game;
    World &W = g_world_data;
    const NpcRt &r = G.npc[n];
    /* d off, or nearer if that is all wall (someone in a small room); on
     * their side of the walls, as the game judges it (someone in the arch
     * between two rooms is in the building) */
    int side = game_side_at(r.pos + v3(0, 0.5f, 0), r.area);
    for (int k = 0; k < 36; ++k) {
        float a = (float)k * (RV_TAU / 12.0f);
        V3 p = r.pos + v3(rv_sin(a), 0, rv_cos(a)) * (d * (k < 12 ? 1.0f : k < 24 ? 0.6f : 0.375f));
        p.y = W.ground(p + v3(0, 1.0f, 0), r.area);
        if (W.blocked(p, 0.34f, r.area)) continue;
        if (game_side_at(p + v3(0, 0.5f, 0), r.area) != side) continue;
        if (r.area == AREA_ISLAND && W.T.height(p.x, p.z) < 0.1f) continue;
        G.area = r.area;
        G.pos = p;
        G.yaw = rv_atan2(r.pos.x - p.x, r.pos.z - p.z);
        G.npath = 0;
        G.go_hs = G.go_npc = -1;
        return true;
    }
    return false;
}

static bool usable(int n)
{
    const NpcRt &r = g_game.npc[n];
    const Npc &np = g_story.npc[n];
    return np.state == NS_LIVING && !(r.flags & (NF_DEAD | NF_HIDDEN | NF_WAIT | NF_FOLLOW));
}

static bool talk_once(int n)
{
    Game &G = g_game;
    G.dlg.open = false;
    if (!beside(n, 1.4f)) return false;
    game_act(V_TALK, -1, n, -1);
    bool ok = G.dlg.open && G.dlg.npc == n;
    if (verbose && ok) printf("    [%d] %s\n", n, G.dlg.line);
    G.dlg.open = false;
    beside(n, 7.0f);      /* and step back, so as not to crowd them */
    return ok;
}

static int start_away, start_door, start_about;

static void life_check(u32 seed)
{
    Game &G = g_game;
    Story &S = g_story;
    G.popup = POP_NONE;
    ++life_islands;
    LifeStats st;
    life_stats(&st);
    for (int k = 0; k < AN_COUNT; ++k) life_animals[k] += st.animals[k];
    life_messengers += st.messenger;
    life_familiars += st.familiar;
    if (verbose) {
        printf("  animals:");
        for (int k = 0; k < AN_COUNT; ++k) if (st.animals[k]) printf(" %s %d", animal_name(k), st.animals[k]);
        printf("\n");
    }
    /* the ghosts: the form each takes; and one that cannot be seen, with a
     * part in the story, speaks to the player first when they come by */
    for (int n = 0; n < S.nnpc; ++n) {
        int f = ghost_form(n);
        if (f >= 0) ++life_gforms[f];
    }
    {
        int g = -1;
        for (int n = 0; n < S.nnpc && g < 0; ++n)
            if (ghost_form(n) >= 0 && (S.npc[n].step >= 0 || S.npc[n].role >= 0) && G.npc[n].area == AREA_ISLAND &&
                !(G.npc[n].flags & (NF_SPOKE | NF_INTRO | NF_HIDDEN | NF_DEAD | NF_WAIT | NF_FOLLOW)) && npc_attitude(n) != ATT_HOSTILE)
                g = n;
        if (g >= 0) {
            ++life_ghost_tries;
            g_dev_ghost_form = GF_UNSEEN;
            G.dlg.open = false;
            G.popup = POP_NONE;
            /* well away from it (the landing place, or the first place of
             * the island that is far enough off) */
            G.pos = S.spawn_pos;
            for (int k = 0; k < g_world_data.nplace && dist2d(G.pos, G.npc[g].pos) < 40.0f; ++k) {
                const Place &pl = g_world_data.place[k];
                if (pl.area != AREA_ISLAND || dist2d(pl.pos, G.npc[g].pos) < 40.0f) continue;
                V3 c = pl.pos;
                c.y = g_world_data.ground(c + v3(0, 1.0f, 0), AREA_ISLAND);
                if (g_world_data.T.height(c.x, c.z) > 0.3f) G.pos = c;
            }
            G.area = AREA_ISLAND;
            life_ticks(60.0f);      /* long enough away to be met afresh */
            bool spoke = false, stood = false;
            for (int k = 0; k < 20 && !spoke && !G.over && !G.pending_ending; ++k) {
                if (!G.dlg.open) {
                    if (!beside(g, 4.0f)) break;
                    stood = true;
                }
                life_ticks(0.5f);
                spoke = G.dlg.open && G.dlg.npc == g;
                if (G.dlg.open && G.dlg.npc != g) G.dlg.open = false;
            }
            if (spoke) ++life_ghost_spoke;
            else printf("  ghost: seed %u npc %d, unseen, did not speak first%s (dist %.1f, area %d/%d, att %d, flags %x, form %d, hidden %d, dlg %d, popup %d, sneak %d, over %d, step %d role %d)\n",
                        seed, g, stood ? "" : ": nowhere to stand beside it", dist2d(G.npc[g].pos, G.pos), G.npc[g].area, G.area, npc_attitude(g),
                        (unsigned)G.npc[g].flags, ghost_form(g), (int)ghost_hidden(g), (int)G.dlg.open, (int)G.popup, (int)G.sneak, (int)G.over,
                        S.npc[g].step, S.npc[g].role);
            G.dlg.open = false;
            /* its faint light is there to point at: from the camera, the
             * pointer on the light finds the ghost */
            {
                life_ticks(0.1f);
                const int W = 1280, H = 720;
                World &W_ = g_world_data;
                M4 view, proj;
                game_camera(&view, &proj, W, H);
                M4 vp = proj * view;
                V3 lp = G.npc[g].pos + v3(0, S.npc[g].look.height * 0.8f, 0);
                V3 c = vp.point(lp);
                const float *m = vp.m;
                float cw = m[3] * lp.x + m[7] * lp.y + m[11] * lp.z + m[15];
                bool ok = false;
                if (cw > 0.01f) {
                    float sx = (c.x / cw * 0.5f + 0.5f) * W, sy = (0.5f - c.y / cw * 0.5f) * H;
                    if (sx >= 0 && sx < W && sy >= 0 && sy < H) {
                        Pick p = game_pick(sx, sy, W, H);
                        V3 hitp;
                        ok = p.npc == g;
                        if (!ok && p.npc >= 0 && p.t < len(lp - G.cam_eye)) ++life_ghost_screened;   /* someone in front */
                        else if (!ok && g_world_data.T.ray(G.cam_eye, norm(lp - G.cam_eye), len(lp - G.cam_eye) - 0.3f, &hitp))
                            ++life_ghost_screened;   /* a rise of the ground in front */
                        else if (!ok && p.hs >= 0 && p.t < len(lp - G.cam_eye) &&
                                 (dist2d(W_.hs[p.hs].pos, lp) > W_.hs[p.hs].r || rv_fabs(lp.y - W_.hs[p.hs].pos.y) > W_.hs[p.hs].h * 0.5f))
                            ++life_ghost_screened;   /* a thing in front, seen from here (the light is not within it, to be lost from every side) */
                        else if (!ok) {
                            printf("  ghost: seed %u npc %d, the pointer on its faint light found npc %d hs %d%s%s%s\n", seed, g, p.npc, p.hs,
                                   p.hs >= 0 ? " (" : "", p.hs >= 0 && W_.hs[p.hs].name ? W_.hs[p.hs].name : "", p.hs >= 0 ? ")" : "");
                            if (verbose) printf("    ghost at %.1f %.1f %.1f in bld %d, act %d; player %.1f %.1f %.1f in bld %d; eye %.1f %.1f %.1f; screen %.0f %.0f\n",
                                                G.npc[g].pos.x, G.npc[g].pos.y, G.npc[g].pos.z, W_.inside(G.npc[g].pos + v3(0, 0.5f, 0), G.npc[g].area, 0), (int)(npc_visible(g) * 100 + G.npc[g].alpha * 10),
                                                G.pos.x, G.pos.y, G.pos.z, W_.inside(G.pos + v3(0, 0.5f, 0), G.area, 0), G.cam_eye.x, G.cam_eye.y, G.cam_eye.z, sx, sy);
                            if (verbose) printf("    ground %d at %.1f, light at %.1f, ghost h %.2f, terrain under eye %.2f\n", (int)p.has_ground, p.has_ground ? len(p.ground - G.cam_eye) : -1.0f, len(lp - G.cam_eye), S.npc[g].look.height, W_.T.height(G.cam_eye.x, G.cam_eye.z));
                            ++life_ghost_missed;
                        }
                    } else if (verbose) printf("  ghost: %d, light off screen\n", g);
                }
                if (ok) ++life_ghost_pointed;
            }
            g_dev_ghost_form = -1;
        }
    }
    /* an hour of the island's life, the player calling on each in turn */
    int bad_p = 0, bad_a = 0;
    for (int m = 0; m < 60 && !G.over && !G.pending_ending; ++m) {
        if (m % 3 == 0) {
            int n = (m / 3) % rv_max(1, S.nnpc);
            if (usable(n)) beside(n, 5.0f);
        }
        life_ticks(60.0f);
        life_stats(&st);
        /* people are solid: none should stand inside another */
        for (int i = 0; i < S.nnpc; ++i) {
            const NpcRt &a1 = G.npc[i];
            if ((a1.flags & (NF_DEAD | NF_HIDDEN)) || S.npc[i].state == NS_GHOST) continue;
            for (int j = i + 1; j < S.nnpc; ++j) {
                const NpcRt &a2 = G.npc[j];
                if ((a2.flags & (NF_DEAD | NF_HIDDEN)) || S.npc[j].state == NS_GHOST || a2.area != a1.area) continue;
                if (rv_fabs(a1.pos.y - a2.pos.y) > 1.5f) continue;
                ++life_pairs;
                if (dist2d(a1.pos, a2.pos) < 0.45f) {
                    ++life_overlaps;
                    if (verbose) printf("  life: %d and %d stand %.2f m apart\n", i, j, dist2d(a1.pos, a2.pos));
                }
            }
        }
        bad_p += st.people_bad;
        bad_a += st.animals_bad;
        life_far += st.people_far;
        life_at += st.at_haunt;
        life_ppl += st.people;
        ++life_samples;
    }
    life_people_bad += bad_p;
    life_animals_bad += bad_a;
    if (bad_a > 0) printf("  life: animals somewhere they should not be in %d sample(s)\n", bad_a);
    /* a deed seen, and the word going round */
    int a = -1;
    for (int n = 0; n < S.nnpc && a < 0; ++n)
        if (usable(n) && G.npc[n].area == AREA_ISLAND) a = n;
    if (a >= 0 && beside(a, 3.0f)) {
        life_stats(&st);
        int k0 = st.known, k1 = k0;
        /* a theft can slip by unnoticed (light fingers; 1 in 20 for a clumsy
         * thief), and the game says so when it does: then another, a while
         * later (a new deed, at the same clumsy hand), until one is seen. A
         * theft unseen that did not slip by is a fault. */
        float lf = G.metric[M_LARCENY];
        int slips = 0;
        for (int k = 0; k < 5 && k1 <= k0; ++k) {
            if (k) G.played += 120.0f;
            G.metric[M_LARCENY] = lf;
            G.nmsg = 0;
            life_deed(D_THEFT, G.pos, -1);
            life_stats(&st);
            k1 = st.known;
            if (k1 > k0 || !msg_has("Nobody saw your hand move")) break;
            ++slips;
        }
        if (k1 <= k0) {
            if (slips < 5) printf("  life: a theft done in front of %d went unseen\n", a);
            else printf("  life: a theft done in front of %d slipped by unnoticed %d times running\n", a, slips);
            ++life_fails;
        }
        if (verbose && slips) printf("  deed: the theft slipped by unnoticed %d time(s) first\n", slips);
        G.pos = S.spawn_pos;
        G.area = AREA_ISLAND;
        life_ticks(900.0f);
        life_stats(&st);
        if (st.known > k1) ++life_spread;
        if (verbose) printf("  deed: known by %d, then %d after a quarter hour\n", k1, st.known);
    }
    /* a friend's word in the ear, when the player is idle */
    int b = -1, c = -1;
    for (int n = 0; n < S.nnpc; ++n) {
        if (!usable(n) || n == a) continue;
        if (b < 0) b = n;
        else if (c < 0) c = n;
    }
    if (b >= 0) {
        ++life_tries_nudge;
        G.npc[b].regard = 300;
        life_stats(&st);
        int n0 = st.nudges;
        for (int k = 0; k < 4 && st.nudges == n0; ++k) {
            talk_once(b);
            life_ticks(70.0f);
            life_stats(&st);
        }
        if (st.nudges > n0) ++life_nudged;
        else if (verbose) printf("  nudge: none from %d\n", b);
    }
    /* an enemy's lie, near the end */
    if (c >= 0 && !G.over && !G.pending_ending) {
        ++life_tries_lie;
        G.npc[c].regard = -300;
        float keep = G.played;
        G.played = rv_max(G.played, S.limit * 0.86f);
        life_stats(&st);
        int l0 = st.lies_told;
        for (int k = 0; k < 6 && st.lies_told == l0 && !G.pending_ending; ++k) {
            talk_once(c);
            life_ticks(50.0f);
            life_stats(&st);
        }
        if (st.lies_told > l0) ++life_lied;
        else if (verbose) printf("  lie: none from %d\n", c);
        G.played = keep;
    }
    /* the black cat, liking the player, leads them somewhere worth a look;
     * the player follows wherever it goes */
    if (!G.over && !G.pending_ending && life_dev_near(AN_CAT, 0)) {
        World &W = g_world_data;
        G.dlg.open = false;
        float keep[M_COUNT];
        for (int m = 0; m < M_COUNT; ++m) keep[m] = G.metric[m];
        G.metric[M_STEALTH] = rv_max(G.metric[M_STEALTH], 6.0f);
        G.metric[M_CURIOSITY] = rv_max(G.metric[M_CURIOSITY], 4.0f);
        life_stats(&st);
        int l0 = st.leads, d0 = st.led, cat = st.familiar_id;
        bool began = false, arrived = false;
        for (int k = 0; k < 900 && !G.over && !G.pending_ending; ++k) {
            V3 cp = life_animal_pos(cat);
            float d = dist2d(cp, G.pos);
            if (began && d > 2.5f) {
                /* walk after it, at a walking pace */
                V3 step = flat(cp - G.pos) * (rv_min(0.7f, d - 2.0f) / d);
                V3 p = G.pos + step;
                p.y = W.ground(p + v3(0, 1.5f, 0), G.area);
                G.pos = p;
                G.yaw = rv_atan2(step.x, step.z);
            }
            life_ticks(0.5f);
            life_stats(&st);
            if (st.leads > l0) began = true;
            if (verbose && began && k % 20 == 0) {
                int sta, ph; float td, gd, wt;
                life_dev_animal(cat, &sta, &ph, &td, &gd, &wt);
                printf("    t %3d state %d phase %d to %.1f goal %.1f wait %.0f player %.1f\n", k / 2, sta, ph, td, gd, wt, d);
            }
            if (st.led > d0) { arrived = true; break; }
        }
        ++life_tries_lead;
        if (began) ++life_lead_began;
        if (arrived) ++life_lead_arrived;
        if (verbose) printf("  cat: %s\n", arrived ? "led the player there" : began ? "set off but did not get there" : "never set off");
        for (int m = 0; m < M_COUNT; ++m) G.metric[m] = keep[m];
    }
    /* the island's life saves and comes back the same */
    {
        static u8 b1[16384], b2[16384];
        int n1 = life_save(b1, sizeof b1);
        if (n1 <= 0 || !life_load(b1, n1)) { printf("  life: save/load failed (%d bytes)\n", n1); ++life_fails; }
        else {
            int n2 = life_save(b2, sizeof b2);
            if (n2 != n1 || memcmp(b1, b2, (size_t)n1) != 0) { printf("  life: loaded differently\n"); ++life_fails; }
        }
    }
    life_stats(&st);
    life_said += st.barks;
    life_brought += st.brought;
    life_led += st.led;
    life_gossip += st.gossip;
    (void)seed;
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

/* What is worn and carried ready: a weapon taken up and put away, a light
 * shuttered and opened, a charm worn, a hat taken off; and all of it kept
 * through a save and a load. Returns false, with why, if any of it fails. */
static int equip_islands, equip_weapon, equip_charm, equip_lamp;
/* every looking-glass: examined, uncovered where it is draped or turned,
 * and the old dare said into it in the dark with a light in hand */
static int mir_glasses, mir_veiled, mir_uncovered, mir_dared, mir_dare_ok, mir_mute, mir_fails, mir_seen, mir_notes, mir_notes_read;

static int msgs_since(int n0) { return g_game.nmsg - n0; }

static int pet_beasts, pet_wary, pet_petted, pet_fled, pet_fed, pet_after, pet_nofood, pet_fails;

/* every cat and dog: one that will be touched purrs or wags; a wary one
 * shies off until it has been fed, and then lets itself be stroked */
static void pet_check(u32 seed)
{
    for (int i = 0; i < 40; ++i) {
        bool wary = false;
        int r = life_dev_pet(i, 0, &wary);
        if (r < 0) break;
        ++pet_beasts;
        if (wary) ++pet_wary;
        if (r == 1) ++pet_petted;
        if (r == 2) ++pet_fled;
        if (wary && r != 2) { printf("  pets: seed %u beast %d is wary but did not shy away (%d)\n", seed, i, r); ++pet_fails; }
        if (!wary && r != 1 && r != 0) { printf("  pets: seed %u beast %d would not be petted (%d)\n", seed, i, r); ++pet_fails; }
        if (!wary) continue;
        r = life_dev_pet(i, 1, &wary);
        if (r == 4) { ++pet_nofood; continue; }
        if (r != 3) { printf("  pets: seed %u beast %d would not be fed (%d)\n", seed, i, r); ++pet_fails; continue; }
        ++pet_fed;
        r = life_dev_pet(i, 0, &wary);
        if (r == 1) ++pet_after;
        else { printf("  pets: seed %u beast %d, fed, still would not be petted (%d)\n", seed, i, r); ++pet_fails; }
    }
}

/* Examine from across the room: stood about 3 m in front of a thing set in
 * a building (a painting, a glass, a feature), Examine opens it where the
 * player stands, without a walk to its foot. */
static int far_tries, far_ok, far_walked, far_fails;

static void far_look_check(u32 seed)
{
    Game &G = g_game;
    World &W = g_world_data;
    int done = 0;
    for (int h = 0; h < W.nhs && done < 40; ++h) {
        const Hotspot &e = W.hs[h];
        if (e.area != AREA_ISLAND || e.building < 0 || (e.flags & HF_SECRET)) continue;
        int v[10];
        int nv = game_verbs(h, -1, v, 10);
        bool ex = false;
        for (int k = 0; k < nv; ++k) ex |= v[k] == V_EXAMINE;
        if (!ex) continue;
        /* from about 3 m in front, or nearer if that is taken (a picture
         * over a mantelpiece is looked at from the hearth) */
        V3 f = v3(rv_sin(e.yaw), 0, rv_cos(e.yaw));
        V3 at = e.pos;
        bool ok = false;
        static const float OUT[4] = {2.9f, 2.0f, 1.3f, 0.8f};
        for (int k = 0; k < 4 && !ok; ++k) {
            at = e.pos + f * (e.r + OUT[k]);
            at.y = W.ground(v3(at.x, e.pos.y - e.h * 0.5f + 0.5f, at.z), AREA_ISLAND);
            if (rv_fabs(at.y - e.pos.y) > 3.2f || W.blocked(at, 0.34f, AREA_ISLAND)) continue;
            if (W.inside(at + v3(0, 0.5f, 0), AREA_ISLAND, 0) != e.building) continue;
            if (W.level(e.building, at.y) != W.level(e.building, e.pos.y - e.h * 0.5f)) continue;
            ok = true;
        }
        if (!ok) continue;
        ++far_tries;
        ++done;
        G.area = AREA_ISLAND;
        G.pos = at;
        G.npath = 0;
        G.go_hs = G.go_npc = -1;
        G.popup = POP_NONE;
        G.dlg.open = false;
        game_act(V_EXAMINE, h, -1, -1);
        for (int t = 0; t < 240 && G.popup != POP_SCENE; ++t) tick(1);
        float moved = dist2d(G.pos, at);
        if (G.popup == POP_SCENE) {
            ++far_ok;
            if (moved > 0.8f) ++far_walked;
        } else {
            printf("  far look: seed %u hotspot %d (%s) did not open from %.1f m (walked %.1f m)\n", seed, h, e.name,
                   dist2d(at, e.pos), moved);
            ++far_fails;
        }
        G.popup = POP_NONE;
        G.dlg.open = false;
    }
}

/* Keys: a key never lies inside what it opens; with it in the bag, a door or
 * box offers Unlock, then Lock, then Unlock again, and each does what it
 * says. */
static int key_tries, key_ok, key_fails;

static void key_check(u32 seed)
{
    Game &G = g_game;
    World &W = g_world_data;
    Story &S = g_story;
    int done = 0;
    for (int h = 0; h < W.nhs && done < 3; ++h) {
        Hotspot &e = W.hs[h];
        if (e.area != AREA_ISLAND || e.key < 0 || e.lock != LK_KEY) continue;
        if (e.kind != HS_DOOR && e.kind != HS_CONTAINER) continue;
        const Thing &kt = S.thing[e.key];
        /* where the story put it: one put down since (by the player, or
         * brought to them by a cat or a crow) lies where the player stood,
         * which in these checks may be anywhere */
        if (kt.where == IN_HS && kt.at >= 0 && kt.at < G.base_nhs) {
            const Hotspot &kh = W.hs[kt.at];
            bool inside = kt.at == h || (e.kind == HS_DOOR && e.building >= 0 && kh.building == e.building);
            if (inside) {
                printf("  keys: seed %u the key to %s lies inside it (hotspot %d)\n", seed, e.name, kt.at);
                ++key_fails;
            }
        }
        ++key_tries;
        ++done;
        game_dev_hold(e.key);
        int v[10];
        int nv = game_verbs(h, -1, v, 10);
        bool un = false;
        for (int k = 0; k < nv; ++k) un |= v[k] == V_UNLOCK;
        if (!un) { printf("  keys: seed %u %s offers no Unlock with its key held\n", seed, e.name); ++key_fails; continue; }
        act(V_UNLOCK, h, -1, -1);
        if (e.lock != LK_NONE) { printf("  keys: seed %u %s did not unlock\n", seed, e.name); ++key_fails; continue; }
        nv = game_verbs(h, -1, v, 10);
        bool lk = false;
        for (int k = 0; k < nv; ++k) lk |= v[k] == V_LOCK;
        if (!lk) { printf("  keys: seed %u %s offers no Lock once open\n", seed, e.name); ++key_fails; continue; }
        act(V_LOCK, h, -1, -1);
        if (e.lock != LK_KEY) { printf("  keys: seed %u %s did not lock again\n", seed, e.name); ++key_fails; continue; }
        act(V_UNLOCK, h, -1, -1);
        if (e.lock != LK_NONE) { printf("  keys: seed %u %s did not unlock a second time\n", seed, e.name); ++key_fails; continue; }
        if (G.popup != POP_NONE) G.popup = POP_NONE;
        G.dlg.open = false;
        ++key_ok;
    }
}

/* the player's nature and standing: the start each calling gives, the
 * console telling of a word changed, the standing with a kind of being and
 * a person, a check in talk (charm talking round someone who would not
 * help), and a strong arm forcing what wanted a bar */
static int kc_islands, kc_fails, kc_talk_offered, kc_talk_won, kc_talk_lost, kc_force_tries, kc_force_won;

/* love: one in ten grown people drawn to their own sex, children never
 * courted; someone grows fond, is courted, loves the player back, is
 * betrothed and comes away, and it survives a save; a love the age forbade
 * is kept secret; and leaving with them ends the game as it should */
static int lv_lost, lv_shy;
static int lv_far;
static int lv_cooled;   /* their regard fell as the player came to them, and was warmed again */
static int lv_islands, lv_adults, lv_drawn, lv_fails, lv_tries, lv_fond, lv_courted, lv_sweet, lv_betrothed, lv_came, lv_ended,
           lv_secret, lv_secret_said, lv_declined, lv_shocked;

static int find_love(int what)
{
    for (int j = 0; j < g_game.dlg.nch; ++j)
        if (g_game.dlg.ch[j].kind == CH_LOVE && g_game.dlg.ch[j].arg == what) return j;
    return -1;
}

/* a talk that offers nothing but goodbye: out of patience with the player */
static bool only_goodbye()
{
    return g_game.dlg.open && g_game.dlg.nch == 1 && g_game.dlg.ch[0].kind == CH_BYE;
}

static bool love_ok(int n)
{
    const NpcRt &r = g_game.npc[n];
    return !(r.flags & (NF_DEAD | NF_HIDDEN | NF_ANGRY)) && r.area == AREA_ISLAND;
}

/* court n from nothing to betrothal; false (and why) where it stuck */
static bool court(int n, char *why, int cap)
{
    Game &G = g_game;
    G.npc[n].flags |= NF_MET;
    G.npc[n].regard += 75.0f - npc_regard(n);
    /* nothing is known of their heart from afar, however warm they are */
    G.dlg.open = false;
    if (love_of(n) == LV_FOND) love_set(n, LV_NONE);   /* seen in the checks before: from nothing again */
    if (dist2d(G.npc[n].pos, G.pos) > 12.0f || G.npc[n].area != G.area) {
        ++lv_far;
        tick(30);
        if (love_of(n) != LV_NONE || love_word(n)) { rv_fmt(why, cap, "their heart was shown from afar (love %d, %s)", love_of(n), love_word(n) ? love_word(n) : "-"); return false; }
    }
    /* face to face it shows */
    stand_at(-1, n);
    tick(30);
    if (love_of(n) != LV_FOND && npc_attitude(n) < ATT_AFFECTION) {
        /* their regard fell while the player stood there: at home after
         * dark, one of the household whom the checks before had angered
         * takes the player for a trespasser, and they hear of it. That is
         * the island's life, not their heart: warm them again, and look
         * once more (no trespass is cried again for a minute and a half) */
        ++lv_cooled;
        G.npc[n].regard += 75.0f - npc_regard(n);
        tick(30);
    }
    if (love_of(n) != LV_FOND) { rv_fmt(why, cap, "warm regard, but never grew fond (love %d)", love_of(n)); return false; }
    ++lv_fond;
    act(V_TALK, -1, n, -1);
    if (!G.dlg.open) { ++lv_shy; why[0] = 0; return false; }   /* pestered by the checks before: fair */
    if (only_goodbye()) {
        /* out of patience with the player for now (pestered by the checks
         * before, or stood beside the while): nothing but goodbye. Left be
         * longer than any sulk lasts, as a player would, they talk again */
        G.dlg.open = false;
        G.area = AREA_ISLAND;
        G.pos = g_story.spawn_pos;
        life_ticks(200.0f);
        G.npc[n].regard += 75.0f - npc_regard(n);
        stand_at(-1, n);
        tick(30);
        act(V_TALK, -1, n, -1);
        if (!G.dlg.open || only_goodbye()) { rv_fmt(why, cap, "would not talk, even after being left be a while"); return false; }
    }
    int fi = find_choice(CH_TOPIC, 7);
    if (fi < 0) { rv_fmt(why, cap, "no word of courtship offered"); return false; }
    game_dialog_choose(fi);
    if (love_of(n) == LV_FOND && G.npc[n].tried[7]) {
        /* the one roll in twenty that fails: it is not offered again until charm rises */
        ++lv_lost;
        why[0] = 0;
        if (find_choice(CH_TOPIC, 7) >= 0) rv_fmt(why, cap, "a failed courtship offered again at once");
        return false;
    }
    if (love_of(n) != LV_COURTING) { rv_fmt(why, cap, "courted with Charm 50, and not courting (love %d)", love_of(n)); return false; }
    ++lv_courted;
    int di = find_love(1);
    if (di < 0) { rv_fmt(why, cap, "courting, and no word of love offered"); return false; }
    game_dialog_choose(di);
    if (love_of(n) == LV_COURTING && G.npc[n].tried[7]) {
        ++lv_lost;
        why[0] = 0;
        if (find_love(1) >= 0) rv_fmt(why, cap, "a failed declaration offered again at once");
        return false;
    }
    if (love_of(n) != LV_SWEETHEARTS) { rv_fmt(why, cap, "love declared with Charm 50, and not returned (love %d)", love_of(n)); return false; }
    ++lv_sweet;
    G.npc[n].regard += 75.0f - npc_regard(n);
    int pi = find_love(2);
    if (pi < 0) { rv_fmt(why, cap, "sweethearts, and no proposal offered"); return false; }
    game_dialog_choose(pi);
    if (love_of(n) != LV_BETROTHED) { rv_fmt(why, cap, "proposed, and not betrothed (love %d)", love_of(n)); return false; }
    ++lv_betrothed;
    return true;
}

static void love_check(u32 seed)
{
    Game &G = g_game;
    Story &S = g_story;
    ++lv_islands;
    for (int n = 0; n < S.nnpc; ++n) {
        if (npc_adult(n)) {
            ++lv_adults;
            if (S.npc[n].drawn) ++lv_drawn;
            if (S.npc[n].role == R_LOVER && (S.npc[n].drawn || S.npc[n].p.sex == G.who.sex)) {
                printf("  love: seed %u the story's beloved is not made for the player\n", seed);
                ++lv_fails;
            }
        } else if (love_possible(n) || love_word(n)) {
            printf("  love: seed %u a child (npc %d, %d years) could be courted\n", seed, n, S.npc[n].p.age);
            ++lv_fails;
        }
    }
    float wc = G.metric[M_CHARM];
    G.metric[M_CHARM] = 50.0f;
    /* someone who could love the player, of the other sex, living */
    int who = -1, same = -1, cold = -1;
    for (int n = 0; n < S.nnpc; ++n) {
        const Npc &np = S.npc[n];
        if (!love_ok(n) || np.role == R_LOVER || np.role == R_HELPER || np.state != NS_LIVING) continue;
        if (love_possible(n) && np.p.sex != G.who.sex && who < 0) who = n;
        else if (love_possible(n) && np.p.sex == G.who.sex && same < 0) same = n;
        else if (!love_possible(n) && npc_adult(n) && np.p.sex == G.who.sex && cold < 0) cold = n;
    }
    char why[200];
    if (who >= 0) {
        ++lv_tries;
        bool ok = court(who, why, sizeof why);
        if (!ok && why[0]) { printf("  love: seed %u npc %d: %s\n", seed, who, why); ++lv_fails; }
        if (ok) {
            int ci = find_love(3);
            if (ci < 0) { printf("  love: seed %u betrothed, and no asking them to come away\n", seed); ++lv_fails; }
            else {
                game_dialog_choose(ci);
                if (love_companion() != who) { printf("  love: seed %u asked to come away, and not coming\n", seed); ++lv_fails; }
                else ++lv_came;
            }
            G.dlg.open = false;
            /* through a save */
            static u8 blob[64 * 1024];
            int nb = game_save_blob(blob, sizeof blob);
            love_set(who, LV_NONE);
            if (nb <= 0 || !game_load_blob(blob, nb) || love_of(who) != LV_BETROTHED) {
                printf("  love: seed %u betrothal lost in a save\n", seed);
                ++lv_fails;
            }
            if (!(G.npc[who].flags & NF_FOLLOW)) G.npc[who].flags |= NF_FOLLOW;
        }
        G.dlg.open = false;
    }
    /* a love that must be hidden */
    if (same >= 0) {
        ++lv_secret;
        G.dlg.open = false;
        bool ok = court(same, why, sizeof why);
        if (!ok && why[0]) { printf("  love: seed %u (secret) npc %d: %s\n", seed, same, why); ++lv_fails; }
        else if (!ok) {}
        else if (!strstr(love_word(same), "in secret")) { printf("  love: seed %u a secret love not shown as one: %s\n", seed, love_word(same)); ++lv_fails; }
        else ++lv_secret_said;
        love_set(same, LV_NONE);
        G.npc[same].flags &= (u16)~NF_FOLLOW;
        G.dlg.open = false;
    }
    /* one not so made, asked all the same */
    if (cold >= 0) {
        G.npc[cold].flags |= NF_MET;
        G.npc[cold].regard += 40.0f - npc_regard(cold);
        act(V_TALK, -1, cold, -1);
        int fi = G.dlg.open ? find_choice(CH_TOPIC, 7) : -1;
        if (fi >= 0) {
            ++lv_declined;
            float before = npc_regard(cold);
            game_dialog_choose(fi);
            if (love_of(cold) != LV_DECLINED) { printf("  love: seed %u courted one not drawn so, and not declined (love %d)\n", seed, love_of(cold)); ++lv_fails; }
            else if (npc_regard(cold) < before - 5.0f) ++lv_shocked;
            G.dlg.open = false;
            act(V_TALK, -1, cold, -1);
            if (G.dlg.open && find_choice(CH_TOPIC, 7) >= 0) { printf("  love: seed %u courtship offered again after a refusal\n", seed); ++lv_fails; }
        }
        G.dlg.open = false;
    }
    G.metric[M_CHARM] = wc;
    /* leave with the betrothed */
    if (who >= 0 && love_companion() == who) {
        int lv = S.role[R_LOVER];
        if (lv >= 0) G.npc[lv].flags &= (u16)~NF_FOLLOW;
        int nsteps = 0;
        char pw[300];
        if (play_escape(pw, sizeof pw, &nsteps)) {
            bool right = rv_streq(G.ending, "escape_beloved") || rv_streq(G.ending, "escape_beloved_secret") ||
                         rv_streq(G.ending, "murderer") || rv_streq(G.ending, "catastrophe");
            if (!right) { printf("  love: seed %u left with the betrothed, and the ending was %s\n", seed, G.ending); ++lv_fails; }
            else if (G.ending[0] == 'e') {
                ++lv_ended;
                if (!strstr(G.ending_text, S.npc[who].p.first)) { printf("  love: seed %u the ending does not name them: %.120s\n", seed, G.ending_text); ++lv_fails; }
            }
        } else if (verbose) printf("  love: seed %u the escape did not play out here: %s\n", seed, pw);
    }
}

/* ------------------------------------------------ the visitor from the mainland */

static int vs_islands, vs_with, vs_fails, vs_arrived, vs_met, vs_helped, vs_passage, vs_arrested, vs_cleared, vs_caught,
           vs_ran_lost, vs_unseen, vs_thief;
static int vs_kind[6];

static int find_visit(int what)
{
    for (int j = 0; j < g_game.dlg.nch; ++j)
        if (g_game.dlg.ch[j].kind == CH_VISIT && g_game.dlg.ch[j].arg == what) return j;
    return -1;
}

/* a fresh game, the visitor brought ashore and the player at their side */
static int visit_begin(const NewGame &ng)
{
    Game &G = g_game;
    Story &S = g_story;
    if (!game_new(ng)) return -1;
    G.popup = POP_NONE;
    int v = S.visitor;
    visit_arrive_now();
    G.npc[v].flags |= NF_MET;
    tick(5);
    G.dlg.open = false;
    return v;
}

static void visit_fail(u32 seed, const char *what)
{
    printf("  visitor: seed %u (%s) %s\n", seed, visit_kind() ? visit_kind() : "?", what);
    ++vs_fails;
}

/* the player has done murder, and the visitor has heard */
static void visit_blood(int v)
{
    Game &G = g_game;
    Story &S = g_story;
    int victim = -1;
    for (int n = 0; n < S.nnpc && victim < 0; ++n)
        if (n != v && S.npc[n].state == NS_LIVING && !(G.npc[n].flags & NF_HIDDEN)) victim = n;
    /* the deed done before their eyes */
    G.pos = G.npc[v].pos + v3(1.2f, 0, 0);
    G.area = G.npc[v].area;
    life_deed(D_MURDER, G.pos, victim);
}

static void visit_check(u32 seed, const NewGame &ng)
{
    Game &G = g_game;
    Story &S = g_story;
    ++vs_islands;
    if (!game_new(ng)) { visit_fail(seed, "game_new failed"); return; }
    G.popup = POP_NONE;
    int v = S.visitor;
    for (int n = 0; n < S.nnpc; ++n)
        if (S.npc[n].visitor && n != v) visit_fail(seed, "a visitor who is not the visitor");
    if (v < 0) { game_free(); return; }
    ++vs_with;
    static const char *const KINDS[6] = {"constable", "inspector", "inquiry_agent", "coroner", "excise_officer", "?"};
    int ki = 5;
    for (int k = 0; k < 5; ++k) if (rv_streq(visit_kind(), KINDS[k])) ki = k;
    ++vs_kind[ki];
    const Npc &vn = S.npc[v];
    if (vn.want >= 0 || vn.gives >= 0 || vn.step >= 0 || vn.riddle >= 0) visit_fail(seed, "is given a part in the story before landing");
    if (S.visit_at < 0.2f || S.visit_at > 0.6f || S.visit_stay < 20 * 60.0f) visit_fail(seed, "comes at an odd time, or stays too short a while");
    /* not there until their hour */
    if (!(G.npc[v].flags & NF_HIDDEN)) visit_fail(seed, "is on the island from the start");
    G.played = S.visit_at * S.limit - 2.0f;
    tick(30);
    if (!(G.npc[v].flags & NF_HIDDEN)) visit_fail(seed, "came early");
    G.played = S.visit_at * S.limit + 0.5f;
    tick(3);
    if (G.npc[v].flags & NF_HIDDEN) { visit_fail(seed, "never came"); game_free(); return; }
    ++vs_arrived;
    int dk = -1;
    for (int p = 0; p < g_world_data.nplace; ++p) if (rv_streq(g_world_data.place[p].type, "docks")) dk = p;
    if (dk >= 0 && dist(G.npc[v].pos, g_world_data.place[dk].entry) > 15.0f) visit_fail(seed, "landed away from the docks");
    /* they seek out a stranger with a clean name, and talk */
    G.pos = G.npc[v].pos + v3(6.0f, 0, 0);
    G.area = G.npc[v].area;
    for (int i = 0; i < 30 * 90 && !(G.dlg.open && G.dlg.npc == v) && !G.over; ++i) game_update(1.0f / 30.0f);
    if (!(G.dlg.open && G.dlg.npc == v)) {
        ++vs_unseen;
        if (verbose) printf("  visitor: seed %u did not come up to the player; spoken to instead\n", seed);
        G.dlg.open = false;
        act(V_TALK, -1, v, -1);
    }
    if (!G.dlg.open || G.dlg.npc != v) { visit_fail(seed, "would not talk"); game_free(); return; }
    ++vs_met;
    if (!G.dlg.line[0]) visit_fail(seed, "had nothing to say on meeting");
    if (verbose) printf("  visitor: seed %u %s: %.140s\n", seed, visit_kind(), G.dlg.line);
    int hi = find_visit(VA_HELP);
    if (hi >= 0) {
        int sc = G.score;
        game_dialog_choose(hi);
        if (G.score != sc) visit_fail(seed, "charged for a word of help");
        else ++vs_helped;
        if (find_visit(VA_HELP) >= 0) visit_fail(seed, "offered help twice");
    } else if (npc_attitude(v) != ATT_HOSTILE) visit_fail(seed, "offered no help to an honest stranger");
    /* through a save */
    {
        static u8 blob[64 * 1024];
        VisitRt was = G.visit;
        int nb = game_save_blob(blob, sizeof blob);
        G.visit.stage = VS_GONE;
        if (nb <= 0 || !game_load_blob(blob, nb) || G.visit.stage != was.stage || G.visit.flags != was.flags ||
            (G.npc[v].flags & NF_HIDDEN))
            visit_fail(seed, "lost in a save");
    }
    bool want_passage = rv_streq(visit_kind(), "inquiry_agent") || rv_streq(visit_kind(), "excise_officer");
    G.dlg.open = false;
    act(V_TALK, -1, v, -1);
    int pi = G.dlg.open ? find_visit(VA_PASSAGE) : -1;
    if (want_passage && pi < 0) visit_fail(seed, "offered no passage to a clean name");
    if (pi >= 0) {
        game_dialog_choose(pi);
        bool right = G.over && (rv_streq(G.ending, "taken_off") || rv_streq(G.ending, "fetched_home"));
        if (!right) visit_fail(seed, "passage taken, and no ending to it");
        else ++vs_passage;
    }
    game_free();

    /* a thief: a caution, and a lie to try */
    v = visit_begin(ng);
    if (v < 0) { visit_fail(seed, "game_new failed"); return; }
    {
        int victim = -1;
        for (int n = 0; n < S.nnpc && victim < 0; ++n) if (n != v && S.npc[n].state == NS_LIVING) victim = n;
        G.pos = G.npc[v].pos + v3(1.2f, 0, 0);
        G.area = G.npc[v].area;
        life_deed(D_THEFT, G.pos, victim);
        act(V_TALK, -1, v, -1);
        if (G.dlg.open && find_visit(VA_SORRY) >= 0) {
            if (find_visit(VA_QUIET) >= 0 || find_visit(VA_RUN) >= 0) visit_fail(seed, "would arrest a thief");
            if (find_visit(VA_LIE) < 0) visit_fail(seed, "no lying to them about a theft");
            float wit = G.metric[M_WIT];
            G.metric[M_WIT] = 50.0f;
            game_dialog_choose(find_visit(VA_LIE));
            G.metric[M_WIT] = wit;
            if (G.over) visit_fail(seed, "lied about a theft, and the game ended");
            if (find_visit(VA_SORRY) >= 0) visit_fail(seed, "answered, and asked again");
            ++vs_thief;
        } else if (verbose) printf("  visitor: seed %u did not see the theft; skipped\n", seed);
    }
    game_free();

    /* a murderer, going quietly */
    v = visit_begin(ng);
    if (v < 0) { visit_fail(seed, "game_new failed"); return; }
    visit_blood(v);
    G.dlg.open = false;
    act(V_TALK, -1, v, -1);
    if (!G.dlg.open || G.dlg.npc != v) { visit_fail(seed, "a murderer, and they would not talk"); game_free(); return; }
    if (find_visit(VA_QUIET) < 0) {
        printf("  visitor: seed %u (%s) did not see the murder; skipped\n", seed, visit_kind());
        game_free();
        return;
    }
    for (int j = 0; j < G.dlg.nch; ++j)
        if (G.dlg.ch[j].kind != CH_VISIT) { visit_fail(seed, "talk of other things while making an arrest"); break; }
    game_dialog_choose(find_visit(VA_QUIET));
    if (!G.over || !rv_streq(G.ending, "arrested")) visit_fail(seed, "went quietly, and was not arrested");
    else ++vs_arrested;
    game_free();

    /* a murderer with a ready tongue */
    v = visit_begin(ng);
    if (v < 0) return;
    visit_blood(v);
    float wit = G.metric[M_WIT];
    G.metric[M_WIT] = 50.0f;
    act(V_TALK, -1, v, -1);
    int di = G.dlg.open ? find_visit(VA_DENY) : -1;
    if (di < 0) visit_fail(seed, "no denying it");
    else {
        game_dialog_choose(di);
        if (G.over) visit_fail(seed, "denied it, and the game ended");
        else if (find_visit(VA_QUIET) >= 0) { if (verbose) printf("  visitor: seed %u the denial was not believed (5%%)\n", seed); }
        else {
            ++vs_cleared;
            G.dlg.open = false;
            tick(30 * 10);
            if (G.over) visit_fail(seed, "cleared, and arrested all the same");
        }
    }
    G.metric[M_WIT] = wit;
    game_free();

    /* a murderer who runs, and stands still */
    v = visit_begin(ng);
    if (v < 0) return;
    visit_blood(v);
    act(V_TALK, -1, v, -1);
    int ri = G.dlg.open ? find_visit(VA_RUN) : -1;
    if (ri < 0) visit_fail(seed, "no running for it");
    else {
        game_dialog_choose(ri);
        if (G.dlg.open) visit_fail(seed, "ran, and the talk went on");
        /* a few strides off, inland, then standing: they must close the gap */
        V3 off = G.npc[v].pos - norm(flat(G.npc[v].pos) + v3(0.001f, 0, 0)) * 6.0f;
        off.y = g_world_data.ground(off + v3(0, 0.6f, 0), G.area);
        if (!g_world_data.blocked(off, 0.3f, G.area)) G.pos = off;
        for (int i = 0; i < 30 * 60 && !G.over; ++i) game_update(1.0f / 30.0f);
        if (G.over && rv_streq(G.ending, "arrested")) ++vs_caught;
        else visit_fail(seed, "ran, stood still, and was never caught");
    }
    game_free();

    /* a murderer who runs, and keeps running: sent far off at once */
    v = visit_begin(ng);
    if (v < 0) return;
    visit_blood(v);
    act(V_TALK, -1, v, -1);
    ri = G.dlg.open ? find_visit(VA_RUN) : -1;
    if (ri >= 0) {
        game_dialog_choose(ri);
        V3 far = G.npc[v].pos;
        float best = 0;
        for (int p = 0; p < g_world_data.nplace; ++p) {
            float d = dist(g_world_data.place[p].pos, G.npc[v].pos);
            if (g_world_data.place[p].placed && g_world_data.place[p].area <= 0 && d > best) { best = d; far = g_world_data.place[p].entry; }
        }
        G.pos = far;
        G.area = AREA_ISLAND;
        for (int i = 0; i < 30 * 30 && !G.over; ++i) game_update(1.0f / 30.0f);
        if (G.over) visit_fail(seed, "caught from the far side of the island");
        else if (G.visit.flags & VF_FLED) visit_fail(seed, "chased forever");
        else ++vs_ran_lost;
    }
    game_free();
}

static void karma_check(u32 seed)
{
    Game &G = g_game;
    Story &S = g_story;
    World &W = g_world_data;
    ++kc_islands;
    for (int call = 0; call < CALL_COUNT; ++call) {
        int tot = 0;
        for (int k = 0; k < N_SHOWN; ++k) tot += calling_trait(call, SHOWN_TRAIT[k]);
        Character c;
        memset(&c, 0, sizeof c);
        c.calling = (u8)call;
        float t[M_COUNT];
        trait_start(c, t);
        float shown = 0;
        for (int k = 0; k < N_SHOWN; ++k) shown += t[SHOWN_TRAIT[k]];
        c.spend[3] = 4; c.spend[7] = 1;
        float t2[M_COUNT];
        trait_start(c, t2);
        if (tot != CALLING_POINTS || shown != CALLING_POINTS + FREE_POINTS || t2[SHOWN_TRAIT[3]] != calling_trait(call, SHOWN_TRAIT[3]) + 4) {
            printf("  karma: calling %d gives %d points, %.0f with the five; spent points do not land\n", call, tot, shown);
            ++kc_fails;
        }
    }
    /* a word rises and falls, and is told */
    G.nmsg = 0;
    float was = G.metric[M_CHARM];
    G.metric[M_CHARM] = 20.0f;
    tick(20);
    if (!msg_has("Your Charm is now ample")) { printf("  karma: seed %u charm rose to ample untold\n", seed); ++kc_fails; }
    /* the console cleared again: news waits for a free line (what came
     * with the rise, or a place's name on the way, may fill it) */
    G.nmsg = 0;
    G.metric[M_CHARM] = was;
    tick(20);
    if (!msg_has("Your Charm has fallen")) { printf("  karma: seed %u charm fell untold\n", seed); ++kc_fails; }
    G.stand[FA_DEAD] = 0;
    tick(20);
    G.nmsg = 0;
    fame(FA_DEAD, 10.0f);
    tick(20);
    if (!msg_has("The dead now regard you as cordial")) { printf("  karma: seed %u the dead's good opinion untold\n", seed); ++kc_fails; }
    fame(FA_DEAD, -10.0f);
    tick(20);
    /* a person */
    int who = -1;
    for (int n = 0; n < S.nnpc && who < 0; ++n)
        if (!(G.npc[n].flags & (NF_DEAD | NF_HIDDEN)) && !(G.npc[n].flags & NF_ANGRY)) who = n;
    if (who >= 0) {
        G.npc[who].flags |= NF_MET;
        tick(20);
        G.nmsg = 0;
        /* from indifference, whatever earlier checks (or their own liking) made of them */
        G.npc[who].regard -= npc_regard(who);
        tick(20);
        G.nmsg = 0;
        G.npc[who].regard += 75.0f - npc_regard(who);
        tick(20);
        if (!msg_has("now regards you as allies")) {
            printf("  karma: seed %u a person's warmer regard untold (npc %d, regard %.0f)\n", seed, who, npc_regard(who));
            if (verbose) for (int k = 0; k < G.nmsg; ++k) printf("    > %s\n", G.msg[k].text);
            ++kc_fails;
        }
        G.npc[who].regard -= 90;
        tick(20);
    }
    /* talked round: someone who would not hand over what a step wants */
    for (int s = 0; s < S.nstep; ++s) {
        const Step &st = S.step[s];
        if (st.tmpl != T_PERSUADE || (st.flags & SF_DONE) || st.npc < 0 || st.thing < 0) continue;
        int n = st.npc;
        if (G.npc[n].flags & (NF_DEAD | NF_HIDDEN)) continue;
        G.npc[n].regard -= npc_regard(n) + (S.npc[n].role == R_HELPER ? 40.0f : 0.0f);
        act(V_TALK, -1, n, -1);
        if (!G.dlg.open) break;
        int hi = find_choice(CH_TOPIC, 4);
        if (hi < 0) { printf("  karma: seed %u no help to ask of the one who holds it back\n", seed); ++kc_fails; break; }
        game_dialog_choose(hi);
        if (step_is_done(s)) { G.dlg.open = false; break; }
        int ci = -1;
        for (int j = 0; j < G.dlg.nch; ++j)
            if (G.dlg.ch[j].kind == CH_CHECK && G.dlg.ch[j].arg == 0) ci = j;
        if (ci < 0) { printf("  karma: seed %u refused, and no Charm check offered\n", seed); ++kc_fails; G.dlg.open = false; break; }
        ++kc_talk_offered;
        if (!strstr(G.dlg.ch[ci].text, "[Charm, ")) { printf("  karma: seed %u the check is not tagged: %s\n", seed, G.dlg.ch[ci].text); ++kc_fails; }
        G.metric[M_CHARM] = 50.0f;
        game_dialog_choose(ci);
        bool won = step_is_done(s);
        if (won) ++kc_talk_won;
        else ++kc_talk_lost;
        if (won && S.thing[st.thing].where != IN_INV) { printf("  karma: seed %u talked round, but nothing handed over\n", seed); ++kc_fails; }
        if (!won) {
            for (int j = 0; j < G.dlg.nch; ++j)
                if (G.dlg.ch[j].kind == CH_CHECK && G.dlg.ch[j].arg == 0) { printf("  karma: seed %u a lost check offered again at once\n", seed); ++kc_fails; }
        }
        G.dlg.open = false;
        G.metric[M_CHARM] = was;
        break;
    }
    /* a strong arm, and a weak one */
    for (int h = 0; h < W.nhs; ++h) {
        Hotspot &e = W.hs[h];
        if (e.lock != LK_FORCE || e.area != AREA_ISLAND) continue;
        float ws = G.metric[M_STRENGTH];
        G.metric[M_STRENGTH] = 2.0f;
        act(default_verb(h), h, -1, -1);
        if (e.lock != LK_FORCE) { printf("  karma: seed %u a weak arm forced %s\n", seed, e.name); ++kc_fails; }
        G.metric[M_STRENGTH] = 50.0f;
        ++kc_force_tries;
        act(default_verb(h), h, -1, -1);
        if (e.lock == LK_NONE) ++kc_force_won;
        G.metric[M_STRENGTH] = ws;
        G.popup = POP_NONE;
        G.dlg.open = false;
        break;
    }
}

static void mirror_check(u32 seed)
{
    Game &G = g_game;
    World &W = g_world_data;
    if (game_lamp() >= 0 && !game_has_light()) game_lamp_toggle();
    bool dared = false;
    for (int i = 0; i < W.nmirror; ++i) {
        int h = W.mirror[i].hs;
        if (h < 0) continue;
        ++mir_glasses;
        int v[10];
        int nv = game_verbs(h, -1, v, 10);
        bool ex = false, un = false;
        for (int k = 0; k < nv; ++k) { ex |= v[k] == V_EXAMINE; un |= v[k] == V_UNCOVER; }
        if (!ex) { printf("  mirrors: seed %u glass %d cannot be examined\n", seed, i); ++mir_fails; continue; }
        G.nmsg = 0;
        act(V_LOOK, h, -1, -1);
        if (msgs_since(0) < 1) { printf("  mirrors: seed %u glass %d says nothing when looked at\n", seed, i); ++mir_mute; }
        if (un) {
            ++mir_veiled;
            act(V_UNCOVER, h, -1, -1);
            if (!(W.hs[h].flags & HF_OPEN)) { printf("  mirrors: seed %u glass %d would not uncover\n", seed, i); ++mir_fails; continue; }
            ++mir_uncovered;
            nv = game_verbs(h, -1, v, 10);
            for (int k = 0; k < nv; ++k)
                if (v[k] == V_UNCOVER) { printf("  mirrors: seed %u glass %d still offers Uncover\n", seed, i); ++mir_fails; }
        }
        if (dared || game_lamp() < 0 || (W.hs[h].flags & HF_BROKEN)) continue;
        /* the dare: in the dark, a light in hand */
        stand_at(h, -1);
        g_sky.darkness = 0.9f;
        nv = game_verbs(h, -1, v, 10);
        bool inv = false;
        for (int k = 0; k < nv; ++k) inv |= v[k] == V_INVOKE;
        if (!inv) { printf("  mirrors: seed %u glass %d offers no dare in the dark with a light\n", seed, i); ++mir_fails; continue; }
        ++mir_dared;
        dared = true;
        int sc = G.score;
        G.nmsg = 0;
        g_sky.darkness = 0.9f;
        u16 flags0[MAX_NPCS];
        int att0[MAX_NPCS];
        for (int n = 0; n < g_story.nnpc; ++n) { flags0[n] = G.npc[n].flags; att0[n] = npc_attitude(n); }
        game_act(V_INVOKE, h, -1, -1);
        /* one who comes and will not be called like a servant is furious, as
         * she should be; she is calmed again here, or she would follow the
         * player through the checks after this one and kill them */
        for (int n = 0; n < g_story.nnpc; ++n) {
            if (!(G.npc[n].flags & NF_ANGRY) || (flags0[n] & NF_ANGRY)) continue;
            if (att0[n] != ATT_HOSTILE || !(G.npc[n].flags & NF_GLASS)) {
                printf("  mirrors: seed %u the dare at glass %d angered npc %d, who was not hostile (%d) or did not come\n", seed, i, n, att0[n]);
                ++mir_fails;
            }
            G.npc[n].flags &= (u16)~NF_ANGRY;
        }
        if (!(W.hs[h].flags & HF_USED) || G.score <= sc || msgs_since(0) < 2) {
            printf("  mirrors: seed %u the dare at glass %d came to nothing (used %d, score %d->%d, %d lines)\n", seed, i,
                   (W.hs[h].flags & HF_USED) != 0, sc, G.score, msgs_since(0));
            ++mir_fails;
        } else {
            ++mir_dare_ok;
            if (verbose)
                for (int m = 0; m < G.nmsg; ++m) printf("    dare: %s\n", G.msg[m].text);
        }
        nv = game_verbs(h, -1, v, 10);
        for (int k = 0; k < nv; ++k)
            if (v[k] == V_INVOKE) { printf("  mirrors: seed %u the dare can be said twice at glass %d\n", seed, i); ++mir_fails; }
        if (G.popup != POP_NONE) G.popup = POP_NONE;
        G.dlg.open = false;
    }
    /* a page written backwards: unreadable away from any glass, read in one */
    for (int ni = 0; ni < g_story.nnote; ++ni) {
        if (!g_story.note[ni].mirror) continue;
        int t = -1;
        for (int k = 0; k < g_story.nthing && t < 0; ++k)
            if (g_story.thing[k].note == ni) t = k;
        if (t < 0) break;
        ++mir_notes;
        int clear = -1;
        for (int i = 0; i < W.nmirror && clear < 0; ++i)
            if (W.mirror[i].hs >= 0 && !(W.hs[W.mirror[i].hs].flags & HF_BROKEN)) clear = i;
        G.area = AREA_ISLAND;
        G.pos = g_story.spawn_pos;
        G.note_read[ni] = 0;
        game_examine(t);
        bool held = game_glass_at_hand() >= 0;
        if (G.pop_mirrored == held) { printf("  mirrors: seed %u backwards note: mirrored %d with a glass %s\n", seed, (int)G.pop_mirrored, held ? "carried" : "not to hand"); ++mir_fails; }
        G.popup = POP_NONE;
        if (clear < 0 || held) break;
        const Mirror &m = W.mirror[clear];
        G.area = m.area;
        G.pos = m.c + m.nrm * 1.0f;
        G.pos.y = m.c.y - 1.4f;
        int sc = G.score;
        game_examine(t);
        if (G.pop_mirrored || !(G.note_read[ni] & 2) || G.score != sc + 10) {
            printf("  mirrors: seed %u backwards note not read at glass %d (mirrored %d, read %d, score +%d)\n", seed, clear,
                   (int)G.pop_mirrored, G.note_read[ni], G.score - sc);
            ++mir_fails;
        } else {
            ++mir_notes_read;
        }
        G.popup = POP_NONE;
        break;
    }
    /* the hand-glass, where one is carried */
    for (int t = 0; t < g_story.nthing; ++t) {
        if (!game_is_glass(t)) continue;
        G.nmsg = 0;
        game_look_glass(t);
        if (G.pop_ntext < 1) { printf("  mirrors: seed %u the hand-glass shows nothing\n", seed); ++mir_fails; }
        else ++mir_seen;
        G.popup = POP_NONE;
        break;
    }
}

static bool equip_check(char *why, int cap)
{
    Story &S = g_story;
    Game &G = g_game;
    why[0] = 0;
    ++equip_islands;
    game_dev_give(3);
    int w = -1, c = -1;
    for (int i = 0; i < G.ninv; ++i) {
        if (w < 0 && game_can_wield(G.inv[i])) w = G.inv[i];
        if (c < 0 && game_can_wear(G.inv[i])) c = G.inv[i];
    }
    if (w >= 0) {
        ++equip_weapon;
        if (item_def(S.thing[w].def).kind == IK_WEAPON && G.wield != w) { rv_fmt(why, cap, "a weapon picked up is not in hand"); return false; }
        game_wield(-1);
        if (G.wield != -1) { rv_fmt(why, cap, "a weapon would not be put away"); return false; }
        game_wield(w);
        if (G.wield != w) { rv_fmt(why, cap, "a weapon would not be taken in hand"); return false; }
    }
    if (c >= 0) {
        ++equip_charm;
        game_wear(c);
        if (G.charm != c) { rv_fmt(why, cap, "a charm would not be worn"); return false; }
    }
    if (game_lamp() >= 0) {
        ++equip_lamp;
        if (!game_has_light()) { rv_fmt(why, cap, "a lamp carried gives no light"); return false; }
        game_lamp_toggle();
        if (game_has_light()) { rv_fmt(why, cap, "a shuttered lamp still gives light"); return false; }
    }
    if (G.who.look.hat) game_hat_toggle();
    int ww = G.wield, cc = G.charm;
    bool ls = G.lamp_shut, ho = G.hat_off;
    static u8 blob[64 * 1024];
    int n = game_save_blob(blob, sizeof blob);
    if (n <= 0) { rv_fmt(why, cap, "the game would not save"); return false; }
    G.wield = G.charm = -1;
    G.lamp_shut = G.hat_off = false;
    if (!game_load_blob(blob, n)) { rv_fmt(why, cap, "the saved game would not load"); return false; }
    if (G.wield != ww || G.charm != cc || G.lamp_shut != ls || G.hat_off != ho) {
        rv_fmt(why, cap, "what was worn and carried ready did not come back from the save (%d/%d %d/%d %d/%d %d/%d)", G.wield, ww, G.charm, cc,
               (int)G.lamp_shut, (int)ls, (int)G.hat_off, (int)ho);
        return false;
    }
    return true;
}

/* A minute of the island's sound on the strand in fair weather, then a
 * minute in a storm, written to a WAV file (16-bit stereo at 22050 Hz), with
 * the level every quarter second printed, to hear and see the sea and the
 * wind rise and fall. */
static void put32(FILE *f, u32 v) { fputc(v & 255, f); fputc((v >> 8) & 255, f); fputc((v >> 16) & 255, f); fputc(v >> 24, f); }
static void put16(FILE *f, u32 v) { fputc(v & 255, f); fputc((v >> 8) & 255, f); }

static void ambience_take(const char *path)
{
    Story &S = g_story;
    Game &G = g_game;
    const int RATE = 22050, FPS = 30, PER = RATE / FPS, SECS = 60;
    static short buf[2 * RATE * (SECS * 2 + 12)];
    audio_init(16);
    audio_levels(1.0f, 1.0f, 0.0f, false);
    G.pos = S.spawn_pos;
    G.area = AREA_ISLAND;
    long n = 0;
    for (int part = 0; part < 2; ++part) {
        g_sky.weather = part ? WX_STORM : WX_CLEAR;
        for (int f = 0; f < SECS * FPS; ++f) {
            G.dlg.open = false;
            G.popup = POP_NONE;
            G.pos = S.spawn_pos;
            g_sky.weather = part ? WX_STORM : WX_CLEAR;
            rv_memset(&g_in, 0, sizeof g_in);
            game_update(1.0f / FPS);
            audio_mix(buf + n * 2, PER, RATE);
            n += PER;
        }
    }
    /* then 4 s of fair weather, 3 s with the menu up, and 5 s back */
    long menu_at = 0;
    for (int f = 0; f < 12 * FPS; ++f) {
        G.dlg.open = false;
        G.popup = POP_NONE;
        G.pos = S.spawn_pos;
        g_sky.weather = WX_CLEAR;
        rv_memset(&g_in, 0, sizeof g_in);
        if (f == 4 * FPS) menu_at = n;
        if (f >= 4 * FPS && f < 7 * FPS) game_hush(1.0f / FPS);
        else game_update(1.0f / FPS);
        audio_mix(buf + n * 2, PER, RATE);
        n += PER;
    }
    FILE *fp = fopen(path, "wb");
    if (!fp) { printf("  ambience: cannot write %s\n", path); return; }
    u32 bytes = (u32)n * 4u;
    fwrite("RIFF", 1, 4, fp); put32(fp, 36 + bytes); fwrite("WAVE", 1, 4, fp);
    fwrite("fmt ", 1, 4, fp); put32(fp, 16); put16(fp, 1); put16(fp, 2); put32(fp, (u32)RATE);
    put32(fp, (u32)RATE * 4u); put16(fp, 4); put16(fp, 16);
    fwrite("data", 1, 4, fp); put32(fp, bytes);
    for (long i = 0; i < n * 2; ++i) put16(fp, (u16)buf[i]);
    fclose(fp);
    printf("  ambience: %s, %.0f s; level (dB) every quarter second:\n", path, (double)n / RATE);
    const long W = RATE / 4;
    for (long i = 0; i + W <= n; i += W) {
        double acc = 0;
        for (long j = i; j < i + W; ++j) { double l = buf[j * 2], r = buf[j * 2 + 1]; acc += (l * l + r * r) * 0.5; }
        double db = 10.0 * log10(acc / W / (32767.0 * 32767.0) + 1e-12);
        printf("%s%.0f", (i / W) % 20 ? " " : (i ? "\n    " : "    "), db);
    }
    printf("\n  the last 12 s: the menu goes up at %.0f s and down 3 s later\n", (double)menu_at / RATE);
}

int main(int argc, char **argv)
{
    int count = 20;
    u32 first = 1;
    bool world_only = false, play = false, doors = false, life = false;
    const char *amb_out = 0;
    int worst_hoard = 0, worst_carry = 0, hoarders = 0;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "-n") && i + 1 < argc) count = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-s") && i + 1 < argc) first = (u32)strtoul(argv[++i], 0, 10);
        else if (!strcmp(argv[i], "-v")) verbose = true;
        else if (!strcmp(argv[i], "-w")) world_only = true;
        else if (!strcmp(argv[i], "-p")) play = true;
        else if (!strcmp(argv[i], "-d")) doors = true;
        else if (!strcmp(argv[i], "-l")) life = true;
        else if (!strcmp(argv[i], "-a") && i + 1 < argc) amb_out = argv[++i];
        else if (!strcmp(argv[i], "-D") && i + 1 < argc) force_diff = atoi(argv[++i]);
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
    int by_season[SEASON_COUNT] = {0, 0, 0, 0};
    for (int k = 0; k < count; ++k) {
        u32 seed = first + (u32)k;
        NewGame ng;
        newgame_defaults(&ng);
        ng.seed = seed;
        ng.difficulty = force_diff >= 0 ? force_diff : k % 3;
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
        if (g_story.season >= 0 && g_story.season < SEASON_COUNT) ++by_season[g_story.season];
        if (verbose) {
            if (g_story.theme) printf("  theme %s\n", g_story.theme->id);
            printf("  season %s: %s %d, %s; %s; the catastrophe %s\n", season_name(g_story.season), g_story.month, g_story.year,
                   g_story.feast ? g_story.feast : "-",
                   g_story.season != SEASON_WINTER ? "no snow" : g_story.snow >= 0.5f ? "snow lying" : "a hard frost",
                   g_story.doom ? g_story.doom->id : "-");
            printf("  opens with %s at %02d:%02d\n", g_story.opening ? g_story.opening->id : "-", (int)g_story.start_hour, (int)(g_story.start_hour * 60) % 60);
            for (int i = 0; i < g_story.nnpc; ++i) {
                const Npc &np = g_story.npc[i];
                printf("  npc %d: %s%s%s %s, %s %d, %s\n", i, np.p.title, np.p.title[0] ? " " : "", np.p.first, np.p.last,
                       np.p.sex ? "woman" : "man", (int)np.p.age, np.arch ? np.arch->id : "-");
            }
            {
                int nin = 0, nout = 0;
                for (int i = 0; i < g_story.nnpc; ++i) {
                    const Npc &np = g_story.npc[i];
                    if (np.area != AREA_ISLAND) continue;
                    if (g_world_data.inside(np.home_pos + v3(0, 0.5f, 0), AREA_ISLAND, 0) >= 0) ++nin; else ++nout;
                }
                printf("  people at home: %d inside, %d outside\n", nin, nout);
            }
            for (int i = 0; i < g_story.npaint; ++i) {
                const Painting &pt = g_story.paint[i];
                printf("  painting %d (hs %d, kind %d, place %d, npc %d, person %d, step %d): %s, %d\n", i, pt.hs, pt.kind, pt.place, pt.npc, pt.person, pt.step, pt.title, pt.year);
            }
            const World &W = g_world_data;
            for (int i = 0; i < W.nmirror; ++i) {
                const Mirror &m = W.mirror[i];
                printf("  mirror %d (hs %d, bld %d, %d points, r %.2f) at %.1f %.1f %.1f facing %.2f %.2f %.2f\n", i, m.hs, m.bld, m.n, m.rad,
                       m.c.x, m.c.y, m.c.z, m.nrm.x, m.nrm.y, m.nrm.z);
            }
            for (int i = 0; i < W.nhs; ++i) {
                const Hotspot &e = W.hs[i];
                if (e.lock != LK_KEY || e.key < 0) continue;
                const Thing &kt = g_story.thing[e.key];
                int kb = -1;
                if (kt.where == 1 && kt.at >= 0) kb = W.hs[kt.at].building;
                printf("  lock %s (%s, bld %d %s) opens to %s, which lies in bld %d%s\n", e.name, e.kind == HS_DOOR ? "door" : e.sub ? e.sub : "-",
                       e.building, e.building >= 0 && W.bld[e.building].place >= 0 ? W.place[W.bld[e.building].place].type : "-",
                       item_def(kt.def).id, kb, kb >= 0 && kb == e.building && e.kind == HS_DOOR ? "  <-- INSIDE" : "");
            }
            for (int i = 0; i < g_story.nnote; ++i)
                if (g_story.note[i].mirror)
                    printf("  backwards note %d (%s, step %d): %s\n", i, g_story.note[i].rec->get_def("use", "-"), g_story.note[i].step,
                           g_story.note[i].rec->get_def("title", "-"));
            for (int i = 0; i < g_story.nthing; ++i) {
                const Thing &t = g_story.thing[i];
                if (!game_is_glass(i)) continue;
                const char *sub = t.where == 1 && t.at >= 0 && t.at < W.nhs && W.hs[t.at].sub ? W.hs[t.at].sub : "-";
                printf("  glass thing %d (%s) where %d at %d (%s)\n", i, item_def(t.def).id, t.where, t.at, sub);
            }
            /* where the player comes ashore: the nearest place */
            int bp = -1;
            float bd = 1e9f;
            for (int p = 0; p < W.nplace; ++p)
                if (W.place[p].placed && dist2d(W.place[p].pos, g_story.spawn_pos) < bd) { bd = dist2d(W.place[p].pos, g_story.spawn_pos); bp = p; }
            if (bp >= 0) printf("  comes ashore %.0f m from the %s\n", bd, W.place[bp].type);
        }
        if (verbose || getenv("RV_ISLAND")) {
            World &W = g_world_data;
            const Terrain &T = W.T;
            int land = 0;
            for (int k = 0; k < T.n * T.n; ++k) if (T.h[k] > 0.15f) ++land;
            int placed = 0;
            for (int k = 0; k < W.nplace; ++k) if (W.place[k].placed) ++placed;
            static const char *const FORMS[] = {"round", "long", "twin", "bay"};
            int things_out = 0;
            for (int k = 0; k < W.nhs; ++k) if (W.hs[k].kind == HS_ITEM) ++things_out;
            if (getenv("RV_MAP")) {
                /* a map: sea, beach, grass, forest, heath, rock, marsh; places as white dots */
                char path[256];
                snprintf(path, sizeof path, "%s/map_%u.ppm", getenv("RV_MAP"), seed);
                FILE *fp = fopen(path, "wb");
                if (fp) {
                    int N = 256;
                    fprintf(fp, "P6\n%d %d\n255\n", N, N);
                    for (int j = 0; j < N; ++j)
                        for (int i = 0; i < N; ++i) {
                            float x = -T.half + (i + 0.5f) * 2 * T.half / N, z = -T.half + (j + 0.5f) * 2 * T.half / N;
                            float hh = T.height(x, z);
                            int b = T.biome(x, z);
                            unsigned char c[3];
                            static const unsigned char BC[][3] = {{40, 60, 90}, {200, 190, 150}, {150, 145, 135}, {95, 140, 70}, {120, 160, 80},
                                                                  {50, 90, 50}, {130, 110, 90}, {110, 105, 100}, {90, 85, 80}, {80, 110, 90}, {160, 140, 100}};
                            int bi = b < 11 ? b : 0;
                            float sh = hh > 0 ? 0.75f + 0.25f * hh / T.hmax : 1.0f;
                            for (int q = 0; q < 3; ++q) c[q] = (unsigned char)rv_clamp((int)(BC[bi][q] * sh), 0, 255);
                            if (hh <= -0.2f) { c[0] = 40; c[1] = 60; c[2] = (unsigned char)rv_clamp(90 + (int)hh * 2, 40, 90); }
                            for (int k = 0; k < W.nplace; ++k)
                                if (W.place[k].placed && dist2d(W.place[k].pos, v3(x, 0, z)) < 2.5f * T.half / N) c[0] = c[1] = c[2] = 255;
                            fwrite(c, 1, 3, fp);
                        }
                    fclose(fp);
                }
            }
            static const char *const RELIEFS[] = {"dome", "ridge", "hills", "plateau", "low"};
            {
                /* what covers the land, and the high ground */
                static const char *const BN[] = {"sea", "sand", "grass", "meadow", "heath", "forest", "marsh", "rock", "cliff", "path", "yard", "mud", "shingle"};
                int cnt[BIO_COUNT] = {0}, hi[BIO_COUNT] = {0}, nl = 0, nh = 0;
                for (int k = 0; k < T.n * T.n; ++k) {
                    if (T.h[k] <= 0.15f) continue;
                    ++nl; ++cnt[T.bio[k]];
                    if (T.h[k] > T.hmax * 0.72f) { ++nh; ++hi[T.bio[k]]; }
                }
                printf("  land:");
                for (int b = 1; b < BIO_COUNT; ++b) if (cnt[b] * 100 >= nl) printf(" %s %d%%", BN[b], cnt[b] * 100 / rv_max(nl, 1));
                printf("; high ground (%d%% of land):", nh * 100 / rv_max(nl, 1));
                for (int b = 1; b < BIO_COUNT; ++b) if (hi[b] * 100 >= rv_max(nh, 1) * 3) printf(" %s %d%%", BN[b], hi[b] * 100 / rv_max(nh, 1));
                printf("\n");
            }
            /* what lies within 70 m of the landing */
            int by_landing = 0;
            for (int k = 0; k < W.nplace; ++k)
                if (W.place[k].placed && W.place[k].area <= 0 && k != g_story.spawn_place && dist2d(W.place[k].pos, g_story.spawn_pos) < 70.0f) ++by_landing;
            {
                int trees = 0, close = 0;
                for (int k = 0; k < W.props.n; ++k) {
                    const PropInst &pi = W.props[k];
                    if (pi.area != AREA_ISLAND || !(prop_info(pi.kind).flags & PF_TREE)) continue;
                    ++trees;
                    if (W.near_building(pi.pos.x, pi.pos.z, 1.5f)) {
                        ++close;
                        if (verbose) {
                            int nb = -1; float bd = 1e9f;
                            for (int b = 0; b < W.nbld; ++b) if (dist2d(W.bld[b].pos, pi.pos) < bd) { bd = dist2d(W.bld[b].pos, pi.pos); nb = b; }
                            printf("    tree %s by building %d (kind %d) %.1f m from its middle\n", prop_info(pi.kind).name, nb, nb >= 0 ? W.bld[nb].kind : -1, bd);
                        }
                    }
                }
                printf("  trees: %d, %d with a trunk within 1.5 m of a wall\n", trees, close);
            }
            {
                /* where things lie: on furniture indoors, on furniture or the
                 * ground outdoors, on a floor indoors (should be none), and
                 * papers put away in drawers */
                int furn_in = 0, furn_out = 0, ground = 0, floor_in = 0, pap_in = 0, pap_out = 0, pap_drawer = 0, nsurf = W.surfs.n;
                for (int k = 0; k < W.nhs; ++k) {
                    const Hotspot &e = W.hs[k];
                    int t = -1;
                    for (int j = 0; j < 4 && t < 0; ++j) t = e.contents[j];
                    if (t < 0 || e.area != AREA_ISLAND) continue;
                    int d = g_story.thing[t].def;
                    bool paper = item_def(d).kind == IK_NOTE || item_tag(d, "paper") || item_tag(d, "book");
                    if (e.kind == HS_CONTAINER) { if (paper) ++pap_drawer; continue; }
                    if (e.kind != HS_ITEM) continue;
                    V3 at = e.pos - v3(0, 0.25f, 0);
                    int sec = -1, b = W.inside(at + v3(0, 0.05f, 0), AREA_ISLAND, &sec);
                    bool roof = b >= 0 && sec >= 0 && !W.bld[b].sec[sec].roofless;
                    bool raised = at.y > W.ground(at + v3(0, 0.02f, 0), AREA_ISLAND) + 0.2f ||
                                  at.y > W.T.height(at.x, at.z) + 0.3f;
                    if (roof) { if (raised) ++furn_in; else ++floor_in; }
                    else if (raised) ++furn_out;
                    else ++ground;
                    if (paper) { if (roof) ++pap_in; else ++pap_out; }
                    if (!paper && !roof && !raised && getenv("RV_WHERE")) {
                        int st = g_story.thing[t].step;
                        printf("    on the ground: %s at %s, step tmpl %d\n", item_def(d).id, e.place >= 0 ? W.place[e.place].name : "?",
                               st >= 0 ? g_story.step[st].tmpl : -1);
                    }
                    if (paper && !roof && getenv("RV_WHERE")) {
                        int st = g_story.thing[t].step;
                        printf("    paper outdoors: %s at %s, step tmpl %d, raised %d\n", item_def(d).id, e.place >= 0 ? W.place[e.place].name : "?",
                               st >= 0 ? g_story.step[st].tmpl : -1, raised);
                    }
                }
                /* the ground poking up through a building's floor */
                {
                    int bad = 0, tot = 0;
                    float worst = 0;
                    for (int f = 0; f < W.nfloor; ++f) {
                        const Floor &fl = W.floor[f];
                        if (fl.area != AREA_ISLAND || fl.building < 0 || fl.section < 0) continue;
                        for (float u = -0.9f; u <= 0.91f; u += 0.3f)
                            for (float v = -0.9f; v <= 0.91f; v += 0.3f) {
                                float lx = u * fl.hx, lz = v * fl.hz;
                                float x = fl.x + lx * fl.c + lz * fl.s, z = fl.z - lx * fl.s + lz * fl.c;
                                float over = W.T.height(x, z) - fl.y;
                                ++tot;
                                if (over > -0.02f) { ++bad; if (over > worst) worst = over; }
                            }
                    }
                    printf("  floors: %d of %d points have the ground at or above the floor (worst %.2f m)\n", bad, tot, worst);
                }
                printf("  things: %d on furniture indoors, %d on furniture outdoors, %d on the ground outdoors, %d on a floor indoors; "
                       "papers: %d indoors, %d in drawers, %d outdoors; %d surfaces\n",
                       furn_in, furn_out, ground, floor_in, pap_in, pap_drawer, pap_out, nsurf);
            }
            printf("  island: %s, %s, radius %.0f, height %.0f, land %.0f ha, %d of %d places, %d within 70 m of the landing, %d hotspots (%d things in the open), %d colliders, %d buildings, wet %.2f\n",
                   FORMS[T.form], RELIEFS[T.relief], T.radius, T.hmax, land * T.cell * T.cell / 10000.0f, placed, W.nplace, by_landing, W.nhs, things_out, W.ncol, W.nbld, T.wet);
            {
                /* how the land is shared among the kinds of ground, and how
                 * high the stony ground lies */
                static const char *const BIONAMES[] = {"sea", "sand", "grass", "meadow", "heath", "forest", "marsh", "stony", "cliff", "path", "yard", "mud", "shingle"};
                int cnt[BIO_COUNT] = {0}, tot = 0, hi_stony = 0;
                for (int k = 0; k < T.n * T.n; ++k) {
                    if (T.bio[k] == BIO_SEA) continue;
                    ++cnt[T.bio[k]];
                    ++tot;
                    if (T.bio[k] == BIO_ROCK && T.h[k] > T.hmax * 0.72f) ++hi_stony;
                }
                printf("  ground:");
                for (int b = 1; b < BIO_COUNT; ++b) if (cnt[b]) printf(" %s %.0f%%", BIONAMES[b], 100.0f * cnt[b] / rv_max(1, tot));
                printf(" (stony on the tops: %d of %d)\n", hi_stony, cnt[BIO_ROCK]);
            }
        }
        if (!solved) ++failures;
        if (g_story.carry > worst_carry) worst_carry = g_story.carry;
        if (g_story.carry > 8) printf("  carry: the story asks %d things carried at once\n", g_story.carry);
        if (verbose) story_dump();
        if (life && solved) {
            if (!game_new(ng)) { printf("  life: game_new failed\n"); ++failures; continue; }
            /* where people begin: away at their hour's business, about their
             * own place, or by its door */
            for (int i = 0; i < g_story.nnpc; ++i) {
                const Npc &np = g_story.npc[i];
                const NpcRt &rt = g_game.npc[i];
                if (i == g_story.open_npc || np.place < 0 || rt.area != AREA_ISLAND) continue;
                const Place &pl = g_world_data.place[np.place];
                float dd = dist2d(rt.pos, pl.entry), dp = dist2d(rt.pos, pl.pos);
                if (dp > pl.r + 15.0f) ++start_away;
                else if (dd < 4.0f) ++start_door;
                else ++start_about;
            }
            char ow[300];
            g_game.popup = POP_NONE;
            if (!do_opening(ow, sizeof ow) && verbose) printf("  life: opening: %s\n", ow);
            /* each check on the island as the one before left it; one that
             * ends the game (the player killed, say) is at fault, and those
             * after it cannot be run */
            static const char *const LIFE_CHECKS[] = {"life", "equip", "mirrors", "pets", "far look", "keys", "karma", "love"};
            for (int c = 0; c < RV_COUNT(LIFE_CHECKS); ++c) {
                if (g_game.over || g_game.pending_ending) {
                    printf("  life: seed %u the game ended (%s) in the %s check; the checks after it were not run\n", seed,
                           g_game.pending_ending ? g_game.pending_ending : g_game.ending, c ? LIFE_CHECKS[c - 1] : "opening");
                    ++failures;
                    break;
                }
                char ew[200];
                switch (c) {
                case 0: life_check(seed); break;
                case 1: if (!equip_check(ew, sizeof ew)) { printf("  equip: %s\n", ew); ++failures; } break;
                case 2: mirror_check(seed); break;
                case 3: pet_check(seed); break;
                case 4: far_look_check(seed); break;
                case 5: key_check(seed); break;
                case 6: karma_check(seed); break;
                default: love_check(seed); break;
                }
            }
            game_free();
            visit_check(seed, ng);
        }
        if (amb_out && solved && k == 0) {
            if (game_new(ng)) {
                g_game.popup = POP_NONE;
                ambience_take(amb_out);
                game_free();
            }
        }
        if (doors && solved) {
            if (!game_new(ng)) { printf("  doors: game_new failed\n"); ++failures; continue; }
            g_game.popup = POP_NONE;
            door_walk(seed);
            game_free();
        }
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
            if (verbose) {
                printf("  traits at the end:");
                for (int m = 0; m < M_COUNT; ++m) printf(" %s %.1f", trait_label(m), g_game.metric[m]);
                printf("\n  standing:");
                for (int f = 0; f < FA_COUNT; ++f) printf(" %s %.1f", fac_label(f), g_game.stand[f]);
                printf("; %d changes told\n", g_karma_said);
            }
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
    printf("seasons: spring %d, summer %d, autumn %d, winter %d (the seed favours autumn, 2:1:1:1)\n", by_season[SEASON_SPRING],
           by_season[SEASON_SUMMER], by_season[SEASON_AUTUMN], by_season[SEASON_WINTER]);
    printf("most quest things carried at once: %d by the generator's reckoning", worst_carry);
    if (play) printf(", %d by one who takes everything (%d island(s) over 8)", worst_hoard, hoarders);
    printf("\n");
    if (play) {
        static const char *const GN[G_COUNT] = {"escape", "lover", "rest", "bargain", "resurrect", "keeper"};
        printf("openings: %d people, %d papers, %d things; first quests:", open_npcs, open_notes, open_things);
        for (int g = 0; g < G_COUNT; ++g) printf(" %s %d", GN[g], open_by_goal[g]);
        printf("\n");
    }
    if (life) {
        printf("life: animals made:");
        for (int k = 0; k < AN_COUNT; ++k) printf(" %s %d", animal_name(k), life_animals[k]);
        printf("\n      messenger crows %d, black cats %d on %d island(s)\n", life_messengers, life_familiars, life_islands);
        printf("      people at their business %d%% of the time, %d%% stopped short; %d sample(s) of someone in a wall, %d of an animal astray\n",
               life_ppl ? life_at * 100 / life_ppl : 0, life_ppl ? life_far * 100 / life_ppl : 0, life_people_bad, life_animals_bad);
        printf("      word spread on %d island(s); friends nudged on %d of %d; enemies lied on %d of %d\n", life_spread, life_nudged,
               life_tries_nudge, life_lied, life_tries_lie);
        printf("      said aloud %d, gossip %d, brought %d, led %d\n", life_said, life_gossip, life_brought, life_led);
        printf("      people standing inside one another: %d of %d pairs sampled\n", life_overlaps, life_pairs);
        printf("      people begin: %d away at their hour's business, %d about their own place, %d by its door\n", start_away, start_about, start_door);
        printf("      the black cat set off to lead on %d of %d island(s), and got the player there on %d\n",
               life_lead_began, life_tries_lead, life_lead_arrived);
        printf("      ghosts: glow %d, faint %d, light %d, unseen %d, seeming %d, fitful %d; an unseen one spoke first on %d of %d island(s)\n",
               life_gforms[GF_GLOW], life_gforms[GF_FAINT], life_gforms[GF_LIGHT], life_gforms[GF_UNSEEN], life_gforms[GF_SEEMING],
               life_gforms[GF_FITFUL], life_ghost_spoke, life_ghost_tries);
        printf("      worn and wielded: a weapon on %d of %d island(s), a charm on %d, a lamp on %d; all kept through a save\n",
               equip_weapon, equip_islands, equip_charm, equip_lamp);
        printf("      the pointer on an unseen ghost's faint light found it on %d of %d (someone or something stood in front on %d)\n",
               life_ghost_pointed, life_ghost_tries, life_ghost_screened);
        printf("      mirrors: %d glass(es), %d draped or turned and %d uncovered; the dare said on %d island(s), answered on %d; "
               "%d hand-glass(es) looked into; %d glass(es) silent\n", mir_glasses, mir_veiled, mir_uncovered, mir_dared, mir_dare_ok,
               mir_seen, mir_mute);
        printf("      backwards writing on %d island(s), read in a glass on %d\n", mir_notes, mir_notes_read);
        printf("      cats and dogs: %d, %d wary; %d let themselves be petted, %d shied off; %d wary one(s) fed and then petted "
               "%d; no food on the island for %d\n", pet_beasts, pet_wary, pet_petted, pet_fled, pet_fed, pet_after, pet_nofood);
        printf("      examined from across the room: %d of %d opened where the player stood (%d walked first)\n", far_ok,
               far_tries, far_walked);
        printf("      keys: %d locked door(s) or box(es) unlocked, locked and unlocked again with their key, %d of %d\n", key_ok,
               key_ok, key_tries);
        printf("      nature: %d island(s); talked round with charm %d of %d (%d lost); forced bare-handed %d of %d\n", kc_islands,
               kc_talk_won, kc_talk_offered, kc_talk_lost, kc_force_won, kc_force_tries);
        printf("      love: %d island(s), %d of %d grown people drawn to their own sex; courted %d: fond %d, courting %d, sweethearts %d, "
               "betrothed %d, came away %d, left together %d; secret loves %d (shown so %d); declined %d (shocked %d); %d roll(s) lost, "
               "%d would not talk\n", lv_islands, lv_drawn, lv_adults, lv_tries, lv_fond, lv_courted, lv_sweet, lv_betrothed, lv_came,
               lv_ended, lv_secret, lv_secret_said, lv_declined, lv_shocked, lv_lost, lv_shy);
        printf("      love: %d courtship(s) begun out of sight (a heart shown from afar is a failure, listed above); "
               "%d cooled as the player came to them (word of a trespass in their home, say), and were warmed again\n", lv_far, lv_cooled);
        printf("      visitors: %d of %d island(s) (constable %d, inspector %d, inquiry agent %d, coroner %d, revenue %d); landed %d, "
               "met %d (%d sought out by the test), helped %d, passage %d; murderers: arrested %d, talked clear %d, caught running %d, "
               "got away %d; thieves cautioned %d\n", vs_with, vs_islands, vs_kind[0], vs_kind[1], vs_kind[2], vs_kind[3], vs_kind[4], vs_arrived, vs_met,
               vs_unseen, vs_helped, vs_passage, vs_arrested, vs_cleared, vs_caught, vs_ran_lost, vs_thief);
        failures += mir_fails + mir_mute + pet_fails + far_fails + key_fails + kc_fails + lv_fails + vs_fails;
        failures += life_ghost_missed;
        if (life_ghost_spoke < life_ghost_tries) { printf("  ghosts: an unseen ghost kept silent\n"); ++failures; }
        failures += life_fails;
    }
    if (doors) printf("doors: %d of %d walks through a door stopped; %d of %d clicks inside did not arrive; %d of %d stairs failed; %d bad wakings\n",
                      door_fails, door_tries, click_fails, click_tries, stair_fails, stair_tries, spawn_fails);
    if (doors) failures += door_fails + click_fails + stair_fails + spawn_fails;
    if (doors && door_talk) printf("       (%d dialogue(s) opened on the player mid-walk, and were waved off)\n", door_talk);
    if (play) printf("talk: repeat questions checked on %d island(s), refused help on %d; asking about the island named someone new on %d\n",
                     topic_checked, persuade_checked, heard_named);
    failures += persuade_failed;
    if (regrade_tries) printf("made again at another quality mid-game: %d of %d island(s) came back wrong\n", regrade_fails, regrade_tries);
    if (g_portrait_codes) printf("portraits that kept a code: %d\n", g_portrait_codes);
    printf("%d failure(s); world arena peak %u KB, perm %u KB\n", failures, g_world.peak / 1024, g_perm.used / 1024);
    return failures ? 1 : 0;
}
