/* Revenant Risen: the island's life: people's days, what they see and say,
 * and the animals. See rv_life.h.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_life.h"
#include "rv_audio.h"
#include "rv_props.h"
#include "rv_ui.h"
#include "rv_model.h"
#include "rv_karma.h"

namespace {

Game &G = g_game;
Story &S = g_story;
World &W = g_world_data;

float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
V3 fwd_of(float yaw) { return v3(rv_sin(yaw), 0, rv_cos(yaw)); }
float yaw_to(V3 from, V3 to) { return rv_atan2(to.x - from.x, to.z - from.z); }
float turn_to(float yaw, float want, float rate) { return yaw + rv_wrap_angle(want - yaw) * clampf(rate, 0, 1); }

/* a sound heard from somewhere: quieter with distance, panned to its side */
void sound_at(const char *id, V3 p, float vol)
{
    if (!id || !id[0] || id[0] == '-') return;
    float d = dist(p, G.pos);
    if (d > 45.0f) return;
    float v = vol * clampf(1.0f - d / 45.0f, 0, 1);
    V3 right = v3(rv_cos(G.cam_yaw), 0, -rv_sin(G.cam_yaw));
    V3 to = flat(p - G.pos);
    float pan = d > 0.5f ? clampf(dot(norm(to), right), -0.8f, 0.8f) : 0;
    snd_play(id, v, pan, 1);
}

bool is_ghost(int n) { return S.npc[n].state == NS_GHOST; }
bool living(int n) { return !(G.npc[n].flags & NF_DEAD) && !is_ghost(n) && S.npc[n].state != NS_UNDEAD; }
bool present(int n) { return !(G.npc[n].flags & (NF_DEAD | NF_HIDDEN)); }
float frac_played() { return G.played / rv_max(60.0f, S.limit); }
bool night() { return g_sky.night_at(G.clock); }     /* by the season's sunrise and sunset */
bool dusk() { return g_sky.dusk_at(G.clock); }

/* ------------------------------------------------------------ words */

enum Manner { MN_WARM, MN_RESERVED, MN_SUSPICIOUS, MN_SHY, MN_COUNT };
const char *const MANNER[MN_COUNT] = {"warm", "reserved", "suspicious", "shy"};

const char *const DEED[D_COUNT] = {"theft", "grave", "break", "violence", "murder", "cruelty", "witchcraft",
                                    "trespass", "desecrate", "piety", "kindness", "scandal"};

enum Activity {
    AC_PRAY, AC_MOURN, AC_TEND, AC_WORK, AC_FISH, AC_WATCH, AC_READ, AC_DRINK, AC_REST, AC_WANDER, AC_LAMP,
    AC_HAUNT, AC_DIG, AC_SWEEP, AC_BROOD, AC_STUDY, AC_COUNT
};
const char *const ACTIVITY[AC_COUNT] = {"pray", "mourn", "tend", "work", "fish", "watch", "read", "drink", "rest",
                                         "wander", "lamp", "haunt", "dig", "sweep", "brood", "study"};

int activity_by_name(const char *s)
{
    for (int i = 0; i < AC_COUNT; ++i)
        if (rv_streq(s, ACTIVITY[i])) return i;
    return -1;
}

/* where a haunt is */
enum { WH_HOME, WH_PLACE, WH_GRAVE, WH_ALTAR, WH_SHORE, WH_WATER, WH_WANDER, WH_ISLAND };

struct Haunt {
    s8 h0, h1;          /* hours: from, to (may wrap) */
    u8 act, where;
    u8 area;
    short place;
    V3 pos;             /* where to be */
    float yaw;          /* which way to face there */
    bool seat;          /* sitting there */
    bool kneel_ok;      /* a grave or an altar: kneeling */
};

enum { MAX_HAUNTS = 6 };

/* a person's state through the day */
struct PLife {
    Haunt haunt[MAX_HAUNTS];
    int nh;
    s8 dis[D_COUNT];    /* > 0 they mind it, < 0 they approve */
    u8 manner, patience;
    int cur;            /* the haunt they keep now, or -1 */
    V3 path[40];
    int npath, ipath;
    bool want_path, arrived;
    V3 goal;
    float goal_yaw;
    bool goal_seat, goal_kneel;
    int act;            /* the act for the moment */
    float act_t;        /* how long it has been held */
    float vary_t;       /* when to vary it */
    float gesture_t;    /* a gesture held over the activity */
    int gesture;
    float annoy, sulk_t;
    float near_t, away_t, close_t, follow_t;
    bool met;           /* the player is about: an encounter */
    float remark_t, nudge_t, lie_t;
    float approach_t;   /* coming over to hail or challenge */
    float chase_t;      /* running the player down (the law, after a fugitive) */
    float chase_path_t; /* until the way to the player is worked out again */
    bool demand;        /* coming over to demand an answer */
    float demand_t;     /* until they will demand one again */
    float flee_t;
    V3 flee_from;
    float wander_t;
    V3 wander_to;
    int talks;          /* talks opened lately */
    float talk_t;       /* since the last */
    int gossip_with;
    float gossip_t;
};

PLife P[MAX_NPCS];

/* deeds the island knows of */
enum { MAX_DEEDS = 32 };
struct DeedRec {
    u8 kind;
    short place, victim;
    float at;
    u32 know;           /* who knows, a bit each */
    u32 said;           /* who has said so to the player */
};
DeedRec deeds[MAX_DEEDS];
int ndeeds;
s8 told_by[MAX_DEEDS][MAX_NPCS];   /* who told them; -1 they saw it */

/* lies told */
enum { LIE_PLACE, LIE_WARN, LIE_CODE, LIE_DANGER };
struct Lie {
    short npc;
    u8 kind;
    short place, step, hs;
    char code[12];
    float t;            /* how long the player has been at the place */
    bool caught, said;
};
enum { MAX_LIES = 24 };
Lie lies[MAX_LIES];
int nlies;

float progress_t;       /* seconds since a step was last done */
int n_barks, n_nudges, n_lies, n_brought, n_led, n_leads, n_gossip;   /* counted for the tests */
float path_budget;      /* paths found this frame */
float gossip_clock;

const Rec *life_rec(const char *id) { return db_rec("life", id); }

/* the line for key, from their own record, their kind's, or the default */
const char *person_line(int n, const char *key, TextCtx *c)
{
    const Npc &np = S.npc[n];
    c->speaker = &np.p;
    const Rec *rs[3];
    int k = 0;
    rs[k++] = np.arch;
    const char *kind = np.state == NS_GHOST ? "ghost" : np.state == NS_UNDEAD ? "undead" : np.state == NS_WITCH ? "witch" :
                       MANNER[P[n].manner];
    rs[k++] = life_rec(kind);
    rs[k++] = life_rec("default");
    for (int i = 0; i < k; ++i)
        if (rs[i] && rs[i]->has(key)) {
            const char *s = rec_text(rs[i], key, c);
            if (s && s[0]) return s;
        }
    /* the old greetings serve for hails */
    if (rv_starts(key, "hail.")) {
        int a = npc_attitude(n);
        const char *g = a == ATT_HOSTILE ? "greet.hostile" : a == ATT_NEUTRAL ? "greet.neutral" : a == ATT_FRIENDLY ? "greet.friendly" : "greet.affection";
        const char *s = rec_text(np.arch, g, c);
        if (s && s[0]) return s;
    }
    return 0;
}

u8 bstyle[MAX_NPCS];

void bark_text(int n, const char *s)
{
    if (!s || !s[0]) return;
    bstyle[n] = BS_SAY;
    G.npc[n].bark = g_perm.dup(s);
    G.npc[n].bark_t = 3.5f + 0.035f * (float)rv_strlen(s);
}

/* a challenge or a complaint is shouted; an aside, a confidence or a
 * shy word is said low */
int style_of(const char *key)
{
    static const char *const BAD[] = {"theft", "grave", "desecrate", "break", "violence", "murder", "cruelty", "witchcraft", "trespass"};
    if (rv_starts(key, "annoyed") || rv_streq(key, "hail.suspicious") || rv_streq(key, "demand")) return BS_SHOUT;
    if (rv_starts(key, "saw."))
        for (int i = 0; i < (int)RV_COUNT(BAD); ++i)
            if (rv_streq(key + 4, BAD[i])) return BS_SHOUT;
    if (rv_streq(key, "hail.shy") || rv_streq(key, "observe") || rv_starts(key, "nudge") || rv_starts(key, "gossip")) return BS_WHISPER;
    return BS_SAY;
}

bool bark(int n, const char *key, TextCtx *cx = 0)
{
    TextCtx c;
    if (cx) c = *cx;
    else ctx_clear(&c, 0);
    c.seed = rv_hash3(S.npc[n].voice, rv_hash_str(key), (u32)(G.played * 3.0f));
    /* names said out of earshot are not heard */
    bool heard = G.npc[n].area == G.area && dist(G.npc[n].pos, G.pos) <= 22.0f;
    int was = text_learn(heard);
    const char *s = person_line(n, key, &c);
    text_learn(was);
    if (!s) return false;
    bark_text(n, s);
    bstyle[n] = (u8)style_of(key);
    ++n_barks;
    return true;
}

/* in dialogue, the same lines in quotes */
void dlg_text(const char *s)
{
    if (!s || !s[0]) return;
    Dialog &D = G.dlg;
    char b[400];
    rv_fmt(b, sizeof b, "\"%s\"", s);
    if (D.line[0]) rv_strcat(D.line, "\n\n", sizeof D.line);
    rv_strcat(D.line, b, sizeof D.line);
}

bool dlg_say(int n, const char *key, TextCtx *cx = 0)
{
    TextCtx c;
    if (cx) c = *cx;
    else ctx_clear(&c, 0);
    c.seed = rv_hash3(S.npc[n].voice, rv_hash_str(key), (u32)(G.played * 3.0f) + 7u);
    const char *s = person_line(n, key, &c);
    if (!s) return false;
    dlg_text(s);
    return true;
}

/* -------------------------------------------------------- the day */

int hours_parse(const char *s, s8 *h0, s8 *h1)
{
    int a = rv_atoi(s);
    const char *d = rv_strstr(s, "-");
    int b = d ? rv_atoi(d + 1) : a + 1;
    *h0 = (s8)rv_clamp(a, 0, 24);
    *h1 = (s8)rv_clamp(b, 0, 24);
    return 1;
}

bool hour_in(float h, int h0, int h1)
{
    if (h0 == h1) return false;
    if (h0 < h1) return h >= h0 && h < h1;
    return h >= h0 || h < h1;
}

