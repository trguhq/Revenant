/* Revenant Risen: what is kept: the settings, the player's own character,
 * and saved games; and the quest tracker with its hints.
 *
 * A saved game is the seed and what has changed since: the world itself is
 * made again from the seed. Numbers are written little-endian, byte by byte,
 * so that a game saved in a browser loads on a big-endian SPARC.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_game.h"
#include "rv_ui.h"
#include "rv_audio.h"
#include "rv_life.h"
#include "rv_karma.h"

Settings g_set;
Character g_char;
bool g_char_exists;

namespace {

const u32 SET_MAGIC = 0x52565331u;   /* RVS1 */
const u32 CHAR_MAGIC = 0x52564332u;  /* RVC2: the points spent on traits after the look */
const u32 CHAR_MAGIC1 = 0x52564331u; /* RVC1: before there were points to spend */
const u32 SAVE_MAGIC = 0x52564731u;  /* RVG1 */
const u32 SAVE_VERSION = 13;   /* 5: people's days, deeds and lies, the animals; 6: what is worn and wielded; 7: who the player has heard of;
                               * 8: traits on the 0..50 scale, the points spent, standings, trait checks tried;
                               * 9: love, and the scandal deed; 10: the visitor from the mainland;
                               * 11: the season (chosen or the seed's), which also weighs the story's theme;
                               * 12: the things on the bar, and where;
                               * 13: Europe or North America, and buildings in the manner of the coast */

enum { LIFE_CAP = 12 * 1024 };

struct Out {
    u8 *p;
    int n, cap;
    bool bad;
    void u8_(u32 v) { if (n < cap) p[n++] = (u8)v; else bad = true; }
    void u16_(u32 v) { u8_(v); u8_(v >> 8); }
    void u32_(u32 v) { u16_(v); u16_(v >> 16); }
    void i16(int v) { u16_((u32)(v & 0xffff)); }
    void i32(int v) { u32_((u32)v); }
    void f32(float f) { u32 v; rv_memcpy(&v, &f, 4); u32_(v); }
    void v3_(V3 v) { f32(v.x); f32(v.y); f32(v.z); }
    void str(const char *s, int max)
    {
        int l = s ? rv_strlen(s) : 0;
        if (l > max) l = max;
        u8_((u32)l);
        for (int i = 0; i < l; ++i) u8_((u8)s[i]);
    }
};

struct In {
    const u8 *p;
    int n, len;
    bool bad;
    u32 u8_() { if (n < len) return p[n++]; bad = true; return 0; }
    u32 u16_() { u32 a = u8_(); return a | (u8_() << 8); }
    u32 u32_() { u32 a = u16_(); return a | (u16_() << 16); }
    int i16() { return (int)(short)(u16)u16_(); }
    int i32() { return (int)u32_(); }
    float f32() { u32 v = u32_(); float f; rv_memcpy(&f, &v, 4); return f; }
    V3 v3_() { V3 v; v.x = f32(); v.y = f32(); v.z = f32(); return v; }
    void str(char *out, int cap)
    {
        int l = (int)u8_();
        int k = 0;
        for (int i = 0; i < l; ++i) {
            char c = (char)u8_();
            if (k < cap - 1) out[k++] = c;
        }
        out[k] = 0;
    }
};

void put_look(Out &o, const Look &l)
{
    o.u8_(l.sex); o.u8_(l.build); o.u8_(l.age); o.u8_(l.dress); o.u8_(l.hat); o.u8_(l.hair); o.u8_(l.beard);
    o.u8_(l.spectacles);
    o.f32(l.height);
    o.u32_(l.skin); o.u32_(l.hair_col); o.u32_(l.eye_col); o.u32_(l.main_col); o.u32_(l.trim_col); o.u32_(l.lower_col);
}

void get_look(In &i, Look *l)
{
    l->sex = (u8)i.u8_(); l->build = (u8)i.u8_(); l->age = (u8)i.u8_(); l->dress = (u8)i.u8_(); l->hat = (u8)i.u8_();
    l->hair = (u8)i.u8_(); l->beard = (u8)i.u8_(); l->spectacles = (u8)i.u8_();
    l->height = i.f32();
    l->skin = i.u32_(); l->hair_col = i.u32_(); l->eye_col = i.u32_(); l->main_col = i.u32_(); l->trim_col = i.u32_();
    l->lower_col = i.u32_();
}

void put_char(Out &o, const Character &c)
{
    o.str(c.first, 23);
    o.str(c.last, 31);
    o.u8_(c.sex); o.u8_(c.age); o.u8_(c.calling);
    put_look(o, c.look);
    for (int k = 0; k < N_SHOWN; ++k) o.u8_(c.spend[k]);
}

void get_char(In &i, Character *c, bool spend = true)
{
    i.str(c->first, sizeof c->first);
    i.str(c->last, sizeof c->last);
    c->sex = (u8)i.u8_(); c->age = (u8)i.u8_(); c->calling = (u8)i.u8_();
    get_look(i, &c->look);
    int left = 5;
    for (int k = 0; k < N_SHOWN; ++k) {
        int p = spend ? (int)i.u8_() : 0;
        p = rv_clamp(p, 0, left);
        c->spend[k] = (u8)p;
        left -= p;
    }
    c->magic = CHAR_MAGIC;
}

}  // namespace

/* -------------------------------------------------------------- settings */

void settings_defaults()
{
    rv_memset(&g_set, 0, sizeof g_set);
    g_set.magic = SET_MAGIC;
    g_set.detail = 3;
    g_set.view = 220;
    g_set.flora = 0.7f;
    g_set.render_scale = 1.0f;
    g_set.fog = 1;
    g_set.reflections = true;
    g_set.mouse_sens = 1.0f;
    g_set.click_move = true;
    g_set.edge_hold = true;
    g_set.autohide = true;
    g_set.tracker = true;
    g_set.difficulty = 1;
    g_set.size = 1;
    g_set.master = 0.8f;
    g_set.sfx = 0.8f;
    g_set.music = 0.5f;
    g_set.music_on = true;
    g_set.ui_vol = 0.6f;
    g_set.glints = true;
}

void settings_save()
{
    u8 buf[128];
    Out o = {buf, 0, (int)sizeof buf, false};
    o.u32_(SET_MAGIC);
    o.u8_((u32)g_set.detail); o.f32(g_set.view); o.f32(g_set.flora); o.f32(g_set.render_scale); o.u8_((u32)g_set.fog);
    o.u8_(g_set.show_fps);
    o.f32(g_set.mouse_sens); o.u8_(g_set.invert_y); o.u8_(g_set.click_move); o.u8_(g_set.edge_hold);
    o.u8_(g_set.autohide); o.u8_(g_set.tracker); o.u8_(g_set.subtitles_slow); o.u8_((u32)g_set.difficulty); o.u8_((u32)g_set.size);
    o.f32(g_set.master); o.f32(g_set.sfx); o.f32(g_set.music); o.u8_(g_set.music_on);
    o.u8_(g_set.reflections);
    o.f32(g_set.ui_vol); o.u8_(g_set.glints);
    o.u8_(1);                    /* the detail scale: 1 runs 0..4 */
    plat_store_write("settings", buf, (u32)o.n);
}

void settings_load()
{
    settings_defaults();
    u8 buf[128];
    int n = plat_store_read("settings", buf, sizeof buf);
    if (n < 8) return;
    In i = {buf, 0, n, false};
    if (i.u32_() != SET_MAGIC) return;
    Settings s = g_set;
    s.detail = (int)i.u8_(); s.view = i.f32(); s.flora = i.f32(); s.render_scale = i.f32(); s.fog = (int)i.u8_();
    s.show_fps = i.u8_() != 0;
    s.mouse_sens = i.f32(); s.invert_y = i.u8_() != 0; s.click_move = i.u8_() != 0; s.edge_hold = i.u8_() != 0;
    s.autohide = i.u8_() != 0; s.tracker = i.u8_() != 0; s.subtitles_slow = i.u8_() != 0; s.difficulty = (int)i.u8_();
    s.size = (int)i.u8_();
    s.master = i.f32(); s.sfx = i.f32(); s.music = i.f32(); s.music_on = i.u8_() != 0;
    if (i.bad) return;
    if (i.n < i.len) s.reflections = i.u8_() != 0;   /* added later: may be missing */
    if (i.n + 5 <= i.len) { s.ui_vol = i.f32(); s.glints = i.u8_() != 0; }
    /* settings kept from before buildings had their ornament: the detail
     * left where it stood by default moves to the new default */
    bool new_scale = i.n < i.len && i.u8_() >= 1;
    if (!new_scale && s.detail == 1) s.detail = 3;
    s.ui_vol = rv_clamp(s.ui_vol, 0.0f, 1.0f);
    s.detail = rv_clamp((int)s.detail, 0, (int)DETAIL_MAX);
    s.view = rv_clamp(s.view, 80.0f, 600.0f);
    s.flora = rv_clamp(s.flora, 0.2f, 1.5f);
    s.render_scale = rv_clamp(s.render_scale, 0.25f, 1.0f);
    s.fog = rv_clamp(s.fog, 0, 2);
    s.difficulty = rv_clamp(s.difficulty, 0, 2);
    s.size = rv_clamp(s.size, 0, 2);
    g_set = s;
}