/* a seat near p, within r: its index in the props, or -1 */
int seat_near(V3 p, float r, int ar, int self = -1)
{
    int best = -1;
    float bd = r;
    for (int i = 0; i < W.props.n; ++i) {
        const PropInst &q = W.props[i];
        if (q.area != ar) continue;
        if (q.kind != P_BENCH && q.kind != P_CHAIR && q.kind != P_PEW && q.kind != P_ROCKING_CHAIR) continue;
        /* a chair someone else has already taken for their hour is theirs
         * (a bench or a pew holds more than one) */
        bool taken = false;
        for (int j = 0; j < S.nnpc && !taken && q.kind != P_BENCH && q.kind != P_PEW; ++j) {
            if (j == self) continue;
            for (int k = 0; k < P[j].nh && !taken; ++k)
                taken = P[j].haunt[k].seat && dist2d(P[j].haunt[k].pos, q.pos) < 0.3f;
        }
        if (taken) continue;
        float d = dist2d(q.pos, p);
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

int hs_near(V3 p, float r, int kind, int ar, u32 pick)
{
    int cand[32], n = 0;
    for (int i = 0; i < W.nhs && n < 32; ++i) {
        const Hotspot &e = W.hs[i];
        if (e.kind != kind || e.area != ar || dist2d(e.pos, p) > r) continue;
        cand[n++] = i;
    }
    return n ? cand[pick % (u32)n] : -1;
}

/* a clear standing place in front of a hotspot */
V3 before(const Hotspot &e, float d)
{
    V3 f = fwd_of(e.yaw);
    V3 c = e.pos + f * (e.r + d);
    c.y = W.ground(c + v3(0, 1.0f, 0), e.area);
    if (W.blocked(c, 0.3f, e.area)) {
        for (int k = 0; k < 8; ++k) {
            float a = e.yaw + (float)k * 0.785f;
            V3 q = e.pos + fwd_of(a) * (e.r + d);
            q.y = W.ground(q + v3(0, 1.0f, 0), e.area);
            if (!W.blocked(q, 0.3f, e.area)) return q;
        }
    }
    return c;
}

V3 on_ground(V3 p, int ar)
{
    p.y = W.ground(p + v3(0, 1.5f, 0), ar);
    return p;
}

/* a point on the shore near p */
bool shore_near(V3 p, V3 *out, u32 seed)
{
    float best = 1e9f;
    bool ok = false;
    for (int k = 0; k < 48; ++k) {
        float a = (float)k * 0.1309f * 2.0f + rv_hashf(seed + (u32)k) * 0.3f;
        for (float r = 30.0f; r < 260.0f; r += 18.0f) {
            V3 q = p + fwd_of(a) * r;
            float sd = W.T.shore_dist(q.x, q.z);
            if (sd > 2.0f && sd < 9.0f && W.T.slope(q.x, q.z) < 0.35f && !W.blocked(on_ground(q, AREA_ISLAND), 0.3f, AREA_ISLAND)) {
                if (r < best) { best = r; *out = on_ground(q, AREA_ISLAND); ok = true; }
                break;
            }
        }
    }
    return ok;
}

/* make a haunt real on this island; false if it cannot be */
bool place_haunt(int n, Haunt *h, const char *where, u32 seed)
{
    const Npc &np = S.npc[n];
    V3 home = np.home_pos;
    h->area = np.area;
    h->place = np.place;
    h->pos = home;
    h->yaw = np.home_yaw;
    h->seat = h->kneel_ok = false;
    h->where = WH_HOME;
    bool island = np.area == AREA_ISLAND;
    if (rv_streq(where, "home") || !where[0]) {
        h->where = WH_HOME;
    } else if (rv_streq(where, "grave")) {
        int c = W.find_place("cemetery");
        V3 at = c >= 0 && W.place[c].placed ? W.place[c].pos : home;
        int g = hs_near(at, 60.0f, HS_GRAVE, AREA_ISLAND, seed);
        if (g < 0 || !island) return false;
        h->where = WH_GRAVE;
        h->area = AREA_ISLAND;
        h->place = W.hs[g].place;
        h->pos = before(W.hs[g], 0.75f);
        h->yaw = yaw_to(h->pos, W.hs[g].pos);
        h->kneel_ok = true;
    } else if (rv_streq(where, "altar")) {
        int g = hs_near(home, 400.0f, HS_ALTAR, np.area, seed);
        if (g < 0) return false;
        h->where = WH_ALTAR;
        h->area = W.hs[g].area;
        h->place = W.hs[g].place;
        h->pos = before(W.hs[g], 0.7f);
        h->yaw = yaw_to(h->pos, W.hs[g].pos);
        h->kneel_ok = true;
    } else if (rv_streq(where, "water")) {
        int g = hs_near(home, 300.0f, HS_WATER, np.area, seed);
        if (g < 0) return false;
        h->where = WH_WATER;
        h->area = W.hs[g].area;
        h->place = W.hs[g].place;
        h->pos = before(W.hs[g], 1.0f);
        h->yaw = yaw_to(h->pos, W.hs[g].pos);
    } else if (rv_streq(where, "shore")) {
        V3 q;
        if (!island || !shore_near(home, &q, seed)) return false;
        h->where = WH_SHORE;
        h->area = AREA_ISLAND;
        h->pos = q;
        h->yaw = yaw_to(v3(0, 0, 0), q);   /* out to sea */
        h->place = -1;
    } else if (rv_streq(where, "wander")) {
        h->where = WH_WANDER;
    } else if (rv_streq(where, "island")) {
        if (!island) return false;
        h->where = WH_ISLAND;
    } else {
        int p = W.find_place(where);
        if (p < 0 || !W.place[p].placed) return false;
        if (p == np.place) { h->where = WH_HOME; return true; }
        /* places on the island have no area of their own (-1); one below
         * ground is kept at its door above, unless they live down there */
        h->where = WH_PLACE;
        h->place = (short)p;
        h->area = (u8)(W.place[p].area > 0 && W.place[p].area == np.area ? (int)np.area : (int)AREA_ISLAND);
        if (h->area != AREA_ISLAND) { h->pos = home; return true; }
        /* somewhere suited inside it: a seat to drink or read, an altar to
         * pray, else where one arrives */
        const Place &pl = W.place[p];
        h->pos = on_ground(pl.entry, h->area);
        h->yaw = yaw_to(pl.entry, pl.pos);
        int hk = h->act == AC_PRAY ? HS_ALTAR : h->act == AC_FISH ? HS_WATER : h->act == AC_MOURN ? HS_GRAVE : -1;
        int g = hk >= 0 ? hs_near(pl.pos, pl.r + 10.0f, hk, h->area, seed) : -1;
        if (g >= 0) {
            h->pos = before(W.hs[g], 0.8f);
            h->yaw = yaw_to(h->pos, W.hs[g].pos);
            h->kneel_ok = hk != HS_WATER;
        } else {
            /* inside the building, if it has one */
            int b = pl.building;
            if (b >= 0 && W.bld[b].nsec > 0) {
                V3 c = W.bld[b].sec[0].c;
                c = on_ground(c, h->area);
                if (!W.blocked(c, 0.3f, h->area)) h->pos = c;
            }
        }
    }
    /* sitting, where sitting is the thing and there is somewhere to sit */
    if (h->act == AC_READ || h->act == AC_DRINK || h->act == AC_REST || (h->act == AC_STUDY && (seed & 1))) {
        int s = seat_near(h->where == WH_WANDER ? home : h->pos, h->where == WH_PLACE ? 12.0f : 8.0f, h->area, n);
        if (s >= 0) {
            const PropInst &q = W.props[s];
            h->pos = q.pos - fwd_of(q.yaw) * 0.04f;
            h->yaw = q.yaw;
            h->seat = true;
        }
    }
    return true;
}

/* the day as their record has it, or one made from who they are */
void make_day(int n, Rng &r)
{
    PLife &L = P[n];
    const Npc &np = S.npc[n];
    L.nh = 0;
    int cnt = np.arch->count("haunt");
    for (int i = 0; i < cnt && L.nh < MAX_HAUNTS; ++i) {
        const char *line = np.arch->get("haunt", i);
        char hw[16], aw[16], ww[24];
        if (!rv_word(line, 0, hw, sizeof hw) || !rv_word(line, 1, aw, sizeof aw)) continue;
        if (!rv_word(line, 2, ww, sizeof ww)) rv_strcpy(ww, "home", sizeof ww);
        Haunt h;
        rv_memset(&h, 0, sizeof h);
        hours_parse(hw, &h.h0, &h.h1);
        int a = activity_by_name(aw);
        if (a < 0) continue;
        h.act = (u8)a;
        if (!place_haunt(n, &h, ww, rv_hash2(np.voice, (u32)i))) continue;
        L.haunt[L.nh++] = h;
    }
    if (L.nh) return;
    /* none written: a day from their state and home */
    struct D { const char *hours, *act, *where; };
    static const D GHOST[] = {{"0-24", "haunt", "home"}};
    static const D LIVING[] = {{"7-12", "work", "home"}, {"12-14", "rest", "home"}, {"14-18", "wander", "home"},
                               {"18-22", "rest", "home"}, {"22-7", "rest", "home"}};
    const D *d = is_ghost(n) || np.state == NS_UNDEAD ? GHOST : LIVING;
    int nd = is_ghost(n) || np.state == NS_UNDEAD ? 1 : 5;
    for (int i = 0; i < nd && L.nh < MAX_HAUNTS; ++i) {
        Haunt h;
        rv_memset(&h, 0, sizeof h);
        hours_parse(d[i].hours, &h.h0, &h.h1);
        h.act = (u8)activity_by_name(d[i].act);
        if (place_haunt(n, &h, d[i].where, rv_hash2(np.voice, (u32)i + 40u))) L.haunt[L.nh++] = h;
    }
    (void)r;
}

/* what they mind, from their record, or from what they like */
void make_mind(int n)
{
    PLife &L = P[n];
    const Npc &np = S.npc[n];
    rv_memset(L.dis, 0, sizeof L.dis);
    const char *keys[2] = {"dislike", "approve"};
    bool any = false;
    for (int k = 0; k < 2; ++k) {
        const char *line = np.arch->get(keys[k]);
        if (!line) continue;
        any = true;
        char w[24], v[8];
        for (int i = 0; rv_word(line, i, w, sizeof w); i += 2) {
            int wt = rv_word(line, i + 1, v, sizeof v) ? rv_atoi(v) : 1;
            for (int d = 0; d < D_COUNT; ++d)
                if (rv_streq(w, DEED[d])) L.dis[d] = (s8)(k == 0 ? wt : -wt);
        }
    }
    /* everyone minds murder and violence, unless they say otherwise */
    if (!L.dis[D_MURDER]) L.dis[D_MURDER] = 3;
    if (!L.dis[D_VIOLENCE]) L.dis[D_VIOLENCE] = 2;
    /* a love between two men or two women: most of the age minded it, the
     * pious most of all; those so made themselves did not */
    if (!L.dis[D_SCANDAL]) L.dis[D_SCANDAL] = (s8)(np.drawn ? 0 : np.like[M_PIETY] > 0.5f ? 2 : 1);
    if (any) return;
    const float *lk = np.like;
    L.dis[D_THEFT] = (s8)rv_clamp((int)(1 + lk[M_HONESTY] - lk[M_STEALTH] * 0.5f), -2, 3);
    L.dis[D_GRAVE] = (s8)rv_clamp((int)(1 + lk[M_PIETY] - lk[M_CURIOSITY] * 0.5f), -2, 3);
    L.dis[D_DESECRATE] = (s8)rv_clamp((int)(1 + lk[M_PIETY]), -2, 3);
    L.dis[D_WITCHCRAFT] = (s8)rv_clamp((int)(lk[M_PIETY] - lk[M_CURIOSITY] * 0.5f), -2, 3);
    L.dis[D_BREAK] = (s8)rv_clamp((int)(1 + lk[M_HONESTY] * 0.5f - lk[M_STRENGTH] * 0.5f), -1, 3);
    L.dis[D_CRUELTY] = (s8)rv_clamp((int)(1 + lk[M_KINDNESS]), 0, 3);
    L.dis[D_TRESPASS] = 1;
    L.dis[D_PIETY] = (s8)-rv_clamp((int)lk[M_PIETY], -2, 2);
    L.dis[D_KINDNESS] = (s8)-rv_clamp((int)(1 + lk[M_KINDNESS]), 0, 2);
}

int manner_of(int n)
{
    const Npc &np = S.npc[n];
    const char *m = np.arch->get("manner");
    for (int i = 0; m && i < MN_COUNT; ++i)
        if (rv_streq(m, MANNER[i])) return i;
    if (np.aggressive) return MN_SUSPICIOUS;
    if (np.like[M_CHARM] >= 2 || np.like[M_KINDNESS] >= 2) return MN_WARM;
    if (np.like[M_CHARM] <= -2) return MN_SHY;
    return MN_RESERVED;
}

int haunt_now(int n)
{
    const PLife &L = P[n];
    for (int i = 0; i < L.nh; ++i)
        if (hour_in(G.clock, L.haunt[i].h0, L.haunt[i].h1)) return i;
    return -1;
}

/* someone with business with the player keeps near enough to be found:
 * a person the story needs does not wander the island */
bool story_bound(int n)
{
    if (n == S.open_npc && !G.opened) return true;
    for (int r = 0; r < R_COUNT; ++r)
        if (S.role[r] == n) return true;
    return S.npc[n].step >= 0 && !(S.step[S.npc[n].step].flags & SF_DONE);
}

/* the act an activity shows, varied now and then */
int activity_act(int n, const Haunt &h, int variant)
{
    bool ghost = is_ghost(n);
    switch (h.act) {
    case AC_PRAY: return h.kneel_ok && !ghost ? (variant % 4 == 3 ? ACT_MOURN : ACT_PRAY) : ACT_MOURN;
    case AC_MOURN: return h.kneel_ok && !ghost && variant % 3 == 0 ? ACT_KNEEL : ACT_MOURN;
    case AC_TEND: case AC_WORK: case AC_SWEEP: case AC_LAMP: case AC_FISH:
        return variant % 5 == 4 ? ACT_LOOK : ghost ? ACT_FLOAT : ACT_WORK;
    case AC_STUDY: return h.seat ? ACT_SIT : variant % 4 == 3 ? ACT_LOOK : ACT_WORK;
    case AC_DIG: return variant % 4 == 3 ? ACT_IDLE : ACT_SWING;
    case AC_WATCH: return variant & 1 ? ACT_FOLD : ACT_LOOK;
    case AC_READ: case AC_DRINK: case AC_REST: return h.seat ? ACT_SIT : variant % 3 == 0 ? ACT_LOOK : variant % 3 == 1 ? ACT_FOLD : ACT_IDLE;
    case AC_BROOD: return variant & 1 ? ACT_FOLD : ACT_LOOK;
    case AC_HAUNT: return ghost ? (variant % 4 == 3 ? ACT_MOURN : ACT_FLOAT) : ACT_LOOK;
    case AC_WANDER: default: return variant & 1 ? ACT_LOOK : ACT_IDLE;
    }
}

/* the player's next business, for a nudge or a lie: a step and the place
 * it is at, or -1 */
int player_target(int *place_out, int *hs_out)
{
    static char lines[24][200];
    int ind[24], steps[24];
    int n = game_tracker(lines, ind, steps, 24);
    int best = -1;
    float bd = 1e9f;
    for (int i = 0; i < n; ++i) {
        int s = steps[i];
        if (s < 0 || (S.step[s].flags & SF_DONE)) continue;
        const Step &st = S.step[s];
        int h = st.hs;
        int pl = -1;
        V3 at = G.pos;
        if (st.npc >= 0) { pl = S.npc[st.npc].place; at = G.npc[st.npc].pos; }
        else if (h >= 0) { pl = W.hs[h].place; at = W.hs[h].pos; }
        if (pl < 0) continue;
        float d = dist2d(at, G.pos);
        if (d < bd) { bd = d; best = s; if (place_out) *place_out = pl; if (hs_out) *hs_out = h; }
    }
    return best;
}

const char *place_name(int p) { return p >= 0 && p < W.nplace ? W.place[p].name : S.village; }

/* a context naming the player's next business */
bool target_ctx(TextCtx *c, int *step_out, int *place_out)
{
    int pl = -1, h = -1;
    int s = player_target(&pl, &h);
    if (s < 0) return false;
    const Step &st = S.step[s];
    c->place = place_name(pl);
    c->spot = h >= 0 && W.hs[h].name ? W.hs[h].name : "what is there";
    c->item = st.need >= 0 ? thing_name(st.need) : st.thing >= 0 ? thing_name(st.thing) : "what you need";
    c->target = c->item;
    if (step_out) *step_out = s;
    if (place_out) *place_out = pl;
    return true;
}

/* a place with nothing the player needs, away from where they need to be */
int wrong_place(int right, u32 seed, bool danger)
{
    int cand[MAX_PLACES], n = 0;
    for (int p = 0; p < W.nplace; ++p) {
        const Place &pl = W.place[p];
        if (!pl.placed || p == right || pl.area > 0) continue;
        if (danger && !(rv_streq(pl.type, "cliffs") || rv_streq(pl.type, "marsh") || rv_streq(pl.type, "beach") ||
                        rv_streq(pl.type, "shipwreck") || rv_streq(pl.type, "gibbet"))) continue;
        bool needed = false;
        for (int s = 0; s < S.nstep && !needed; ++s) {
            const Step &st = S.step[s];
            if (st.flags & SF_DONE) continue;
            if (st.hs >= 0 && W.hs[st.hs].place == p) needed = true;
            if (st.npc >= 0 && S.npc[st.npc].place == p) needed = true;
        }
        if (!needed) cand[n++] = p;
    }
    return n ? cand[seed % (u32)n] : -1;
}

/* ---------------------------------------------------------- nudges, lies */

bool unfound_lie(int n)
{
    for (int i = 0; i < nlies; ++i)
        if (lies[i].npc == n && !lies[i].caught) return true;
    return false;
}

void add_lie(int n, int kind, int place, int step, int hs, const char *code)
{
    if (nlies >= MAX_LIES) { for (int i = 1; i < MAX_LIES; ++i) lies[i - 1] = lies[i]; --nlies; }
    Lie &l = lies[nlies++];
    rv_memset(&l, 0, sizeof l);
    l.npc = (short)n;
    l.kind = (u8)kind;
    l.place = (short)place;
    l.step = (short)step;
    l.hs = (short)hs;
    if (code) rv_strcpy(l.code, code, sizeof l.code);
}

/* how likely they are to lie, if they would: more as the end comes */
float lie_chance(int n)
{
    int a = npc_attitude(n);
    float base = a == ATT_HOSTILE ? 0.35f : (a == ATT_NEUTRAL && S.npc[n].role == R_VILLAIN) ? 0.2f : 0.0f;
    if (base <= 0) return 0;
    return clampf(base * (0.4f + 1.6f * frac_played()), 0, 0.85f);
}

/* a word for the player: a nudge from a friend, a lie from an enemy. In
 * dialogue, or said aloud; false if they have nothing to say */
bool counsel(int n, bool in_dialog)
{
    PLife &L = P[n];
    int a = npc_attitude(n);
    TextCtx c;
    ctx_clear(&c, 0);
    int step = -1, place = -1;
    if (!target_ctx(&c, &step, &place)) return false;
    u32 h = rv_hash3(S.npc[n].voice, (u32)step, (u32)(G.played / 30.0f));
    float late = frac_played();
    bool idle = progress_t > 420.0f;
    if (a >= ATT_FRIENDLY) {
        const char *key = late > 0.8f ? "nudge.late" : idle ? "nudge.idle" : (a == ATT_AFFECTION || S.step[step].hints > 0) ? "nudge.2" : "nudge.1";
        bool ok = in_dialog ? dlg_say(n, key, &c) : bark(n, key, &c);
        if (ok && !in_dialog) { L.gesture = ACT_POINT; L.gesture_t = 2.5f; }
        if (ok) ++n_nudges;
        return ok;
    }
    if (unfound_lie(n) || rv_hashf(h) >= lie_chance(n)) return false;
    /* which lie */
    const Step &st = S.step[step];
    int kinds[4], nk = 0;
    kinds[nk++] = LIE_PLACE;
    kinds[nk++] = LIE_WARN;
    if (st.tmpl == T_CONTAINER_CODE && st.code[0]) kinds[nk++] = LIE_CODE;
    if (late > 0.5f) kinds[nk++] = LIE_DANGER;
    int kind = kinds[(h >> 4) % (u32)nk];
    const char *key = 0;
    switch (kind) {
    case LIE_PLACE: case LIE_DANGER: {
        int wp = wrong_place(place, h, kind == LIE_DANGER);
        if (wp < 0) { if (kind == LIE_DANGER) wp = wrong_place(place, h, false); if (wp < 0) return false; kind = LIE_PLACE; }
        c.place = place_name(wp);
        key = kind == LIE_DANGER ? "lie.danger" : "lie.place";
        add_lie(n, kind, wp, step, st.hs, 0);
        break;
    }
    case LIE_WARN:
        key = "lie.warn";
        add_lie(n, kind, place, step, st.hs, 0);
        break;
    case LIE_CODE: {
        char code[12];
        rv_strcpy(code, st.code, sizeof code);
        for (int i = 0; code[i]; ++i)
            if (code[i] >= '0' && code[i] <= '9') code[i] = (char)('0' + (code[i] - '0' + 1 + (int)((h >> (i * 3)) % 8u)) % 10);
        c.code = g_frame.fmt("%s", code);
        key = "lie.code";
        add_lie(n, kind, place, step, st.hs, code);
        break;
    }
    }
    bool ok = in_dialog ? dlg_say(n, key, &c) : bark(n, key, &c);
    if (!ok) --nlies;
    else {
        ++n_lies;
        /* a quick head may hear the lie in it (told only when it does) */
        if (trait_check(M_INTELLECT, 14, rv_hash2(S.npc[n].voice, (u32)nlies * 977u), false))
            game_message("(Intellect) Something in the way that was said rings false.", UI_GOLD);
    }
    return ok;
}

/* ------------------------------------------------------------ deeds */

/* can they see the player do it */
bool sees(int n, V3 at)
{
    const NpcRt &r = G.npc[n];
    if (!present(n) || r.area != G.area) return false;
    if (G.dlg.open && G.dlg.npc == n) return true;
    float range = 18.0f;
    if (G.area == AREA_ISLAND && g_sky.darkness > 0.5f) range = game_lamp_lit() ? 14.0f : 8.0f;
    if (g_sky.weather == WX_MIST) range *= 0.6f;
    if (G.sneak) range *= 0.55f;
    /* a stealthy player is easier to miss */
    range *= 1.0f - rv_clampf(G.metric[M_STEALTH], 0, 40) * 0.01f;
    if (dist(r.pos, at) > range) return false;
    /* walls: in the same building, or both outside */
    int bp = W.inside(at + v3(0, 0.5f, 0), G.area, 0), bn = W.inside(r.pos + v3(0, 0.5f, 0), r.area, 0);
    return bp == bn;
}

void learn(int n, int d, int src)
{
    DeedRec &e = deeds[d];
    if (e.know & (1u << n)) return;
    e.know |= 1u << n;
    told_by[d][n] = (s8)src;
    int w = P[n].dis[e.kind];
    float k = src < 0 ? 1.0f : 0.6f;
    if (e.victim == n) return;          /* the one it was done to has already said so */
    if (w > 0) G.npc[n].regard -= (float)w * 7.0f * k;
    else if (w < 0) G.npc[n].regard += (float)(-w) * 4.0f * k;
}

/* gossip: what one knows another learns */
void tell(int from, int to)
{
    for (int d = 0; d < ndeeds; ++d)
        if ((deeds[d].know & (1u << from)) && !(deeds[d].know & (1u << to))) learn(to, d, from);
}

/* what they have to say of what they know, when the player is by */
bool speak_of_deeds(int n, bool in_dialog)
{
    for (int d = ndeeds - 1; d >= 0; --d) {
        DeedRec &e = deeds[d];
        if (!(e.know & (1u << n)) || (e.said & (1u << n)) || e.victim == n) continue;
        e.said |= 1u << n;
        int w = P[n].dis[e.kind];
        if (w == 0) continue;
        TextCtx c;
        ctx_clear(&c, 0);
        int src = told_by[d][n];
        const char *k = 0;
        char key[32];
        if (src < 0) { rv_fmt(key, sizeof key, "saw.%s", DEED[e.kind]); k = key; }
        else { rv_fmt(key, sizeof key, "heard.%s", DEED[e.kind]); k = key; }
        if (e.kind == D_VIOLENCE || e.kind == D_MURDER) { if (e.victim >= 0 && e.victim < MAX_NPCS) c.subject = &S.npc[e.victim].p; }
        else if (src >= 0) c.subject = &S.npc[src].p;
        c.place = place_name(e.place);
        bool ok = in_dialog ? dlg_say(n, k, &c) : bark(n, k, &c);
        if (ok) {
            if (!in_dialog && w > 0) { P[n].gesture = ACT_SCOLD; P[n].gesture_t = 2.5f; }
            return true;
        }
    }
    return false;
}

void annoy(int n, float a)
{
    PLife &L = P[n];
    if (!present(n) || L.sulk_t > 0) return;
    L.annoy += a;
    float lim = 1.0f + 1.3f * (float)L.patience;
    if (L.annoy > lim) {
        L.annoy = lim * 0.3f;
        L.sulk_t = 60.0f + 20.0f * (float)(6 - L.patience);
        G.npc[n].regard -= 4;
        if (G.dlg.open && G.dlg.npc == n) dlg_say(n, "annoyed.leave");
        else bark(n, "annoyed.leave");
        L.gesture = ACT_FOLD;
        L.gesture_t = 3.0f;
    } else if (L.annoy > lim * 0.6f && L.annoy - a <= lim * 0.6f) {
        if (G.dlg.open && G.dlg.npc == n) dlg_say(n, "annoyed");
        else bark(n, "annoyed");
    }
}

}  // namespace

const char *deed_name(int d) { return d >= 0 && d < D_COUNT ? DEED[d] : "?"; }

int life_bark_style(int n) { return n >= 0 && n < MAX_NPCS ? (int)bstyle[n] : (int)BS_SAY; }
void life_set_bark_style(int n, int style) { if (n >= 0 && n < MAX_NPCS) bstyle[n] = (u8)style; }

/* ---------------------------------------------------------- a person's day */

namespace {

/* a ghost that cannot be seen, with a part in the story, that has not yet
 * spoken: it must make itself known, or the player might never find it */
bool must_speak_first(int n)
{
    const Npc &np = S.npc[n];
    return ghost_hidden(n) && !(G.npc[n].flags & (NF_SPOKE | NF_INTRO)) && (np.step >= 0 || np.role >= 0) &&
           npc_attitude(n) != ATT_HOSTILE;
}

/* coming upon the player: a greeting, a challenge, or a step back */
void hail(int n)
{
    PLife &L = P[n];
    const Npc &np = S.npc[n];
    int a = npc_attitude(n);
    bool busy = L.arrived && L.cur >= 0 && (L.haunt[L.cur].seat || L.act == ACT_KNEEL || L.act == ACT_PRAY);
    /* a ghost that cannot be seen, and has something to do with the story,
     * speaks first, the first time the player comes by: else they might
     * never know it was there */
    if (must_speak_first(n) && !G.dlg.open && G.popup == POP_NONE) {
        game_ghost_speaks(n);
        return;
    }
    if (speak_of_deeds(n, false)) return;
    if (a == ATT_HOSTILE) {
        if (L.manner == MN_SUSPICIOUS || np.aggressive) {
            bark(n, "hail.suspicious");
            L.gesture = ACT_SCOLD;
            L.gesture_t = 3.0f;
            if (!busy) { L.approach_t = 6.0f; L.demand = L.demand_t <= 0; }
        } else {
            bark(n, "observe");
            L.gesture = ACT_FOLD;
            L.gesture_t = 4.0f;
        }
        return;
    }
    switch (a >= ATT_FRIENDLY ? (int)MN_WARM : (int)L.manner) {
    case MN_WARM:
        bark(n, "hail.warm");
        L.gesture = ACT_WAVE;
        L.gesture_t = 2.4f;
        if (!busy) L.approach_t = 4.0f;
        break;
    case MN_SUSPICIOUS:
        bark(n, "hail.suspicious");
        L.gesture = ACT_FOLD;
        L.gesture_t = 4.0f;
        /* a stranger they have never spoken with is asked their business */
        if (!busy) { L.approach_t = 5.0f; L.demand = L.demand_t <= 0 && !(G.npc[n].flags & NF_MET); }
        break;
    case MN_SHY:
        bark(n, "hail.shy");
        if (!busy) { L.flee_t = 2.5f; L.flee_from = G.pos; }
        break;
    default:
        if (rv_hashf(rv_hash2(np.voice, (u32)G.played)) < 0.65f) bark(n, "hail.reserved");
        break;
    }
}

/* something to say while the player is about */
void remark(int n)
{
    PLife &L = P[n];
    if (speak_of_deeds(n, false)) return;
    int a = npc_attitude(n);
    float late = frac_played();
    bool idle = progress_t > 420.0f;
    if (L.nudge_t <= 0 && (a >= ATT_FRIENDLY || lie_chance(n) > 0)) {
        float want = a >= ATT_FRIENDLY ? (late > 0.8f || idle ? 0.9f : 0.35f) : 1.0f;
        if (rv_hashf(rv_hash2(S.npc[n].voice, (u32)(G.played * 2.0f))) < want && counsel(n, false)) {
            L.nudge_t = late > 0.8f || idle ? 70.0f : 150.0f;
            return;
        }
        L.nudge_t = 40.0f;
    }
    TextCtx c;
    ctx_clear(&c, 0);
    const char *key = 0;
    u32 h = rv_hash2(S.npc[n].voice, (u32)(G.played / 7.0f));
    float roll = rv_hashf(h);
    if (G.hp < G.hp_max * 0.5f && roll < 0.5f) key = "remark.hurt";
    else if (G.wade > 0.3f && roll < 0.5f) key = "remark.wet";
    else if (G.held >= 0 && roll < 0.4f) { key = "remark.carry"; c.item = thing_name(G.held); }
    else if (late > 0.75f && roll < 0.4f) key = "remark.late";
    else if (roll < 0.25f) {
        key = g_sky.falling() ? (g_sky.snowing ? "remark.snow" : "remark.rain") : g_sky.weather == WX_MIST ? "remark.fog" :
              night() ? "remark.night" : dusk() ? (G.clock < 12 ? "remark.dawn" : "remark.dusk") : 0;
    }
    if (!key && L.cur >= 0) {
        char k[32];
        rv_fmt(k, sizeof k, "doing.%s", ACTIVITY[L.haunt[L.cur].act]);
        if (bark(n, k, &c)) return;
    }
    if (!key) key = "observe";
    c.place = place_name(G.last_place);
    bark(n, key, &c);
}

/* where to go now; sets L.goal */
void choose_goal(int n, bool fresh)
{
    PLife &L = P[n];
    const Npc &np = S.npc[n];
    NpcRt &r = G.npc[n];
    L.goal_seat = L.goal_kneel = false;
    L.goal_yaw = np.home_yaw;
    if (L.cur < 0) {
        L.goal = np.home_pos;
        return;
    }
    const Haunt &h = L.haunt[L.cur];
    u32 sd = rv_hash3(np.voice, (u32)L.cur, (u32)(G.played / 20.0f));
    switch (h.where) {
    case WH_WANDER: {
        /* about home: now a spot in the open, now something to look at */
        V3 c = np.home_pos;
        int hs = rv_hashf(sd) < 0.4f ? hs_near(c, 16.0f, rv_hashf(sd ^ 5u) < 0.5f ? HS_SPOT : HS_FEATURE, r.area, sd >> 3) : -1;
        if (hs >= 0) {
            L.goal = before(W.hs[hs], 0.6f);
            L.goal_yaw = yaw_to(L.goal, W.hs[hs].pos);
        } else {
            float a = rv_hashf(sd ^ 0x77u) * RV_TAU, d = 3.0f + rv_hashf(sd ^ 0x99u) * 11.0f;
            V3 q = on_ground(c + fwd_of(a) * d, r.area);
            L.goal = W.blocked(q, 0.3f, r.area) ? c : q;
            L.goal_yaw = a;
        }
        break;
    }
    case WH_ISLAND: {
        int cand[MAX_PLACES], k = 0;
        for (int p = 0; p < W.nplace; ++p)
            if (W.place[p].placed && W.place[p].area <= 0) cand[k++] = p;
        int p = k ? cand[sd % (u32)k] : np.place;
        L.goal = p >= 0 ? on_ground(W.place[p].entry, AREA_ISLAND) : np.home_pos;
        L.goal_yaw = p >= 0 ? yaw_to(W.place[p].entry, W.place[p].pos) : 0;
        break;
    }
    default:
        L.goal = h.pos;
        L.goal_yaw = h.yaw;
        L.goal_seat = h.seat;
        L.goal_kneel = h.kneel_ok;
        if (h.act == AC_HAUNT && !fresh) {
            float a = rv_hashf(sd) * RV_TAU;
            L.goal = on_ground(h.pos + fwd_of(a) * (1.0f + 4.0f * rv_hashf(sd ^ 3u)), h.area);
        }
        break;
    }
}

}  // namespace

void life_person(int n, float dt)
{
    NpcRt &r = G.npc[n];
    PLife &L = P[n];
    const Npc &np = S.npc[n];
    bool ghost = is_ghost(n);
    L.sulk_t -= dt;
    L.gesture_t -= dt;
    L.remark_t -= dt;
    L.nudge_t -= dt;
    L.approach_t -= dt;
    L.chase_t -= dt;
    L.flee_t -= dt;
    L.gossip_t -= dt;
    L.talk_t += dt;
    L.act_t += dt;
    V3 to_p = G.pos - r.pos;
    float dp = len(flat(to_p));
    bool same = r.area == G.area;
    bool in_dlg = G.dlg.open && G.dlg.npc == n;
    /* the hour's business */
    int hn = haunt_now(n);
    if (hn >= 0 && story_bound(n)) {
        const Haunt &h = L.haunt[hn];
        if (h.where == WH_ISLAND || (h.area == np.area && dist2d(h.pos, np.home_pos) > 110.0f)) hn = -1;
    }
    if (hn != L.cur) {
        L.cur = hn;
        L.arrived = false;
        choose_goal(n, true);
        L.want_path = true;
        L.npath = 0;
    }
    int goal_area = L.cur >= 0 ? L.haunt[L.cur].area : np.area;
    /* a goal in another area is reached when no one is looking */
    if (goal_area != r.area) {
        if (!same || dp > 30.0f) { r.area = (u8)goal_area; r.pos = L.goal; L.npath = 0; L.want_path = false; L.arrived = true; }
    }
    /* the player about */
    float notice = (night() && G.area == AREA_ISLAND && !game_lamp_lit() ? 6.5f : 11.0f) * (G.sneak ? 0.5f : 1.0f);
    bool near = same && dp < notice && !(r.flags & NF_FOLLOW);
    if (near) { L.near_t += dt; L.away_t = 0; } else { L.away_t += dt; L.near_t = 0; }
    if (L.away_t > 40.0f) L.met = false;
    /* an unseen ghost with its first word still to say says it as soon as
     * it can be heard (no talk or window open), whatever its mood, and
     * whether or not the player passed it by before */
    bool first_word = must_speak_first(n);
    bool can_hear = !G.dlg.open && G.popup == POP_NONE;
    if (near && L.near_t > 0.5f && !in_dlg && (first_word ? can_hear : !L.met && L.sulk_t <= 0)) {
        L.met = true;
        hail(n);
        L.remark_t = 22.0f + rv_hashf(np.voice ^ (u32)G.played) * 20.0f;
    }
    if (near && L.met && !in_dlg && L.remark_t <= 0 && r.bark_t <= 0) {
        L.remark_t = 35.0f + rv_hashf(rv_hash2(np.voice, (u32)G.played)) * 40.0f;
        if (L.sulk_t <= 0) remark(n);
    }
    /* pestering: standing too close, dogging their steps */
    if (same && dp < 1.6f && !in_dlg) L.close_t += dt; else L.close_t = rv_max(0.0f, L.close_t - dt);
    if (L.close_t > 8.0f) annoy(n, dt * 0.05f);
    L.annoy = rv_max(0.0f, L.annoy - dt * (dp > 8.0f ? 0.05f : 0.01f));
    /* where to go */
    V3 goal = L.goal;
    float speed = ghost ? 0.9f : 1.25f;
    bool approach = L.approach_t > 0 && same && dp > 2.6f && !in_dlg;
    L.demand_t -= dt;
    if (L.demand && (L.approach_t <= 0 || !same)) L.demand = false;
    if (L.demand && dp <= 2.9f && !in_dlg && !G.dlg.open && G.popup == POP_NONE && L.sulk_t <= 0) {
        /* close enough to have it out: they will have an answer */
        L.demand = false;
        L.demand_t = 600.0f;
        TextCtx c;
        ctx_clear(&c, rv_hash2(np.voice, (u32)G.played));
        const char *line = person_line(n, "demand", &c);
        game_npc_demands(n, line);
        return;
    }
    bool flee = L.flee_t > 0 && same;
    bool chase = L.chase_t > 0 && same && !in_dlg;
    if (chase) { approach = false; flee = false; }
    if (chase) {
        /* round what is in the way, the way worked out afresh as the player moves */
        goal = G.pos - norm(flat(to_p) + v3(0.001f, 0, 0)) * 0.6f;
        speed = 3.6f;
        L.chase_path_t -= dt;
        if (L.chase_path_t <= 0 && path_budget > 0) {
            path_budget -= 1;
            L.chase_path_t = 0.8f;
            L.ipath = 0;
            L.npath = dist2d(r.pos, goal) > 2.0f ? W.find_path(r.pos, goal, r.area, L.path, 40) : 0;
            if (L.npath <= 0) { L.path[0] = goal; L.npath = 1; }
            L.want_path = false;
        }
    }
    if (approach) { goal = G.pos - norm(flat(to_p) + v3(0.001f, 0, 0)) * 2.4f; speed = 1.5f; }
    if (flee) { goal = r.pos + norm(flat(r.pos - L.flee_from) + v3(0.001f, 0, 0)) * 3.0f; speed = 2.6f; }
    if (in_dlg) goal = r.pos;
    /* a way there */
    if (L.want_path && !approach && !flee && !chase && path_budget > 0 && goal_area == r.area) {
        path_budget -= 1;
        L.want_path = false;
        L.npath = 0;
        L.ipath = 0;
        if (dist2d(r.pos, L.goal) > 2.5f) L.npath = W.find_path(r.pos, L.goal, r.area, L.path, 40);
        if (L.npath <= 0) { L.path[0] = L.goal; L.npath = 1; }
    }
    V3 step_to = goal;
    if (!approach && !flee && !in_dlg) {
        if (L.ipath < L.npath) {
            step_to = L.path[L.ipath];
            if (dist2d(r.pos, step_to) < 0.4f && L.ipath < L.npath - 1) step_to = L.path[++L.ipath];
        } else step_to = L.goal;
        /* the last stretch of a chase is to where the player is now */
        if (chase && L.ipath >= L.npath - 1) step_to = goal;
    }
    V3 d = flat(step_to - r.pos);
    float l = len(d);
    bool moving = false;
    bool waiting = L.want_path && !approach && !flee && !chase;
    float stop = approach ? 0.3f : 0.25f;
    if (l > stop && !in_dlg && !waiting) {
        bool last = approach || flee || chase || L.ipath >= L.npath - 1;
        V3 np2 = r.pos + d * (rv_min(speed * dt, l) / l);
        bool seat_in = last && L.goal_seat && dist2d(np2, L.goal) < 1.1f;
        /* others are solid: walk round them, and stop short of a spot
         * someone else already has; one running the player down shoves
         * them aside, or could be held between a bystander and a tree */
        bool bumped = !ghost && people_push(&np2, r.pos, n, r.area, 0.3f, chase);
        if (!ghost && !seat_in) W.collide(&np2, 0.3f, r.area);
        np2.y = W.ground(np2 + v3(0, 0.6f, 0), r.area);
        float moved = dist2d(np2, r.pos);
        r.pos = np2;
        r.yaw = turn_to(r.yaw, rv_atan2(d.x, d.z), dt * 8.0f);
        r.pose.phase += moved / 1.3f;
        if (r.pose.phase > 1) r.pose.phase -= (float)(int)r.pose.phase;
        moving = moved > 0.002f;
        if (bumped && !approach && !flee && !chase && last && dist2d(r.pos, L.goal) < 1.6f) {
            L.arrived = true;
            L.act_t = 0;
            L.vary_t = 6.0f + rv_hashf(np.voice ^ (u32)G.played) * 8.0f;
            moving = false;
        } else if (!moving && !approach && !flee && !chase) {
            /* stuck: skip on, or give up on this spot */
            if (L.ipath < L.npath - 1) ++L.ipath;
            else { L.arrived = true; }
        }
    } else if (!approach && !flee && !chase && !in_dlg && !waiting && !L.arrived) {
        L.arrived = true;
        L.act_t = 0;
        L.vary_t = 6.0f + rv_hashf(np.voice ^ (u32)G.played) * 8.0f;
        if (L.goal_seat && dist2d(r.pos, L.goal) < 1.2f) r.pos = L.goal;
    }
    /* ghosts float */
    if (ghost) r.pos.y = W.ground(r.pos + v3(0, 0.6f, 0), r.area) + 0.08f + 0.05f * rv_sin(G.played * 1.7f + (float)n);
    /* a wanderer moves on */
    if (L.arrived && L.cur >= 0 && (L.haunt[L.cur].where == WH_WANDER || L.haunt[L.cur].where == WH_ISLAND ||
                                    (L.haunt[L.cur].act == AC_HAUNT && ghost))) {
        L.wander_t += dt;
        float stay = L.haunt[L.cur].where == WH_ISLAND ? 60.0f : 14.0f + 10.0f * rv_hashf(np.voice ^ (u32)L.act_t);
        if (L.wander_t > stay && !in_dlg && !(L.met && near)) {
            L.wander_t = 0;
            L.arrived = false;
            choose_goal(n, false);
            L.want_path = true;
        }
    }
    /* what they show */
    int act;
    if (moving) act = ghost ? ACT_FLOAT : speed > 2.4f ? ACT_RUN : ACT_WALK;
    else if (in_dlg) act = L.arrived && L.goal_seat ? ACT_SIT : ghost ? ACT_FLOAT : ACT_TALK;
    else if (L.gesture_t > 0) act = L.gesture;
    else if (L.gossip_t > 115.0f) act = ACT_TALK;
    else if (L.arrived && L.cur >= 0) {
        if (L.act_t > L.vary_t) {
            L.act_t = 0;
            L.vary_t = 7.0f + rv_hashf(rv_hash2(np.voice, (u32)G.played)) * 11.0f;
            ++L.act;
        }
        act = activity_act(n, L.haunt[L.cur], L.act & 0xff);
        /* coming upon something: a touch of the hand */
        if (L.haunt[L.cur].where == WH_WANDER && L.act_t < 1.4f && (L.act & 3) == 1) act = ACT_REACH;
    } else act = ghost ? ACT_FLOAT : ACT_IDLE;
    if (ghost && (act == ACT_IDLE || act == ACT_WORK || act == ACT_SWING || act == ACT_SIT || act == ACT_KNEEL || act == ACT_PRAY))
        act = act == ACT_KNEEL || act == ACT_PRAY ? ACT_MOURN : ACT_FLOAT;
    if (r.pose.act != act && !(r.pose.act == ACT_PUNCH && r.pose.t < 0.6f)) { r.pose.act = act; r.pose.t = 0; }
    /* which way they look: at the player when about them, else at their work */
    if (!moving) {
        bool seated = L.arrived && L.goal_seat;
        float want = r.yaw;
        if ((in_dlg || L.gesture_t > 0 || (L.met && near && dp < 7.0f)) && !seated && act != ACT_KNEEL && act != ACT_PRAY)
            want = rv_atan2(to_p.x, to_p.z);
        else if (L.arrived) want = L.goal_yaw;
        r.yaw = turn_to(r.yaw, want, dt * 3.0f);
    }
}

/* -------------------------------------------------------------- deeds */

/* what a deed does to the player's name among the kinds of being, whether
 * anyone saw it or not: the dead know who digs at their graves */
void deed_fame(int deed, int victim, bool seen)
{
    int vf = victim >= 0 && victim < S.nnpc ? npc_fac(victim) : -1;
    bool beast = victim >= ANIMAL_BASE;
    switch (deed) {
    case D_VIOLENCE:
        if (vf >= 0) fame(vf, -4);
        if (beast) { fame(FA_BEASTS, -4); fame(FA_WILD, -1); }
        break;
    case D_MURDER: if (vf >= 0) fame(vf, -12); fame(FA_MEN, -3); fame(FA_WOMEN, -3); break;
    case D_CRUELTY: fame(FA_BEASTS, -5); fame(FA_WILD, -2); break;
    case D_KINDNESS: if (vf >= 0) fame(vf, 1); break;
    case D_PIETY: fame(FA_DEAD, 1); break;
    case D_GRAVE: fame(FA_DEAD, -3); break;
    case D_DESECRATE: fame(FA_DEAD, -2); fame(FA_MEN, -1); fame(FA_WOMEN, -1); break;
    case D_WITCHCRAFT: fame(FA_WITCHES, 3); fame(FA_DEAD, 1); break;
    case D_SCANDAL: fame(FA_MEN, -1.5f); fame(FA_WOMEN, -1.5f); break;
    case D_THEFT: case D_BREAK: case D_TRESPASS:
        if (seen) { fame(FA_MEN, -0.8f); fame(FA_WOMEN, -0.8f); }
        break;
    default: break;
    }
}

void life_deed(int deed, V3 at, int victim)
{
    if (deed < 0 || deed >= D_COUNT || !G.active) return;
    int pl = G.area == AREA_ISLAND ? game_place_at(at) : W.area[G.area].place;
    /* the same thing again, here and now, is the same deed */
    int d = -1;
    for (int i = 0; i < ndeeds; ++i)
        if (deeds[i].kind == deed && deeds[i].place == pl && deeds[i].victim == victim && G.played - deeds[i].at < 90.0f) d = i;
    bool fresh = d < 0;
    if (d < 0) {
        if (ndeeds >= MAX_DEEDS) {
            for (int i = 1; i < MAX_DEEDS; ++i) { deeds[i - 1] = deeds[i]; rv_memcpy(told_by[i - 1], told_by[i], sizeof told_by[0]); }
            --ndeeds;
        }
        d = ndeeds++;
        rv_memset(&deeds[d], 0, sizeof deeds[d]);
        rv_memset(told_by[d], -1, sizeof told_by[d]);
        deeds[d].kind = (u8)deed;
        deeds[d].place = (short)pl;
        deeds[d].victim = (short)victim;
    }
    deeds[d].at = G.played;
    bool bad = deed != D_PIETY && deed != D_KINDNESS;
    bool seen = false;
    /* light fingers: a theft under someone's nose may still go unnoticed */
    bool slip = false;
    if (deed == D_THEFT) {
        int eyes = 0;
        for (int n = 0; n < S.nnpc; ++n)
            if (n != victim && sees(n, at) && !(G.dlg.open && G.dlg.npc == n)) ++eyes;
        if (eyes > 0 && trait_check(M_LARCENY, 10 + 3 * eyes, rv_hash2((u32)d, (u32)(G.played * 2.0f)), false)) {
            slip = true;
            game_message("Nobody saw your hand move.", UI_DIM);
            rep(M_LARCENY, 0.8f);
        }
    }
    for (int n = 0; n < S.nnpc && !slip; ++n) {
        if (n == victim || !sees(n, at)) continue;
        bool knew = (deeds[d].know & (1u << n)) != 0;
        learn(n, d, -1);
        seen = true;
        int w = P[n].dis[deed];
        if (knew || w == 0) continue;
        /* on the spot */
        PLife &L = P[n];
        if (dist(G.npc[n].pos, at) < 14.0f && G.npc[n].bark_t <= 1.0f) {
            char key[32];
            rv_fmt(key, sizeof key, "saw.%s", DEED[deed]);
            TextCtx c;
            ctx_clear(&c, 0);
            if (victim >= 0 && victim < MAX_NPCS) c.subject = &S.npc[victim].p;
            c.place = place_name(pl);
            if (bark(n, key, &c)) deeds[d].said |= 1u << n;
            L.gesture = w > 0 ? ACT_SCOLD : ACT_WAVE;
            L.gesture_t = w > 0 ? 3.0f : 1.5f;
            L.met = true;
        }
        if (w > 0 && (deed == D_VIOLENCE || deed == D_MURDER)) {
            if (S.npc[n].aggressive) G.npc[n].flags |= NF_ANGRY;
            else if (L.manner == MN_SHY || L.manner == MN_RESERVED) { L.flee_t = 4.0f; L.flee_from = G.pos; }
        }
    }
    if (bad && deed != D_SCANDAL) {
        if (!seen) rep(M_STEALTH, 0.4f);
        else if (deed == D_THEFT || deed == D_BREAK || deed == D_GRAVE) rep(M_HONESTY, -0.3f);
        if (deed == D_THEFT) rep(M_LARCENY, seen ? 0.2f : 0.6f);
        if (deed == D_BREAK && !seen) rep(M_LARCENY, 0.3f);
    }
    if (fresh || deed == D_MURDER) deed_fame(deed, victim, seen);
    if (victim >= 0 && victim < MAX_NPCS) { deeds[d].know |= 1u << victim; told_by[d][victim] = -1; deeds[d].said |= 1u << victim; }
}

bool life_talk_open(int n)
{
    if (n < 0 || n >= S.nnpc) return true;
    PLife &L = P[n];
    if (L.talk_t > 150.0f) L.talks = 0;
    if (L.talk_t < 45.0f) ++L.talks;
    L.talk_t = 0;
    if (L.sulk_t > 0) {
        TextCtx c;
        ctx_clear(&c, 0);
        c.seed = rv_hash2(S.npc[n].voice, (u32)G.played);
        const char *s = person_line(n, "annoyed.leave", &c);
        rv_strcpy(G.dlg.line, "", sizeof G.dlg.line);
        dlg_text(s ? s : "...");
        return false;
    }
    if (L.talks >= 3) annoy(n, 0.5f * (float)(L.talks - 2));
    /* interrupting prayer or grief */
    if (L.arrived && L.cur >= 0 && (L.haunt[L.cur].act == AC_PRAY || L.haunt[L.cur].act == AC_MOURN) && L.manner != MN_WARM)
        annoy(n, 0.6f);
    return L.sulk_t <= 0;
}

void life_talk_lines(int n)
{
    if (n < 0 || n >= S.nnpc) return;
    PLife &L = P[n];
    L.met = true;
    /* a lie found out */
    for (int i = 0; i < nlies; ++i)
        if (lies[i].npc == n && lies[i].caught && !lies[i].said) {
            lies[i].said = true;
            dlg_say(n, "lie.caught");
            return;
        }
    if (speak_of_deeds(n, true)) return;
    int a = npc_attitude(n);
    float late = frac_played();
    bool idle = progress_t > 420.0f;
    float want = a >= ATT_FRIENDLY ? (late > 0.8f || idle ? 0.85f : 0.35f) : 0.6f;
    if (L.nudge_t <= 0 && rv_hashf(rv_hash2(S.npc[n].voice, (u32)(G.played * 5.0f))) < want) {
        if (counsel(n, true)) L.nudge_t = 60.0f;
    }
}

void life_annoy(int n, float amount)
{
    if (n >= 0 && n < S.nnpc) annoy(n, amount);
}

bool life_lie_open(int n) { return n >= 0 && n < S.nnpc && unfound_lie(n); }

void life_expose_lie(int n)
{
    for (int i = 0; i < nlies; ++i) {
        Lie &l = lies[i];
        if (l.npc != n || l.caught) continue;
        l.caught = l.said = true;
        if (!dlg_say(n, "lie.caught")) dlg_text("So I lied. What of it?");
        char nm[80];
        person_name(&S.npc[n].p, nm, sizeof nm);
        const char *pn = l.place >= 0 ? place_name(l.place) : "that place";
        switch (l.kind) {
        case LIE_WARN: game_messagef("There was never any danger at %s; %s only wanted you away from it.", pn, nm); break;
        case LIE_CODE: game_messagef("The number %s gave you, %s, is false.", nm, l.code); break;
        default: game_messagef("You were right to doubt it: there is nothing for you at %s.", pn); break;
        }
        return;
    }
}

void life_code_tried(int hs, const char *code)
{
    for (int i = 0; i < nlies; ++i) {
        Lie &l = lies[i];
        if (l.kind != LIE_CODE || l.caught || l.hs != hs || !rv_streq(l.code, code)) continue;
        l.caught = true;
        char nm[80];
        game_messagef("The number %s gave you is wrong. Of course it is.", person_name(&S.npc[l.npc].p, nm, sizeof nm));
        rep(M_INTELLECT, 0.5f);
    }
}

void life_progress(int step)
{
    progress_t = 0;
    for (int i = 0; i < nlies; ++i) {
        Lie &l = lies[i];
        if (l.caught || l.step != step) continue;
        l.caught = true;
        if (l.kind == LIE_WARN) {
            char nm[80];
            game_messagef("So much for %s's warning.", person_name(&S.npc[l.npc].p, nm, sizeof nm));
        } else l.said = true;   /* overtaken: nothing to say of it */
    }
}

/* -------------------------------------------------------------- animals */

namespace {

struct KindDef {
    const Rec *rec;
    float shy;
    int gmin, gmax, most;
    float chance;
    const char *sound;
    float snd_min, snd_max;
    bool day, dusk_ok, night_ok;
};
KindDef KD[AN_COUNT];

enum { AR_PLAIN, AR_MESSENGER, AR_FAMILIAR, AR_OWNED, AR_OMEN };
enum { AS_IDLE, AS_MOVE, AS_FLEE, AS_FLY, AS_PERCH, AS_FOLLOW, AS_LEAD, AS_BRING, AS_AWAY, AS_DEAD, AS_MOB, AS_WATCH };
enum { AF_FED = 1, AF_HURT = 2, AF_TALKED = 4, AF_DEAD = 8, AF_ANGRY = 16, AF_LED = 32, AF_SEEN = 64, AF_BACK = 128,
       AF_ON = 256, AF_SHY = 512, AF_PETTED = 1024 };

struct Animal {
    u8 kind, var, role, area, state;
    u16 flags;
    short group, owner;
    V3 pos, home, to;
    float yaw, alt, alt_to;
    float t, think, snd_t, talk_t, job_t, dead_t;
    AnimalPose pose;
    short carry, carry_hs, lead_hs;
    int phase;              /* of a job: bringing, leading */
    int brought;            /* things brought the player so far */
    float wait_t;
    const char *bark;
    float bark_t;
};

enum { MAX_ANIMALS = 96 };
Animal A[MAX_ANIMALS];
int nan;
bool built;
float noise_t;
V3 noise_at;
float crow_mood;            /* what the crows make of the player, beyond their nature */
float cat_mood;

bool is_bird(int k) { return k == AN_CROW || k == AN_GULL || k == AN_OWL || k == AN_BAT; }

bool when_now(const KindDef &k)
{
    float h = G.clock;
    bool day = h >= 6.0f && h < 19.5f, ds = (h >= 17.5f && h < 21.0f) || (h >= 4.5f && h < 7.0f), nt = h >= 20.0f || h < 5.5f;
    if (G.area != AREA_ISLAND) return true;
    return (k.day && day) || (k.dusk_ok && ds) || (k.night_ok && nt);
}

/* what the crows, and the cat, think of the player */
float beast_fame() { return G.stand[FA_BEASTS] * 0.5f + G.stand[FA_WILD] * 0.25f; }
float crow_regard() { return G.metric[M_CURIOSITY] * 1.5f + G.metric[M_WIT] - G.metric[M_STRENGTH] * 0.7f + crow_mood + beast_fame(); }
float cat_regard()
{
    float pi = G.metric[M_PIETY] > 5 ? G.metric[M_PIETY] * 0.5f : 0;
    return G.metric[M_STEALTH] * 1.5f + G.metric[M_CURIOSITY] + G.metric[M_KINDNESS] * 0.5f - G.metric[M_STRENGTH] - pi + cat_mood +
           beast_fame();
}

const char *animal_line(int k, const char *key, TextCtx *c)
{
    const Rec *r = KD[k].rec;
    if (!r || !r->has(key)) return 0;
    const char *s = rec_text(r, key, c);
    return s && s[0] ? s : 0;
}

bool animal_on(const Animal &an);

void animal_say(int a, const char *key, TextCtx *cx)
{
    TextCtx c;
    if (cx) c = *cx;
    else ctx_clear(&c, 0);
    c.seed = rv_hash3((u32)a * 977u, rv_hash_str(key), (u32)(G.played * 3.0f));
    int was = text_learn(animal_on(A[a]) && dist(A[a].pos, G.pos) <= 22.0f);
    const char *s = animal_line(A[a].kind, key, &c);
    text_learn(was);
    if (!s) return;
    A[a].bark = g_perm.dup(s);
    A[a].bark_t = 4.0f + 0.035f * (float)rv_strlen(s);
}

void animal_tell(int a, const char *key, TextCtx *cx, Col col)
{
    TextCtx c;
    if (cx) c = *cx;
    else ctx_clear(&c, 0);
    c.seed = rv_hash3((u32)a * 131u, rv_hash_str(key), (u32)(G.played * 3.0f));
    const char *s = animal_line(A[a].kind, key, &c);
    if (s) game_message(s, col);
}

V3 ground_at(V3 p, int ar) { p.y = W.ground(p + v3(0, 2.0f, 0), ar); return p; }

/* a perch near p: the top of a stone, a cross, a dead tree, a gibbet */
bool perch_near(V3 p, float r, u32 seed, V3 *out)
{
    int cand[24], n = 0;
    for (int i = 0; i < W.props.n && n < 24; ++i) {
        const PropInst &q = W.props[i];
        if (q.area != AREA_ISLAND || dist2d(q.pos, p) > r) continue;
        switch (q.kind) {
        case P_DEAD_TREE: case P_GIBBET: case P_CELTIC_CROSS: case P_GRAVE_ANGEL: case P_OBELISK: case P_HEADSTONE:
        case P_STANDING_STONE: case P_SCARECROW: case P_WAYSIDE_CROSS: case P_SIGNPOST: case P_FENCE: case P_STONE_WALL:
        case P_BOLLARD: case P_MAST: case P_LAMP_POST:
            cand[n++] = i;
            break;
        default: break;
        }
    }
    if (!n) return false;
    const PropInst &q = W.props[cand[seed % (u32)n]];
    float h = 1.0f;
    switch (q.kind) {
    case P_DEAD_TREE: h = 4.2f; break;
    case P_GIBBET: h = 3.3f; break;
    case P_CELTIC_CROSS: h = 1.55f; break;
    case P_GRAVE_ANGEL: h = 1.9f; break;
    case P_OBELISK: h = 2.4f; break;
    case P_HEADSTONE: h = 0.85f; break;
    case P_STANDING_STONE: h = 2.3f; break;
    case P_SCARECROW: h = 1.75f; break;
    case P_WAYSIDE_CROSS: h = 2.2f; break;
    case P_SIGNPOST: h = 2.0f; break;
    case P_FENCE: h = 1.0f; break;
    case P_STONE_WALL: h = 1.1f; break;
    case P_BOLLARD: h = 0.6f; break;
    case P_MAST: h = 5.0f; break;
    case P_LAMP_POST: h = 2.9f; break;
    default: break;
    }
    *out = q.pos;
    out->y = W.T.height(q.pos.x, q.pos.z) + h * q.scale;
    return true;
}

/* a clear spot on the island near p, within r */
bool spot_near(V3 p, float r, u32 seed, V3 *out, int ar)
{
    for (int k = 0; k < 10; ++k) {
        float a = rv_hashf(seed + (u32)k * 31u) * RV_TAU, d = r * (0.25f + 0.75f * rv_hashf(seed + (u32)k * 57u));
        V3 q = ground_at(p + fwd_of(a) * d, ar);
        if (ar == AREA_ISLAND && W.T.shore_dist(q.x, q.z) < 1.5f) continue;
        if (W.blocked(q, 0.25f, ar)) continue;
        *out = q;
        return true;
    }
    return false;
}

int add_animal(int k, V3 at, int ar, int group, Rng &r)
{
    if (nan >= MAX_ANIMALS) return -1;
    Animal &a = A[nan];
    rv_memset(&a, 0, sizeof a);
    a.kind = (u8)k;
    a.var = (u8)r.below(animal_variants(k));
    a.area = (u8)ar;
    a.group = (short)group;
    a.owner = -1;
    a.home = a.pos = a.to = at;
    a.yaw = r.f() * RV_TAU;
    a.state = AS_IDLE;
    a.carry = a.carry_hs = a.lead_hs = -1;
    a.think = r.f(0.5f, 4.0f);
    a.snd_t = r.f(KD[k].snd_min, KD[k].snd_max + 1.0f);
    a.talk_t = 30.0f;
    a.job_t = 120.0f + r.f() * 120.0f;
    /* some cats and dogs will not be touched until they have been fed (by
     * a hash, not the draw, so the rest of the island is as it was) */
    if ((k == AN_CAT || k == AN_DOG) && rv_hashf(rv_hash3(S.ng.seed, (u32)nan, 991u)) < (k == AN_CAT ? 0.5f : 0.35f))
        a.flags |= AF_SHY;
    return nan++;
}

bool place_is(const Place &pl, const char *words)
{
    return rv_word_in(words, pl.type);
}

/* terrain kinds: a point of the island that suits them */
bool terrain_spot(const char *word, Rng &r, V3 *out)
{
    for (int k = 0; k < 60; ++k) {
        float x = r.f(-W.T.radius, W.T.radius), z = r.f(-W.T.radius, W.T.radius);
        if (W.T.shore_dist(x, z) < 1.0f) continue;
        int b = W.T.biome(x, z);
        bool ok = (rv_streq(word, "field") && (b == BIO_MEADOW || b == BIO_GRASS)) || (rv_streq(word, "wood") && b == BIO_FOREST) ||
                  (rv_streq(word, "marsh") && (b == BIO_MARSH || b == BIO_MUD)) || (rv_streq(word, "shore") && (b == BIO_SAND || b == BIO_SHINGLE)) ||
                  (rv_streq(word, "hill") && W.T.height(x, z) > W.T.hmax * 0.6f);
        if (!ok) continue;
        V3 q = ground_at(v3(x, 0, z), AREA_ISLAND);
        if (W.blocked(q, 0.3f, AREA_ISLAND)) continue;
        *out = q;
        return true;
    }
    return false;
}

/* the season: "season: winter 0" keeps a kind asleep or away, "summer
 * 1.5" brings more of it */
void season_animals(KindDef &K)
{
    float m = rec_season_weight(K.rec, "season", S.season, 1.0f);
    K.chance = rv_clampf(K.chance * m, 0, 1);
    K.most = (int)((float)K.most * m + 0.5f);
}

void spawn_animals()
{
    nan = 0;
    crow_mood = cat_mood = 0;
    Rng r;
    r.seed(S.ng.seed, "animals");
    int group = 0;
    for (int k = 0; k < AN_COUNT; ++k) {
        KindDef &K = KD[k];
        rv_memset(&K, 0, sizeof K);
        K.rec = db_rec("animal", animal_name(k));
        if (!K.rec) continue;
        K.shy = K.rec->getf("shy", 5);
        char w[16];
        const char *g = K.rec->get_def("group", "1 1");
        K.gmin = rv_word(g, 0, w, sizeof w) ? rv_atoi(w) : 1;
        K.gmax = rv_word(g, 1, w, sizeof w) ? rv_atoi(w) : K.gmin;
        K.chance = K.rec->getf("chance", 0.5f);
        K.most = K.rec->geti("most", 8);
        season_animals(K);
        const char *sn = K.rec->get_def("sound", "- 0 0");
        static char sbuf[AN_COUNT][24];
        rv_word(sn, 0, sbuf[k], sizeof sbuf[k]);
        K.sound = sbuf[k];
        K.snd_min = rv_word(sn, 1, w, sizeof w) ? rv_atof(w) : 20;
        K.snd_max = rv_word(sn, 2, w, sizeof w) ? rv_atof(w) : 60;
        const char *wh = K.rec->get_def("when", "any");
        K.day = rv_word_in(wh, "day") || rv_word_in(wh, "any");
        K.dusk_ok = rv_word_in(wh, "dusk") || rv_word_in(wh, "any");
        K.night_ok = rv_word_in(wh, "night") || rv_word_in(wh, "any");
    }
    /* by place */
    for (int k = 0; k < AN_COUNT; ++k) {
        KindDef &K = KD[k];
        if (!K.rec) continue;
        const char *where = K.rec->get_def("where", "");
        int made = 0;
        if (k == AN_CAT) {
            /* the one black cat: the witch's, if there is a witch */
            int best = -1;
            if (S.role[R_WITCH] >= 0) best = S.npc[S.role[R_WITCH]].place;
            char w[24];
            for (int i = 0; best < 0 && rv_word(where, i, w, sizeof w); ++i) {
                int p = W.find_place(w);
                if (p >= 0 && W.place[p].placed && W.place[p].area <= 0) best = p;
            }
            if (best >= 0 && (W.place[best].area > 0 || !W.place[best].placed)) best = -1;
            V3 at;
            if (best >= 0 && spot_near(W.place[best].entry, 6.0f, r.next(), &at, AREA_ISLAND)) {
                int a = add_animal(k, at, AREA_ISLAND, group++, r);
                if (a >= 0) { A[a].role = AR_FAMILIAR; A[a].var = 0; }
            }
            continue;
        }
        if (k == AN_SWAN) {
            if (W.T.has_pond && r.chance(K.chance)) {
                int n = r.range(K.gmin, K.gmax);
                for (int i = 0; i < n; ++i) {
                    float a = r.f() * RV_TAU;
                    V3 at = v3(W.T.pond_x, W.T.pond_y, W.T.pond_z) + fwd_of(a) * W.T.pond_r * 0.4f;
                    at.y = W.T.pond_y;
                    add_animal(k, at, AREA_ISLAND, group, r);
                }
                ++group;
            }
            continue;
        }
        for (int p = 0; p < W.nplace && made < K.most; ++p) {
            const Place &pl = W.place[p];
            if (!pl.placed || (pl.area > 0 && pl.r <= 0) || !place_is(pl, where) || !r.chance(K.chance)) continue;
            int n = r.range(K.gmin, K.gmax);
            V3 c;
            if (!spot_near(pl.pos, pl.r + 8.0f, r.next(), &c, AREA_ISLAND)) continue;
            for (int i = 0; i < n && made < K.most; ++i) {
                V3 at;
                if (!spot_near(c, 4.0f + (float)n, r.next(), &at, AREA_ISLAND)) at = c;
                int a = add_animal(k, at, AREA_ISLAND, group, r);
                if (a < 0) break;
                ++made;
                if (k == AN_DOG) {
                    /* someone's dog */
                    for (int m = 0; m < S.nnpc; ++m)
                        if (S.npc[m].place == p && living(m) && S.npc[m].area == AREA_ISLAND) { A[a].role = AR_OWNED; A[a].owner = (short)m; break; }
                }
                if (k == AN_GRIM) A[a].role = AR_OMEN;
            }
            ++group;
        }
        /* by the lie of the land */
        char w[24];
        for (int i = 0; rv_word(where, i, w, sizeof w) && made < K.most; ++i) {
            if (!rv_streq(w, "field") && !rv_streq(w, "wood") && !rv_streq(w, "marsh") && !rv_streq(w, "shore") && !rv_streq(w, "hill")) continue;
            int tries = 2 + S.ng.size;
            for (int t = 0; t < tries && made < K.most; ++t) {
                if (!r.chance(K.chance)) continue;
                V3 c;
                if (!terrain_spot(w, r, &c)) continue;
                int n = r.range(K.gmin, K.gmax);
                for (int j = 0; j < n && made < K.most; ++j) {
                    V3 at;
                    if (!spot_near(c, 3.0f + (float)n, r.next(), &at, AREA_ISLAND)) at = c;
                    if (add_animal(k, at, AREA_ISLAND, group, r) >= 0) ++made;
                }
                ++group;
            }
        }
    }
    /* something alive where the player lands: gulls on the shore and a
     * few crows by day, a bat or two at dusk and by night */
    {
        static const int NK[3] = {AN_GULL, AN_CROW, AN_BAT};
        static const int LO[3] = {3, 2, 1}, HI[3] = {5, 4, 2};
        static const float RAD[3] = {12.0f, 22.0f, 16.0f};
        for (int q = 0; q < 3; ++q) {
            if (!KD[NK[q]].rec || !KD[NK[q]].most) continue;
            V3 c;
            if (!spot_near(S.spawn_pos, RAD[q], r.next(), &c, AREA_ISLAND)) continue;
            int n = r.range(LO[q], HI[q]);
            for (int j = 0; j < n; ++j) {
                V3 at;
                if (!spot_near(c, 3.0f + (float)n, r.next(), &at, AREA_ISLAND)) at = c;
                add_animal(NK[q], at, AREA_ISLAND, group, r);
            }
            ++group;
        }
    }
    /* one crow is more than a crow: the one nearest the churchyard */
    int best = -1;
    float bd = 1e9f;
    int cem = W.find_place("cemetery");
    V3 c = cem >= 0 ? W.place[cem].pos : S.spawn_pos;
    for (int a = 0; a < nan; ++a)
        if (A[a].kind == AN_CROW && dist2d(A[a].pos, c) < bd) { bd = dist2d(A[a].pos, c); best = a; }
    if (best >= 0) A[best].role = AR_MESSENGER;
    /* the dogs' owners' dogs start at their heels */
    for (int a = 0; a < nan; ++a)
        if (A[a].role == AR_OWNED && A[a].owner >= 0) A[a].pos = ground_at(G.npc[A[a].owner].pos + v3(1.2f, 0, 0.8f), AREA_ISLAND);
}

/* things lying in the open that a crow would take: shiny ones */
bool shiny(int t)
{
    int d = S.thing[t].def;
    return item_tag(d, "gold") || item_tag(d, "silver") || item_tag(d, "brass") || item_tag(d, "jewel") ||
           item_tag(d, "coin") || item_tag(d, "key") || item_tag(d, "glass") || item_tag(d, "tin");
}

/* something to bring the player: the thing their next step wants, if it
 * lies in the open, else a trinket; a hotspot, or -1 */
int bring_target(int a, bool crow)
{
    int pl = -1, h = -1;
    int s = player_target(&pl, &h);
    if (s >= 0 && S.step[s].tmpl == T_FOUND && h >= 0) {
        const Hotspot &e = W.hs[h];
        int t = e.contents[0];
        if (e.kind == HS_ITEM && !(e.flags & (HF_HIDDEN | HF_TAKEN)) && e.area == AREA_ISLAND && t >= 0 &&
            dist2d(e.pos, G.pos) < 220.0f && (!crow || shiny(t) || S.thing[t].note >= 0))
            return h;
    }
    int best = -1;
    float bd = 160.0f;
    for (int i = 0; i < W.nhs; ++i) {
        const Hotspot &e = W.hs[i];
        if (e.kind != HS_ITEM || e.area != AREA_ISLAND || (e.flags & (HF_HIDDEN | HF_TAKEN))) continue;
        int t = e.contents[0];
        if (t < 0) continue;
        int k = item_def(S.thing[t].def).kind;
        if (k != IK_TRINKET && k != IK_TREASURE && !(crow && shiny(t))) continue;
        if (crow && !shiny(t)) continue;
        float d = dist2d(e.pos, A[a].pos);
        if (d < bd && dist2d(e.pos, G.pos) > 6.0f) { bd = d; best = i; }
    }
    return best;
}

/* something hidden to lead the player to, or -1 */
int lead_target(int a)
{
    int best = -1;
    float bd = 170.0f;
    for (int i = 0; i < W.nhs; ++i) {
        const Hotspot &e = W.hs[i];
        if (e.area != AREA_ISLAND) continue;
        if (e.flags & (HF_HIDDEN | HF_TAKEN)) continue;
        bool dig = e.lock == LK_DIG && e.step >= 0 && !(S.step[e.step].flags & SF_DONE);
        bool spot = (e.kind == HS_SPOT || e.kind == HS_GRAVE) && !(e.flags & HF_SEARCHED) && e.contents[0] >= 0 &&
                    e.lock == LK_NONE;
        if (!dig && !spot) continue;
        float d = dist2d(e.pos, G.pos);
        if (d < 8.0f) continue;
        if (d < bd) { bd = d; best = i; }
    }
    (void)a;
    return best;
}

void pick_up(int a, int hs)
{
    Animal &an = A[a];
    Hotspot &e = W.hs[hs];
    int t = e.contents[0];
    if (t < 0) return;
    int nh = W.add_hotspot(HS_ITEM, an.pos, 0.45f, 0.7f, thing_name(t), e.place, e.area);
    if (nh < 0) return;
    for (int i = 0; i < 4; ++i)
        if (e.contents[i] == t) e.contents[i] = -1;
    bool empty = true;
    for (int i = 0; i < 4; ++i) empty = empty && e.contents[i] < 0;
    if (empty && e.kind == HS_ITEM) e.flags |= HF_TAKEN;
    W.hs[nh].contents[0] = (short)t;
    W.hs[nh].flags |= HF_TAKEN;     /* in the beak: not lying anywhere yet */
    W.hs[nh].building = -1;
    S.thing[t].where = IN_HS;
    S.thing[t].at = (short)nh;
    an.carry = (short)t;
    an.carry_hs = (short)nh;
}

/* put down what it carries, where it is; or, brought to the player, where
 * they can reach it: on the floor they stand on and their side of any wall
 * (a crow still on the wing over a house would drop it on the floor above
 * them), else at their feet */
void put_down(int a, bool to_player)
{
    Animal &an = A[a];
    if (an.carry_hs < 0) return;
    Hotspot &e = W.hs[an.carry_hs];
    V3 p = ground_at(an.pos, an.area);
    if (to_player) {
        int ps = -1, qs = -1;
        int pb = W.inside(G.pos + v3(0, 0.5f, 0), G.area, &ps);
        V3 q = v3(an.pos.x, 0, an.pos.z);
        q.y = W.ground(v3(q.x, G.pos.y + 0.5f, q.z), G.area);
        bool ok = dist2d(q, G.pos) < 2.5f && rv_fabs(q.y - G.pos.y) < 0.6f && W.inside(q + v3(0, 0.5f, 0), G.area, &qs) == pb &&
                  qs == ps && !W.deep_water(q, G.area);
        p = ok ? q : G.pos;
    }
    e.pos = p + v3(0, 0.25f, 0);
    e.flags &= (u16)~HF_TAKEN;
    e.place = (short)game_place_at(p);
    e.building = (short)W.inside(p + v3(0, 0.5f, 0), an.area);
    an.carry = an.carry_hs = -1;
}

void fly_to(Animal &an, V3 to, float alt)
{
    an.state = AS_FLY;
    an.to = to;
    an.alt_to = alt;
    an.pose.act = AA_FLY;
    an.pose.t = 0;
}

/* startled: up and away to somewhere else near home */
void startle(int a)
{
    Animal &an = A[a];
    if (an.state == AS_DEAD || an.state == AS_AWAY) return;
    V3 to;
    u32 sd = rv_hash3((u32)a, (u32)(G.played * 10.0f), 77u);
    if (is_bird(an.kind)) {
        bool perched = an.kind != AN_GULL && perch_near(an.home, 40.0f, sd, &to) && dist2d(to, G.pos) > 12.0f;
        if (!perched && !spot_near(an.home, 30.0f, sd, &to, an.area)) to = an.home;
        if (dist2d(to, G.pos) < 10.0f) to = an.home + norm(flat(an.home - G.pos) + v3(0.01f, 0, 0)) * 20.0f;
        to = perched ? to : ground_at(to, an.area);
        fly_to(an, to, 5.0f + rv_hashf(sd) * 7.0f);
        if (an.kind == AN_CROW || an.kind == AN_GULL) sound_at("wings", an.pos, 0.5f);
    } else {
        V3 away = norm(flat(an.pos - G.pos) + v3(0.01f, 0, 0));
        an.to = ground_at(an.pos + away * (an.kind == AN_HARE ? 30.0f : an.kind == AN_SHEEP ? 6.0f : 9.0f), an.area);
        an.state = AS_FLEE;
    }
}

void startle_group(int a)
{
    for (int b = 0; b < nan; ++b)
        if (A[b].group == A[a].group && A[b].state != AS_FLY && A[b].state != AS_DEAD && A[b].state != AS_AWAY) startle(b);
}

int ground_act(int k, u32 h)
{
    float f = rv_hashf(h);
    switch (k) {
    case AN_CROW: case AN_GULL: return f < 0.45f ? AA_PECK : f < 0.6f ? AA_CALL : AA_STAND;
    case AN_CAT: return f < 0.3f ? AA_SIT : f < 0.5f ? AA_WASH : f < 0.65f ? AA_LIE : AA_STAND;
    case AN_SHEEP: return f < 0.6f ? AA_GRAZE : f < 0.75f ? AA_LIE : AA_STAND;
    case AN_HARE: return f < 0.5f ? AA_GRAZE : f < 0.8f ? AA_SIT : AA_STAND;
    case AN_DOG: case AN_GRIM: return f < 0.35f ? AA_SIT : f < 0.5f ? AA_LIE : AA_STAND;
    case AN_RAT: return f < 0.4f ? AA_PECK : f < 0.6f ? AA_SIT : AA_STAND;
    case AN_SWAN: return AA_SWIM;
    case AN_OWL: return AA_STAND;
    default: return AA_STAND;
    }
}

float walk_speed(int k)
{
    switch (k) {
    case AN_CROW: case AN_GULL: return 0.6f;
    case AN_CAT: return 0.8f;
    case AN_RAT: return 0.9f;
    case AN_SHEEP: return 0.5f;
    case AN_DOG: return 1.3f;
    case AN_GRIM: return 1.0f;
    case AN_HARE: return 1.0f;
    case AN_TOAD: return 0.3f;
    case AN_SWAN: return 0.4f;
    default: return 0.6f;
    }
}

float run_speed(int k)
{
    switch (k) {
    case AN_RAT: return 3.4f;
    case AN_HARE: return 7.5f;
    case AN_SHEEP: return 2.2f;
    case AN_CAT: return 3.5f;
    case AN_DOG: return 4.5f;
    case AN_TOAD: return 0.7f;
    default: return 2.5f;
    }
}

/* step toward a point on the ground; true on arriving */
bool walk(Animal &an, V3 to, float speed, float dt)
{
    V3 d = flat(to - an.pos);
    float l = len(d);
    if (l < 0.2f) return true;
    V3 np2 = an.pos + d * (rv_min(speed * dt, l) / l);
    /* creatures on the ground keep out from under people's feet */
    if (an.kind != AN_GRIM && an.kind != AN_SWAN && an.alt < 0.3f)
        people_push(&np2, an.pos, -2, an.area, an.kind == AN_SHEEP ? 0.4f : an.kind == AN_DOG ? 0.3f : 0.15f);
    if (an.kind != AN_GRIM && an.kind != AN_SWAN) W.collide(&np2, 0.12f, an.area);
    if (an.kind == AN_SWAN) np2.y = W.T.pond_y;
    else np2.y = W.ground(np2 + v3(0, 0.6f, 0), an.area);
    float moved = dist2d(np2, an.pos);
    an.pos = np2;
    an.yaw = turn_to(an.yaw, rv_atan2(d.x, d.z), dt * 7.0f);
    an.pose.phase += moved / rv_max(0.1f, animal_length(an.kind) * 1.2f);
    an.pose.phase -= (float)(int)an.pose.phase;
    if (moved < speed * dt * 0.2f) return true;   /* blocked: as good as there */
    return false;
}

/* the next leg of a way on foot toward goal, at most legl long: to the
 * first corner of the walking grid's way round walls and water, or that far
 * along it. A cat leading the player goes this way, for they come after it
 * on foot; straight on, it would take them into the sea. */
V3 leg_toward(V3 from, V3 goal, float legl, int ar)
{
    V3 way[24];
    int nw = W.find_path(from, goal, ar, way, 24);
    int k = 0;
    while (k < nw - 1 && dist2d(way[k], from) < 0.6f) ++k;
    V3 to = nw > 0 ? way[k] : goal;
    float l = dist2d(to, from);
    if (l > legl) to = ground_at(from + flat(to - from) * (legl / l), ar);
    return to;
}

/* fly toward an.to; true on landing */
bool fly(Animal &an, float dt)
{
    V3 d = an.to - an.pos;
    float l2 = len(flat(d));
    float speed = an.kind == AN_BAT ? 5.0f : an.kind == AN_OWL ? 5.5f : 7.0f;
    float ground = W.ground(an.pos + v3(0, 2.0f, 0), an.area);
    /* up, along, then down */
    float want_y = l2 > 4.0f ? rv_max(ground, an.to.y) + an.alt_to : an.to.y;
    float vy = clampf((want_y - an.pos.y) * 2.0f, -4.0f, 4.0f);
    if (l2 > 0.05f) {
        float st = rv_min(speed * dt, l2);
        an.pos = an.pos + flat(d) * (st / l2);
        an.yaw = turn_to(an.yaw, rv_atan2(d.x, d.z), dt * 5.0f);
    }
    an.pos.y += vy * dt;
    if (an.pos.y < ground) an.pos.y = ground;
    an.pose.act = l2 < 3.0f || vy < -1.0f ? AA_GLIDE : AA_FLY;
    float beat = an.kind == AN_BAT ? 7.0f : an.kind == AN_OWL ? 2.5f : 3.6f;
    an.pose.phase += dt * beat;
    an.pose.phase -= (float)(int)an.pose.phase;
    if (l2 < 0.3f && rv_fabs(an.pos.y - an.to.y) < 0.25f) { an.pos = an.to; return true; }
    return false;
}

void set_act(Animal &an, int act)
{
    if (an.pose.act != act) { an.pose.act = act; an.pose.t = 0; }
}

void look_at_player(Animal &an, float dt)
{
    float want = yaw_to(an.pos, G.pos);
    float rel = rv_wrap_angle(want - an.yaw);
    float lim = an.kind == AN_OWL ? 2.4f : 1.1f;
    an.pose.look += (clampf(rel, -lim, lim) - an.pose.look) * clampf(dt * 3.0f, 0, 1);
}

/* the jobs of the messenger crow and the cat */
bool can_talk(int a)
{
    const Animal &an = A[a];
    if (an.state == AS_DEAD || an.state == AS_AWAY) return false;
    if (an.role == AR_MESSENGER)
        return crow_regard() >= 0 && (dusk() || night() || G.doom_stage >= 1 || (an.flags & AF_FED) || G.metric[M_CURIOSITY] >= 6);
    if (an.role == AR_FAMILIAR)
        return (an.flags & AF_FED) && (night() || S.role[R_WITCH] >= 0 || cat_regard() >= 25);
    return false;
}

void animal_speak(int a)
{
    Animal &an = A[a];
    TextCtx c;
    ctx_clear(&c, 0);
    const char *key = "talk.idle";
    bool regard_ok = an.role == AR_MESSENGER ? crow_regard() >= 0 : cat_regard() >= 0;
    if (!(an.flags & AF_TALKED)) key = "talk.greet";
    else if (!regard_ok && an.role == AR_FAMILIAR) key = "talk.scorn";
    else if (frac_played() > 0.8f) key = "talk.late";
    else if (target_ctx(&c, 0, 0) && rv_hashf(rv_hash2((u32)a, (u32)G.played)) < 0.6f) key = "talk.hint";
    an.flags |= AF_TALKED;
    animal_say(a, key, &c);
    an.talk_t = 0;
    set_act(an, AA_CALL);
}

void update_job(int a, float dt)
{
    Animal &an = A[a];
    bool crow = an.kind == AN_CROW;
    an.job_t -= dt;
    float dp = dist2d(an.pos, G.pos);
    if (an.state == AS_BRING) {
        if (an.phase == 0) {
            /* to the thing */
            const Hotspot &e = W.hs[an.lead_hs];
            if (e.contents[0] < 0 || (e.flags & HF_TAKEN)) { an.state = AS_IDLE; return; }
            an.to = ground_at(e.pos, an.area);
            bool there = crow ? (an.state = AS_BRING, fly(an, dt)) : walk(an, an.to, run_speed(an.kind) * 0.6f, dt);
            if (!crow) set_act(an, AA_RUN);
            if (there) { pick_up(a, an.lead_hs); an.phase = 1; if (an.carry < 0) an.state = AS_IDLE; }
        } else {
            /* to the player, a little in front of them */
            V3 to = ground_at(G.pos + fwd_of(G.yaw) * 1.6f, G.area);
            if (G.area != an.area) { put_down(a, false); an.state = AS_IDLE; return; }
            an.to = to;
            if (an.carry_hs >= 0) W.hs[an.carry_hs].pos = an.pos;
            bool there = crow ? fly(an, dt) : walk(an, to, run_speed(an.kind) * 0.6f, dt);
            if (!crow) set_act(an, AA_RUN);
            if (there || dp < 1.8f) {
                TextCtx c;
                ctx_clear(&c, 0);
                c.item = thing_name(an.carry);
                put_down(a, true);
                animal_tell(a, "bring", &c, UI_GOLD);
                ++n_brought;
                ++an.brought;
                sound_at(crow ? "crow" : "cat", an.pos, 0.6f);
                an.state = AS_WATCH;
                an.t = 0;
                an.job_t = 600.0f;
                set_act(an, crow ? AA_CALL : AA_SIT);
                if (can_talk(a)) animal_speak(a);
            }
        }
        return;
    }
    if (an.state == AS_LEAD) {
        const Hotspot &e = W.hs[an.lead_hs];
        V3 goal = ground_at(e.pos + fwd_of(e.yaw) * (e.r + 0.6f), an.area);
        float dg = dist2d(an.pos, goal);
        if (an.phase == 0) {
            /* a leg of the way: a crow's straight, over whatever lies
             * between; a cat's by the ways the player can walk after it */
            V3 dir = norm(flat(goal - an.pos) + v3(0.01f, 0, 0));
            float legl = rv_min(dg, crow ? 18.0f : 12.0f);
            V3 to = crow ? (dg < 20.0f ? goal : ground_at(an.pos + dir * legl, an.area))
                         : leg_toward(an.pos, goal, dg < 20.0f ? dg : legl, an.area);
            if (crow) { V3 p; if (dg > 20.0f && perch_near(to, 6.0f, (u32)a + (u32)G.played, &p)) to = p; fly_to(an, to, 4.0f); an.state = AS_LEAD; }
            an.to = to;
            an.phase = 1;
            an.wait_t = 0;
        } else if (an.phase == 1) {
            bool there = crow ? fly(an, dt) : walk(an, an.to, walk_speed(an.kind) * 1.8f, dt);
            if (!crow) set_act(an, AA_WALK);
            if (there) { an.phase = 2; an.wait_t = 0; sound_at(crow ? "crow" : "cat", an.pos, 0.6f); }
        } else {
            /* wait for them, looking back */
            an.wait_t += dt;
            look_at_player(an, dt);
            /* there, or as near as it can get: the spot itself may stand
             * in the way (a grave, a heap of stones) */
            bool at_goal = dg < 3.0f || dist2d(an.pos, e.pos) < e.r + 2.5f;
            set_act(an, at_goal ? (crow ? AA_PECK : AA_SIT) : (crow ? AA_STAND : AA_SIT));
            if (at_goal) {
                if (dp < 3.0f || an.wait_t > 90.0f) { an.state = AS_IDLE; an.job_t = 300.0f; an.flags |= AF_LED; if (dp < 3.0f) ++n_led; }
                else if ((int)(an.wait_t * 0.25f) != (int)((an.wait_t - dt) * 0.25f)) sound_at(crow ? "crow" : "cat", an.pos, 0.5f);
            } else if (dp < 9.0f && an.wait_t > 0.5f) {
                /* on, after a look back; a cat at a shut door waits by it
                 * for the player to open it */
                an.phase = 0;
            } else if (an.wait_t > 40.0f) { an.state = AS_IDLE; an.job_t = 200.0f; }
        }
        return;
    }
    /* a new job? */
    if (an.job_t > 0 || an.state == AS_FLY || G.area != AREA_ISLAND || G.dlg.open) return;
    float reg = crow ? crow_regard() : cat_regard();
    bool fed = (an.flags & AF_FED) != 0;
    bool idle = progress_t > 360.0f;
    if (dp < 14.0f && (reg >= 6 || fed) && rv_hashf(rv_hash2((u32)a, (u32)G.played)) < 0.5f) {
        int h = lead_target(a);
        if (h >= 0) {
            an.state = AS_LEAD;
            an.lead_hs = (short)h;
            an.phase = 0;
            ++n_leads;
            TextCtx c;
            ctx_clear(&c, 0);
            if (!(an.flags & AF_LED)) animal_tell(a, "lead", &c, UI_INK);
            return;
        }
    }
    if (dp < 70.0f && an.brought < (crow ? 3 : 2) && ((idle && reg >= 0) || (fed && reg >= 10))) {
        int h = bring_target(a, crow);
        if (h >= 0) {
            an.state = AS_BRING;
            an.lead_hs = (short)h;
            an.phase = 0;
            if (crow) fly_to(an, ground_at(W.hs[h].pos, an.area), 8.0f), an.state = AS_BRING;
            return;
        }
    }
    an.job_t = 45.0f;
}

void update_animal(int a, float dt)
{
    Animal &an = A[a];
    const KindDef &K = KD[an.kind];
    an.pose.t += dt;
    an.t += dt;
    an.talk_t += dt;
    if (an.bark_t > 0) an.bark_t -= dt;
    /* the cat comes back */
    if (an.state == AS_DEAD) {
        an.dead_t += dt;
        if (an.role == AR_FAMILIAR && an.dead_t > 300.0f && dist2d(an.home, G.pos) > 30.0f) {
            an.state = AS_IDLE;
            an.flags |= AF_BACK;
            an.flags &= (u16)~AF_DEAD;
            an.pos = an.home;
        }
        return;
    }
    /* the hours they keep */
    bool on = when_now(K) && an.area == AREA_ISLAND;
    if (an.role == AR_OMEN) on = (night() || (frac_played() > 0.75f && dusk())) && !(an.flags & AF_SEEN);
    if (an.role == AR_OWNED && an.owner >= 0 && (G.npc[an.owner].flags & NF_DEAD)) on = on && true;
    if (an.carry >= 0 || an.state == AS_BRING || an.state == AS_LEAD) on = true;
    if (!on) {
        if (an.state != AS_AWAY && (dist2d(an.pos, G.pos) > 40.0f || G.area != an.area)) {
            an.state = AS_AWAY;
            an.flags &= (u16)~AF_ON;
        }
        if (an.state == AS_AWAY) return;
    } else if (an.state == AS_AWAY) {
        if (dist2d(an.home, G.pos) < 25.0f && G.area == an.area && an.kind != AN_BAT) return;   /* not while watched */
        an.state = AS_IDLE;
        an.pos = an.home;
        if (an.kind == AN_BAT) an.pos.y += 5.0f;
        an.flags |= AF_ON;
    }
    if (an.area != G.area) return;
    float dp = dist2d(an.pos, G.pos);
    /* far off: nothing much */
    if (dp > 80.0f && an.state != AS_BRING && an.state != AS_LEAD && an.state != AS_FLY) return;
    /* the call */
    an.snd_t -= dt;
    if (an.snd_t <= 0) {
        an.snd_t = K.snd_min + rv_hashf(rv_hash2((u32)a, (u32)G.played)) * (K.snd_max - K.snd_min + 0.01f);
        if (dp < 40.0f) {
            sound_at(K.sound, an.pos, 0.45f);
            if (an.state == AS_IDLE || an.state == AS_PERCH) set_act(an, AA_CALL);
        }
    }
    /* the player too near */
    float shy = K.shy * (G.run ? 1.6f : G.sneak ? 0.5f : 1.0f);
    if (an.role == AR_MESSENGER && crow_regard() >= 5) shy *= 0.4f;
    if (an.role == AR_FAMILIAR && cat_regard() >= 0) shy = 0;
    bool startled = dp < shy || (noise_t > 0 && dist2d(an.pos, noise_at) < 25.0f);
    if (an.state == AS_BRING || an.state == AS_LEAD) { update_job(a, dt); return; }
    if (an.role == AR_MESSENGER || an.role == AR_FAMILIAR) update_job(a, dt);
    if (an.state == AS_BRING || an.state == AS_LEAD) return;
    switch (an.kind) {
    case AN_BAT: {
        /* loops about home, never still */
        float ph = G.played * (0.7f + 0.13f * (float)(a % 5)) + (float)a;
        V3 c = an.home + v3(rv_sin(ph) * 6.0f + rv_sin(ph * 2.7f) * 1.5f, 0, rv_cos(ph * 1.3f) * 6.0f);
        float gy = W.ground(c + v3(0, 2, 0), an.area);
        c.y = gy + 4.0f + 1.5f * rv_sin(ph * 3.1f);
        V3 d = c - an.pos;
        an.pos = an.pos + d * clampf(dt * 2.5f, 0, 1);
        an.yaw = rv_atan2(d.x, d.z);
        set_act(an, AA_FLY);
        an.pose.phase += dt * 7.0f;
        an.pose.phase -= (float)(int)an.pose.phase;
        return;
    }
    case AN_GRIM: {
        if (an.state == AS_IDLE) an.state = AS_WATCH;
        an.yaw = turn_to(an.yaw, yaw_to(an.pos, G.pos), dt * 2.0f);
        set_act(an, AA_STAND);
        if (dp < 45.0f) an.t += dt; else an.t = 0;
        if (dp < 40.0f && !(an.flags & AF_TALKED)) {
            an.flags |= AF_TALKED;
            animal_tell(a, "seen", 0, UI_DIM);
        }
        if (dp < K.shy || an.t > 14.0f) { an.flags |= AF_SEEN; an.state = AS_AWAY; an.flags &= (u16)~AF_TALKED; sound_at("ghost_vanish", an.pos, 0.4f); }
        return;
    }
    default: break;
    }
    if (an.state == AS_FLY) {
        if (fly(an, dt)) {
            float gy = W.ground(an.pos + v3(0, 2, 0), an.area);
            an.state = an.pos.y > gy + 0.4f ? AS_PERCH : AS_IDLE;
            set_act(an, AA_STAND);
            an.think = 3.0f + rv_hashf((u32)a + (u32)G.played) * 6.0f;
            if (dist2d(an.pos, an.home) > 45.0f) an.home = an.pos;
        }
        return;
    }
    if (an.state == AS_MOB) {
        /* round the player's head, pecking */
        float ph = G.played * 3.0f + (float)a;
        an.to = G.pos + v3(rv_sin(ph) * 1.4f, 1.9f + 0.3f * rv_sin(ph * 2.0f), rv_cos(ph) * 1.4f);
        V3 d = an.to - an.pos;
        an.pos = an.pos + d * clampf(dt * 4.0f, 0, 1);
        an.yaw = rv_atan2(d.x, d.z);
        set_act(an, AA_FLY);
        an.pose.phase += dt * 4.5f;
        an.pose.phase -= (float)(int)an.pose.phase;
        an.think -= dt;
        if (an.think <= 0) {
            an.think = 2.5f + rv_hashf((u32)a ^ (u32)G.played);
            if (dist(an.pos, G.pos + v3(0, 1.6f, 0)) < 1.8f) { G.hp -= 0.35f; G.shake = 0.2f; }
        }
        if (an.t > 15.0f) { an.flags &= (u16)~AF_ANGRY; startle(a); }
        return;
    }
    if (an.kind == AN_OWL) {
        look_at_player(an, dt);
        if (an.state == AS_IDLE) {
            V3 p;
            if (perch_near(an.home, 25.0f, (u32)a, &p)) fly_to(an, p, 2.0f);
            else an.state = AS_PERCH;
        }
        if (startled && an.state == AS_PERCH && dp < 5.0f) startle(a);
        set_act(an, AA_STAND);
        return;
    }
    if (an.kind == AN_SWAN) {
        if (dp < K.shy) {
            an.yaw = turn_to(an.yaw, yaw_to(an.pos, G.pos), dt * 3.0f);
            set_act(an, AA_HISS);
            if (an.pose.t < dt * 1.5f) sound_at("swan_hiss", an.pos, 0.5f);
            return;
        }
        an.think -= dt;
        if (an.think <= 0 || dist2d(an.pos, an.to) < 0.3f) {
            an.think = 8.0f + rv_hashf((u32)a + (u32)G.played) * 10.0f;
            float ang = rv_hashf((u32)a * 7u + (u32)G.played) * RV_TAU;
            an.to = v3(W.T.pond_x, W.T.pond_y, W.T.pond_z) + fwd_of(ang) * W.T.pond_r * (0.2f + 0.5f * rv_hashf((u32)G.played));
        }
        walk(an, an.to, walk_speed(an.kind), dt);
        set_act(an, AA_SWIM);
        return;
    }
    /* the dog keeps to its owner and minds whom they mind */
    if (an.role == AR_OWNED && an.owner >= 0 && !(G.npc[an.owner].flags & NF_DEAD)) {
        const NpcRt &o = G.npc[an.owner];
        int att = npc_attitude(an.owner);
        if (o.area != an.area) { an.area = o.area; an.pos = o.pos; }
        if (dp < 9.0f && att == ATT_HOSTILE) {
            an.yaw = turn_to(an.yaw, yaw_to(an.pos, G.pos), dt * 4.0f);
            set_act(an, AA_HISS);
            if (an.t > 4.0f) { an.t = 0; sound_at(rv_hashf((u32)G.played) < 0.5f ? "dog" : "dog_growl", an.pos, 0.6f); }
            return;
        }
        if (dp < 7.0f && att >= ATT_FRIENDLY && dp > 1.5f) {
            walk(an, G.pos, walk_speed(an.kind) * 1.6f, dt);
            set_act(an, AA_WALK);
            return;
        }
        V3 heel = o.pos + fwd_of(o.yaw + 2.2f) * 1.3f;
        if (dist2d(an.pos, heel) > 2.5f) {
            walk(an, heel, dist2d(an.pos, heel) > 8 ? run_speed(an.kind) : walk_speed(an.kind) * 1.5f, dt);
            set_act(an, dist2d(an.pos, heel) > 8 ? AA_RUN : AA_WALK);
        } else {
            an.think -= dt;
            if (an.think <= 0) { an.think = 6.0f + rv_hashf((u32)a + (u32)G.played) * 8.0f; set_act(an, ground_act(an.kind, (u32)a * 13u + (u32)G.played)); }
            if (dp < 8.0f) look_at_player(an, dt);
        }
        return;
    }
    /* the cat: its own way */
    if (an.role == AR_FAMILIAR) {
        float reg = cat_regard();
        if (dp < 3.0f && reg < -5) {
            an.yaw = turn_to(an.yaw, yaw_to(an.pos, G.pos), dt * 5.0f);
            set_act(an, AA_HISS);
            if (an.pose.t < dt * 1.5f) { sound_at("cat_hiss", an.pos, 0.5f); animal_tell(a, "hiss", 0, UI_DIM); }
            if (an.pose.t > 2.0f) startle(a);
            return;
        }
        if (reg >= 15 && dp > 3.0f && dp < 25.0f && an.state != AS_FLEE) {
            /* follows, at its own distance */
            walk(an, G.pos - norm(flat(G.pos - an.pos) + v3(0.01f, 0, 0)) * 1.8f, dp > 8 ? run_speed(an.kind) * 0.6f : walk_speed(an.kind), dt);
            set_act(an, dp > 8 ? AA_RUN : AA_WALK);
            return;
        }
        if (reg >= 0 && dp < 1.5f && !(an.flags & AF_ON) && an.state == AS_IDLE) {
            an.flags |= AF_ON;
            animal_tell(a, "rub", 0, UI_INK);
            sound_at("purr", an.pos, 0.4f);
        }
    }
    if (an.state == AS_FLEE) {
        bool done = walk(an, an.to, run_speed(an.kind), dt);
        set_act(an, an.kind == AN_TOAD ? AA_WALK : AA_RUN);
        if (an.kind == AN_HARE) an.to = an.to + v3(rv_sin(G.played * 6.0f), 0, 0) * dt * 3.0f;
        if (done) { an.state = AS_IDLE; an.think = 2.0f; if (dist2d(an.pos, an.home) > 30.0f) an.home = an.pos; }
        return;
    }
    if (startled && an.state != AS_WATCH) {
        if (an.kind == AN_HARE && an.pose.act != AA_SIT && an.state == AS_IDLE) { set_act(an, AA_SIT); an.state = AS_WATCH; an.t = 0; return; }
        startle(an.kind == AN_CROW || an.kind == AN_GULL || an.kind == AN_SHEEP ? -1 - a + a : a);
        if (an.kind == AN_CROW || an.kind == AN_GULL) startle_group(a);
        return;
    }
    if (an.state == AS_WATCH) {
        look_at_player(an, dt);
        if (an.kind == AN_HARE && an.t > 1.0f) { an.state = AS_IDLE; startle(a); }
        else if (an.t > 6.0f) an.state = AS_IDLE;
        return;
    }
    if (an.state == AS_PERCH) {
        an.think -= dt;
        if (dp < 20.0f) look_at_player(an, dt);
        if (an.think <= 0) {
            an.think = 6.0f + rv_hashf((u32)a + (u32)G.played) * 14.0f;
            if (rv_hashf((u32)a * 3u + (u32)G.played) < 0.3f) {
                V3 to;
                if (spot_near(an.home, 12.0f, (u32)a + (u32)G.played, &to, an.area) && dist2d(to, G.pos) > shy) fly_to(an, to, 2.0f);
            } else set_act(an, rv_hashf((u32)a ^ (u32)G.played) < 0.3f ? AA_CALL : AA_STAND);
        }
        return;
    }
    /* about home: a little way, then a pause */
    an.think -= dt;
    if (an.state == AS_MOVE) {
        bool done = walk(an, an.to, walk_speed(an.kind), dt);
        set_act(an, AA_WALK);
        if (done) { an.state = AS_IDLE; an.think = 2.0f + rv_hashf((u32)a + (u32)G.played) * 6.0f; set_act(an, ground_act(an.kind, (u32)a * 7u + (u32)G.played)); }
        return;
    }
    if (an.think <= 0) {
        u32 h = rv_hash3((u32)a, (u32)G.played, 5u);
        an.think = 3.0f + rv_hashf(h) * 7.0f;
        float f = rv_hashf(h ^ 0x55u);
        if (is_bird(an.kind) && f < 0.2f) {
            V3 p;
            if (perch_near(an.home, 25.0f, h, &p) && dist2d(p, G.pos) > shy) { fly_to(an, p, 2.5f); return; }
        }
        if (f < 0.55f) {
            float range = an.kind == AN_SHEEP ? 10.0f : an.kind == AN_CAT ? 12.0f : an.kind == AN_TOAD ? 2.0f : 5.0f;
            V3 to;
            if (spot_near(an.home, range, h, &to, an.area) && dist2d(to, G.pos) > shy) { an.to = to; an.state = AS_MOVE; return; }
        }
        set_act(an, ground_act(an.kind, h));
    }
}

}  // namespace

/* ------------------------------------------------------ the island's life */

namespace {

float trespass_t;
bool rats_gone;

const char *const HOMES = "cottage mansion witch_hut fisher_hut lighthouse hermitage boathouse windmill";

int place_here()
{
    if (G.area != AREA_ISLAND) return W.area[G.area].place;
    return game_place_at(G.pos);
}

/* two who meet pass on what they know; and word gets about anyway */
void gossip_update(float dt)
{
    for (int a = 0; a < S.nnpc; ++a) {
        if (!living(a) || P[a].gossip_t > 0 || (G.npc[a].flags & (NF_FOLLOW | NF_HIDDEN)) || !P[a].arrived) continue;
        for (int b = a + 1; b < S.nnpc; ++b) {
            if (!living(b) || P[b].gossip_t > 0 || (G.npc[b].flags & (NF_FOLLOW | NF_HIDDEN)) || G.npc[a].area != G.npc[b].area) continue;
            if (dist2d(G.npc[a].pos, G.npc[b].pos) > 3.5f) continue;
            if (G.dlg.open && (G.dlg.npc == a || G.dlg.npc == b)) continue;
            bool news = false;
            for (int d = 0; d < ndeeds; ++d) {
                u32 k = deeds[d].know;
                if (((k >> a) & 1u) != ((k >> b) & 1u)) news = true;
            }
            P[a].gossip_t = P[b].gossip_t = 120.0f;
            P[a].gossip_with = b;
            P[b].gossip_with = a;
            if (news) {
                tell(a, b);
                tell(b, a);
                ++n_gossip;
                if (G.area == G.npc[a].area && dist2d(G.npc[a].pos, G.pos) < 15.0f) {
                    TextCtx c;
                    ctx_clear(&c, 0);
                    c.subject = &S.npc[b].p;
                    bark(a, "gossip.tell", &c);
                }
            }
            break;
        }
    }
    gossip_clock += dt;
    if (gossip_clock < 75.0f) return;
    gossip_clock = 0;
    /* out of sight: one who knows something tells the nearest soul */
    u32 h = rv_hash2(S.ng.seed, (u32)G.played);
    for (int k = 0; k < S.nnpc; ++k) {
        int a = (int)((h + (u32)k) % (u32)S.nnpc);
        if (!living(a)) continue;
        bool knows = false;
        for (int d = 0; d < ndeeds; ++d) knows = knows || ((deeds[d].know >> a) & 1u);
        if (!knows) continue;
        /* the nearest who has not heard, or on an island this small anyone */
        int best = -1, any = -1, nany = 0;
        float bd = 150.0f;
        for (int b = 0; b < S.nnpc; ++b) {
            if (b == a || !living(b)) continue;
            bool news = false;
            for (int d = 0; d < ndeeds; ++d) news = news || (((deeds[d].know >> a) & 1u) && !((deeds[d].know >> b) & 1u));
            if (!news) continue;
            if (rv_hashf(h + (u32)b * 31u) * (float)(++nany) < 1.0f) any = b;
            float d = dist2d(G.npc[a].pos, G.npc[b].pos);
            if (G.npc[b].area == G.npc[a].area && d < bd) { bd = d; best = b; }
        }
        if (best < 0) best = any;
        if (best >= 0) { tell(a, best); ++n_gossip; break; }
    }
}

/* a lie found out: the player went where they were sent and found nothing */
void lies_update(float dt)
{
    int here = place_here();
    for (int i = 0; i < nlies; ++i) {
        Lie &l = lies[i];
        if (l.caught || (l.kind != LIE_PLACE && l.kind != LIE_DANGER)) continue;
        if (here != l.place) continue;
        l.t += dt;
        if (l.t < 25.0f) continue;
        l.caught = true;
        char nm[80];
        person_name(&S.npc[l.npc].p, nm, sizeof nm);
        if (l.kind == LIE_DANGER) {
            G.hp -= 1.0f;
            G.shake = 0.35f;
            snd_play("fall", 0.6f, 0, 1);
            game_messagef("The ground gives under you, and you only just keep your footing. There was never anything here. %s meant you harm.", nm);
        } else game_messagef("There is nothing here. %s sent you on a fool's errand.", nm);
        rep(M_INTELLECT, 0.3f);
    }
}

/* in someone's house, uninvited, and seen */
void trespass_update(float dt)
{
    trespass_t -= dt;
    if (trespass_t > 0) return;
    trespass_t = 1.0f;
    if (W.inside(G.pos + v3(0, 0.5f, 0), G.area) < 0 && G.area == AREA_ISLAND) return;
    int pl = place_here();
    if (pl < 0 || !rv_word_in(HOMES, W.place[pl].type)) return;
    for (int n = 0; n < S.nnpc; ++n) {
        if (S.npc[n].place != pl || !living(n) || !sees(n, G.pos)) continue;
        int a = npc_attitude(n);
        if (a >= ATT_AFFECTION) continue;
        bool minds = night() || a == ATT_HOSTILE || (a == ATT_NEUTRAL && P[n].manner == MN_SUSPICIOUS);
        if (!minds) continue;
        life_deed(D_TRESPASS, G.pos, -1);
        trespass_t = 90.0f;
        return;
    }
}

/* near the end the rats leave, as from a sinking ship */
void rats_update()
{
    if (rats_gone || frac_played() < 0.85f) return;
    rats_gone = true;
    bool told = false;
    for (int a = 0; a < nan; ++a) {
        Animal &an = A[a];
        if (an.kind != AN_RAT || an.state == AS_DEAD) continue;
        V3 to;
        if (!shore_near(an.pos, &to, (u32)a)) continue;
        an.home = to;
        an.to = to;
        an.state = AS_FLEE;
        if (!told && an.area == G.area && dist2d(an.pos, G.pos) < 30.0f) {
            told = true;
            animal_tell(a, "flee", 0, UI_DIM);
        }
    }
}

M4 animal_world(const Animal &an)
{
    return M4::translate(an.pos.x, an.pos.y, an.pos.z) * M4::rot_y(an.yaw);
}

float draw_range(int k)
{
    switch (k) {
    case AN_RAT: case AN_TOAD: return 28.0f;
    case AN_BAT: case AN_HARE: return 45.0f;
    case AN_SHEEP: case AN_SWAN: case AN_GRIM: return 80.0f;
    default: return 60.0f;
    }
}

bool animal_on(const Animal &an)
{
    return an.state != AS_AWAY && an.state != AS_DEAD && an.area == G.area;
}

/* a thing fit to feed it, and not one the story wants */
bool food_for(int k, int t)
{
    int def = S.thing[t].def;
    const ItemDef &d = item_def(def);
    bool food = d.kind == IK_FOOD || item_tag(def, "food") || item_tag(def, "fish") || item_tag(def, "bait");
    if (!food) return false;
    switch (k) {
    case AN_CAT: return item_tag(def, "fish") || item_tag(def, "meat") || item_tag(def, "milk") || d.kind == IK_FOOD;
    case AN_CROW: case AN_GULL: case AN_RAT: case AN_DOG: case AN_SWAN: case AN_SHEEP: case AN_HARE: return true;
    default: return false;
    }
}

/* the first thing carried fit to feed a kind, that the story does not need */
int food_carried(int k)
{
    for (int i = 0; i < G.ninv; ++i) {
        int t = G.inv[i];
        if (t >= 0 && food_for(k, t) && !game_thing_wanted(t)) return t;
    }
    return -1;
}

}  // namespace

void life_new()
{
    rv_memset(P, 0, sizeof P);
    rv_memset(deeds, 0, sizeof deeds);
    rv_memset(told_by, -1, sizeof told_by);
    rv_memset(lies, 0, sizeof lies);
    ndeeds = nlies = 0;
    progress_t = 0;
    gossip_clock = 0;
    path_budget = 2;
    n_barks = n_nudges = n_lies = n_brought = n_led = n_leads = n_gossip = 0;
    trespass_t = 3.0f;
    rats_gone = false;
    noise_t = 0;
    Rng r;
    r.seed(S.ng.seed, "life");
    for (int n = 0; n < S.nnpc; ++n) {
        PLife &L = P[n];
        L.cur = -1;
        /* home, until the hour's business takes them elsewhere: one with no
         * business at this hour (or none they may go off on, being wanted
         * by the story) would otherwise make for the middle of the island */
        choose_goal(n, true);
        L.gossip_with = -1;
        make_day(n, r);
        make_mind(n);
        L.manner = (u8)manner_of(n);
        int pat = S.npc[n].arch->geti("patience", -1);
        if (pat < 0) pat = L.manner == MN_WARM ? 4 : L.manner == MN_SUSPICIOUS ? 2 : 3;
        L.patience = (u8)rv_clamp(pat, 0, 6);
        L.remark_t = 10.0f + r.f() * 20.0f;
        L.gossip_t = r.f() * 60.0f;
        L.talk_t = 1000.0f;
    }
    /* everyone begins where their day has them at this hour: at the altar,
     * by a grave, on the shore, over a drink, out walking; only those whose
     * hour is spent at home begin there, in it or about it */
    for (int n = 0; n < S.nnpc; ++n) {
        NpcRt &rt = G.npc[n];
        if (n == S.open_npc || (rt.flags & (NF_DEAD | NF_FOLLOW | NF_WAIT))) continue;
        PLife &L = P[n];
        int hn = haunt_now(n);
        if (hn < 0) continue;
        const Haunt &h = L.haunt[hn];
        if (story_bound(n) && (h.where == WH_ISLAND || (h.area == S.npc[n].area && dist2d(h.pos, S.npc[n].home_pos) > 110.0f))) continue;
        if (h.where == WH_HOME) continue;
        L.cur = hn;
        choose_goal(n, true);
        V3 at = L.goal;
        if (h.where == WH_ISLAND) {
            /* on the way there, not at its door */
            float a = r.f(0, RV_TAU), d = r.f(4.0f, 12.0f);
            V3 q = on_ground(at + fwd_of(a) * d, AREA_ISLAND);
            if (!W.blocked(q, 0.4f, AREA_ISLAND) && !W.deep_water(q, AREA_ISLAND) && W.inside(q + v3(0, 0.5f, 0), AREA_ISLAND, 0) < 0) at = q;
        }
        int area = h.where == WH_WANDER || h.where == WH_ISLAND ? (int)rt.area : (int)h.area;
        if (W.blocked(at, 0.3f, (u8)area) && !L.goal_seat) continue;
        rt.area = (u8)area;
        rt.pos = rt.dest = at;
        rt.yaw = L.goal_yaw;
        L.arrived = true;
        L.npath = 0;
        L.want_path = false;
    }
    if (!built) { animals_build(G.quality.detail); built = true; }
    spawn_animals();
}

void life_free()
{
    nan = 0;
    ndeeds = nlies = 0;
    if (built) { animals_free(); built = false; }
}

void life_update(float dt)
{
    if (!G.active || G.over) return;
    path_budget = 2;
    progress_t += dt;
    if (noise_t > 0) noise_t -= dt;
    gossip_update(dt);
    lies_update(dt);
    trespass_update(dt);
    rats_update();
    for (int a = 0; a < nan; ++a) update_animal(a, dt);
}

void life_draw()
{
    for (int a = 0; a < nan; ++a) {
        const Animal &an = A[a];
        if (!animal_on(an)) continue;
        float d = dist(an.pos, G.cam_eye);
        if (d > draw_range(an.kind)) continue;
        if (game_dark_here() && dist(an.pos, G.pos) > 3.0f) continue;
        M4 m = animal_world(an);
        float tint[4] = {0.8f, 0.85f, 1.0f, 0.75f};
        bool grim = an.kind == AN_GRIM;
        if (grim) {
            /* fades in and out at the edge of seeing */
            float k = clampf(an.t * 0.5f, 0, 1) * (an.t > 12.0f ? clampf(14.0f - an.t, 0, 1) : 1.0f);
            tint[3] = 0.2f + 0.6f * k;
        }
        animal_draw(an.kind, an.var, m, an.pose, grim ? RV_BLEND : 0, grim ? tint : 0);
        if (an.carry >= 0) {
            Model *md = model_get(item_def(S.thing[an.carry].def).model);
            if (md) {
                float sc = 0.12f / rv_max(0.05f, md->radius);
                M4 mm = animal_mouth(an.kind, m, an.pose) * M4::scale(sc, sc, sc);
                md->g.draw(&mm, 0);
            }
        }
    }
}

/* --------------------------------------------------------- animals: acting */

void life_shadows(MB &b)
{
    /* rx across the body, rz along it */
    static const float SZ[AN_COUNT][2] = {
        {0.11f, 0.2f}, {0.13f, 0.3f}, {0.1f, 0.06f}, {0.06f, 0.15f}, {0.1f, 0.12f}, {0.12f, 0.22f},
        {0.32f, 0.55f}, {0.17f, 0.42f}, {0.1f, 0.22f}, {0.07f, 0.08f}, {0.2f, 0.38f}, {0, 0}};
    for (int a = 0; a < nan; ++a) {
        const Animal &an = A[a];
        if (!animal_on(an) || an.kind == AN_GRIM) continue;   /* the grim casts none */
        if (dist(an.pos, G.cam_eye) > rv_min(40.0f, draw_range(an.kind))) continue;
        if (game_dark_here() && dist(an.pos, G.pos) > 3.0f) continue;
        if (an.kind == AN_SWAN && W.T.has_pond && dist2d(an.pos, v3(W.T.pond_x, 0, W.T.pond_z)) < W.T.pond_r) continue;
        shadow_under(b, an.pos, an.area, SZ[an.kind][0], SZ[an.kind][1], an.yaw, 0.3f);
    }
}

V3 life_animal_pos(int a)
{
    a -= ANIMAL_BASE;
    if (a < 0 || a >= nan) return G.pos;
    return A[a].pos;
}

bool life_animal_live(int a)
{
    a -= ANIMAL_BASE;
    return a >= 0 && a < nan && animal_on(A[a]);
}

const char *life_animal_label(int a, char *buf, int cap)
{
    a -= ANIMAL_BASE;
    if (a < 0 || a >= nan) { rv_strcpy(buf, "", cap); return buf; }
    const Animal &an = A[a];
    const char *lab = KD[an.kind].rec ? KD[an.kind].rec->get("label") : 0;
    if (an.role == AR_OWNED && an.owner >= 0) {
        char nm[80];
        rv_fmt(buf, cap, "%s's dog", person_name(&S.npc[an.owner].p, nm, sizeof nm));
        return buf;
    }
    if (lab) { rv_strcpy(buf, lab, cap); return buf; }
    static const char *const DEF[AN_COUNT] = {"a crow", "the black cat", "a bat", "a rat", "an owl", "a gull", "a sheep",
                                              "a dog", "a hare", "a toad", "a swan", "a great black dog"};
    rv_strcpy(buf, DEF[an.kind], cap);
    return buf;
}

int life_animal_verbs(int a, int *out, int cap)
{
    a -= ANIMAL_BASE;
    if (a < 0 || a >= nan || cap < 3) return 0;
    const Animal &an = A[a];
    int k = 0;
    if (an.role == AR_MESSENGER || an.role == AR_FAMILIAR || an.kind == AN_DOG) out[k++] = V_TALK;
    out[k++] = V_LOOK;
    if ((an.kind == AN_CAT || an.kind == AN_DOG) && k < cap) out[k++] = V_PET;
    if (food_carried(an.kind) >= 0 && k < cap) out[k++] = V_FEED;
    if (k < cap) out[k++] = V_ATTACK;
    return k;
}

int life_pick(V3 o, V3 d, float maxd, float *t)
{
    int best = -1;
    float bt = maxd;
    for (int a = 0; a < nan; ++a) {
        const Animal &an = A[a];
        if (!animal_on(an) || dist(an.pos, o) > maxd + 2.0f) continue;
        float h = animal_height(an.kind), l = animal_length(an.kind);
        float r = rv_max(0.5f, rv_max(h, l) * 0.6f);
        V3 c = an.pos + v3(0, h * 0.5f, 0);
        V3 oc = o - c;
        float b = dot(oc, d), cc = dot(oc, oc) - r * r;
        float disc = b * b - cc;
        if (disc < 0) continue;
        float tt = -b - rv_sqrt(disc);
        if (tt < 0) tt = 0;
        if (tt < bt) { bt = tt; best = a; }
    }
    if (best >= 0 && t) *t = bt;
    return best >= 0 ? best + ANIMAL_BASE : -1;
}

void life_animal_act(int id, int verb, int thing)
{
    int a = id - ANIMAL_BASE;
    if (a < 0 || a >= nan || !animal_on(A[a])) return;
    Animal &an = A[a];
    const int k = an.kind;
    char lab[80];
    life_animal_label(id, lab, sizeof lab);
    TextCtx c;
    ctx_clear(&c, 0);
    float dp = dist2d(an.pos, G.pos);
    if (verb == V_FEED) {
        thing = food_carried(k);
        if (thing < 0) { game_message("You have nothing it would eat.", UI_DIM); return; }
        verb = V_USE;
    }
    switch (verb) {
    case V_PET: {
        char cap[80];
        rv_strcpy(cap, lab, sizeof cap);
        if (cap[0] >= 'a' && cap[0] <= 'z') cap[0] = (char)(cap[0] - 32);
        bool fed = (an.flags & AF_FED) != 0;
        bool wary = (an.flags & AF_SHY) && !fed && an.role != AR_FAMILIAR && an.role != AR_MESSENGER;
        if (k == AN_CAT && cat_regard() < -10 && !fed) wary = true;
        if (k == AN_DOG && an.owner >= 0 && npc_attitude(an.owner) == ATT_HOSTILE && !fed) {
            set_act(an, AA_HISS);
            sound_at("dog_growl", an.pos, 0.6f);
            animal_tell(a, "growl", 0, UI_DIM);
            if (wary) startle(a);      /* and backs off, still growling */
            return;
        }
        if (wary && !(k == AN_CAT && cat_regard() < -10)) {
            /* the beasts' friend, or a kind enough hand, is let near */
            bool calm = stand_level(G.stand[FA_BEASTS]) >= 5 ||
                        (trait_lv(M_KINDNESS) >= 2 && trait_check(M_KINDNESS, 14, rv_hash2((u32)a * 29u + 5u, (u32)an.var), true));
            if (calm) { wary = false; game_message("It hesitates, and then it lets you.", UI_INK); }
        }
        if (wary) {
            /* off it goes, before the hand is near */
            sound_at(k == AN_CAT ? "cat" : "dog", an.pos, 0.25f);
            animal_tell(a, "shy", 0, UI_DIM);
            startle(a);
            return;
        }
        if (dp > 2.4f) { game_messagef("%s is out of reach.", cap); return; }
        an.yaw = yaw_to(an.pos, G.pos);
        set_act(an, k == AN_CAT ? AA_SIT : (an.var & 1) ? AA_LIE : AA_SIT);
        an.state = AS_IDLE;
        an.think = 6.0f;
        sound_at(k == AN_CAT ? "purr" : "dog", an.pos, 0.4f);
        animal_tell(a, "pet", 0, UI_INK);
        if (!(an.flags & AF_PETTED)) {
            an.flags |= AF_PETTED;
            if (k == AN_CAT) cat_mood += 6.0f;
            rep(M_KINDNESS, 0.3f);
            fame(FA_BEASTS, 1.0f);
            if (an.owner < 0) fame(FA_WILD, 0.3f);
            life_deed(D_KINDNESS, an.pos, an.owner >= 0 ? an.owner : -1);
        }
        return;
    }
    case V_LOOK: {
        if (an.role == AR_FAMILIAR && (an.flags & AF_BACK)) {
            an.flags &= (u16)~AF_BACK;
            animal_tell(a, "nine", 0, UI_GOLD);
            return;
        }
        c.seed = rv_hash2((u32)a, (u32)an.var);
        const char *s = animal_line(k, "look", &c);
        char cap[80];
        rv_strcpy(cap, lab, sizeof cap);
        if (cap[0] >= 'a' && cap[0] <= 'z') cap[0] = (char)(cap[0] - 32);
        game_message(s ? s : g_frame.fmt("%s.", cap), UI_INK);
        if (an.role == AR_OMEN) an.t = rv_max(an.t, 10.0f);
        rep(M_CURIOSITY, 0.05f);
        return;
    }
    case V_TALK: {
        if (can_talk(a)) { animal_speak(a); if (an.bark) game_message(an.bark, UI_GOLD); return; }
        if (k == AN_CAT) {
            if (cat_regard() < 0) { set_act(an, AA_HISS); sound_at("cat_hiss", an.pos, 0.5f); animal_tell(a, "hiss", 0, UI_DIM); }
            else { set_act(an, AA_SIT); sound_at("cat", an.pos, 0.5f); animal_tell(a, "rub", 0, UI_INK); }
            return;
        }
        if (k == AN_CROW) {
            sound_at("crow", an.pos, 0.6f);
            set_act(an, AA_CALL);
            game_message("The crow cocks its head at you and says nothing a person could make out. Not yet.", UI_INK);
            rep(M_CURIOSITY, 0.1f);
            return;
        }
        if (k == AN_DOG) {
            int att = an.owner >= 0 ? npc_attitude(an.owner) : ATT_NEUTRAL;
            bool good = att >= ATT_FRIENDLY || (an.flags & AF_FED);
            set_act(an, good ? AA_STAND : AA_HISS);
            sound_at(good ? "dog" : "dog_growl", an.pos, 0.5f);
            animal_tell(a, good ? "wag" : "growl", 0, UI_INK);
            return;
        }
        game_messagef("You speak to %s. It pays you no mind.", lab);
        return;
    }
    case V_USE: {
        if (thing < 0 || !game_has_thing(thing)) return;
        if (dp > 9.0f) { game_message("Too far off to reach.", UI_DIM); return; }
        int def = S.thing[thing].def;
        bool wanted = game_thing_wanted(thing);
        bool feed = food_for(k, thing);
        bool bright = (k == AN_CROW) && shiny(thing);
        if (wanted && (feed || bright)) {
            game_messagef("You may yet need %s.", thing_name(thing));
            return;
        }
        if (feed || bright) {
            c.item = thing_name(thing);
            game_spend(thing);
            an.flags |= AF_FED;
            if (k == AN_CROW) { crow_mood += bright ? 25.0f : 15.0f; an.job_t = rv_min(an.job_t, 30.0f); }
            if (k == AN_CAT) { cat_mood += 25.0f; an.job_t = rv_min(an.job_t, 40.0f); sound_at("purr", an.pos, 0.5f); }
            game_messagef("You hold out %s. %s", thing_name(thing),
                          k == AN_CROW ? (bright ? "The crow takes it with a quick, careful beak and looks at you anew." : "The crow snatches it and gulps it down, watching you all the while.")
                          : k == AN_CAT ? "The cat eats, slowly and with dignity, then looks up at you as if you were worth considering."
                          : k == AN_DOG ? "The dog wolfs it down and thumps its tail."
                          : "It is taken, warily.");
            set_act(an, k == AN_CAT ? AA_SIT : AA_PECK);
            an.state = AS_IDLE;
            an.think = 4.0f;
            life_deed(D_KINDNESS, an.pos, an.owner >= 0 ? an.owner : -1);
            rep(M_KINDNESS, 0.5f);
            rep(M_MERCY, 0.2f);
            fame(FA_BEASTS, 2.0f);
            if (an.owner < 0) fame(FA_WILD, 1.0f);
            if ((k == AN_CAT || k == AN_DOG) && (an.flags & AF_SHY)) animal_tell(a, "fed", 0, UI_INK);
            if (can_talk(a)) animal_speak(a);
            return;
        }
        (void)def;
        game_messagef("%s has no use for %s.", lab, thing_name(thing));
        return;
    }
    case V_ATTACK: {
        life_deed(D_CRUELTY, an.pos, an.owner >= 0 ? an.owner : -1);
        rep(M_KINDNESS, -1.0f);
        rep(M_STRENGTH, 0.2f);
        G.pose.act = ACT_PUNCH;
        G.pose.t = 0;
        noise_t = 2.0f;
        noise_at = an.pos;
        if (k == AN_GRIM) {
            G.hp -= 1.0f;
            game_message("Your hand passes through it as through cold water. The chill stays in your bones.", UI_DIM);
            an.flags |= AF_SEEN;
            an.state = AS_AWAY;
            return;
        }
        if (k == AN_CROW) {
            crow_mood -= 40.0f;
            game_message("The crow is up before your hand is near. Then they all are, and they are angry.", UI_DIM);
            for (int b = 0; b < nan; ++b)
                if (A[b].kind == AN_CROW && (A[b].group == an.group || dist2d(A[b].pos, G.pos) < 25.0f) && animal_on(A[b])) {
                    A[b].state = AS_MOB;
                    A[b].t = 0;
                    A[b].think = 1.5f;
                    A[b].flags |= AF_ANGRY;
                }
            sound_at("crow_mob", an.pos, 0.8f);
            animal_tell(a, "mob", 0, UI_DIM);
            return;
        }
        if (k == AN_CAT) {
            cat_mood -= 50.0f;
            if (dp < 1.8f && G.held >= 0 && item_def(S.thing[G.held].def).kind == IK_WEAPON) {
                an.state = AS_DEAD;
                an.flags |= AF_DEAD;
                an.dead_t = 0;
                game_message("The cat lies still. Somewhere, you are sure, something has noted it.", UI_DIM);
                return;
            }
            set_act(an, AA_HISS);
            sound_at("cat_hiss", an.pos, 0.6f);
            game_message("The cat is not there when your blow lands. It watches you from further off, and will remember.", UI_DIM);
            startle(a);
            return;
        }
        if (k == AN_DOG) {
            G.hp -= 1.5f;
            G.shake = 0.3f;
            sound_at("dog_growl", an.pos, 0.8f);
            game_message("The dog bites, hard, and backs off snarling.", UI_DIM);
            startle(a);
            return;
        }
        if (k == AN_SWAN) {
            G.hp -= 0.5f;
            sound_at("swan_hiss", an.pos, 0.8f);
            game_message("The swan comes at you, hissing, all wings and fury. You retreat.", UI_DIM);
            return;
        }
        if ((k == AN_RAT || k == AN_TOAD) && dp < 1.8f) {
            an.state = AS_DEAD;
            an.flags |= AF_DEAD;
            game_messagef("You kill %s. It was not much of a fight.", lab);
            return;
        }
        if (is_bird(k)) startle(a);
        else startle(a);
        game_messagef("%s is too quick for you.", lab);
        return;
    }
    default: break;
    }
}

int life_barks(V3 *pos, const char **text, float *alpha, int cap)
{
    int n = 0;
    for (int a = 0; a < nan && n < cap; ++a) {
        const Animal &an = A[a];
        if (an.bark_t <= 0 || !an.bark || !animal_on(an) || dist(an.pos, G.pos) > 22.0f) continue;
        pos[n] = an.pos + v3(0, animal_height(an.kind) + 0.35f, 0);
        text[n] = an.bark;
        alpha[n] = clampf(an.bark_t, 0, 1);
        ++n;
    }
    return n;
}

/* ------------------------------------------------------------ saving */

namespace {

struct Blob {
    u8 *p;
    const u8 *q;
    int n, cap;
    bool bad;
    void put(const void *v, int len)
    {
        if (n + len > cap) { bad = true; return; }
        if (p) rv_memcpy(p + n, v, (u32)len);
        n += len;
    }
    void get(void *v, int len)
    {
        if (n + len > cap) { bad = true; rv_memset(v, 0, (u32)len); return; }
        rv_memcpy(v, q + n, (u32)len);
        n += len;
    }
};

}  // namespace

int life_save(u8 *out, int cap)
{
    Blob b;
    b.p = out; b.q = 0; b.n = 0; b.cap = cap; b.bad = false;
    u32 magic = 0x4c494645u;   /* LIFE */
    b.put(&magic, 4);
    b.put(&progress_t, 4);
    b.put(&crow_mood, 4);
    b.put(&cat_mood, 4);
    u8 rg = rats_gone;
    b.put(&rg, 1);
    int nn = S.nnpc;
    b.put(&nn, 4);
    for (int i = 0; i < nn; ++i) {
        b.put(&P[i].annoy, 4);
        b.put(&P[i].sulk_t, 4);
        b.put(&P[i].nudge_t, 4);
    }
    b.put(&ndeeds, 4);
    for (int d = 0; d < ndeeds; ++d) { b.put(&deeds[d], sizeof deeds[d]); b.put(told_by[d], sizeof told_by[d]); }
    b.put(&nlies, 4);
    for (int i = 0; i < nlies; ++i) b.put(&lies[i], sizeof lies[i]);
    b.put(&nan, 4);
    for (int a = 0; a < nan; ++a) {
        const Animal &an = A[a];
        u8 st = an.state == AS_DEAD ? 1 : 0;
        b.put(&st, 1);
        b.put(&an.flags, 2);
        b.put(&an.home, sizeof an.home);
        b.put(&an.dead_t, 4);
    }
    return b.bad ? -1 : b.n;
}

bool life_load(const u8 *in, int len)
{
    Blob b;
    b.p = 0; b.q = in; b.n = 0; b.cap = len; b.bad = false;
    u32 magic = 0;
    b.get(&magic, 4);
    if (magic != 0x4c494645u) return false;
    b.get(&progress_t, 4);
    b.get(&crow_mood, 4);
    b.get(&cat_mood, 4);
    u8 rg = 0;
    b.get(&rg, 1);
    rats_gone = rg != 0;
    int nn = 0;
    b.get(&nn, 4);
    if (nn != S.nnpc) return false;
    for (int i = 0; i < nn; ++i) {
        b.get(&P[i].annoy, 4);
        b.get(&P[i].sulk_t, 4);
        b.get(&P[i].nudge_t, 4);
    }
    b.get(&ndeeds, 4);
    if (ndeeds < 0 || ndeeds > MAX_DEEDS) { ndeeds = 0; return false; }
    for (int d = 0; d < ndeeds; ++d) { b.get(&deeds[d], sizeof deeds[d]); b.get(told_by[d], sizeof told_by[d]); }
    b.get(&nlies, 4);
    if (nlies < 0 || nlies > MAX_LIES) { nlies = 0; return false; }
    for (int i = 0; i < nlies; ++i) b.get(&lies[i], sizeof lies[i]);
    int na = 0;
    b.get(&na, 4);
    if (na != nan) return false;
    for (int a = 0; a < nan; ++a) {
        Animal &an = A[a];
        u8 st = 0;
        b.get(&st, 1);
        b.get(&an.flags, 2);
        b.get(&an.home, sizeof an.home);
        b.get(&an.dead_t, 4);
        an.carry = an.carry_hs = -1;
        an.pos = an.home;
        an.state = st ? AS_DEAD : AS_IDLE;
    }
    /* anything a bird was carrying when the game was saved is where it fell */
    for (int h = G.base_nhs; h < W.nhs; ++h) {
        Hotspot &e = W.hs[h];
        int t = e.contents[0];
        if (e.kind != HS_ITEM || !(e.flags & HF_TAKEN) || t < 0) continue;
        if (S.thing[t].where != IN_HS || S.thing[t].at != h) continue;
        e.flags &= (u16)~HF_TAKEN;
        e.pos.y = W.ground(e.pos + v3(0, 2.0f, 0), e.area) + 0.25f;
    }
    return !b.bad;
}

void life_stats(LifeStats *st)
{
    rv_memset(st, 0, sizeof *st);
    st->familiar_id = -1;
    for (int a = 0; a < nan; ++a) {
        const Animal &an = A[a];
        ++st->animals[an.kind];
        if (an.role == AR_FAMILIAR && st->familiar_id < 0) st->familiar_id = ANIMAL_BASE + a;
        if (an.role == AR_MESSENGER) ++st->messenger;
        if (an.role == AR_FAMILIAR) ++st->familiar;
        if (an.state == AS_AWAY || an.state == AS_DEAD) continue;
        ++st->animals_out[an.kind];
        bool nanpos = !(an.pos.x == an.pos.x) || !(an.pos.y == an.pos.y) || !(an.pos.z == an.pos.z);
        float g = nanpos ? 0 : W.ground(an.pos + v3(0, 0.3f, 0), an.area);
        bool sea = an.area == AREA_ISLAND && !nanpos && W.T.height(an.pos.x, an.pos.z) < -0.2f && an.kind != AN_SWAN &&
                   an.kind != AN_GULL && an.kind != AN_BAT && an.state != AS_FLY && an.state != AS_MOB;
        if (nanpos || sea || an.pos.y < g - 0.5f) ++st->animals_bad;
    }
    for (int n = 0; n < S.nnpc; ++n) {
        if (!living(n) || (G.npc[n].flags & (NF_HIDDEN | NF_FOLLOW | NF_WAIT))) continue;
        ++st->people;
        const PLife &L = P[n];
        if (L.arrived) {
            ++st->at_haunt;
            if (dist2d(G.npc[n].pos, L.goal) > 4.0f && G.npc[n].area == (L.cur >= 0 ? L.haunt[L.cur].area : S.npc[n].area)) ++st->people_far;
        } else ++st->moving;
        if (!L.goal_seat || !L.arrived) {
            V3 q = G.npc[n].pos;
            if (W.blocked(q, 0.15f, G.npc[n].area)) ++st->people_bad;
        }
    }
    st->deeds = ndeeds;
    for (int d = 0; d < ndeeds; ++d)
        for (int n = 0; n < S.nnpc; ++n) st->known += (deeds[d].know >> n) & 1u;
    st->lies = nlies;
    for (int i = 0; i < nlies; ++i) st->lies_caught += lies[i].caught;
    st->barks = n_barks;
    st->nudges = n_nudges;
    st->lies_told = n_lies;
    st->brought = n_brought;
    st->led = n_led;
    st->leads = n_leads;
    st->gossip = n_gossip;
}

void life_dev_animal(int id, int *state, int *phase, float *to_dist, float *goal_dist, float *wait)
{
    int a = id - ANIMAL_BASE;
    *state = *phase = -1;
    *to_dist = *goal_dist = *wait = 0;
    if (a < 0 || a >= nan) return;
    const Animal &an = A[a];
    *state = an.state;
    *phase = an.phase;
    *to_dist = dist2d(an.pos, an.to);
    *wait = an.wait_t;
    if (an.lead_hs >= 0 && an.lead_hs < W.nhs) {
        const Hotspot &e = W.hs[an.lead_hs];
        *goal_dist = dist2d(an.pos, e.pos + fwd_of(e.yaw) * (e.r + 0.6f));
    }
}

int life_dev_pet(int i, int what, bool *wary)
{
    int seen = 0, a = -1;
    for (int k = 0; k < nan && a < 0; ++k)
        if ((A[k].kind == AN_CAT || A[k].kind == AN_DOG) && A[k].state != AS_DEAD && seen++ == i) a = k;
    *wary = false;
    if (a < 0) return -1;
    Animal &an = A[a];
    if (an.state == AS_AWAY || an.state == AS_FLEE) { an.state = AS_IDLE; an.pos = an.home; }
    *wary = (an.flags & AF_SHY) && !(an.flags & AF_FED) && an.role != AR_FAMILIAR && an.role != AR_MESSENGER;
    bool placed = false;
    for (int k = 0; k < 16 && !placed; ++k) {
        V3 p = an.pos + fwd_of((float)k * (RV_TAU / 16.0f)) * 1.0f;
        p.y = W.ground(p + v3(0, 1.5f, 0), an.area);
        if (W.blocked(p, 0.3f, an.area)) continue;
        G.area = an.area;
        G.pos = p;
        G.yaw = yaw_to(p, an.pos);
        placed = true;
    }
    if (!placed) { G.area = an.area; G.pos = an.pos + v3(0.8f, 0, 0); }
    u16 was = an.flags;
    if (what == 1) {
        int f = -1;
        for (int t = 0; t < S.nthing && f < 0; ++t)
            if (S.thing[t].where != IN_INV && food_for(an.kind, t) && !game_thing_wanted(t)) f = t;
        if (f < 0) return 4;
        game_dev_hold(f);
        life_animal_act(ANIMAL_BASE + a, V_FEED, -1);
        return (an.flags & AF_FED) && !(was & AF_FED) ? 3 : 0;
    }
    life_animal_act(ANIMAL_BASE + a, V_PET, -1);
    if (an.state == AS_FLEE) return 2;
    return (an.flags & AF_PETTED) && !(was & AF_PETTED) ? 1 : 0;
}

bool life_dev_near(int kind, int i)
{
    V3 at;
    int ar;
    if (kind < 0) {
        int seen = 0, n = -1;
        for (int k = 0; k < S.nnpc && n < 0; ++k)
            if ((kind == -2 ? is_ghost(k) && !(G.npc[k].flags & (NF_HIDDEN | NF_DEAD)) : present(k)) && seen++ == i) n = k;
        if (n < 0) return false;
        at = G.npc[n].pos;
        ar = G.npc[n].area;
    } else {
        int seen = 0, a = -1;
        for (int k = 0; k < nan && a < 0; ++k)
            if (A[k].kind == kind && seen++ == i) a = k;
        if (a < 0) return false;
        Animal &an = A[a];
        if (an.state == AS_AWAY) { an.state = AS_IDLE; an.pos = an.home; }
        at = an.pos;
        ar = an.area;
    }
    for (int k = 0; k < 16; ++k) {
        float ang = (float)k * (RV_TAU / 16.0f);
        V3 p = at + fwd_of(ang) * (kind == -2 ? 4.0f : kind < 0 ? 2.0f : 5.0f);
        p.y = W.ground(p + v3(0, 1.5f, 0), ar);
        if (W.blocked(p, 0.34f, ar) || (ar == AREA_ISLAND && W.T.height(p.x, p.z) < 0.1f)) continue;
        G.area = ar;
        G.pos = p;
        G.yaw = yaw_to(p, at);
        G.cam_yaw = G.yaw + RV_PI;
        G.cam_dist = 6.0f;
        G.cam_pitch = 0.25f;
        G.npath = 0;
        G.popup = POP_NONE;
        G.dlg.open = false;
        return true;
    }
    return false;
}

const char *life_line(int n, const char *key, TextCtx *c)
{
    if (n < 0 || n >= S.nnpc) return 0;
    return person_line(n, key, c);
}

int life_eyes(V3 at, int except)
{
    int eyes = 0;
    for (int n = 0; n < S.nnpc; ++n)
        if (n != except && !(G.npc[n].flags & NF_DEAD) && sees(n, at)) ++eyes;
    return eyes;
}

int life_inquire(int n, float radius)
{
    if (n < 0 || n >= S.nnpc || !present(n)) return 0;
    int got = 0;
    const NpcRt &r = G.npc[n];
    for (int k = 0; k < S.nnpc; ++k) {
        if (k == n || !present(k) || G.npc[k].area != r.area || dist(G.npc[k].pos, r.pos) > radius) continue;
        for (int d = 0; d < ndeeds; ++d)
            if ((deeds[d].know & (1u << k)) && !(deeds[d].know & (1u << n))) { learn(n, d, k); ++got; }
    }
    return got;
}

int life_worst_known(int n, int *victim)
{
    /* how grave each deed is, to the law */
    static const int GRAVE[D_COUNT] = {3, 4, 3, 5, 6, 1, 2, 1, 4, 0, 0, 2};
    int best = -1, bg = 0, bv = -1;
    for (int d = 0; d < ndeeds; ++d) {
        if (!(deeds[d].know & (1u << n))) continue;
        int k = deeds[d].kind, g = k < D_COUNT ? GRAVE[k] : 0;
        if (g > bg) { bg = g; best = k; bv = deeds[d].victim; }
    }
    if (victim) *victim = bv;
    return best;
}

void life_seek(int n, float secs)
{
    if (n < 0 || n >= S.nnpc) return;
    P[n].approach_t = rv_max(P[n].approach_t, secs);
}

void life_chase(int n, float secs)
{
    if (n < 0 || n >= S.nnpc) return;
    P[n].chase_t = rv_max(P[n].chase_t, secs);
}

void life_put(int n, V3 pos, int area)
{
    if (n < 0 || n >= S.nnpc) return;
    NpcRt &r = G.npc[n];
    r.pos = r.dest = pos;
    r.area = area;
    PLife &L = P[n];
    L.npath = L.ipath = 0;
    L.want_path = true;
    L.arrived = false;
    L.goal = pos;
}