Quality settings_quality()
{
    Quality q;
    q.detail = g_set.detail;
    q.flora = g_set.flora;
    q.view = g_set.view;
    q.terrain_step = g_set.detail == 0 ? 2 : 1;
    return q;
}

/* ------------------------------------------------------------ character */

const char *calling_name(int c)
{
    static const char *const N[CALL_COUNT] = {"gentleman of leisure", "scholar", "physician", "clergyman", "painter",
                                              "sailor", "spiritualist", "widow"};
    if (c == CALL_WIDOW && g_char.sex == 0) return "widower";
    if (c == CALL_GENTLEMAN && g_char.sex == 1) return "lady of means";
    if (c == CALL_CLERIC && g_char.sex == 1) return "missionary";
    return c >= 0 && c < CALL_COUNT ? N[c] : "traveller";
}

const char *calling_desc(int c)
{
    static const char *const D[CALL_COUNT] = {
        "Born to money and manners. People of standing warm to you; you are strong enough, and charming.",
        "A reader of old books and dead languages. Clever, curious, and a little frail.",
        "A doctor of medicine. Kind, clear-headed, and not easily frightened by the dead.",
        "A servant of the Church. Pious and honest, and the haunted listen to prayer.",
        "A painter of moody landscapes. Curious, quick-witted and charming; not strong.",
        "A seaman, hard-handed and brave. You know boats, and how to use your fists.",
        "A medium of the seance table. Very curious, a little sly, and the dead are nearer to you.",
        "In mourning, and come to the island for reasons of your own. Kind, devout and patient.",
    };
    return c >= 0 && c < CALL_COUNT ? D[c] : "";
}

void char_defaults(Character *c, u32 seed)
{
    rv_memset(c, 0, sizeof *c);
    c->magic = CHAR_MAGIC;
    Rng r;
    r.seed(seed, "player");
    c->sex = (u8)r.below(2);
    c->age = (u8)r.range(24, 46);
    c->calling = (u8)r.below(CALL_COUNT);
    if (c->calling == CALL_WIDOW && c->age < 28) c->age = 30;
    static const char *const CULT[] = {"english", "english", "english", "scottish", "irish", "welsh"};
    const char *cult = CULT[r.below(RV_COUNT(CULT))];
    char key[48];
    rv_fmt(key, sizeof key, "first.%s.%s", c->sex ? "female" : "male", cult);
    const char *f = db_pick(key, r);
    rv_fmt(key, sizeof key, "last.%s", cult);
    const char *l = db_pick(key, r);
    rv_strcpy(c->first, f ? f : (c->sex ? "Eleanor" : "Arthur"), sizeof c->first);
    rv_strcpy(c->last, l ? l : "Pendleton", sizeof c->last);
    look_random(&c->look, r, c->sex, c->age, -1, -1);
    /* the five points, mostly where the calling leans */
    for (int p = 0; p < 5; ++p) {
        int tot = 0;
        for (int k = 0; k < N_SHOWN; ++k) tot += calling_trait(c->calling, SHOWN_TRAIT[k]) + 1;
        int pick = r.below(tot), k = 0;
        for (; k < N_SHOWN - 1; ++k) {
            pick -= calling_trait(c->calling, SHOWN_TRAIT[k]) + 1;
            if (pick < 0) break;
        }
        ++c->spend[k];
    }
}

bool char_load()
{
    u8 buf[256];
    int n = plat_store_read("character", buf, sizeof buf);
    g_char_exists = false;
    if (n < 8) return false;
    In i = {buf, 0, n, false};
    u32 mg = i.u32_();
    if (mg != CHAR_MAGIC && mg != CHAR_MAGIC1) return false;
    Character c;
    rv_memset(&c, 0, sizeof c);
    get_char(i, &c, mg == CHAR_MAGIC);
    if (i.bad || !c.first[0]) return false;
    g_char = c;
    g_char_exists = true;
    return true;
}

void char_save()
{
    u8 buf[256];
    Out o = {buf, 0, (int)sizeof buf, false};
    o.u32_(CHAR_MAGIC);
    put_char(o, g_char);
    g_char.magic = CHAR_MAGIC;
    if (!o.bad && plat_store_write("character", buf, (u32)o.n)) g_char_exists = true;
}

/* -------------------------------------------------------------- tracker */

const char *goal_title(const Goal &g, char *buf, int cap)
{
    const char *t = "{Island}";
    switch (g.kind) {
    case G_ESCAPE: t = "{Escape from|Get off|Leave} {island}"; break;
    case G_LOVER: {
        const Npc *lv = role_npc(R_LOVER);
        t = lv && lv->state == NS_GHOST ? "{Find|Call back} {lover.first}" : "{Win|Save} {lover.first}";
        break;
    }
    case G_REST: t = "{Lay the dead to rest|Give the dead their peace}"; break;
    case G_BARGAIN: t = role_npc(R_WITCH) ? "{Strike a bargain with|Deal with} {witch.name}" : "{Strike a bargain with|Deal with} {villain.name}"; break;
    case G_RESURRECT: t = "{Raise the dead|Bring {lover.first} back}"; break;
    case G_KEEPER: t = "{Earn the keeping of|Belong to} {island}"; break;
    default: break;
    }
    TextCtx c;
    ctx_clear(&c, rv_hash2(g_story.ng.seed, g.kind));
    text_expand(buf, cap, t, &c);
    text_cap(buf);
    return buf;
}

int game_tracker(char lines[][200], int *indent, int *steps, int cap)
{
    Story &S = g_story;
    int n = 0;
    /* until the opening is dealt with, it is the one thing to do */
    if (!g_game.opened && S.opening && S.open_goal >= 0 && !S.goal[S.open_goal].known && n + 1 < cap) {
        TextCtx c;
        ctx_clear(&c, rv_hash2(S.ng.seed, 0x0be7u));
        if (S.open_thing >= 0) c.item = thing_name(S.open_thing);
        text_expand(lines[n], 200, "{Ashore|Come ashore|Cast up} on {island}", &c);
        text_cap(lines[n]);
        indent[n] = 0; steps[n] = -1; ++n;
        text_expand(lines[n], 200, S.opening->get_def("task", "Look about you."), &c);
        text_cap(lines[n]);
        indent[n] = 1; steps[n] = -1; ++n;
    }
    for (int g = 0; g < S.ngoal && n < cap; ++g) {
        const Goal &gl = S.goal[g];
        if (!gl.known) continue;
        goal_title(gl, lines[n], 200);
        indent[n] = 0;
        steps[n] = -1;
        if (gl.done) {
            /* what remains is to choose the ending */
            ++n;
            if (n < cap) {
                const char *t = gl.kind == G_LOVER ? "Speak with {lover.first}." :
                                gl.kind == G_BARGAIN ? "Go back and close the bargain." :
                                gl.kind == G_KEEPER ? "Go to the boat, and choose to stay." :
                                gl.kind == G_RESURRECT ? "Take {lover.first} with you, off the island." :
                                gl.kind == G_REST ? "Leave the island in peace." : "Done.";
                TextCtx c;
                ctx_clear(&c, 1);
                text_expand(lines[n], 200, t, &c);
                indent[n] = 1;
                steps[n] = -1;
                ++n;
            }
            continue;
        }
        ++n;
        /* the next thing to do along each of its needs, once each */
        int shown[16], ns = 0;
        int roots[9];
        int nr = 0;
        for (int i = 0; i < gl.nroot; ++i) roots[nr++] = gl.root[i];
        if (gl.final_step >= 0) {
            bool in = false;
            for (int i = 0; i < nr; ++i) in = in || roots[i] == gl.final_step;
            if (!in) roots[nr++] = gl.final_step;
        }
        for (int i = 0; i < nr && n < cap && ns < 5; ++i) {
            int f = step_frontier(roots[i]);
            if (f < 0) continue;
            bool dup = false;
            for (int k = 0; k < ns; ++k) dup = dup || shown[k] == f;
            if (dup) continue;
            /* the final step is shown only when it is all that is left */
            if (f == gl.final_step && ns > 0) continue;
            shown[ns++] = f;
            step_task(f, lines[n], 200);
            indent[n] = 1;
            steps[n] = f;
            ++n;
        }
    }
    return n;
}

void game_hint(int s)
{
    Story &S = g_story;
    if (s < 0 || s >= S.nstep) return;
    Step &st = S.step[s];
    char b[400];
    int level = st.hints < 3 ? st.hints : 2;
    step_hint(s, level, b, sizeof b);
    if (st.hints < 3) {
        int cost = hint_cost(st.hints);
        g_game.score -= cost;
        if (g_game.score < 0) g_game.score = 0;
        st.hints++;
    }
    st.flags |= SF_KNOWN;
    game_message(b, UI_GOLD);
    snd_play("hint", 0.7f, 0, 1);
}

/* ---------------------------------------------------------------- saving */

namespace {

void put_game(Out &o)
{
    Game &G = g_game;
    Story &S = g_story;
    World &W = g_world_data;
    o.u32_(SAVE_MAGIC);
    o.u32_(SAVE_VERSION);
    /* what makes the world */
    o.u32_(S.ng.seed); o.u8_((u32)S.ng.difficulty); o.u8_((u32)S.ng.size); o.i16(S.ng.theme); o.i16(S.ng.region);
    o.u8_((u32)S.ng.hours);
    o.u8_((u32)(S.ng.season + 1));
    o.u8_((u32)(S.ng.continent + 1));
    o.u8_((u32)G.quality.detail); o.f32(G.quality.flora); o.f32(G.quality.view); o.u8_((u32)G.quality.terrain_step);
    put_char(o, G.who);
    /* for the slot list */
    o.str(S.island, 60);
    o.f32(G.played);
    o.i32(G.score);
    o.i32(W.nhs);
    o.i32(G.base_nhs);
    o.i32(S.nthing);
    o.i32(S.nstep);
    o.i32(S.nnpc);
    /* the player */
    o.v3_(G.pos); o.f32(G.yaw); o.u8_((u32)G.area); o.f32(G.hp);
    o.f32(G.cam_yaw); o.f32(G.cam_pitch); o.f32(G.cam_dist);
    o.u8_(G.sneak);
    for (int m = 0; m < M_COUNT; ++m) o.f32(G.metric[m]);
    for (int f = 0; f < FA_COUNT; ++f) o.f32(G.stand[f]);
    o.u8_((u32)G.nltried);
    for (int k = 0; k < G.nltried; ++k) { o.i16(G.ltried_hs[k]); o.u8_(G.ltried_lv[k]); }
    o.u8_((u32)G.ninv);
    for (int i = 0; i < G.ninv; ++i) o.i16(G.inv[i]);
    o.u8_((u32)BAR_N);
    for (int k = 0; k < BAR_N; ++k) o.i16(G.bar[k]);
    o.i16(G.wield); o.i16(G.charm);
    o.u8_((u32)(G.charm_spent | (G.lamp_shut << 1) | (G.hat_off << 2) | (G.specs_off << 3)));
    o.u8_((u32)G.doom_stage);
    o.u8_((u32)(G.released | (G.rested << 1) | (G.bargained << 2) | (G.resurrected << 3) | (G.opened << 4)));
    o.u8_((u32)G.told);
    o.u32_(G.known);
    o.u8_((u32)g_sky.weather);
    for (int i = 0; i < MAX_NOTES; ++i) o.u8_(G.note_read[i]);
    for (int i = 0; i < MAX_PLACES; ++i) o.u8_(G.visited[i]);
    /* the story's changes */
    for (int t = 0; t < S.nthing; ++t) {
        const Thing &th = S.thing[t];
        o.i16(th.def); o.u8_(th.where); o.i16(th.at); o.i16(th.step); o.i16(th.note); o.u8_(th.quest);
    }
    for (int s = 0; s < S.nstep; ++s) {
        const Step &st = S.step[s];
        o.u8_(st.flags); o.u8_(st.hints); o.i16(st.need); o.i16(st.need2);
    }
    for (int g = 0; g < S.ngoal; ++g) o.u8_((u32)(S.goal[g].known | (S.goal[g].done << 1)));
    for (int n = 0; n < S.nnpc; ++n) {
        const Npc &np = S.npc[n];
        const NpcRt &r = G.npc[n];
        o.u8_(np.state); o.u32_(np.look.skin); o.i16(np.want); o.i16(np.gives); o.i16(np.step);
        o.v3_(r.pos); o.f32(r.yaw); o.u8_(r.area); o.f32(r.hp); o.u16_(r.flags); o.f32(r.regard);
        o.u16_(r.asked); o.u16_(r.asked_about); o.i16(r.help_step); o.u8_((u8)r.help_att);
        for (int k = 0; k < 8; ++k) o.u8_(r.tried[k]);
        o.u8_(r.love);
    }
    /* the visitor from the mainland, if one comes */
    o.u8_(G.visit.stage); o.u8_(G.visit.flags); o.u8_(G.visit.verdict); o.u8_(G.visit.victim);
    o.f32(G.visit.t); o.f32(G.visit.ask_t); o.f32(G.visit.chase_t);
    /* the world's changes */
    for (int h = 0; h < W.nhs; ++h) {
        const Hotspot &e = W.hs[h];
        if (h >= G.base_nhs) {
            o.u8_(e.kind); o.u8_(e.area); o.i16(e.place); o.v3_(e.pos); o.f32(e.r); o.f32(e.h); o.f32(e.yaw);
            o.i16(e.building);
        }
        o.u16_(e.flags); o.u8_(e.lock);
        for (int k = 0; k < 4; ++k) o.i16(e.contents[k]);
    }
    o.i32(W.ndoor);
    for (int d = 0; d < W.ndoor; ++d) o.u8_(W.door[d].target > 0.5f);
    o.i32(W.nlight);
    for (int l = 0; l < W.nlight; ++l) o.u8_(W.light[l].on);
    /* the island's life: what people know of the player, the animals */
    {
        static u8 lb[LIFE_CAP];
        int ln = life_save(lb, LIFE_CAP);
        if (ln < 0) ln = 0;
        o.i32(ln);
        for (int k = 0; k < ln; ++k) o.u8_(lb[k]);
    }
    o.u32_(0x454e4421u);   /* END! */
}

/* the header, without making the world */
bool peek(In &i, NewGame *ng, Quality *q, Character *who, char *island, int icap, float *played, int *score)
{
    if (i.u32_() != SAVE_MAGIC) return false;
    if (i.u32_() != SAVE_VERSION) return false;
    ng->seed = i.u32_(); ng->difficulty = (int)i.u8_(); ng->size = (int)i.u8_(); ng->theme = i.i16(); ng->region = i.i16();
    ng->hours = (int)i.u8_();
    ng->season = (int)i.u8_() - 1;
    if (ng->season >= SEASON_COUNT) ng->season = -1;
    ng->continent = (int)i.u8_() - 1;
    if (ng->continent > 1) ng->continent = -1;
    q->detail = (int)i.u8_(); q->flora = i.f32(); q->view = i.f32(); q->terrain_step = (int)i.u8_();
    get_char(i, who);
    i.str(island, icap);
    *played = i.f32();
    *score = i.i32();
    return !i.bad;
}

}  // namespace

int game_save_blob(u8 *out, int cap)
{
    if (!g_game.active || g_game.over) return 0;
    Out o = {out, 0, cap, false};
    put_game(o);
    return o.bad ? 0 : o.n;
}

namespace {
/* a saved game brought back: at the quality it was saved at, or at `force`
 * (the island is the same island at every quality; only how finely it is
 * made differs) */
bool load_blob(const u8 *data, int len, const Quality *force, bool quiet)
{
    NewGame ng;
    Quality q;
    Character who;
    char island[64];
    float played;
    int score;
    In i = {data, 0, len, false};
    if (!peek(i, &ng, &q, &who, island, sizeof island, &played, &score)) return false;
    if (force) q = *force;
    /* make the world again, as the one who began it */
    Character keep = g_char;
    g_char = who;
    bool ok = game_new_q(ng, q);
    g_char = keep;
    if (!ok) return false;
    Game &G = g_game;
    Story &S = g_story;
    World &W = g_world_data;
    G.played = played;
    G.score = score;
    int nhs = i.i32(), base = i.i32(), nthing = i.i32(), nstep = i.i32(), nnpc = i.i32();
    if (base != G.base_nhs || nstep != S.nstep || nnpc != S.nnpc || nthing < S.nthing || nthing > MAX_THINGS ||
        nhs < base || nhs > MAX_HOTSPOTS) {
        rv_log("load: the saved game does not match its world (%d/%d hotspots, %d/%d steps)", base, G.base_nhs, nstep, S.nstep);
        game_free();
        return false;
    }
    G.pos = i.v3_(); G.yaw = i.f32(); G.area = (int)i.u8_(); G.hp = i.f32();
    G.cam_yaw = i.f32(); G.cam_pitch = i.f32(); G.cam_dist = i.f32();
    G.sneak = i.u8_() != 0;
    for (int m = 0; m < M_COUNT; ++m) G.metric[m] = i.f32();
    for (int f = 0; f < FA_COUNT; ++f) G.stand[f] = i.f32();
    G.nltried = rv_min((int)i.u8_(), 32);
    for (int k = 0; k < G.nltried; ++k) { G.ltried_hs[k] = (short)i.i16(); G.ltried_lv[k] = (u8)i.u8_(); }
    G.ninv = (int)i.u8_();
    if (G.ninv > MAX_INV) G.ninv = MAX_INV;
    for (int k = 0; k < G.ninv; ++k) G.inv[k] = i.i16();
    {
        int nb = (int)i.u8_();
        for (int k = 0; k < BAR_N; ++k) G.bar[k] = -1;
        for (int k = 0; k < nb; ++k) {
            int t = i.i16();
            if (k < BAR_N) G.bar[k] = t;
        }
    }
    G.wield = i.i16(); G.charm = i.i16();
    {
        u32 f = i.u8_();
        G.charm_spent = (f & 1) != 0; G.lamp_shut = (f & 2) != 0; G.hat_off = (f & 4) != 0; G.specs_off = (f & 8) != 0;
    }
    G.doom_stage = (int)i.u8_();
    u32 fl = i.u8_();
    G.released = fl & 1; G.rested = (fl >> 1) & 1; G.bargained = (fl >> 2) & 1; G.resurrected = (fl >> 3) & 1;
    G.opened = (fl >> 4) & 1;
    G.told = (u8)i.u8_();
    G.known = i.u32_();
    g_sky.weather = (int)i.u8_();
    g_sky.doom_weather(G.doom_stage);       /* a blizzard or a storm come back with it */
    for (int k = 0; k < MAX_NOTES; ++k) G.note_read[k] = (u8)i.u8_();
    for (int k = 0; k < MAX_PLACES; ++k) G.visited[k] = (u8)i.u8_();
    S.nthing = nthing;
    for (int t = 0; t < nthing; ++t) {
        Thing &th = S.thing[t];
        th.def = (short)i.i16(); th.where = (u8)i.u8_(); th.at = (short)i.i16(); th.step = (short)i.i16();
        th.note = (short)i.i16(); th.quest = i.u8_() != 0;
    }
    for (int s = 0; s < nstep; ++s) {
        Step &st = S.step[s];
        st.flags = (u8)i.u8_(); st.hints = (u8)i.u8_(); st.need = (short)i.i16(); st.need2 = (short)i.i16();
    }
    for (int g = 0; g < S.ngoal; ++g) { u32 v = i.u8_(); S.goal[g].known = v & 1; S.goal[g].done = (v >> 1) & 1; }
    for (int n = 0; n < nnpc; ++n) {
        Npc &np = S.npc[n];
        NpcRt &r = G.npc[n];
        np.state = (u8)i.u8_(); np.look.skin = i.u32_(); np.want = (short)i.i16(); np.gives = (short)i.i16();
        np.step = (short)i.i16();
        r.pos = i.v3_(); r.yaw = i.f32(); r.area = (u8)i.u8_(); r.hp = i.f32(); r.flags = (u16)i.u16_(); r.regard = i.f32();
        r.asked = (u16)i.u16_(); r.asked_about = (u16)i.u16_(); r.help_step = (short)i.i16(); r.help_att = (s8)i.u8_();
        for (int k = 0; k < 8; ++k) r.tried[k] = (u8)i.u8_();
        r.love = (u8)i.u8_();
        if (r.flags & NF_DEAD) { r.pose.act = ACT_DEAD; }
    }
    G.visit.stage = (u8)i.u8_(); G.visit.flags = (u8)i.u8_(); G.visit.verdict = (u8)i.u8_(); G.visit.victim = (u8)i.u8_();
    G.visit.t = i.f32(); G.visit.ask_t = i.f32(); G.visit.chase_t = i.f32();
    for (int h = 0; h < nhs; ++h) {
        if (h >= base) {
            int kind = (int)i.u8_(), area = (int)i.u8_(), place = i.i16();
            V3 pos = i.v3_();
            float r = i.f32(), hh = i.f32(), yaw = i.f32();
            int bld = i.i16();
            int nh = W.add_hotspot(kind, pos, r, hh, "something", place, area);
            if (nh != h) { rv_log("load: hotspot %d came back as %d", h, nh); game_free(); return false; }
            W.hs[nh].yaw = yaw;
            W.hs[nh].building = (short)bld;
        }
        Hotspot &e = W.hs[h];
        e.flags = (u16)i.u16_(); e.lock = (u8)i.u8_();
        for (int k = 0; k < 4; ++k) e.contents[k] = (short)i.i16();
        if (h >= base && e.contents[0] >= 0) e.name = thing_name(e.contents[0]);
    }
    int nd = i.i32();
    for (int d = 0; d < nd && d < W.ndoor; ++d) { W.door[d].target = W.door[d].open = i.u8_() ? 1.0f : 0.0f; }
    int nl = i.i32();
    for (int l = 0; l < nl && l < W.nlight; ++l) W.light[l].on = i.u8_() != 0;
    static u8 lb[LIFE_CAP];
    int ln = i.i32();
    if (ln < 0 || ln > LIFE_CAP) { ln = 0; i.bad = true; }
    for (int k = 0; k < ln; ++k) lb[k] = (u8)i.u8_();
    if (i.u32_() != 0x454e4421u || i.bad) {
        rv_log("load: the saved game is damaged");
        game_free();
        return false;
    }
    if (ln > 0 && !life_load(lb, ln)) rv_log("load: the island's life did not come back; it starts afresh");
    G.popup = POP_NONE;
    G.clock = S.start_hour + G.played / 3600.0f;
    while (G.clock >= 24) G.clock -= 24;
    g_sky.hour = G.clock;
    G.last_place = -1;
    if (G.wield >= 0 && (G.wield >= S.nthing || S.thing[G.wield].where != IN_INV)) G.wield = -1;
    if (G.charm >= 0 && (G.charm >= S.nthing || S.thing[G.charm].where != IN_INV)) G.charm = -1;
    game_bar_fix();
    game_dress();
    karma_start();
    if (!quiet) game_message("The game is restored.", UI_DIM);
    return true;
}
}  // namespace

/* A saved game comes back at the quality the settings ask for now, so that
 * what the Settings page says is what is on the screen; should the island
 * not come back the same at that quality, at the one it was saved at. */
bool game_load_blob(const u8 *data, int len)
{
    Quality q = settings_quality();
    if (load_blob(data, len, &q, false)) return true;
    return load_blob(data, len, 0, false);
}

/* The island made again at another quality, with the game going on as it
 * was: what a save keeps comes back, and the messages on the screen with
 * it. False, and the island as it stood, if it would not come back. */
bool game_regrade(const Quality &q)
{
    Game &G = g_game;
    if (!G.active || G.over || G.pending_ending) return false;
    static u8 *b;
    static Msg *keep;
    if (!b) b = (u8 *)g_perm.alloc(64 * 1024);
    if (!keep) keep = (Msg *)g_perm.alloc(sizeof(Msg) * MAX_MSG);
    int n = game_save_blob(b, 64 * 1024);
    if (n <= 0) return false;
    Quality was = G.quality;
    int nmsg = G.nmsg;
    for (int k = 0; k < nmsg; ++k) keep[k] = G.msg[k];
    /* and what a save has no need of, but a game going on has: where the
     * player was last told they were, what they hold, the stones pressed */
    int last_place = G.last_place, dark_warned = G.dark_warned, warned_sea = G.warned_sea, held = G.held;
    int seq_place = G.seq_place;
    char seq_buf[sizeof G.seq_buf];
    rv_memcpy(seq_buf, G.seq_buf, sizeof seq_buf);
    float lit_t = G.lit_t, agile_t = G.agile_t;
    Pose pose = G.pose;
    bool ok = load_blob(b, n, &q, true);
    if (!ok && !load_blob(b, n, &was, true)) return false;      /* (a save that will not load: the game is gone) */
    G.nmsg = nmsg;
    for (int k = 0; k < nmsg; ++k) G.msg[k] = keep[k];
    G.last_place = last_place; G.dark_warned = dark_warned; G.warned_sea = warned_sea; G.held = held;
    G.seq_place = seq_place;
    rv_memcpy(G.seq_buf, seq_buf, sizeof seq_buf);
    G.lit_t = lit_t; G.agile_t = agile_t;
    G.pose = pose;
    return ok;
}

namespace {
const int SAVE_CAP = 64 * 1024;
u8 *save_buf()
{
    static u8 *b;
    if (!b) b = (u8 *)g_perm.alloc(SAVE_CAP);
    return b;
}
void slot_key(int slot, char *k, int cap) { rv_fmt(k, cap, "save%d", slot); }
}  // namespace

bool game_save_slot(int slot)
{
    u8 *b = save_buf();
    int n = game_save_blob(b, SAVE_CAP);
    if (n <= 0) return false;
    char k[16];
    slot_key(slot, k, sizeof k);
    bool ok = plat_store_write(k, b, (u32)n) != 0;
    game_message(ok ? "Saved." : "The game could not be saved.", ok ? UI_DIM : UI_RED);
    return ok;
}

bool game_load_slot(int slot)
{
    u8 *b = save_buf();
    char k[16];
    slot_key(slot, k, sizeof k);
    int n = plat_store_read(k, b, SAVE_CAP);
    if (n <= 0) return false;
    return game_load_blob(b, n);
}

void game_slots_clear()
{
    char k[16];
    for (int i = 0; i < 10; ++i) {
        slot_key(i, k, sizeof k);
        plat_store_delete(k);
    }
}

bool game_slot_info(int slot, char *out, int cap)
{
    u8 *b = save_buf();
    char k[16];
    slot_key(slot, k, sizeof k);
    int n = plat_store_read(k, b, 512);
    if (n <= 0) { out[0] = 0; return false; }
    NewGame ng;
    Quality q;
    Character who;
    char island[64];
    float played;
    int score;
    In i = {b, 0, n, false};
    if (!peek(i, &ng, &q, &who, island, sizeof island, &played, &score)) { rv_strcpy(out, "(damaged)", cap); return true; }
    int m = (int)(played / 60.0f);
    rv_fmt(out, cap, "%s %s -- %s, %d:%02d played, %d", who.first, who.last, island, m / 60, m % 60, score);
    return true;
}

void game_export()
{
    u8 *b = save_buf();
    int n = game_save_blob(b, SAVE_CAP);
    if (n <= 0) { game_message("There is no game to save.", UI_DIM); return; }
    char name[96];
    rv_fmt(name, sizeof name, "revenant-%u.rvsave", g_story.ng.seed);
    plat_export(name, b, (u32)n);
}

void game_import(const u8 *data, u32 len)
{
    if (!game_load_blob(data, (int)len)) game_message("That file is not a saved game of this island.", UI_RED);
}
