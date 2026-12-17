/* Revenant Risen: the game being played: the player and the camera, the
 * people of the island, the verbs, locks and puzzles, combat, the clock and
 * the catastrophe, and the endings.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_game.h"
#include "rv_input.h"
#include "rv_ui.h"
#include "rv_model.h"
#include "rv_audio.h"
#include "rv_life.h"
#include "rv_karma.h"
#include "rv_love.h"
#include "rv_visit.h"
#include <stdarg.h>

Game g_game;
Sky g_sky;

void open_riddle(int riddle, int npc, int h);

namespace {

Game &G = g_game;
Story &S = g_story;
World &W = g_world_data;

const float REACH = 1.9f;
const float WALK = 2.7f, RUN = 5.2f, SNEAK = 1.3f;
float cam_dt = 1.0f / 30.0f;    /* the last frame's time, for the camera's easing */

float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

void sfx(const char *id, float vol = 1.0f) { snd_play(id, vol, 0, 1); }
/* a sound from somewhere: quieter far off, to the side it is on */
void sfx_at(const char *id, V3 p, float vol)
{
    V3 d = flat(p - G.cam_eye);
    float l = len(d);
    V3 right = v3(rv_cos(G.cam_yaw), 0, -rv_sin(G.cam_yaw));
    float pan = l > 0.01f ? rv_clampf(dot(d, right) / l, -1, 1) * 0.8f : 0;
    snd_play(id, vol / (1.0f + len(flat(p - G.pos)) / 6.0f), pan, 1);
}

/* which building a thing is in (-1 out of doors); a thing set into a wall
 * (a chimney breast, a cupboard) counts as in the building whose room it
 * opens on */
int side_of(V3 tp, int h, int ar)
{
    int b = W.inside(tp + v3(0, 0.3f, 0), ar, 0);
    if (b >= 0 || h < 0) return b;
    int hb = W.hs[h].building;
    if (hb < 0 || hb >= W.nbld || W.bld[hb].nsec == 0) return -1;
    for (float r = 0.5f; r <= 1.3f; r += 0.4f)
        for (int k = 0; k < 8; ++k) {
            float a = k * (RV_TAU / 8.0f);
            if (W.inside(tp + v3(rv_sin(a) * r, 0.3f, rv_cos(a) * r), ar, 0) == hb) return hb;
        }
    return -1;
}

/* the player and tp on the same storey of building b (always so in a
 * building of one storey, or out of doors). A thing h is judged by its
 * foot: a picture hung high on a ground-floor wall is not upstairs. */
bool same_storey(int b, V3 tp, int h)
{
    float y = tp.y;
    if (h >= 0) y -= W.hs[h].h * 0.5f;
    return W.level(b, y) == W.level(b, G.pos.y);
}

/* Somewhere a walker can stand near tp (from `near` down to 0.6 m away),
 * clear of everything, on the same side of the walls as tp (in the same
 * building or out of doors), and as near `pref` as may be. */
bool stand_spot(V3 tp, float near, int ar, V3 pref, V3 *out, int bld)
{
    float best = 1e30f;
    bool found = false;
    for (float r = near; r >= 0.6f; r -= 0.35f)
        for (int k = 0; k < 16; ++k) {
            float a = k * (RV_TAU / 16.0f);
            V3 c = tp + v3(rv_sin(a), 0, rv_cos(a)) * r;
            c.y = W.ground(v3(c.x, tp.y + 0.8f, c.z), ar);
            /* indoors a thing high on a wall is reached from the floor under it */
            if (rv_fabs(c.y - tp.y) > (bld >= 0 ? 3.2f : 2.5f)) continue;
            if (W.inside(c + v3(0, 0.5f, 0), ar, 0) != bld) continue;
            if (W.blocked(c, 0.34f, ar)) continue;
            if (ar == AREA_ISLAND && W.deep_water(c, ar)) continue;
            float sc = dist2d(c, pref) + (near - r) * 0.5f;
            if (sc < best) { best = sc; *out = c; found = true; }
        }
    return found;
}

/* a line of a list, by the game's own wheel of chance */
u32 chance_seed;

/* the ambient sounds playing */
struct Amb {
    int surf, wind, rain, fire, crickets, stream, wash;
    float tick, oneshot;
    const char *tag;
    /* the sea and the wind rise and fall: their levels before that, and
     * how far through a wave or a gust they are */
    float surf_base, wind_base;
    bool storm;
    u32 rs;
    float wave_t, wave_len, wave_size;
    int set_left, to_set;
    float gust_t, gust_len, gust_peak, gust_wait, lull, lull_to, lull_wait;
    float surf_k, wash_k, wind_k;
    float hush;            /* 1 playing, down to 0 while the menu is up */
} amb = {-1, -1, -1, -1, -1, -1, -1, 0, 4, 0, 0, 0, false, 0x5eaf00du, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0.7f, 0.7f, 0, 0, 0, 0, 1.0f};
const char *list_line(const char *id)
{
    chance_seed = rv_hash32(chance_seed + 0x9e37u);
    const char *e = season_line(id, chance_seed);      /* the id.<season> lines among them */
    if (!e) return 0;
    TextCtx c;
    ctx_clear(&c, chance_seed);
    return text_frame(e, &c);
}

void say(const char *list, const char *fallback)
{
    const char *s = list_line(list);
    game_message(s ? s : fallback, UI_INK);
}

bool has_thing(int t)
{
    for (int i = 0; i < G.ninv; ++i)
        if (G.inv[i] == t) return true;
    return false;
}

int inv_index(int t)
{
    for (int i = 0; i < G.ninv; ++i)
        if (G.inv[i] == t) return i;
    return -1;
}

void step_done(int s);

/* a kind of thing the story spends: fitted, given, laid down or made into something */
bool used_up(int def)
{
    for (int s = 0; s < S.nstep; ++s) {
        const Step &st = S.step[s];
        int tm = st.tmpl;
        if (tm != T_ASSEMBLE && tm != T_SUMMON && tm != T_TRADE && tm != T_PAY && tm != T_GIVE_GHOST && tm != T_COMBINE &&
            tm != T_FILL)
            continue;
        if (st.need >= 0 && S.thing[st.need].def == def) return true;
        if (st.need2 >= 0 && S.thing[st.need2].def == def) return true;
    }
    return false;
}

/* taking something: from a grave, a church, or someone's house, it may be
 * seen; what the story needs taken is not held against the player */
void taking_seen(int h, int t)
{
    if (h < 0 || h >= G.base_nhs || game_thing_wanted(t)) return;
    const Hotspot &e = W.hs[h];
    int pl = e.place;
    if (pl < 0 || pl >= W.nplace) return;
    const char *ty = W.place[pl].type;
    if (e.kind == HS_ALTAR && e.sub && rv_streq(e.sub, "fairy")) {
        game_message("A small cold wind goes once round the ring.", UI_DIM);
        fame(FA_FAIRIES, -6.0f);
        return;
    }
    if (e.kind == HS_GRAVE || rv_word_in("crypt mausoleum", ty)) { life_deed(D_GRAVE, e.pos, -1); return; }
    if (e.kind == HS_ALTAR || (rv_word_in("church chapel abbey ruined_church", ty) && e.building >= 0)) {
        life_deed(D_DESECRATE, e.pos, -1);
        return;
    }
    if (e.building < 0 && e.kind != HS_CONTAINER) return;
    for (int n = 0; n < S.nnpc; ++n)
        if (S.npc[n].place == pl && S.npc[n].state != NS_GHOST && !(G.npc[n].flags & NF_DEAD)) { life_deed(D_THEFT, e.pos, -1); return; }
}

void inv_add(int t)
{
    if (t < 0 || has_thing(t) || G.ninv >= MAX_INV) return;
    Thing &th = S.thing[t];
    if (th.where == IN_HS && th.at >= 0) {
        taking_seen(th.at, t);
        Hotspot &e = W.hs[th.at];
        for (int i = 0; i < 4; ++i)
            if (e.contents[i] == t) e.contents[i] = -1;
        if (e.kind == HS_ITEM) e.flags |= HF_TAKEN;
    }
    th.where = IN_INV;
    th.at = -1;
    G.inv[G.ninv++] = t;
    /* onto the bar's first empty place, if there is one */
    for (int k = 0; k < BAR_N; ++k)
        if (G.bar[k] < 0) { G.bar[k] = t; break; }
    const ItemDef &d = item_def(th.def);
    if (!th.quest && (d.kind == IK_TRINKET || d.kind == IK_TREASURE) && d.points > 0) {
        G.score += d.points;
        game_messagef("You found %s. (+%d)", thing_name(t), d.points);
        sfx(d.kind == IK_TREASURE ? "score" : "pickup");
    } else {
        game_messagef("You take %s.", thing_name(t));
        sfx("pickup");
    }
    /* the first weapon found goes to hand */
    if (G.wield < 0 && d.kind == IK_WEAPON) G.wield = t;
    if (th.step >= 0) step_done(th.step);
    if (t == S.open_thing && !G.opened) game_examine(t);
    /* the story may want another of the same, not yet made: if it is a
     * tool that is never used up, this one serves for both */
    for (int k = 0; k < S.nthing && !used_up(th.def); ++k) {
        Thing &o = S.thing[k];
        if (k == t || o.def != th.def || o.where != IN_NOWHERE) continue;
        o.where = IN_GONE;
        if (o.step >= 0) step_done(o.step);
        for (int s = 0; s < S.nstep; ++s) {
            if (S.step[s].need == k) S.step[s].need = (short)t;
            if (S.step[s].need2 == k) S.step[s].need2 = (short)t;
        }
        for (int h = 0; h < W.nhs; ++h)
            if (W.hs[h].key == k) W.hs[h].key = (short)t;
    }
    rep(M_CURIOSITY, 0.5f);
}

void inv_remove(int t)
{
    game_bar_take(t);
    int i = inv_index(t);
    if (i < 0) return;
    for (int k = i; k < G.ninv - 1; ++k) G.inv[k] = G.inv[k + 1];
    --G.ninv;
    if (G.held == t) G.held = -1;
    if (G.wield == t) G.wield = -1;
    if (G.charm == t) { G.charm = -1; G.charm_spent = false; }
}

void consume(int t)
{
    inv_remove(t);
    if (t >= 0) { S.thing[t].where = IN_GONE; S.thing[t].at = -1; }
}


bool is_ghost(int n) { return S.npc[n].state == NS_GHOST; }

/* --------------------------------------------------------------- goals */

bool goal_complete(int kind)
{
    for (int g = 0; g < S.ngoal; ++g)
        if (S.goal[g].kind == kind) return S.goal[g].done;
    return false;
}

int goal_of(int kind)
{
    for (int g = 0; g < S.ngoal; ++g)
        if (S.goal[g].kind == kind) return g;
    return -1;
}

void know_goal(int kind)
{
    int g = goal_of(kind);
    if (g >= 0 && !S.goal[g].known) {
        S.goal[g].known = true;
        sfx("quest");
        char t[120];
        game_messagef("Added to your tasks: %s.", goal_title(S.goal[g], t, sizeof t));
        /* and where to begin, and why */
        static char lines[24][200];
        int ind[24], st[24];
        int n = game_tracker(lines, ind, st, 24);
        char want[120];
        goal_title(S.goal[g], want, sizeof want);
        bool mine = false;
        int said = 0;
        for (int i = 0; i < n && said < 2; ++i) {
            if (ind[i] == 0) { mine = rv_streq(lines[i], want); continue; }
            if (mine) { game_message(lines[i], UI_INK); ++said; }
        }
    }
}

/* the opening has been dealt with: its quest is known, and whoever waited
 * on the shore may go about their business */
void open_done()
{
    if (G.opened) return;
    G.opened = true;
    if (S.open_goal >= 0) know_goal(S.goal[S.open_goal].kind);
    if (S.open_npc >= 0) G.npc[S.open_npc].flags &= (u16)~NF_WAIT;
}

void step_done(int s)
{
    if (s < 0 || s >= S.nstep) return;
    Step &st = S.step[s];
    if (st.flags & SF_DONE) return;
    st.flags |= SF_DONE | SF_KNOWN;
    life_progress(s);
    if (st.goal != 0xff || st.tmpl != T_FOUND) {
        G.score += st.points;
        if (st.points >= 10) game_messagef("(+%d)", st.points);
    }
    /* a key or tool the story has no more use for is left where it served,
     * so the bag holds only what is still wanted (lights are kept: the dark
     * places stay dark) */
    int needs[2] = {st.need, st.need2};
    for (int k = 0; k < 2; ++k) {
        int t = needs[k];
        if (t < 0 || !has_thing(t) || !S.thing[t].quest || S.thing[t].note >= 0) continue;
        if (item_tag(S.thing[t].def, "light")) continue;
        bool wanted = false;
        for (int o = 0; o < S.nstep && !wanted; ++o)
            if (o != s && !(S.step[o].flags & SF_DONE) && (S.step[o].need == t || S.step[o].need2 == t)) wanted = true;
        if (wanted) continue;
        /* a key is kept, to lock up again with; it is no longer the story's */
        if (item_tag(S.thing[t].def, "key")) { S.thing[t].quest = false; continue; }
        game_messagef("You leave %s behind; it has done its work.", thing_name(t));
        consume(t);
    }
    rep(M_INTELLECT, st.tmpl == T_CONTAINER_CODE || st.tmpl == T_SEQUENCE || st.tmpl == T_RIDDLE ? 2.0f : 0.5f);
    /* a thing done for someone who asked it: loyalty to them, and their kind
     * think the better of the player */
    if (st.npc >= 0 && st.npc < S.nnpc && st.tmpl != T_SUMMON) {
        rep(M_LOYALTY, 1.0f);
        fame(npc_fac(st.npc), 2.0f);
    }
    if (st.tmpl == T_REACH) rep(M_AGILITY, 1.0f);
    if (st.tmpl == T_FORCE) rep(M_STRENGTH, 0.5f);
    for (int g = 0; g < S.ngoal; ++g) {
        Goal &gl = S.goal[g];
        if (gl.final_step == s && !gl.done) {
            gl.done = true;
            sfx("quest");
        }
    }
}

/* ------------------------------------------------------------- people */


void npc_bark(int n, const char *key)
{
    const Npc &np = S.npc[n];
    TextCtx c;
    ctx_clear(&c, rv_hash2(np.voice, (u32)(G.played * 10.0f)));
    c.speaker = &np.p;
    const char *s = rec_text(np.arch, key, &c);
    if (s && s[0]) {
        G.npc[n].bark = g_perm.dup(s);
        G.npc[n].bark_t = 4.5f;
        life_set_bark_style(n, BS_SAY);
    }
}

void npc_dies(int n);

/* ----------------------------------------------------------- endings */

int ending_who = -1;   /* the one the ending is about, if anyone: a beloved taken away */

void end_game(const char *ending)
{
    if (G.over) return;
    G.over = true;
    G.ending = ending;
    const Rec *r = db_rec("ending", ending);
    TextCtx c;
    ctx_clear(&c, rv_hash2(S.ng.seed, rv_hash_str(ending)));
    if (ending_who >= 0 && ending_who < S.nnpc) c.subject = &S.npc[ending_who].p;
    rv_strcpy(G.ending_title, r ? rec_text(r, "title", &c) : "The End", sizeof G.ending_title);
    char body[1400];
    body[0] = 0;
    if (rv_streq(ending, "catastrophe") && S.doom) {
        rv_strcpy(body, rec_text(S.doom, "end", &c), sizeof body);
        rv_strcat(body, "\n\n", sizeof body);
    }
    if (G.pending_ending == 0 && (rv_streq(ending, "death"))) {
    }
    rv_strcat(body, r ? rec_text(r, "text", &c) : "", sizeof body);
    rv_strcpy(G.ending_text, body, sizeof G.ending_text);
    int bonus = ending_points(ending);
    G.score += bonus;
    G.popup = POP_ENDING;
    G.dlg.open = false;
    music_play(music_for(bonus > 0 ? "ending_good" : "ending_sad", S.ng.seed, true));
}

void die(const char *list)
{
    if (G.over || G.pending_ending) return;
    const char *s = list_line(list);
    if (s) game_message(s, UI_RED);
    G.pending_ending = "death";
    G.death_t = 3.5f;
    G.pose.act = ACT_DEAD;
    G.pose.t = 0;
    sfx("death");
}

/* ------------------------------------------------------------- things in the world */

void reveal(int h)
{
    Hotspot &e = W.hs[h];
    e.flags |= HF_OPEN | HF_SEARCHED;
    int got = 0;
    for (int i = 0; i < 4; ++i) {
        int t = e.contents[i];
        if (t >= 0) { inv_add(t); ++got; }
    }
    if (!got) {
        if (e.kind == HS_SPOT) say("look.empty", "There is nothing hidden here.");
        else if (e.kind == HS_GRAVE) { game_message("You turn the earth, and find only earth.", UI_DIM); life_deed(D_GRAVE, e.pos, -1); }
        else game_message("It is empty.", UI_DIM);
    }
    /* any step that happens here is done when it opens */
    for (int s = 0; s < S.nstep; ++s) {
        const Step &st = S.step[s];
        if (st.hs == h && st.thing < 0 && (st.tmpl == T_DOOR_KEY || st.tmpl == T_CONTAINER_KEY)) step_done(s);
    }
}

void unlock(int h, const char *how)
{
    Hotspot &e = W.hs[h];
    e.lock = LK_NONE;
    if (how) game_message(how, UI_INK);
    /* the door steps are done when the door gives */
    for (int s = 0; s < S.nstep; ++s) {
        const Step &st = S.step[s];
        if (st.tmpl == T_DOOR_KEY && st.clue_hs >= 0 && W.hs[st.clue_hs].building == e.building && e.kind == HS_DOOR) {
            /* every door of the building opens to the one key */
            for (int i = 0; i < W.nhs; ++i)
                if (W.hs[i].building == e.building && W.hs[i].kind == HS_DOOR && W.hs[i].lock == LK_KEY) W.hs[i].lock = LK_NONE;
        }
    }
    if (e.kind == HS_DOOR && e.door >= 0) {
        W.door[e.door].target = 1;
        sfx("door_open");
    } else if (e.kind != HS_DOOR) {
        reveal(h);
    }
}

/* turn the key the other way: every door of a building that answers to the
 * same key is shut and locked */
void lock_again(int h)
{
    Hotspot &e = W.hs[h];
    if (e.key < 0 || e.lock != LK_NONE) return;
    if (e.kind == HS_DOOR) {
        for (int i = 0; i < W.nhs; ++i) {
            Hotspot &o = W.hs[i];
            if (o.kind != HS_DOOR || o.key != e.key || o.building != e.building) continue;
            o.lock = LK_KEY;
            if (o.door >= 0) W.door[o.door].target = 0;
        }
        game_message("You pull the door to and turn the key. The bolt goes home with a sound like a full stop.", UI_INK);
    } else {
        e.lock = LK_KEY;
        game_message("You close the lid and turn the little key.", UI_INK);
    }
    sfx("door_locked");
    rep(M_STEALTH, 0.2f);
}

const char *lock_words(int lock)
{
    switch (lock) {
    case LK_KEY: return "It is locked.";
    case LK_CODE: return "It is shut with a lock of numbered dials.";
    case LK_FORCE: return "It is rusted fast. It would take a lever to shift it.";
    case LK_DIG: return "Whatever is here is under the earth.";
    case LK_REACH: return "It is out of reach, high above you.";
    case LK_CUT: return "Brambles and old netting bind it shut; you would need a blade.";
    case LK_BURN: return "It is choked with thorn and dead growth. Fire would clear it.";
    case LK_FISH: return "Something glints far down in the water, out of reach of your hand.";
    case LK_SEQ: return "There is some mechanism to it, waiting to be worked in the right order.";
    case LK_RIDDLE: return "Words are carved upon it: a riddle.";
    default: return "It will not open.";
    }
}

void mark_seen_steps(int h, int npc)
{
    for (int s = 0; s < S.nstep; ++s) {
        Step &st = S.step[s];
        if ((h >= 0 && (st.hs == h || st.clue_hs == h)) || (npc >= 0 && st.npc == npc)) st.flags |= SF_SEEN;
    }
}

/* a tool the story laid down for a lock now opened without it: no longer
 * the story's, and the finding of it no longer asked */
void moot_tool(int h)
{
    for (int s = 0; s < S.nstep; ++s) {
        Step &st = S.step[s];
        if (st.hs != h || (st.flags & SF_DONE)) continue;
        int t = st.need;
        st.need = -1;
        if (t < 0 || has_thing(t)) continue;
        bool wanted = false;
        for (int o = 0; o < S.nstep && !wanted; ++o)
            if (o != s && !(S.step[o].flags & SF_DONE) && (S.step[o].need == t || S.step[o].need2 == t)) wanted = true;
        if (wanted) continue;
        S.thing[t].quest = false;
        for (int o = 0; o < S.nstep; ++o)
            if (S.step[o].thing == t && !(S.step[o].flags & SF_DONE)) S.step[o].flags |= SF_DONE;
    }
}

/* a lock that wants a bar or a hook, tried bare-handed: a strong arm may
 * force it, an agile body climb to it. Only from a moderate trait up, and
 * once for each word the trait reaches. True when it was tried. */
bool bare_handed(int h)
{
    Hotspot &e = W.hs[h];
    int m = e.lock == LK_FORCE ? M_STRENGTH : e.lock == LK_REACH ? M_AGILITY : -1;
    if (m < 0 || trait_lv(m) < 2) return false;
    int k = 0;
    while (k < G.nltried && G.ltried_hs[k] != h) ++k;
    if (k < G.nltried && G.ltried_lv[k] >= trait_lv(m) + 1) return false;
    int diff = m == M_STRENGTH ? (e.kind == HS_DOOR ? 18 : 15) : 15;
    bool ok = trait_check(m, diff, rv_hash2((u32)h * 7u + 3u, 0x0b4eu), true);
    if (!ok) {
        if (k == G.nltried && G.nltried < 32) { G.ltried_hs[k] = (short)h; ++G.nltried; }
        if (k < G.nltried) G.ltried_lv[k] = (u8)(trait_lv(m) + 1);
        game_message(m == M_STRENGTH ? "You strain at it until your arms shake, but it holds." : "You climb, and reach, and slither back down.", UI_DIM);
        rep(m, 0.3f);
        return true;
    }
    rep(m, 1.0f);
    if (m == M_STRENGTH) { sfx("lever"); life_deed(D_BREAK, e.pos, -1); }
    else sfx("rope");
    moot_tool(h);
    unlock(h, m == M_STRENGTH ? "You set your shoulder to it, and heave, and with a shriek of iron it gives."
                              : "You find a hold, and another, and at full stretch you have it.");
    for (int s = 0; s < S.nstep; ++s) {
        const Step &st = S.step[s];
        if (st.hs == h && st.thing < 0 && st.tmpl != T_SUMMON && st.tmpl != T_ASSEMBLE && st.tmpl != T_SIGNAL) step_done(s);
    }
    return true;
}

void try_open(int h)
{
    Hotspot &e = W.hs[h];
    mark_seen_steps(h, -1);
    if (e.lock == LK_NONE) {
        if (e.kind == HS_DOOR && e.door >= 0) {
            Door &d = W.door[e.door];
            d.target = d.target > 0.5f ? 0.0f : 1.0f;
            sfx(d.target > 0.5f ? (d.gate ? "gate_creak" : "door_open") : "door_close");
            return;
        }
        reveal(h);
        sfx(e.kind == HS_CONTAINER ? "chest_open" : "latch");
        return;
    }
    if (e.lock == LK_KEY && e.key >= 0 && has_thing(e.key)) {
        game_use_thing(e.key, h, -1);
        return;
    }
    if (e.lock == LK_CODE) {
        G.popup = POP_CODE;
        G.pop_hs = h;
        G.code_len = 0;
        G.code_buf[0] = 0;
        return;
    }
    if (e.lock == LK_SEQ && e.kind == HS_MECH && !(e.sub && rv_streq(e.sub, "stone"))) {
        G.popup = POP_CODE;
        G.pop_hs = h;
        G.code_len = 0;
        G.code_buf[0] = 0;
        return;
    }
    if (e.lock == LK_RIDDLE) {
        for (int s = 0; s < S.nstep; ++s)
            if (S.step[s].hs == h && S.step[s].riddle >= 0) { open_riddle(S.step[s].riddle, -1, h); return; }
        unlock(h, 0);
        return;
    }
    if (bare_handed(h)) return;
    game_message(lock_words(e.lock), UI_DIM);
    sfx(e.lock == LK_KEY ? "door_locked" : "hit");
}

/* the stones of a circle, pressed in turn */
void press_stone(int h)
{
    Hotspot &e = W.hs[h];
    sfx("stone_grind");
    if (G.seq_place != e.place) { G.seq_place = e.place; G.seq_buf[0] = 0; }
    int n = rv_strlen(G.seq_buf);
    if (n < 10) { G.seq_buf[n] = e.code[0]; G.seq_buf[n + 1] = 0; }
    /* the altar of the circle holds the order */
    for (int i = 0; i < W.nhs; ++i) {
        Hotspot &a = W.hs[i];
        if (a.place != e.place || a.lock != LK_SEQ || !a.code[0]) continue;
        if (!rv_starts(a.code, G.seq_buf)) {
            game_message("The stones fall silent. The order was wrong; you must begin again.", UI_DIM);
            G.seq_buf[0] = 0;
            return;
        }
        if (rv_streq(a.code, G.seq_buf)) {
            G.seq_buf[0] = 0;
            sfx("fairy");
            game_message("A deep note runs through the ground, and something gives at the heart of the circle.", UI_GOLD);
            for (int s = 0; s < S.nstep; ++s)
                if (S.step[s].hs == i && S.step[s].tmpl == T_SEQUENCE) step_done(S.step[s].thing >= 0 ? S.thing[S.step[s].thing].step : s);
            unlock(i, 0);
            return;
        }
        game_message("The stone hums faintly under your hand.", UI_DIM);
        return;
    }
    game_message("The stone is cold, and patient, and does nothing.", UI_DIM);
}

/* -------------------------------------------------------------- talking */

void dlg_add(int kind, int topic, int tone, int arg, const char *text)
{
    Dialog &D = G.dlg;
    if (D.nch >= 10 || (D.nch >= 9 && kind != CH_BYE)) return;   /* the last place is kept for goodbye */
    Choice &c = D.ch[D.nch++];
    c.kind = (u8)kind;
    c.topic = (u8)topic;
    c.tone = (u8)tone;
    c.arg = (short)arg;
    rv_strcpy(c.text, text, sizeof c.text);
}

/* a person the player walks into gives way, if they can */
bool shove_npc(int j, V3 by)
{
    NpcRt &o = G.npc[j];
    if (G.dlg.open && G.dlg.npc == j) return false;
    V3 np = o.pos + by;
    W.collide(&np, 0.3f, o.area);
    float g = W.ground(np + v3(0, 0.6f, 0), o.area);
    if (rv_fabs(g - o.pos.y) > 0.4f) return false;     /* not off a step or a landing */
    np.y = g;
    o.pos = np;
    return true;
}

}  // namespace

int game_side_at(V3 p, int ar)
{
    int b = W.inside(p, ar, 0);
    if (b >= 0) return b;
    /* each room's bounds stop short of its walls, so the opening between
     * two rooms of one building (an arch, an inner doorway) lies outside
     * both: there, a room of the same building is on either hand. (In an
     * outer doorway one hand is out of doors, and so is the doorway.) */
    for (int k = 0; k < 4; ++k) {
        float a = (float)k * (RV_PI / 4.0f);
        V3 u = v3(rv_sin(a), 0, rv_cos(a)) * 0.35f;
        int b1 = W.inside(p + u, ar, 0);
        if (b1 >= 0 && W.inside(p - u, ar, 0) == b1) return b1;
    }
    return -1;
}

bool people_push(V3 *p, V3 from, int self, int area, float r, bool shove)
{
    bool hit = false;
    V3 step = flat(*p - from);
    float sl = len(step);
    for (int j = -1; j < S.nnpc; ++j) {
        if (j == self) continue;
        V3 q;
        float rj;
        if (j < 0) {
            if (!G.active || G.over || G.area != area) continue;
            q = G.pos;
            rj = 0.32f;
        } else {
            const NpcRt &o = G.npc[j];
            if (o.area != area || (o.flags & (NF_DEAD | NF_HIDDEN)) || is_ghost(j)) continue;
            q = o.pos;
            rj = 0.3f;
        }
        if (rv_fabs(q.y - p->y) > 1.5f) continue;     /* another storey */
        V3 dv = flat(*p - q);
        float l = len(dv), m = r + rj;
        if (l >= m) continue;
        V3 n = l > 0.001f ? dv * (1.0f / l) : (sl > 0.001f ? step * (-1.0f / sl) : v3(1, 0, 0));
        float over = m - rv_max(l, 0.0f);
        /* the player shoves (and the law, after a fugitive): half the
         * overlap is the other giving way */
        if ((self == -1 || shove) && j >= 0 && shove_npc(j, n * (-over * 0.5f))) over *= 0.5f;
        p->x += n.x * over;
        p->z += n.z * over;
        /* walking straight into them: step aside to the right */
        if (sl > 0.001f && self != -1) {
            V3 sd = step * (1.0f / sl);
            if (dot(sd, n) < -0.7f) *p = *p + v3(-sd.z, 0, sd.x) * (sl * 0.8f);
        }
        hit = true;
    }
    return hit;
}

bool npc_visible(int n)
{
    if (is_animal_id(n)) return life_animal_live(n);
    const NpcRt &r = G.npc[n];
    if (r.flags & NF_HIDDEN) return false;
    if ((r.flags & NF_FREED) && is_ghost(n)) return false;
    return r.area == G.area;
}

/* ------------------------------------------------------------- shared */

/* while set, what would be said goes into the Examine window instead */
static bool msg_capture = false;

void game_message(const char *text, Col c)
{
    if (!text || !text[0]) return;
    if (msg_capture) {
        if (G.pop_ntext < 4) {
            rv_strcpy(G.pop_text[G.pop_ntext], text, sizeof G.pop_text[0]);
            G.pop_col[G.pop_ntext++] = c;
        }
        return;
    }
    if (G.nmsg >= MAX_MSG) {
        for (int i = 1; i < MAX_MSG; ++i) G.msg[i - 1] = G.msg[i];
        G.nmsg = MAX_MSG - 1;
    }
    Msg &m = G.msg[G.nmsg++];
    rv_strcpy(m.text, text, sizeof m.text);
    m.t = (g_set.subtitles_slow ? 14.0f : 8.0f) + rv_strlen(text) * 0.03f;
    m.col = c;
}

void game_messagef(const char *fmt, ...)
{
    char b[300];
    va_list ap;
    va_start(ap, fmt);
    rv_vfmt(b, sizeof b, fmt, ap);
    va_end(ap);
    text_cap(b);
    game_message(b, UI_INK);
}

void rep(int m, float amount)
{
    if (m < 0 || m >= M_COUNT) return;
    G.metric[m] = clampf(G.metric[m] + amount, (float)TRAIT_MIN, (float)TRAIT_MAX);
}

float npc_regard(int n)
{
    const Npc &np = S.npc[n];
    const NpcRt &r = G.npc[n];
    float a = np.base + r.regard;
    for (int m = 0; m < M_COUNT; ++m) a += np.like[m] * G.metric[m];
    if (np.role == R_LOVER) a += 15;
    a += love_regard(n);
    /* what the player's kind of deeds has earned among their kind */
    int f = npc_fac(n);
    if (f >= 0) a += G.stand[f] * 0.8f;
    /* a trickster, once known for one, is watched by those who value plain
     * dealing */
    if (r.flags & NF_WARY) a -= 10;
    if ((r.flags & (NF_WARY | NF_MET)) && G.metric[M_WIT] >= 16 && np.like[M_HONESTY] > 0)
        a -= rv_min(15.0f, (G.metric[M_WIT] - 15) * 0.6f * np.like[M_HONESTY]);
    return a;
}

namespace {
u32 gf_seed;
int gf_n;
s8 gf_form[MAX_NPCS];
float gf_rgb[MAX_NPCS][3];

void ghost_forms_make()
{
    gf_seed = S.ng.seed;
    gf_n = S.nnpc;
    /* colours a ghost may shine with when its archetype names none */
    static const float PAL[5][3] = {
        {0.55f, 0.75f, 1.00f},    /* moonlight blue */
        {0.80f, 0.86f, 1.00f},    /* bone white */
        {0.45f, 0.95f, 0.82f},    /* sea green */
        {0.72f, 0.62f, 1.00f},    /* cold violet */
        {0.62f, 0.95f, 0.55f},    /* marsh green */
    };
    static const char *const NAMES[GF_COUNT] = {"glow", "faint", "light", "unseen", "seeming", "fitful"};
    for (int n = 0; n < S.nnpc; ++n) {
        gf_form[n] = -1;
        if (S.npc[n].state != NS_GHOST) continue;
        const Rec *r = S.npc[n].arch;
        int w[GF_COUNT] = {4, 3, 2, 2, 2, 2};
        const char *spec = r ? r->get_def("ghost", 0) : 0;
        if (spec) {
            /* "glow 3 faint 2 ...": the forms allowed and their weights */
            for (int k = 0; k < GF_COUNT; ++k) w[k] = 0;
            const char *q = spec;
            while (*q) {
                while (*q == ' ') ++q;
                char word[16];
                int i = 0;
                while (*q && *q != ' ' && i < 15) word[i++] = *q++;
                word[i] = 0;
                while (*q == ' ') ++q;
                int wt = 1;
                if (*q >= '0' && *q <= '9') { wt = rv_atoi(q); while (*q >= '0' && *q <= '9') ++q; }
                for (int k = 0; k < GF_COUNT; ++k) if (rv_streq(word, NAMES[k])) w[k] = wt;
            }
        }
        int tot = 0;
        for (int k = 0; k < GF_COUNT; ++k) tot += w[k];
        if (tot <= 0) { w[GF_GLOW] = 1; tot = 1; }
        u32 h = rv_hash2(S.ng.seed ^ 0x67686f73u, (u32)n * 2654435761u + S.npc[n].voice);
        int pick = (int)(h % (u32)tot), f = 0;
        while (f < GF_COUNT - 1 && pick >= w[f]) pick -= w[f++];
        gf_form[n] = (s8)f;
        const char *hex = r ? r->get_def("glow", 0) : 0;
        if (hex && hex[0]) {
            u32 v = 0;
            for (int i = 0; i < 6 && hex[i]; ++i) {
                int c = hex[i];
                v = v * 16 + (u32)(c >= 'a' ? c - 'a' + 10 : c >= 'A' ? c - 'A' + 10 : c - '0');
            }
            Col c = hexcol(v, 1);
            gf_rgb[n][0] = c.r; gf_rgb[n][1] = c.g; gf_rgb[n][2] = c.b;
        } else {
            const float *c = PAL[(h >> 8) % 5];
            for (int k = 0; k < 3; ++k) gf_rgb[n][k] = c[k];
        }
    }
}
}  // namespace

namespace {
float ghost_shine(int n);   /* below, with the drawing */
float ghost_wisp(int n);
void talk_to(int n);        /* below, with the dialogue */
}

int g_dev_ghost_form = -1;

int ghost_form(int n)
{
    if (n < 0 || n >= S.nnpc || S.npc[n].state != NS_GHOST) return -1;
    if (g_dev_ghost_form >= 0 && g_dev_ghost_form < GF_COUNT) return g_dev_ghost_form;
    if (gf_seed != S.ng.seed || gf_n != S.nnpc || gf_form[n] < 0) ghost_forms_make();
    return gf_form[n];
}

float ghost_presence(int n)
{
    int gf = ghost_form(n);
    if (gf != GF_SEEMING && gf != GF_FITFUL) return 0;
    u32 h = rv_hash2(S.ng.seed ^ 0x70726573u, (u32)n);
    float off = (float)(h % 997u);
    if (gf == GF_SEEMING) {
        /* every minute and a half to three, a couple of seconds' flicker */
        float per = 90.0f + (float)((h >> 10) % 90u);
        float t = rv_fmod(G.played + off, per);
        if (t > 2.6f) return 0;
        float f = rv_sin(t / 2.6f * RV_PI);
        return f * (0.6f + 0.4f * rv_fabs(rv_sin(t * 23.0f)));
    }
    /* there for a while every few minutes, longer by night; and there for
     * as long as they are being spoken with */
    if (G.dlg.open && G.dlg.npc == n) return 1;
    float per = 160.0f + (float)((h >> 10) % 140u);
    float stay = (30.0f + (float)((h >> 20) % 30u)) * (1.0f + 0.8f * g_sky.darkness);
    float t = rv_fmod(G.played + off, per);
    if (t > stay) return 0;
    const float FADE = 3.0f;
    return rv_clampf(rv_min(t, stay - t) / FADE, 0, 1);
}

bool ghost_hidden(int n)
{
    int gf = ghost_form(n);
    return gf == GF_UNSEEN || (gf == GF_FITFUL && ghost_presence(n) < 0.05f);
}

void ghost_colour(int n, float *rgb)
{
    rgb[0] = rgb[1] = rgb[2] = 0.8f;
    if (ghost_form(n) < 0) return;
    for (int k = 0; k < 3; ++k) rgb[k] = gf_rgb[n][k];
}

void game_ghost_speaks(int n)
{
    if (n < 0 || n >= S.nnpc || G.dlg.open || G.over) return;
    G.npc[n].flags |= NF_SPOKE;
    sfx_at("whisper_name", G.npc[n].pos + v3(0, 1.5f, 0), 0.8f);
    game_message("A voice speaks out of the faint light beside you.", UI_DIM);
    talk_to(n);
}

void game_npc_demands(int n, const char *line)
{
    if (n < 0 || n >= S.nnpc || G.dlg.open || G.over) return;
    talk_to(n);
    if (visit_is(n)) return;   /* they have their own say */
    if (!G.dlg.open || !line || !line[0]) return;
    rv_fmt(G.dlg.line, sizeof G.dlg.line, "\"%s\"", line);
    sfx("ui_open");
}

int npc_attitude(int n)
{
    if (G.npc[n].flags & NF_ANGRY) return ATT_HOSTILE;
    float a = npc_regard(n);
    return a < -20 ? ATT_HOSTILE : a < 20 ? ATT_NEUTRAL : a < 60 ? ATT_FRIENDLY : ATT_AFFECTION;
}

bool step_is_done(int s) { return s >= 0 && s < S.nstep && (S.step[s].flags & SF_DONE); }

int ending_points(const char *id)
{
    static const char *const E[][2] = {{"escape", "100"}, {"escape_with", "300"}, {"reunion", "250"}, {"release", "250"},
                                       {"rest", "250"}, {"bargain", "150"}, {"resurrection", "300"}, {"keeper", "200"},
                                       {"escape_beloved", "250"}, {"escape_beloved_secret", "250"},
                                       {"taken_off", "60"}, {"fetched_home", "50"}};
    for (int i = 0; i < RV_COUNT(E); ++i)
        if (rv_streq(E[i][0], id)) return rv_atoi(E[i][1]);
    return 0;
}

int hint_cost(int level) { return level == 0 ? 2 : level == 1 ? 5 : 10; }

int game_lamp()
{
    for (int i = 0; i < G.ninv; ++i) {
        int d = S.thing[G.inv[i]].def;
        if (item_tag(d, "light") && item_tag(d, "fire")) return G.inv[i];
    }
    return -1;
}

bool game_lamp_lit() { return !G.lamp_shut && game_lamp() >= 0; }

bool game_has_light() { return game_lamp_lit(); }

/* ------------------------------------------------------------- what is worn */

const char *slot_name(int slot)
{
    static const char *const N[SLOT_COUNT] = {"Head", "Eyes", "Clothes", "In hand", "Light", "Worn"};
    return slot >= 0 && slot < SLOT_COUNT ? N[slot] : "";
}

bool game_can_wield(int t)
{
    if (t < 0) return false;
    const ItemDef &d = item_def(S.thing[t].def);
    return d.kind == IK_WEAPON || d.damage >= 2;
}

bool game_can_wear(int t)
{
    return t >= 0 && item_tag(S.thing[t].def, "wear");
}

void game_wield(int t)
{
    if (t >= 0 && (!has_thing(t) || !game_can_wield(t))) return;
    if (t == G.wield) return;
    G.wield = t;
    if (t >= 0) game_messagef("You take %s in hand.", thing_name(t));
    else game_message("You put your weapon away. Your fists will have to do.", UI_DIM);
    sfx("pickup");
}

bool game_charm_holy() { return G.charm >= 0 && !G.charm_spent && item_tag(S.thing[G.charm].def, "holy"); }

void game_wear(int t)
{
    if (t >= 0 && (!has_thing(t) || !game_can_wear(t))) return;
    if (t == G.charm) return;
    if (t >= 0 && G.charm >= 0) game_messagef("You take off %s.", thing_name(G.charm));
    G.charm = t;
    G.charm_spent = false;
    if (t >= 0) {
        bool holy = item_tag(S.thing[t].def, "holy");
        game_messagef(holy ? "You put on %s. It lies cold against your skin." : "You put on %s.", thing_name(t));
        rep(M_PIETY, holy ? 0.3f : 0.0f);
    } else {
        game_message("You take it off and put it in your pocket.", UI_DIM);
    }
    sfx("pickup");
}

void game_lamp_toggle()
{
    if (game_lamp() < 0) return;
    G.lamp_shut = !G.lamp_shut;
    game_message(G.lamp_shut ? "You close the shutter. The dark comes in close, and you are one more shadow in it."
                             : "You open the shutter, and the light leaps out ahead of you.", UI_DIM);
    sfx(G.lamp_shut ? "latch" : "match");
}

void game_dress()
{
    Look lk = G.who.look;
    if (G.hat_off) lk.hat = 0;
    if (G.specs_off) lk.spectacles = 0;
    if (G.model_ok) char_free(&G.model);
    char_build(&G.model, lk);
    G.model_ok = true;
}

const char *game_clothes(int slot)
{
    const Look &lk = G.who.look;
    if (slot == SLOT_HEAD) {
        static const char *const HATS[] = {0, "a top hat", "a bowler hat", "a cap", "a bonnet", "a veil", "a pointed hat",
                                           "a hood", "a sou'wester", "a helm", "a tricorn hat", "a wimple"};
        return lk.hat > 0 && lk.hat < RV_COUNT(HATS) ? HATS[lk.hat] : 0;
    }
    if (slot == SLOT_EYES) return lk.spectacles ? "spectacles" : 0;
    if (slot == SLOT_BODY) {
        static const char *const DRESS[] = {"a frock coat", "a cassock", "a fisherman's smock", "a sailor's jacket", "a dress",
                                            "mourning black", "a nightgown", "a dress and apron", "a servant's dress",
                                            "a gentleman's coat", "a lady's gown", "a witch's robe", "a monk's robe",
                                            "a nun's habit", "a knight's harness", "a child's clothes", "rags",
                                            "a doctor's black coat", "a keeper's coat", "a workman's jacket", "a cloak"};
        return lk.dress < RV_COUNT(DRESS) ? DRESS[lk.dress] : "your clothes";
    }
    return 0;
}

void game_hat_toggle()
{
    const char *h = game_clothes(SLOT_HEAD);
    if (!h) return;
    G.hat_off = !G.hat_off;
    game_dress();
    const char *noun = h + (h[1] == ' ' ? 2 : h[2] == ' ' ? 3 : 0);
    game_messagef(G.hat_off ? "You take off your %s." : "You put your %s back on.", noun);
}

void game_specs_toggle()
{
    if (!G.who.look.spectacles) return;
    G.specs_off = !G.specs_off;
    game_dress();
    game_message(G.specs_off ? "You fold your spectacles away. The world softens at its edges." : "You put your spectacles back on.", UI_DIM);
}

bool game_dark_here() { return G.area != AREA_ISLAND && W.area[G.area].dark && !game_has_light(); }

int game_place_at(V3 p)
{
    int best = -1;
    float bd = 1e9f;
    for (int i = 0; i < W.nplace; ++i) {
        const Place &pl = W.place[i];
        if (!pl.placed || pl.r <= 0) continue;
        float d = dist2d(p, pl.pos) - pl.r;
        if (d < bd) { bd = d; best = i; }
    }
    return bd < 12.0f ? best : -1;
}

const char *verb_label(int v)
{
    static const char *const L[V_COUNT] = {"Walk", "Look", "Take", "Open", "Search", "Use", "Talk", "Attack", "Read",
                                           "Pray", "Go", "Light", "Examine", "Uncover", "Say the name", "Unlock", "Lock",
                                           "Pet", "Feed"};
    return v >= 0 && v < V_COUNT ? L[v] : "?";
}

/* -------------------------------------------------------------- new game */

bool game_new(const NewGame &ng) { return game_new_q(ng, settings_quality()); }

void game_heard(const Person *p)
{
    if (!p || !G.active) return;
    for (int i = 0; i < S.nnpc && i < 32; ++i) {
        const Person &q = S.npc[i].p;
        if (p == &q || (rv_streq(p->first, q.first) && rv_streq(p->last, q.last))) { G.known |= 1u << i; return; }
    }
}

bool game_knows(int n)
{
    return n >= 0 && n < S.nnpc && ((G.known >> n) & 1u || (G.npc[n].flags & NF_INTRO));
}

bool game_new_q(const NewGame &ng, const Quality &q)
{
    game_free();
    W.free_all();
    g_world.reset();
    g_frame.reset();
    rv_memset(&G, 0, sizeof G);
    Person pl;
    rv_memset(&pl, 0, sizeof pl);
    rv_strcpy(pl.first, g_char.first, sizeof pl.first);
    rv_strcpy(pl.last, g_char.last, sizeof pl.last);
    pl.sex = g_char.sex;
    pl.age = g_char.age;
    pl.job = calling_name(g_char.calling);
    pl.home = -1;
    pl.eyes = "grey";
    pl.hair = "dark";
    rv_strcpy(pl.title, pl.sex ? (g_char.calling == CALL_WIDOW ? "Mrs." : "Miss") :
              g_char.calling == CALL_DOCTOR ? "Dr." : g_char.calling == CALL_CLERIC ? "Rev." :
              g_char.calling == CALL_SAILOR ? "Mr." : "Mr.", sizeof pl.title);
    if (pl.sex && g_char.calling == CALL_DOCTOR) rv_strcpy(pl.title, "Dr.", sizeof pl.title);
    if (!story_make(ng, pl, g_char.look, g_char.calling, q)) return false;
    rv_log("story: theme %s", S.theme ? S.theme->id : "-");
    text_set_heard(game_heard);
    G.quality = q;
    G.who = g_char;
    G.base_nhs = W.nhs;
    G.active = true;
    G.held = -1;
    for (int k = 0; k < BAR_N; ++k) G.bar[k] = -1;
    G.go_hs = G.go_npc = G.go_thing = -1;
    G.hp = G.hp_max = 10;
    G.area = AREA_ISLAND;
    G.seq_place = -1;
    G.last_place = -1;
    chance_seed = rv_hash32(ng.seed ^ 0x5bd1e995u);
    /* what the player's calling makes of them, and the points they spent */
    trait_start(g_char, G.metric);
    for (int f = 0; f < FA_COUNT; ++f) G.stand[f] = 0;
    /* the people */
    for (int i = 0; i < S.nnpc; ++i) {
        NpcRt &r = G.npc[i];
        const Npc &n = S.npc[i];
        r.pos = n.home_pos;
        r.yaw = n.home_yaw;
        r.area = n.area;
        r.hp = n.hp_max;
        r.flags = n.init_flags;
        r.alpha = 1;
        r.dest = n.home_pos;
        r.think_t = (float)i * 0.37f;
    }
    /* the player wakes where the sea left them */
    G.pos = S.spawn_pos;
    G.yaw = S.spawn_yaw;
    /* and someone may be waiting there */
    if (S.open_npc >= 0) {
        NpcRt &r = G.npc[S.open_npc];
        V3 fwd = v3(rv_sin(G.yaw), 0, rv_cos(G.yaw)), side = v3(fwd.z, 0, -fwd.x);
        V3 at = G.pos + fwd * 2.4f;
        for (int k = 0; k < 10; ++k) {
            V3 c = G.pos + fwd * (2.4f + 0.4f * k) + side * (k & 1 ? -0.9f : 0.9f);
            c.y = W.ground(c + v3(0, 1.5f, 0), AREA_ISLAND);
            if (!W.blocked(c, 0.35f, AREA_ISLAND) && W.T.height(c.x, c.z) > 0.3f) { at = c; break; }
        }
        at.y = W.ground(at + v3(0, 1.5f, 0), AREA_ISLAND);
        r.pos = r.dest = at;
        r.area = AREA_ISLAND;
        r.yaw = rv_atan2(G.pos.x - at.x, G.pos.z - at.z);
        r.flags |= NF_WAIT;
    }
    G.clock = S.start_hour;
    life_new();
    love_new();
    visit_new();
    ending_who = -1;
    G.cam_yaw = G.yaw + RV_PI;
    G.cam_pitch = 0.32f;
    G.cam_dist = 7.0f;
    G.wield = G.charm = -1;
    G.charm_spent = G.lamp_shut = G.hat_off = G.specs_off = false;
    game_dress();
    karma_start();
    /* the sky */
    rv_memset(&g_sky, 0, sizeof g_sky);
    g_sky.hour = S.start_hour;
    g_sky.day_of_year = 1;
    g_sky.moon_phase = (int)(S.ng.seed % 8);
    Rng wr;
    wr.seed(ng.seed, "weather");
    int wx = wr.below(10);
    g_sky.weather = wx < 4 ? WX_CLEAR : wx < 7 ? WX_OVERCAST : wx < 9 ? WX_MIST : WX_RAIN;
    g_sky.set_season(S.season, S.snow, wx);
    g_sky.fog_scale = g_set.fog == 0 ? 0.6f : g_set.fog == 2 ? 1.5f : 1.0f;
    static const char *const DS[] = {"none", "storm", "flood", "fog", "fire", "plague", "eclipse", "bloodmoon", "quake", "dead", "ship", "snow", "frost", "gale"};
    const char *dsk = S.doom ? S.doom->get_def("sky", "storm") : "storm";
    for (int i = 0; i < RV_COUNT(DS); ++i)
        if (rv_streq(dsk, DS[i])) g_sky.doom_sky = i;
    G.clock = S.start_hour;
    G.popup = POP_INTRO;
    amb.tag = 0;
    return true;
}

void game_free()
{
    life_free();
    snd_stop_all();
    amb.surf = amb.wind = amb.rain = amb.fire = amb.crickets = amb.stream = amb.wash = -1;
    amb.tag = 0;
    if (G.model_ok) char_free(&G.model);
    G.model_ok = false;
    for (int i = 0; i < MAX_NPCS; ++i)
        if (G.npc[i].model_ok) { char_free(&G.npc[i].model); G.npc[i].model_ok = false; }
    G.active = false;
}

/* ----------------------------------------------------------- the camera */

namespace {
float cam_in_k;          /* 0 outdoors .. 1 in a roofed room, eased */
float cam_high_k;        /* 0 .. 1 out on a high gallery, under a cap or a roof, eased */
bool cam_was_in;
float cam_settle;        /* after stepping indoors, the view tilts down once */
}

/* once a frame: indoors the camera comes in a little, and on stepping in it
 * tilts down to see over the near walls, after which the player may tilt
 * it as they like */
void camera_update(float dt)
{
    int ib = W.inside(G.pos + v3(0, 0.5f, 0), G.area);
    bool roofed = false;
    if (ib >= 0)
        for (int s = 0; s < W.bld[ib].nsec; ++s) if (!W.bld[ib].sec[s].roofless) roofed = true;
    cam_in_k += ((roofed ? 1.0f : 0.0f) - cam_in_k) * clampf(dt * 3.0f, 0, 1);
    if (roofed && !cam_was_in) cam_settle = 0.7f;
    cam_was_in = roofed;
    if (cam_settle > 0) {
        cam_settle -= dt;
        if (g_in.btn[MB_RIGHT] && g_in.dragged[MB_RIGHT]) cam_settle = 0;
        else if (G.cam_pitch < 0.62f) G.cam_pitch += (0.62f - G.cam_pitch) * clampf(dt * 6.0f, 0, 1);
    }
    /* indoors, not so low as to look through the floor */
    if (roofed && G.cam_pitch < 0.15f) G.cam_pitch = 0.15f;
    /* out on a gallery high up a building (a lighthouse's, a windmill's):
     * the camera keeps low and near, under whatever caps the building */
    bool high = false;
    for (int i = 0; i < W.nfloor && !high; ++i) {
        const Floor &f = W.floor[i];
        if (f.area != G.area || f.building < 0 || rv_fabs(G.pos.y - f.y) > 0.35f) continue;
        /* (an upper storey is a room, and the cut-away shows it) */
        if (f.y < W.bld[f.building].floor_y + 3.0f || W.bld[f.building].storey > 0) continue;
        float dx = G.pos.x - f.x, dz = G.pos.z - f.z;
        float lx = dx * f.c - dz * f.s, lz = dx * f.s + dz * f.c;
        if (rv_fabs(lx) <= f.hx + 0.2f && rv_fabs(lz) <= f.hz + 0.2f) high = true;
    }
    cam_high_k += ((high ? 1.0f : 0.0f) - cam_high_k) * clampf(dt * 3.0f, 0, 1);
}

void game_camera(M4 *view, M4 *proj, int w, int h)
{
    V3 head = G.pos + v3(0, 1.55f, 0);
    float dist = G.cam_dist;
    if (G.area != AREA_ISLAND) dist = rv_min(dist, 5.0f);
    dist = dist + (rv_min(dist, 7.0f) - dist) * cam_in_k;
    float pitch = G.cam_pitch;
    dist = dist + (rv_min(dist, 5.0f) - dist) * cam_high_k;
    pitch = pitch + (rv_min(pitch, 0.2f) - pitch) * cam_high_k;
    V3 dir = v3(rv_sin(G.cam_yaw) * rv_cos(pitch), rv_sin(pitch), rv_cos(G.cam_yaw) * rv_cos(pitch));
    /* looking up: aim a little above the head, toward the sky */
    V3 at = head + v3(0, rv_max(0.0f, -pitch) * 1.1f, 0);
    V3 eye = head + dir * dist;
    if (G.area == AREA_ISLAND) {
        /* the ground behind: come in along the line rather than rise, so
         * looking up still looks up */
        float d = dist;
        for (int k = 0; k < 14 && d > 1.0f; ++k) {
            if (eye.y >= W.T.height(eye.x, eye.z) + 0.4f) break;
            d *= 0.86f;
            eye = head + dir * d;
        }
        float g = W.T.height(eye.x, eye.z);
        if (eye.y < g + 0.4f) eye.y = g + 0.4f;
    } else {
        const Area &a = W.area[G.area];
        eye.y = rv_min(eye.y, a.ceil_y - 0.3f);
    }
    if (G.shake > 0) eye = eye + v3(rv_sin(G.played * 47.0f), rv_sin(G.played * 61.0f), 0) * (G.shake * 0.08f);
    G.cam_eye = eye;
    G.cam_at = at;
    *view = M4::lookat(eye, at, v3(0, 1, 0));
    *proj = M4::perspective(55.0f * RV_DEG, (float)w / (float)(h > 0 ? h : 1), 0.25f, 2500.0f);
}

/* -------------------------------------------------------------- picking */

Pick game_pick(float mx, float my, int w, int h)
{
    Pick p;
    p.hs = p.npc = -1;
    p.t = 1e9f;
    p.has_ground = false;
    M4 view, proj;
    game_camera(&view, &proj, w, h);
    M4 vp = proj * view, inv;
    if (!vp.invert(inv)) return p;
    float nx = mx / w * 2.0f - 1.0f, ny = 1.0f - my / h * 2.0f;
    /* points at the near and far planes */
    float a[4] = {nx, ny, -1, 1}, b[4] = {nx, ny, 1, 1};
    V3 pa, pb;
    {
        float o[4];
        for (int r = 0; r < 4; ++r) o[r] = inv.m[0 * 4 + r] * a[0] + inv.m[1 * 4 + r] * a[1] + inv.m[2 * 4 + r] * a[2] + inv.m[3 * 4 + r] * a[3];
        pa = v3(o[0] / o[3], o[1] / o[3], o[2] / o[3]);
        for (int r = 0; r < 4; ++r) o[r] = inv.m[0 * 4 + r] * b[0] + inv.m[1 * 4 + r] * b[1] + inv.m[2 * 4 + r] * b[2] + inv.m[3 * 4 + r] * b[3];
        pb = v3(o[0] / o[3], o[1] / o[3], o[2] / o[3]);
    }
    V3 o = pa, d = norm(pb - pa);
    bool dark = game_dark_here();
    /* the ground or floor */
    float tg = 1e9f;
    if (G.area == AREA_ISLAND && W.inside(G.pos + v3(0, 0.5f, 0), G.area) < 0) {
        V3 hit;
        if (W.T.ray(o, d, 600.0f, &hit)) { tg = len(hit - o); p.ground = hit; p.has_ground = true; }
        /* a gallery, a deck or a pier before the ground (not the upper
         * floor of a building the camera has backed into, which is not shown) */
        float tf;
        int cb = W.inside(o, G.area, 0);
        if (W.ray_floor(o, d, G.area, p.has_ground ? tg : 600.0f, &tf, cb) >= 0) { tg = tf; p.ground = o + d * tf; p.has_ground = true; }
    }
    if (!p.has_ground && rv_fabs(d.y) > 1e-4f) {
        float t = (G.pos.y - o.y) / d.y;
        if (t > 0) { tg = t; p.ground = o + d * t; p.has_ground = true; }
    }
    /* people */
    for (int n = 0; n < S.nnpc; ++n) {
        if (!npc_visible(n) || (dark && ghost_shine(n) <= 0.02f && ghost_wisp(n) <= 0.02f)) continue;
        const NpcRt &r = G.npc[n];
        float ox = o.x - r.pos.x, oz = o.z - r.pos.z;
        float aa = d.x * d.x + d.z * d.z, bb = 2 * (ox * d.x + oz * d.z), cc = ox * ox + oz * oz - 0.45f * 0.45f;
        float disc = bb * bb - 4 * aa * cc;
        if (disc < 0 || aa < 1e-8f) continue;
        /* the stretch of the ray inside their column, cut to their height,
         * so that one seen from above is found through the top */
        float sq = rv_sqrt(disc), t0 = (-bb - sq) / (2 * aa), t1 = (-bb + sq) / (2 * aa);
        if (t1 < 0) continue;
        if (t0 < 0) t0 = 0;
        float ylo = r.pos.y, yhi = r.pos.y + S.npc[n].look.height + 0.1f;
        if (rv_fabs(d.y) > 1e-6f) {
            float ta = (ylo - o.y) / d.y, tb = (yhi - o.y) / d.y;
            if (ta > tb) { float q = ta; ta = tb; tb = q; }
            if (ta > t0) t0 = ta;
            if (tb < t1) t1 = tb;
        } else if (o.y < ylo || o.y > yhi) continue;
        if (t0 > t1) continue;
        if (t0 < p.t) { p.t = t0; p.npc = n; }
    }
    /* animals */
    if (!dark) {
        float ta;
        int a = life_pick(o, d, 120.0f, &ta);
        if (a >= 0 && ta < p.t) { p.t = ta; p.npc = a; }
    }
    float th;
    int h2 = W.pick(o, d, G.area, 200.0f, &th);
    if (h2 >= 0 && th < p.t) {
        if (!dark || W.hs[h2].kind == HS_STAIRS) { p.hs = h2; p.t = th; p.npc = -1; }
    }
    if (p.t > tg && (p.hs >= 0 || p.npc >= 0) && tg < p.t - 1.0f) { p.hs = p.npc = -1; }
    return p;
}

const char *game_hs_label(int h, char *buf, int cap)
{
    const Hotspot &e = W.hs[h];
    if (e.kind == HS_ITEM) {
        for (int i = 0; i < 4; ++i)
            if (e.contents[i] >= 0) { rv_strcpy(buf, thing_name(e.contents[i]), cap); text_cap(buf); return buf; }
    }
    rv_strcpy(buf, e.name ? e.name : "something", cap);
    text_cap(buf);
    return buf;
}

const char *game_npc_label(int n, char *buf, int cap)
{
    if (is_animal_id(n)) { life_animal_label(n, buf, cap); text_cap(buf); return buf; }
    const NpcRt &r = G.npc[n];
    const Npc &np = S.npc[n];
    int gf = ghost_form(n);
    if (r.flags & NF_INTRO) person_name(&np.p, buf, cap);
    else if (ghost_hidden(n)) rv_strcpy(buf, "a faint light", cap);
    else if (gf == GF_LIGHT) rv_strcpy(buf, "a drifting light", cap);
    else rv_strcpy(buf, np.arch->get_def("title", "a stranger"), cap);
    if (r.flags & NF_DEAD) rv_strcat(buf, " (dead)", cap);
    text_cap(buf);
    return buf;
}

/* ------------------------------------------------------ looking-glasses */

namespace {

int mirror_of(int h)
{
    if (h < 0) return -1;
    for (int i = 0; i < W.nmirror; ++i)
        if (W.mirror[i].hs == h) return i;
    return -1;
}

/* how the house keeps its glasses: 0 bare, 1 draped in crape, 2 turned to
 * the wall (until the player uncovers one) */
int mirror_veil(int mi)
{
    if (mi < 0 || !S.theme) return 0;
    const Mirror &m = W.mirror[mi];
    if (m.hs >= 0 && (W.hs[m.hs].flags & HF_OPEN)) return 0;
    const char *v = S.theme->get_def("mirrors", "");
    return rv_streq(v, "draped") ? 1 : rv_streq(v, "turned") ? 2 : 0;
}

/* cracked from corner to corner: by the player's own folly, or every glass
 * on the island when the doom's second warning says so */
bool mirror_cracked(int mi)
{
    if (mi < 0) return false;
    const Mirror &m = W.mirror[mi];
    if (m.hs >= 0 && (W.hs[m.hs].flags & HF_BROKEN)) return true;
    if (G.doom_stage < 2 || !S.doom) return false;
    static u32 seed = 0;
    static int known = -1;
    if (known < 0 || seed != S.ng.seed) {
        TextCtx c;
        ctx_clear(&c, rv_hash2(S.ng.seed, 1u));
        const char *t = rec_text(S.doom, "warn2", &c);
        known = t && rv_strstr(t, "mirror") ? 1 : 0;
        seed = S.ng.seed;
    }
    return known == 1;
}

/* dark enough, and a light in hand, for the old dare */
bool glass_hour(int h)
{
    int mi = mirror_of(h);
    if (mi < 0 || mirror_veil(mi) || (W.hs[h].flags & (HF_USED | HF_BROKEN))) return false;
    bool dark = G.area != AREA_ISLAND || g_sky.darkness > 0.45f;
    return dark && game_has_light();
}

}  // namespace

int game_verbs(int h, int n, int *out, int cap)
{
    int k = 0;
#define ADD(v) do { if (k < cap) out[k++] = (v); } while (0)
    if (is_animal_id(n)) return life_animal_verbs(n, out, cap);
    if (n >= 0) {
        if (!(G.npc[n].flags & NF_DEAD)) { ADD(V_TALK); ADD(V_LOOK); ADD(V_ATTACK); }
        else ADD(V_LOOK);
        /* one who passes for the living is not prayed for until they are
         * known, or seen to flicker */
        if (is_ghost(n) && k < cap &&
            (ghost_form(n) != GF_SEEMING || (G.npc[n].flags & (NF_INTRO | NF_GLASS)) || ghost_presence(n) > 0.1f)) ADD(V_PRAY);
        return k;
    }
    if (h < 0) return 0;
    const Hotspot &e = W.hs[h];
    switch (e.kind) {
    case HS_ITEM: ADD(V_TAKE); ADD(V_LOOK); break;
    case HS_CONTAINER: ADD(V_OPEN); ADD(V_LOOK); break;
    case HS_SPOT: ADD(V_SEARCH); ADD(V_LOOK); break;
    case HS_DOOR: ADD(V_OPEN); ADD(V_LOOK); break;
    case HS_MECH: ADD(V_USE); ADD(V_LOOK); break;
    case HS_GRAVE: ADD(V_READ); ADD(V_SEARCH); ADD(V_PRAY); break;
    case HS_SIGN: ADD(V_READ); break;
    case HS_ALTAR: ADD(V_LOOK); ADD(V_PRAY); ADD(V_SEARCH); break;
    case HS_FIRE: ADD(V_LOOK); ADD(V_LIGHT); break;
    case HS_BOAT: ADD(V_USE); ADD(V_LOOK); break;
    case HS_STAIRS: ADD(V_GO); ADD(V_LOOK); break;
    case HS_WATER: ADD(V_LOOK); break;
    default: ADD(V_LOOK); break;
    }
    if (e.flags & HF_STORY) { k = 0; ADD(V_USE); ADD(V_LOOK); }
    /* with its key in the bag, a door or box can be unlocked, and locked again */
    if ((e.kind == HS_DOOR || e.kind == HS_CONTAINER) && e.key >= 0 && has_thing(e.key)) {
        if (e.lock == LK_KEY) ADD(V_UNLOCK);
        else if (e.lock == LK_NONE) ADD(V_LOCK);
    }
    /* anything fixed in its place can be looked at closely, in a window
     * that shows it where it stands */
    if (e.kind != HS_ITEM && e.kind != HS_DOOR && e.kind != HS_STAIRS && e.kind != HS_WATER) ADD(V_EXAMINE);
    int mi = mirror_of(h);
    if (mi >= 0 && mirror_veil(mi)) ADD(V_UNCOVER);
    if (mi >= 0 && glass_hour(h)) ADD(V_INVOKE);
#undef ADD
    return k;
}

/* --------------------------------------------------------- the verbs */

namespace {

void sitter_look(const Painting &pt, Look *lk);   /* below, with the drawing */

/* "a woman with auburn hair", as the painter drew her */
void sitter_words(const Painting &pt, char *out, int cap)
{
    const Person *p = painting_sitter(&pt);
    if (!p) { rv_strcpy(out, "a sitter no one now can name", cap); return; }
    int age = rv_clamp(pt.year - p->born, 1, 100);
    const char *who = p->sex ? (age < 26 ? "a young woman" : age < 58 ? "a woman" : "an old woman")
                             : (age < 26 ? "a young man" : age < 58 ? "a man" : "an old man");
    Look lk;
    sitter_look(pt, &lk);
    if (lk.hat == HAT_NONE || lk.hat >= HAT_COUNT) rv_fmt(out, cap, "%s with %s hair", who, hair_word(lk.hair_col));
    else rv_strcpy(out, who, cap);
}

int ghost_in_glass(int n);   /* with the drawing: 0 not in it, 1 as in the room, 2 there whole */

/* a person as the glass shows them: their name if the player has it */
void glass_who(int n, char *out, int cap)
{
    const Npc &np = S.npc[n];
    if (G.npc[n].flags & NF_INTRO) { person_name(&np.p, out, cap); return; }
    const char *a = np.p.age < 14 ? "a child" : np.p.sex ? (np.p.age > 58 ? "an old woman" : "a woman") : (np.p.age > 58 ? "an old man" : "a man");
    rv_strcpy(out, a, cap);
}

/* what the glass shows besides the player: who stands before it, and who
 * does not show in it at all. A ghost the glass gives away is known for one
 * after; finding out each is worth something */
void glass_words(V3 c, V3 face, bool hand)
{
    int said = 0;
    for (int n = 0; n < S.nnpc && said < 3; ++n) {
        NpcRt &r = G.npc[n];
        if (r.area != G.area || (r.flags & (NF_HIDDEN | NF_FREED))) continue;
        V3 rel = r.pos - c;
        if (len(rel) > 9.0f || dot(face, rel) < 0.2f) continue;
        char who[96];
        glass_who(n, who, sizeof who);
        char Who[96];
        rv_strcpy(Who, who, sizeof Who);
        text_cap(Who);
        if (!is_ghost(n)) {
            if (dist(r.pos, G.pos) < 6.0f) {
                game_messagef("Over your shoulder, in the glass, %s is watching you%s.", who, hand ? " look at yourself" : "");
                ++said;
            }
            continue;
        }
        int gf = ghost_form(n), glass = ghost_in_glass(n);
        bool in_room = r.alpha > 0.05f && gf != GF_LIGHT && gf != GF_UNSEEN;
        bool tells = false;
        if (glass == 0) {
            if (!in_room) continue;
            game_messagef("%s stands at your shoulder. In the glass the room behind you is empty.", Who);
            tells = true;
        } else if (glass == 2) {
            game_messagef("In the glass, and only in the glass, %s stands behind you, quite still, looking at the back of your head.", who);
            tells = true;
        } else if (in_room) {
            game_messagef("%s is in the glass as well, a shade fainter than the room around %s.", Who, S.npc[n].p.sex ? "her" : "him");
        } else {
            continue;
        }
        ++said;
        if (tells && !(r.flags & NF_GLASS)) {
            r.flags |= NF_GLASS;
            G.score += 15;
            rep(M_CURIOSITY, 1.0f);
            rep(M_COURAGE, 0.5f);
            sfx("heartbeat", 0.8f);
            game_message("You know now what you are dealing with.", UI_GOLD);
        }
    }
    if (!said) {
        static const char *const OWN[4] = {
            "Your own face looks back at you, paler than you remember it, and older.",
            "Your own face, and behind it the room, all a little greener and further away than the room itself.",
            "You look into your own eyes, and for a moment it seems that they are a fraction slower than you to look away.",
            "Only yourself, salt-stained and tired, and the room behind you holding very still."};
        u32 k = rv_hash2(S.ng.seed, (u32)(G.played / 30.0f)) & 3u;
        game_message(OWN[k], UI_INK);
    }
}

/* a glass at a glance */
void mirror_brief(int h)
{
    int mi = mirror_of(h);
    const Hotspot &e = W.hs[h];
    bool cheval = e.prop == P_CHEVAL;
    int veil = mirror_veil(mi);
    if (veil == 1) game_message(cheval ? "A tall cheval glass, draped from top to foot in black crape, as is done in a house of mourning."
                                       : "A looking-glass hung over with black crape, as is done in a house where someone has died.", UI_INK);
    else if (veil == 2) game_message(cheval ? "A cheval glass swung round on its stand to face the wall."
                                            : "A looking-glass turned with its face to the wall, its back of old brown deal showing.", UI_INK);
    else if (mirror_cracked(mi)) game_message("A looking-glass cracked from corner to corner, so that the room in it is two rooms, not quite agreeing.", UI_INK);
    else game_message(cheval ? "A tall cheval glass on its swing-stand, tilted a degree from true, so that the room in it leans a little."
                             : "An old looking-glass, the silvering gone to freckles about the edges.", UI_INK);
}

/* a close look into it */
void mirror_words(int h)
{
    int mi = mirror_of(h);
    if (mi < 0) return;
    if (mirror_veil(mi)) {
        game_message(S.theme && rv_streq(S.theme->get_def("mirrors", ""), "draped")
                     ? "In a house of mourning the glasses are covered, so that the dead may not see themselves in them and be caught there, or come back by them."
                     : "Someone in this house could not bear to look, or could not bear to be looked at.", UI_DIM);
        return;
    }
    const Mirror &m = W.mirror[mi];
    glass_words(m.c, m.nrm, false);
    if (glass_hour(h)) game_message("An old dare comes back to you from the nursery: one candle, a looking-glass in the dark, and a dead woman's name said into it three times.", UI_DIM);
}

void uncover_glass(int h)
{
    int mi = mirror_of(h);
    if (mi < 0 || !mirror_veil(mi)) return;
    bool draped = mirror_veil(mi) == 1;
    W.hs[h].flags |= HF_OPEN;
    rep(M_CURIOSITY, 1.0f);
    rep(M_COURAGE, 0.5f);
    sfx(draped ? "paper" : "creak_floor");
    game_message(draped ? "You lift the crape away. It is heavier than it looks, and cold." : "You turn the glass round to face the room.", UI_INK);
    /* the first glass uncovered: who was waiting in it */
    bool first = true;
    for (int i = 0; i < W.nmirror; ++i)
        if (i != mi && W.mirror[i].hs >= 0 && (W.hs[W.mirror[i].hs].flags & HF_OPEN)) first = false;
    int g = -1;
    for (int n = 0; n < S.nnpc && g < 0; ++n)
        if (is_ghost(n) && !(G.npc[n].flags & NF_FREED)) g = n;
    if (first && g >= 0) {
        char who[96];
        glass_who(g, who, sizeof who);
        game_messagef("For the space of a breath, before your own face comes into it, there is another face in the glass: %s, looking out as from a window, surprised to be seen.", who);
        sfx("ghost_appear", 0.7f);
        G.score += 10;
    }
    const Mirror &m = W.mirror[mi];
    glass_words(m.c, m.nrm, false);
}

/* the old dare, said into the glass by candlelight */
void invoke_glass(int h)
{
    Hotspot &e = W.hs[h];
    int mi = mirror_of(h);
    if (mi < 0 || !glass_hour(h)) { game_message("Not now: it wants the dark, and a light in your hand.", UI_DIM); return; }
    /* whose name: a dead woman the player knows by name, else the rhyme's */
    int who = -1;
    for (int pass = 0; pass < 2 && who < 0; ++pass)
        for (int n = 0; n < S.nnpc && who < 0; ++n) {
            const NpcRt &r = G.npc[n];
            if (!is_ghost(n) || S.npc[n].p.sex != 1 || (r.flags & NF_FREED)) continue;
            if (pass == 0 && !(r.flags & NF_INTRO)) continue;
            who = n;
        }
    char nm[64];
    if (who >= 0 && (G.npc[who].flags & NF_INTRO)) rv_strcpy(nm, S.npc[who].p.first, sizeof nm);
    else rv_strcpy(nm, "Mary", sizeof nm);
    game_messagef("You hold the light low, look into your own eyes in the glass, and say it: \"%s.\" And again: \"%s.\" And a third time: \"%s.\"", nm, nm, nm);
    e.flags |= HF_USED;
    rep(M_CURIOSITY, 1.5f);
    rep(M_COURAGE, 1.0f);
    rep(M_PIETY, -1.0f);
    sfx("whisper_name");
    bool first = true;
    for (int i = 0; i < W.nmirror; ++i)
        if (i != mi && W.mirror[i].hs >= 0 && (W.hs[W.mirror[i].hs].flags & HF_USED)) first = false;
    const Mirror &m = W.mirror[mi];
    if (who >= 0 && !(G.npc[who].flags & (NF_HIDDEN | NF_DEAD))) {
        NpcRt &r = G.npc[who];
        /* she comes, and stands behind the one who called */
        V3 f = flat(m.nrm);
        f = len(f) > 0.1f ? norm(f) : v3(0, 0, 1);
        V3 at = G.pos + f * 1.1f;
        V3 sp;
        if (stand_spot(at, 1.0f, G.area, at, &sp, m.bld)) {
            r.pos = sp;
            r.area = (u8)G.area;
            V3 d = flat(G.pos - sp);
            r.yaw = rv_atan2(d.x, d.z);
        }
        r.flags |= NF_GLASS;
        sfx("ghost_appear");
        char Nm[96];
        glass_who(who, Nm, sizeof Nm);
        text_cap(Nm);
        int att = npc_attitude(who);
        if (att == ATT_HOSTILE) {
            game_messagef("The flame lies down flat. In the glass, close behind your own face, there is another face, and it is smiling. %s does not care to be called like a servant.", Nm);
            r.flags |= NF_ANGRY;
        } else if (att >= ATT_FRIENDLY) {
            game_messagef("Behind you in the glass a face comes up out of the dark, the way a drowned face comes up through water, and it is %s, and %s is glad of you.", Nm, "she");
            talk_to(who);
        } else {
            game_messagef("%s looks at you out of the glass for a long time, and then past you, at something over your shoulder, as if to show you which way to go.", Nm);
            for (int s2 = 0; s2 < S.nstep; ++s2) {
                Step &st = S.step[s2];
                if ((st.flags & SF_DONE) || !(st.flags & SF_KNOWN) || !step_ready(s2)) continue;
                char b[400];
                step_hint(s2, rv_min((int)st.hints, 2), b, sizeof b);
                game_message(b, UI_GOLD);
                break;
            }
        }
        if (first) G.score += 25;
        return;
    }
    u32 roll = rv_hash3(S.ng.seed, (u32)h, 0x6d617279u) % 100u;
    if (roll < 40) {
        game_message("Nothing. Your own face, and the flame behind it. Then, from the far side of the glass and very close, something breathes on it, and the mist of that breath stays a long moment after the room has gone quiet again.", UI_INK);
        sfx("breath");
    } else if (roll < 72) {
        game_message("The light gutters. In the dark the glass holds a faint grey shine of its own, and in it, for as long as you can bear to look, is a room very like this one, where someone sits with their back to you, waiting.", UI_INK);
        sfx("candle_out");
    } else {
        game_message("A crack runs across the glass with a sound like ice going on a pond, from corner to corner, and divides your face in two.", UI_INK);
        e.flags |= HF_BROKEN;
        sfx("glass_break");
    }
    if (first) G.score += 10;
}

/* a painting at a glance */
void painting_brief(int h)
{
    const Painting *pt = story_painting(h);
    if (!pt) return;
    char w[96];
    switch (pt->kind) {
    case PK_PORTRAIT: sitter_words(*pt, w, sizeof w); game_messagef("A portrait of %s, with a brass plate beneath.", w); break;
    case PK_LANDSCAPE: game_messagef("A painting of %s, dark with old varnish.", pt->place >= 0 ? W.place[pt->place].name : S.island); break;
    case PK_SEA: game_message("A sea piece in a heavy frame.", UI_INK); break;
    default: game_message("A still life on a dark ground.", UI_INK); break;
    }
}

/* a painting looked at closely: what it shows, its plate, and what the
 * player makes of it */
void painting_words(int h)
{
    const Painting *pt = story_painting(h);
    if (!pt) return;
    char plate[128], w[96];
    painting_plate(h, plate, sizeof plate);
    static const char *const LIGHT[4] = {"in a fair, even light", "at sunset, the sky gone to embers",
                                         "under a hard white moon", "under a sky like a bruise"};
    switch (pt->kind) {
    case PK_PORTRAIT: {
        sitter_words(*pt, w, sizeof w);
        game_messagef("A portrait of %s, painted to the waist against a dark ground. The eyes follow you, as such eyes do.", w);
        break;
    }
    case PK_LANDSCAPE:
        game_messagef("%s %s, painted by someone who loved it, or feared it.", pt->place >= 0 ? W.place[pt->place].name : S.island,
                      LIGHT[rv_clamp((int)pt->light, 0, 3)]);
        break;
    case PK_SEA:
        if (pt->place >= 0) game_messagef("The %s on her beam ends among the rocks, her masts going, a white sea breaking over her.", S.ship);
        else game_messagef("%s seen from the sea, %s.", S.island, LIGHT[rv_clamp((int)pt->light, 0, 3)]);
        break;
    default: {
        char a[3][64];
        int n = 0;
        for (int k = 0; k < 3; ++k)
            if (pt->item[k] >= 0) rv_strcpy(a[n++], item_def(pt->item[k]).name, sizeof a[0]);
        if (n == 3) game_messagef("Painted on a dark ground: %s, %s and %s.", a[0], a[1], a[2]);
        else if (n == 2) game_messagef("Painted on a dark ground: %s and %s.", a[0], a[1]);
        else game_message("Painted on a dark ground: things set out to be looked at.", UI_INK);
        break;
    }
    }
    game_messagef("The brass plate reads: %s.", plate);
    if (W.hs[h].kind == HS_SPOT) game_message("It hangs a little askew on its cord, as if it had been lifted down and put back in a hurry.", UI_DIM);
    if (pt->kind == PK_PORTRAIT) {
        const Person *p = painting_sitter(pt);
        int n = pt->npc;
        bool met = n >= 0 && (G.npc[n].flags & NF_INTRO);
        if (p) game_heard(p);
        if (n >= 0 && n == S.role[R_LOVER] && goal_of(G_LOVER) >= 0) {
            game_message("It is the face you crossed the sea to find.", UI_GOLD);
            know_goal(G_LOVER);
        } else if (n >= 0 && S.npc[n].state == NS_GHOST && met) {
            game_messagef("You know that face. You have seen it on the island, not a day older than the paint, and the paint is old.");
        } else if (pt->step >= 0) {
            game_message("The year is lettered large, as if someone meant it to be remembered.", UI_DIM);
        }
    }
}

void look_hs(int h)
{
    Hotspot &e = W.hs[h];
    mark_seen_steps(h, -1);
    e.flags |= HF_LOOKED;
    rep(M_CURIOSITY, 0.3f);
    TextCtx c;
    ctx_clear(&c, rv_hash2(S.ng.seed, (u32)h));
    if (e.kind == HS_ITEM) {
        for (int i = 0; i < 4; ++i)
            if (e.contents[i] >= 0) { game_message(item_def(S.thing[e.contents[i]].def).desc, UI_INK); return; }
    }
    if (e.kind == HS_GRAVE || (e.kind == HS_SIGN && e.sub && rv_streq(e.sub, "cross") == false && story_grave_person(h) >= 0)) {
        int pi = story_grave_person(h);
        if (pi >= 0) {
            c.dead = &S.person[pi];
            const List *l = db_list("epitaph");
            const char *t = l && l->n ? l->e[rv_hash2(S.ng.seed, (u32)h) % (u32)l->n] : "Here lies {dead.full}.";
            char b[400];
            text_expand(b, sizeof b, t, &c);
            game_message(b, UI_INK);
            if (S.lover_grave == h) {
                know_goal(G_LOVER);
                if (S.theme->has("epitaph")) game_message(rec_text(S.theme, "epitaph", &c), UI_GOLD);
            }
            return;
        }
    }
    if (e.flags & HF_STORY) {
        /* the way off */
        know_goal(G_ESCAPE);
        for (int s = 0; s < S.nstep; ++s)
            if (S.step[s].goal == 0 && (S.step[s].tmpl == T_ASSEMBLE || S.step[s].tmpl == T_SIGNAL)) S.step[s].flags |= SF_SEEN | SF_KNOWN;
        c.seed = rv_hash2(S.ng.seed, 77);
        game_message(rec_text(S.escape, "look", &c), UI_INK);
        bool missing = false;
        for (int s = 0; s < S.nstep; ++s) {
            const Step &st = S.step[s];
            if (st.tmpl == T_ASSEMBLE && st.goal == 0 && !(st.flags & SF_DONE) && st.need >= 0) {
                if (!missing) game_message(rec_text(S.escape, "need", &c), UI_DIM);
                missing = true;
                game_messagef("It still wants %s.", thing_name(st.need));
            }
        }
        if (!missing) game_message("Everything she needs is aboard.", UI_GOLD);
        return;
    }
    if (e.lock != LK_NONE && e.kind != HS_WATER) { game_message(lock_words(e.lock), UI_DIM); return; }
    if (mirror_of(h) >= 0) { mirror_brief(h); return; }
    if (e.prop == P_PAINTING && story_painting(h)) {
        painting_brief(h);
        /* the clue to what is behind it, whatever the picture */
        if (e.kind == HS_SPOT) game_message("It hangs a little askew on its cord, as if it had been lifted down and put back in a hurry.", UI_DIM);
        return;
    }
    const Rec *sp = e.sub ? db_rec("spot", e.sub) : 0;
    if (sp && sp->has("look")) { game_message(rec_text(sp, "look", &c), UI_INK); return; }
    if (e.kind == HS_WATER) { say(e.sub && rv_streq(e.sub, "pond") ? "look.pond" : "look.sea", "Dark water."); return; }
    if (e.kind == HS_STAIRS) { game_message(e.sub && rv_streq(e.sub, "up") ? "Steps lead up." : "Steps lead down into the dark.", UI_INK); return; }
    if (e.place >= 0 && (e.kind == HS_FEATURE || e.kind == HS_ALTAR)) {
        const Rec *pr = W.place[e.place].rec;
        if (pr && pr->has("look") && (h % 3) == 0) { game_message(rec_text(pr, "look", &c), UI_INK); return; }
    }
    game_messagef("%s.", e.name ? e.name : "Nothing remarkable");
}

/* a close look: what Look says, kept in a window with the thing drawn as it
 * stands, and anything more a close look finds */
void examine_hs(int h)
{
    G.pop_ntext = 0;
    msg_capture = true;
    const Hotspot &e = W.hs[h];
    if (e.prop == P_PAINTING && story_painting(h)) {
        mark_seen_steps(h, -1);
        W.hs[h].flags |= HF_LOOKED;
        rep(M_CURIOSITY, 0.4f);
    } else {
        look_hs(h);
    }
    if (e.kind == HS_CONTAINER && e.lock == LK_NONE) {
        bool any = false;
        for (int i = 0; i < 4; ++i) any = any || e.contents[i] >= 0;
        if (e.flags & HF_OPEN) game_message(any ? "Something is still inside." : "You have been through it already.", UI_DIM);
    }
    if (e.prop == P_PAINTING) painting_words(h);
    if (mirror_of(h) >= 0) mirror_words(h);
    msg_capture = false;
    if (!G.pop_ntext) game_messagef("%s.", e.name ? e.name : "Nothing remarkable");
    G.pop_hs = h;
    G.pop_t = 0;
    G.popup = POP_SCENE;
}

void read_hs(int h)
{
    const Hotspot &e = W.hs[h];
    if (e.kind == HS_GRAVE || story_grave_person(h) >= 0) { look_hs(h); return; }
    /* an inn's board: say what is painted on it */
    if (e.kind == HS_SIGN && e.place >= 0)
        for (int bi = 0; bi < W.nbld; ++bi) {
            if (W.bld[bi].place != e.place) continue;
            const char *pic = inn_sign_words(W, bi);
            if (!pic) continue;
            game_messagef("The board creaks on its bracket. On it is %s, and beneath, in letters the weather has worn, %s.",
                          pic, W.place[e.place].name);
            rep(M_CURIOSITY, 0.2f);
            return;
        }
    TextCtx c;
    ctx_clear(&c, rv_hash2(S.ng.seed, (u32)h * 3u));
    /* a sign may carry a quotation */
    const Rec *const *rs;
    int n = db_recs("quote", &rs);
    if (n) {
        const Rec *q = rs[rv_hash2(S.ng.seed, (u32)h) % (u32)n];
        char b[600];
        text_expand(b, sizeof b, q->get_def("text", ""), &c);
        game_message(b, UI_GOLD);
        if (q->has("by")) game_messagef("-- %s", q->get("by"));
        rep(M_INTELLECT, 0.5f);
        return;
    }
    look_hs(h);
}

void go_stairs(int h)
{
    const Hotspot &e = W.hs[h];
    int t = e.target;
    if (t < 0) { game_message("The way is blocked by fallen stone.", UI_DIM); return; }
    /* a locked door over the stairs keeps them */
    if (e.lock != LK_NONE) { try_open(h); return; }
    const Hotspot &to = W.hs[t];
    int old = G.area;
    G.area = to.area;
    V3 f = v3(rv_sin(to.yaw), 0, rv_cos(to.yaw));
    V3 at = to.pos + f * (to.r + 0.8f);
    at.y = W.ground(at + v3(0, 1.0f, 0), G.area);
    /* down into a crypt or a cave: its own place to stand, inside its walls
     * at the foot of the way in, looking into the room */
    if (G.area != AREA_ISLAND && old == AREA_ISLAND && W.area[G.area].exit_hs == t) {
        const Area &A = W.area[G.area];
        at = A.spawn;
        f = v3(rv_sin(A.spawn_yaw), 0, rv_cos(A.spawn_yaw));
        at.y = W.ground(at + v3(0, 1.0f, 0), G.area);
    }
    /* never arrive inside a table or a wall */
    if (W.blocked(at, 0.34f, G.area)) {
        V3 c;
        if (stand_spot(to.pos, to.r + 1.6f, G.area, at, &c, side_of(to.pos, t, G.area))) at = c;
    }
    G.pos = at;
    G.yaw = rv_atan2(f.x, f.z);
    G.cam_yaw = G.yaw + RV_PI;
    G.npath = 0;
    sfx("step_stone");
    if (G.area != AREA_ISLAND) {
        G.dark_warned = 0;
        if (game_dark_here()) game_message(list_line("cant.dark") ? list_line("cant.dark") : "It is too dark to see.", UI_DIM);
    }
    /* followers come too */
    for (int n = 0; n < S.nnpc; ++n)
        if (G.npc[n].flags & NF_FOLLOW) { G.npc[n].area = (u8)G.area; G.npc[n].pos = G.pos - f * 1.2f; }
}

/* something left in the fairy ring: taken, by morning or sooner, and the
 * fair folk think the better of whoever left it; iron they hate */
bool fairy_gift(int t)
{
    int def = S.thing[t].def;
    const ItemDef &id = item_def(def);
    if (item_tag(def, "iron") || item_verb(def, "force")) {
        game_message("The grass shivers back from the iron, and the ring seems to draw in on itself.", UI_DIM);
        fame(FA_FAIRIES, -4.0f);
        return true;
    }
    bool gift = id.kind == IK_FOOD || id.kind == IK_GIFT || id.kind == IK_TRINKET || id.kind == IK_TREASURE;
    if (!gift) return false;
    if (game_thing_wanted(t)) { game_messagef("You may yet need %s.", thing_name(t)); return true; }
    float f = id.kind == IK_TREASURE ? 10.0f : id.kind == IK_FOOD ? 4.0f : 6.0f;
    game_messagef("You leave %s in the ring. When you look again, it is gone, and the grass is not even pressed where it lay.", thing_name(t));
    consume(t);
    sfx("fairy");
    fame(FA_FAIRIES, f);
    rep(M_CURIOSITY, 0.3f);
    return true;
}

void pray_at(int h, int n)
{
    if (h >= 0 && W.hs[h].kind == HS_ALTAR && W.hs[h].sub && rv_streq(W.hs[h].sub, "fairy")) {
        game_message("You kneel in the ring and pray. The grass is very still, as if it listened, and did not like what it heard.", UI_DIM);
        fame(FA_FAIRIES, -2.0f);
        rep(M_PIETY, 0.3f);
        return;
    }
    if (n >= 0 && is_ghost(n)) fame(FA_DEAD, 2.0f);
    rep(M_PIETY, 1.0f);
    life_deed(D_PIETY, G.pos, -1);
    sfx("sigh");
    if (n >= 0) {
        npc_bark(n, is_ghost(n) ? "thanks" : "bark");
        G.npc[n].regard += S.npc[n].like[M_PIETY] * 2.0f + 1.0f;
        game_message("You say a prayer for the dead, quietly, as well as you remember it.", UI_INK);
        return;
    }
    game_message(h >= 0 && W.hs[h].kind == HS_GRAVE ? "You bow your head over the grave. The wind takes the words."
                                                    : "You kneel a moment. Something in the stillness listens.", UI_INK);
}

/* the departure: the last word before the boat goes */
void depart_dialog();

void use_on_vehicle(int t, int h)
{
    for (int s = 0; s < S.nstep; ++s) {
        Step &st = S.step[s];
        if (st.tmpl != T_ASSEMBLE || st.hs != h || (st.flags & SF_DONE) || st.need < 0) continue;
        if (S.thing[st.need].def == S.thing[t].def) {
            consume(t);
            game_messagef("You fit %s to %s.", thing_name(t), W.hs[h].name);
            sfx("hammer");
            step_done(s);
            return;
        }
    }
    /* fire for the final step */
    for (int s = 0; s < S.nstep; ++s) {
        Step &st = S.step[s];
        if (st.tmpl == T_SIGNAL && st.hs == h && !(st.flags & SF_DONE) && item_tag(S.thing[t].def, "fire")) {
            if (!step_ready(s)) { game_message("Not yet: she is not ready.", UI_DIM); return; }
            depart_dialog();
            return;
        }
    }
    game_messagef("%s is no use to %s.", thing_name(t), W.hs[h].name);
}

bool use_on_summon(int t, int h)
{
    for (int s = 0; s < S.nstep; ++s) {
        Step &st = S.step[s];
        if (st.tmpl != T_SUMMON || st.hs != h || (st.flags & SF_DONE)) continue;
        bool fits = (st.need >= 0 && S.thing[st.need].def == S.thing[t].def) || (st.need2 >= 0 && S.thing[st.need2].def == S.thing[t].def);
        if (!fits) continue;
        /* lay it down; the rite needs everything */
        consume(t);
        game_messagef("You lay %s at %s.", thing_name(t), W.hs[h].name);
        if (st.need >= 0 && S.thing[st.need].def == S.thing[t].def) st.need = (short)-2;
        else st.need2 = (short)-2;
        bool all = st.need < 0 && st.need2 < 0;
        if (!all) { game_message("Something more is wanted.", UI_DIM); return true; }
        step_done(s);
        life_deed(D_WITCHCRAFT, W.hs[h].pos, -1);
        sfx("fairy");
        G.shake = 1.0f;
        int g = st.goal;
        int kind = g < S.ngoal ? S.goal[g].kind : -1;
        int n = st.npc;
        if (kind == G_LOVER && n >= 0) {
            G.npc[n].flags &= (u16)~NF_HIDDEN;
            G.npc[n].pos = W.hs[h].pos + v3(0.0f, 0, 1.2f);
            G.npc[n].pos.y = W.ground(G.npc[n].pos + v3(0, 1, 0), G.area);
            G.npc[n].area = (u8)G.area;
            game_message("The air grows cold. Someone is standing beside the grave who was not there before.", UI_GOLD);
        } else if (kind == G_REST) {
            G.rested = true;
            fame(FA_DEAD, 8.0f);
            rep(M_MERCY, 2.0f);
            game_message("The last words are said. All across the island, it seems to you, something lies down to sleep.", UI_GOLD);
            if (n >= 0 && is_ghost(n)) G.npc[n].flags |= NF_FREED;
        } else if (kind == G_RESURRECT && n >= 0) {
            G.resurrected = true;
            G.npc[n].flags &= (u16)~(NF_HIDDEN | NF_FREED);
            /* back among the living, or near enough */
            S.npc[n].state = NS_LIVING;
            S.npc[n].look.skin = 0xa9b0abu;
            if (G.npc[n].model_ok) { char_free(&G.npc[n].model); G.npc[n].model_ok = false; }
            G.npc[n].alpha = 1;
            G.npc[n].pos = W.hs[h].pos + v3(0.8f, 0, 0.8f);
            G.npc[n].area = (u8)G.area;
            g_sky.flash = 1.0f;
            sfx("thunder");
            game_message("Lightning, or something like it, runs down into the stone. And then a breath that is not your own.", UI_GOLD);
        }
        return true;
    }
    return false;
}

}  // namespace

void game_use_thing(int t, int h, int n)
{
    if (t < 0 || !has_thing(t)) return;
    if (is_animal_id(n)) { game_act(V_USE, -1, n, t); return; }
    const ItemDef &d = item_def(S.thing[t].def);
    int def = S.thing[t].def;
    if (n >= 0) {
        /* giving, or striking */
        if (d.kind == IK_WEAPON) { game_attack(n); return; }
        G.dlg.open = false;
        game_act(V_TALK, -1, n, -1);
        /* offer it in the talk */
        for (int i = 0; i < G.dlg.nch; ++i)
            if (G.dlg.ch[i].kind == CH_GIVE && G.dlg.ch[i].arg == t) { game_dialog_choose(i); return; }
        if (G.dlg.open) dlg_add(CH_GIVE, 0, 0, t, g_frame.fmt("Offer %s.", thing_name(t)));
        return;
    }
    if (h < 0) return;
    Hotspot &e = W.hs[h];
    mark_seen_steps(h, -1);
    if (e.flags & HF_STORY) { use_on_vehicle(t, h); return; }
    if (use_on_summon(t, h)) return;
    /* fill a vessel */
    if (e.kind == HS_WATER && item_verb(def, "fill") && e.lock == LK_NONE) {
        for (int s = 0; s < S.nstep; ++s) {
            Step &st = S.step[s];
            if (st.tmpl == T_FILL && st.hs == h && !(st.flags & SF_DONE) && st.thing >= 0) {
                consume(t);
                inv_add(st.thing);
                sfx("bubble");
                return;
            }
        }
        char id[64];
        rv_fmt(id, sizeof id, "%s_water", item_bare(d.id));
        int wd = item_by_id(id);
        if (wd < 0) { rv_fmt(id, sizeof id, "%s_water", d.id); wd = item_by_id(id); }
        if (wd >= 0) {
            bool holy = e.sub && (rv_streq(e.sub, "holy") || rv_streq(e.sub, "font"));
            int hd = holy ? item_by_id("holy_water") : -1;
            consume(t);
            int nt = S.nthing < MAX_THINGS ? S.nthing++ : -1;
            if (nt >= 0) {
                S.thing[nt].def = (short)(hd >= 0 ? hd : wd);
                S.thing[nt].where = IN_NOWHERE;
                S.thing[nt].at = -1;
                S.thing[nt].step = -1;
                S.thing[nt].note = -1;
                S.thing[nt].quest = false;
                inv_add(nt);
            }
            sfx("bubble");
            return;
        }
    }
    /* light a fire */
    if (e.kind == HS_FIRE && item_tag(def, "fire")) {
        if (!(e.flags & HF_LIT)) {
            e.flags |= HF_LIT;
            for (int i = 0; i < W.nlight; ++i)
                if (W.light[i].hs == h) W.light[i].on = true;
            sfx("fire");
            game_messagef("You light %s.", e.name);
            rep(M_COURAGE, 0.3f);
        } else {
            game_message("It is already burning.", UI_DIM);
        }
        return;
    }
    /* keys and tools */
    if (e.lock == LK_NONE && e.key >= 0 && S.thing[e.key].def == def && (e.kind == HS_DOOR || e.kind == HS_CONTAINER)) {
        lock_again(h);
        return;
    }
    bool ok = false;
    const char *how = 0;
    switch (e.lock) {
    case LK_KEY:
        ok = e.key >= 0 && S.thing[e.key].def == def;
        if (!ok && item_tag(def, "key")) { game_message("The key does not fit.", UI_DIM); sfx("door_locked"); return; }
        how = "The key turns, stiffly, and the lock gives.";
        if (ok) sfx("unlock");
        break;
    case LK_FORCE: ok = item_verb(def, "force"); how = "You set your weight against it, and with a shriek of iron it gives."; if (ok) { sfx("lever"); rep(M_STRENGTH, 1); life_deed(D_BREAK, e.pos, -1); } break;
    case LK_DIG: ok = item_verb(def, "dig"); how = "You dig, and the blade strikes something that is not stone."; if (ok) { sfx("dig"); rep(M_STRENGTH, 0.5f); rep(M_COURAGE, 0.5f); if (e.kind == HS_GRAVE) life_deed(D_GRAVE, e.pos, -1); } break;
    case LK_CUT: ok = item_verb(def, "cut"); how = "You cut a way through."; if (ok) { sfx("saw"); fame(FA_WILD, -3.0f); } break;
    case LK_BURN: ok = item_verb(def, "burn") || item_tag(def, "fire"); how = "The dry stuff catches, flares, and is gone."; if (ok) { sfx("fire"); fame(FA_WILD, -3.0f); } break;
    case LK_REACH: ok = item_verb(def, "reach"); how = "At full stretch you just reach it."; if (ok) sfx("rope"); break;
    case LK_FISH: ok = item_verb(def, "fish"); how = "You cast, and wait, and something heavy comes up on the line."; if (ok) { sfx("splash"); fame(FA_WILD, -1.0f); } break;
    default: break;
    }
    if (ok) {
        if (e.lock == LK_KEY && G.held == t) G.held = -1;
        unlock(h, how);
        /* the step for this lock */
        for (int s = 0; s < S.nstep; ++s) {
            const Step &st = S.step[s];
            if (st.hs == h && st.thing < 0 && st.tmpl != T_SUMMON && st.tmpl != T_ASSEMBLE && st.tmpl != T_SIGNAL) step_done(s);
        }
        return;
    }
    if (e.kind == HS_ALTAR && e.sub && rv_streq(e.sub, "fairy") && fairy_gift(t)) return;
    if (e.lock != LK_NONE) { game_message(lock_words(e.lock), UI_DIM); return; }
    if (e.kind == HS_ALTAR && item_tag(def, "holy")) { pray_at(h, -1); return; }
    const char *s = list_line("cant.use");
    game_message(s ? s : "That does nothing.", UI_DIM);
}

void game_combine(int a, int b)
{
    if (a < 0 || b < 0 || a == b) return;
    int keep = -1;
    int r = item_combine(S.thing[a].def, S.thing[b].def, &keep);
    if (r < 0) {
        const char *s = list_line("cant.combine");
        game_message(s ? s : "They will not go together.", UI_DIM);
        return;
    }
    /* the story's own thing of that kind, if there is one waiting: the one
     * made from these very things, else one made from their like */
    int nt = -1, best = -1;
    for (int t = 0; t < S.nthing; ++t) {
        const Thing &th = S.thing[t];
        if (th.def != r || th.where != IN_NOWHERE || th.step < 0 || S.step[th.step].tmpl != T_COMBINE) continue;
        const Step &st = S.step[th.step];
        int score = 1;
        if ((st.need == a && st.need2 == b) || (st.need == b && st.need2 == a)) score = 3;
        else if (st.need >= 0 && st.need2 >= 0 &&
                 ((S.thing[st.need].def == S.thing[a].def && S.thing[st.need2].def == S.thing[b].def) ||
                  (S.thing[st.need].def == S.thing[b].def && S.thing[st.need2].def == S.thing[a].def)))
            score = 2;
        if (score > best) { best = score; nt = t; }
    }
    if (nt < 0 && S.nthing < MAX_THINGS) {
        nt = S.nthing++;
        S.thing[nt].def = (short)r;
        S.thing[nt].step = -1;
        S.thing[nt].note = -1;
        S.thing[nt].quest = S.thing[a].quest || S.thing[b].quest;
    }
    if (nt < 0) return;
    S.thing[nt].where = IN_NOWHERE;
    S.thing[nt].at = -1;
    if (S.thing[a].def != keep) consume(a);
    if (S.thing[b].def != keep) consume(b);
    G.held = -1;
    sfx("combine");
    game_messagef("You make %s.", item_def(r).name);
    int before = G.ninv;
    inv_add(nt);
    (void)before;
    rep(M_INTELLECT, 0.6f);
}

bool game_is_glass(int t)
{
    if (t < 0 || t >= S.nthing) return false;
    const char *id = item_def(S.thing[t].def).id;
    return id && (rv_streq(id, "hand_mirror") || rv_streq(id, "obsidian_mirror"));
}

void game_look_glass(int t)
{
    if (!game_is_glass(t)) return;
    G.pop_ntext = 0;
    msg_capture = true;
    const ItemDef &d = item_def(S.thing[t].def);
    bool black = rv_streq(d.id, "obsidian_mirror");
    game_message(black ? "You hold the black glass up before your face. What looks back is darker than you, and a little late."
                       : "You hold the glass up before your face, and tilt it to see past your own shoulder.", UI_INK);
    V3 f = v3(rv_sin(G.yaw), 0, rv_cos(G.yaw));
    V3 c = G.pos + v3(0, 1.5f, 0) + f * 0.34f;
    glass_words(c, f * -1.0f, true);
    msg_capture = false;
    rep(M_CURIOSITY, 0.3f);
    G.pop_hs = HS_HAND_GLASS;
    G.pop_glass = t;
    G.popup = POP_SCENE;
    G.pop_t = 0;
}

int game_glass_at_hand()
{
    for (int i = 0; i < G.ninv; ++i)
        if (game_is_glass(G.inv[i])) return G.inv[i];
    for (int mi = 0; mi < W.nmirror; ++mi) {
        const Mirror &m = W.mirror[mi];
        if (m.area != G.area || mirror_veil(mi) || dist2d(G.pos, m.c) > 2.8f || rv_fabs(m.c.y - G.pos.y) > 3.0f) continue;
        if (dot(G.pos - m.c, m.nrm) < 0.1f) continue;   /* in front of it, not behind the wall */
        return -2;
    }
    return -1;
}

void game_examine(int t)
{
    if (t < 0) return;
    G.popup = S.thing[t].note >= 0 ? POP_NOTE : POP_EXAMINE;
    G.pop_thing = t;
    G.pop_note = S.thing[t].note;
    rep(M_CURIOSITY, 0.3f);
    if (t == S.open_thing) open_done();
    if (S.thing[t].note >= 0) {
        int ni = S.thing[t].note;
        if (!G.note_read[ni]) {
            G.note_read[ni] = 1;
            G.score += 5;
            rep(M_INTELLECT, 1.0f);
            const Note &nt = S.note[ni];
            if (nt.step >= 0) S.step[nt.step].flags |= SF_KNOWN | SF_SEEN;
            const char *use = nt.rec->get_def("use", "");
            if (rv_streq(use, "clue_witch")) know_goal(G_BARGAIN);
            if (rv_streq(use, "clue_lover")) know_goal(G_LOVER);
            if (rv_streq(use, "lore")) know_goal(G_REST);
        }
        G.pop_mirrored = false;
        if (S.note[ni].mirror) {
            int gl = game_glass_at_hand();
            G.pop_mirrored = gl == -1;
            if (gl == -1) {
                game_message("The hand runs backwards, right to left, every letter turned about, as if it was written to be read in a looking-glass.", UI_DIM);
            } else {
                game_message(gl >= 0 ? "You hold your glass up beside the page, and in it the backwards hand comes the right way round."
                                     : "You hold the page up to the looking-glass, and in it the backwards hand comes the right way round.", UI_INK);
                if (!(G.note_read[ni] & 2)) {
                    G.note_read[ni] |= 2;
                    G.score += 10;
                    rep(M_INTELLECT, 2.0f);
                }
            }
        }
        sfx("paper");
    }
    if (item_tag(S.thing[t].def, "necro") || item_tag(S.thing[t].def, "galvanic")) know_goal(G_RESURRECT);
}

bool game_has_thing(int t) { return t >= 0 && has_thing(t); }

u32 game_thing_classes(int t)
{
    if (t < 0 || t >= S.nthing) return 0;
    u32 c = item_def(S.thing[t].def).classes;
    if (game_thing_wanted(t)) c |= IC_QUEST;
    if (S.thing[t].note >= 0) c |= IC_PAPER;
    return c;
}

int game_bar_slot(int t)
{
    for (int k = 0; k < BAR_N; ++k)
        if (G.bar[k] == t && t >= 0) return k;
    return -1;
}

void game_bar_take(int t)
{
    for (int k = 0; k < BAR_N; ++k)
        if (G.bar[k] == t) G.bar[k] = -1;
}

void game_bar_put(int t, int slot)
{
    if (t < 0 || !has_thing(t)) return;
    if (slot < 0) {
        if (game_bar_slot(t) >= 0) return;
        for (int k = 0; k < BAR_N && slot < 0; ++k)
            if (G.bar[k] < 0) slot = k;
        if (slot < 0) return;
    }
    if (slot >= BAR_N) return;
    int from = game_bar_slot(t);
    if (from == slot) return;
    int was = G.bar[slot];
    G.bar[slot] = t;
    if (from >= 0) { G.bar[from] = was; return; }
    /* what it pushed aside takes the first empty place, if the bar has one */
    if (was < 0) return;
    for (int k = 0; k < BAR_N; ++k)
        if (G.bar[k] < 0) { G.bar[k] = was; return; }
}

/* nothing on the bar that is not carried, and nothing on it twice */
void game_bar_fix()
{
    for (int k = 0; k < BAR_N; ++k) {
        int t = G.bar[k];
        if (t < 0) continue;
        if (t >= S.nthing || !has_thing(t)) { G.bar[k] = -1; continue; }
        for (int j = 0; j < k; ++j)
            if (G.bar[j] == t) { G.bar[k] = -1; break; }
    }
}
void game_spend(int t) { if (has_thing(t)) consume(t); }
bool game_thing_wanted(int t)
{
    if (t < 0) return false;
    if (S.thing[t].quest) return true;
    for (int s = 0; s < S.nstep; ++s) {
        const Step &st = S.step[s];
        if (!(st.flags & SF_DONE) && (st.need == t || st.need2 == t || st.thing == t)) return true;
    }
    return false;
}

void game_drop(int t)
{
    if (t < 0 || !has_thing(t)) return;
    int h = W.add_hotspot(HS_ITEM, G.pos + v3(rv_sin(G.yaw) * 0.6f, 0.25f, rv_cos(G.yaw) * 0.6f), 0.45f, 0.7f,
                          thing_name(t), game_place_at(G.pos), G.area);
    if (h < 0) { game_message("There is no room to put it down.", UI_DIM); return; }
    inv_remove(t);
    S.thing[t].where = IN_HS;
    S.thing[t].at = (short)h;
    W.hs[h].contents[0] = (short)t;
    W.hs[h].building = (short)W.inside(G.pos, G.area);
    game_messagef("You put down %s.", thing_name(t));
}

/* -------------------------------------------------------------- dialogue */

namespace {

const char *const TOPICS[] = {"greet", "ask_who", "ask_island", "ask_about", "ask_help", "ask_item", "give_item",
                              "flirt", "comfort", "insult", "threaten", "pray", "bye"};
enum { TP_GREET, TP_WHO, TP_ISLAND, TP_ABOUT, TP_HELP, TP_ITEM, TP_GIVE, TP_FLIRT, TP_COMFORT, TP_INSULT,
       TP_THREATEN, TP_PRAY, TP_BYE };
const char *const TONES[] = {"plain", "kind", "rude", "charm", "wit", "pious", "honest", "lie", "threat"};
enum { TN_PLAIN, TN_KIND, TN_RUDE, TN_CHARM, TN_WIT, TN_PIOUS, TN_HONEST, TN_LIE, TN_THREAT };

int tone_metric(int tone)
{
    switch (tone) {
    case TN_KIND: return M_KINDNESS;
    case TN_RUDE: return M_KINDNESS;
    case TN_CHARM: return M_CHARM;
    case TN_WIT: return M_WIT;
    case TN_PIOUS: return M_PIETY;
    case TN_HONEST: return M_HONESTY;
    case TN_LIE: return M_HONESTY;
    case TN_THREAT: return M_STRENGTH;
    default: return -1;
    }
}

float tone_sign(int tone) { return tone == TN_RUDE || tone == TN_LIE ? -1.0f : 1.0f; }

int subject_npc;   /* who ask_about speaks of */

const char *player_line(int topic, int tone)
{
    const Rec *r = db_rec("talk", TOPICS[topic]);
    if (!r) return TOPICS[topic];
    const char *k = TONES[tone];
    if (!r->has(k)) k = "plain";
    if (!r->has(k)) return TOPICS[topic];
    TextCtx c;
    ctx_clear(&c, rv_hash3(S.ng.seed, (u32)topic * 31u + (u32)tone, (u32)(G.played / 30.0f)));
    if (subject_npc >= 0) c.subject = &S.npc[subject_npc].p;
    if (G.dlg.npc >= 0 && S.npc[G.dlg.npc].want >= 0) c.want = item_def(S.npc[G.dlg.npc].want).name;
    /* the player's own words teach the player nothing */
    int was = text_learn(0);
    const char *s = rec_text(r, k, &c);
    text_learn(was);
    return s;
}

void dlg_line(const char *s)
{
    char *l = G.dlg.line;
    if (l[0]) rv_strcat(l, " ", sizeof G.dlg.line);
    rv_strcat(l, s, sizeof G.dlg.line);
}

void npc_say(int n, const char *key)
{
    const Npc &np = S.npc[n];
    TextCtx c;
    ctx_clear(&c, rv_hash3(np.voice, rv_hash_str(key), (u32)(G.played / 20.0f)));
    c.speaker = &np.p;
    if (subject_npc >= 0) c.subject = &S.npc[subject_npc].p;
    if (np.want >= 0) c.want = item_def(np.want).name;
    const char *s = rec_text(np.arch, key, &c);
    if (s && s[0]) dlg_line(s);
}

const char *att_key(int a)
{
    return a == ATT_HOSTILE ? "greet.hostile" : a == ATT_NEUTRAL ? "greet.neutral" : a == ATT_FRIENDLY ? "greet.friendly" : "greet.affection";
}

bool escape_ready()
{
    int g = goal_of(G_ESCAPE);
    if (g < 0) return false;
    int f = S.goal[g].final_step;
    if (f < 0) return false;
    /* everything but the final step itself, and the fire it may want */
    const Step &st = S.step[f];
    for (int i = 0; i < st.npre; ++i)
        if (!(S.step[st.pre[i]].flags & SF_DONE)) return false;
    return true;
}

bool fresh(const NpcRt &r, int topic) { return !(r.asked & (1u << topic)); }

int npc_open_step(int n);

/* ------------------------------------------------- trait checks in talk */

/* the checks a person can be tried with, each its own way to get what
 * they hold back or to turn them: talked round with charm, tricked with
 * cunning, threatened with strength; faced down with valor, a ghost bidden
 * be still with piety, and a lie pressed on with cleverness */
enum { CK_TALK, CK_TRICK, CK_THREAT, CK_STAND, CK_BID, CK_PRESS, CK_COUNT };
const int CK_TRAIT[CK_COUNT] = {M_CHARM, M_WIT, M_STRENGTH, M_COURAGE, M_PIETY, M_INTELLECT};

/* tried before and lost: only once the trait's word has risen */
bool check_open(int n, int ck)
{
    u8 t = G.npc[n].tried[ck];
    if (t == 0xff) return false;
    return t == 0 || trait_lv(CK_TRAIT[ck]) + 1 > t;
}

void check_mark(int n, int ck, bool ok) { G.npc[n].tried[ck] = ok ? 0xff : (u8)(trait_lv(CK_TRAIT[ck]) + 1); }

/* the open matter they hold something back over, or -1: a thing they
 * would give if asked nicely enough (persuade), or one they would trade */
int held_back(int n, bool trade)
{
    const Npc &np = S.npc[n];
    int s = npc_open_step(n);
    if (s < 0 || (S.step[s].flags & SF_DONE)) return -1;
    const Step &st = S.step[s];
    const NpcRt &r = G.npc[n];
    if (st.tmpl == T_PERSUADE && r.help_step == s + 1 && st.thing >= 0) return s;
    if (trade && (st.tmpl == T_TRADE || st.tmpl == T_PAY) && np.want >= 0 && np.gives >= 0 && (r.flags & NF_WANT_KNOWN)) return s;
    return -1;
}

int persuade_need(int s, int n)
{
    bool keeper = S.step[s].goal < S.ngoal && S.goal[S.step[s].goal].kind == G_KEEPER;
    return keeper ? ATT_AFFECTION : (S.npc[n].role == R_HELPER ? ATT_NEUTRAL : ATT_FRIENDLY);
}

int check_diff(int n, int ck)
{
    const Npc &np = S.npc[n];
    const NpcRt &r = G.npc[n];
    int att = npc_attitude(n);
    int d = 10;
    switch (ck) {
    case CK_TALK: {
        int s = held_back(n, false);
        int need = s >= 0 ? persuade_need(s, n) : ATT_FRIENDLY;
        d = need == ATT_AFFECTION ? 24 : 8 + 5 * rv_max(0, need - att);
        if (att == ATT_HOSTILE) d += 6;
        break;
    }
    case CK_TRICK: d = 12 + (int)(np.like[M_INTELLECT] * 2) + (np.state == NS_WITCH ? 6 : 0); break;
    case CK_THREAT: d = 9 + (np.aggressive ? 8 : 0) + (int)(np.like[M_COURAGE] * 2); break;
    case CK_STAND: d = 12 + (np.aggressive ? 6 : 0); break;
    case CK_BID: d = 16 + (np.role == R_GHOST ? 4 : 0); break;
    case CK_PRESS: d = 10; break;
    }
    if (r.flags & NF_WARY) d += ck == CK_TRICK ? 10 : 4;
    return d;
}

/* the line the player says for a check, the tag before it */
const char *check_line(int n, int ck)
{
    static const char *const LINES[CK_COUNT] = {
        "{\"Come now. Is it so very much to ask, of someone who has come so far?\"|\"I think you want to help me, really. You only need a reason, and I am giving you one.\"|\"You have a good face. I would be glad to owe you a kindness.\"}",
        "{\"I was sent for it, you know. It was promised; I am only here to collect.\"|\"Strange -- I was told you had already agreed. Shall I say you went back on your word?\"|\"Give it here and I will see you are paid twice over, tomorrow.\"}",
        "{\"Hand it over, or I take it.\"|\"I am asking once more, and then I stop asking.\"|\"You would not want me to lose my temper. Give it to me.\"}",
        "{\"I am not afraid of you. Say what you have to say.\"|\"Enough. You will not frighten me off.\"|\"Look at me. I am not going anywhere.\"}",
        "{\"In God's name, be still.\"|\"Rest. You are done with this world, and it with you.\"|\"By all that is holy, I bid you be at peace.\"}",
        "{\"What you told me before -- that was not true, was it?\"|\"You lied to me. I would like to know why.\"|\"Tell me again what you told me before. Slowly.\"}",
    };
    TextCtx c;
    ctx_clear(&c, rv_hash3(S.npc[n].voice, (u32)ck * 41u + 3u, (u32)G.npc[n].tried[ck]));
    int was = text_learn(0);
    const char *l = text_frame(LINES[ck], &c);
    text_learn(was);
    return g_frame.fmt("%s%s", check_tag(CK_TRAIT[ck], check_diff(n, ck)), l);
}

/* the checks to offer now: at most two, the likeliest to matter first */
void check_choices(int n)
{
    const Npc &np = S.npc[n];
    const NpcRt &r = G.npc[n];
    int att = npc_attitude(n);
    bool ghost = is_ghost(n) || np.state == NS_UNDEAD;
    int shown = 0;
    int s = held_back(n, false);
    if (s >= 0 && att < persuade_need(s, n) && check_open(n, CK_TALK) && shown < 2) {
        dlg_add(CH_CHECK, 0, TN_CHARM, CK_TALK, check_line(n, CK_TALK));
        ++shown;
    }
    if (!ghost && held_back(n, true) >= 0 && check_open(n, CK_TRICK) && shown < 2) {
        dlg_add(CH_CHECK, 0, TN_LIE, CK_TRICK, check_line(n, CK_TRICK));
        ++shown;
    }
    if (!ghost && s >= 0 && np.gives >= 0 && check_open(n, CK_THREAT) && shown < 2 && fresh(r, TP_THREATEN)) {
        dlg_add(CH_CHECK, 0, TN_THREAT, CK_THREAT, check_line(n, CK_THREAT));
        ++shown;
    }
    bool hostile = att == ATT_HOSTILE || (r.flags & NF_ANGRY);
    if (hostile && !ghost && check_open(n, CK_STAND) && shown < 2) {
        dlg_add(CH_CHECK, 0, TN_PLAIN, CK_STAND, check_line(n, CK_STAND));
        ++shown;
    }
    if (hostile && ghost && check_open(n, CK_BID) && shown < 2) {
        dlg_add(CH_CHECK, 0, TN_PIOUS, CK_BID, check_line(n, CK_BID));
        ++shown;
    }
    if (life_lie_open(n) && check_open(n, CK_PRESS) && shown < 2) {
        dlg_add(CH_CHECK, 0, TN_PLAIN, CK_PRESS, check_line(n, CK_PRESS));
        ++shown;
    }
}

/* the thing held back given up: by charm, a trick or a threat */
void hand_over(int n, int s)
{
    Npc &np = S.npc[n];
    const Step &st = S.step[s];
    int t = st.tmpl == T_PERSUADE ? st.thing : np.gives;
    if (t >= 0) inv_add(t);
    if (np.gives == t) np.gives = -1;
    if (st.tmpl != T_PERSUADE) np.want = -1;
    step_done(s);
}

void check_chosen(int n, int ck)
{
    NpcRt &r = G.npc[n];
    const Npc &np = S.npc[n];
    int m = CK_TRAIT[ck];
    u32 salt = rv_hash3((u32)n * 97u + 11u, (u32)ck, (u32)r.tried[ck]);
    bool ok = trait_check(m, check_diff(n, ck), salt, true);
    check_mark(n, ck, ok);
    switch (ck) {
    case CK_TALK: {
        int s = held_back(n, false);
        if (ok && s >= 0) {
            npc_say(n, "thanks");
            dlg_line("\"Oh, very well. You have talked me round.\"");
            r.regard += 6;
            rep(M_CHARM, 1.0f);
            hand_over(n, s);
            if (np.role == R_LOVER) dlg_line("\"Yes. Yes -- take me away from here.\"");
        } else {
            npc_say(n, "refuse");
            r.regard -= 2;
        }
        break;
    }
    case CK_TRICK: {
        int s = held_back(n, true);
        rep(M_WIT, 1.2f);
        rep(M_HONESTY, -1.0f);
        if (ok && s >= 0) {
            dlg_line("\"Is that so? Well -- if it was promised. Here.\"");
            hand_over(n, s);
            /* they will work it out, given time */
            r.flags |= NF_WARY;
        } else {
            dlg_line("\"Do you take me for a fool? I know a lie when I hear one.\"");
            r.flags |= NF_WARY;
            r.regard -= 10;
            life_annoy(n, 1.5f);
            fame(npc_fac(n), -1.0f);
        }
        break;
    }
    case CK_THREAT: {
        int s = held_back(n, true);
        if (s < 0) s = npc_open_step(n);
        r.asked |= (u16)(1u << TP_THREATEN);
        rep(M_KINDNESS, -0.8f);
        rep(M_STRENGTH, 0.6f);
        fame(npc_fac(n), -2.0f);
        if (ok && s >= 0 && !(S.step[s].flags & SF_DONE)) {
            npc_say(n, "refuse");
            dlg_line("\"All right! All right -- take it, and leave me be.\"");
            hand_over(n, s);
            r.regard -= 30;
        } else {
            r.regard -= 12;
            npc_say(n, "attacked");
            life_annoy(n, 2.0f);
            if (np.aggressive && npc_attitude(n) == ATT_HOSTILE) r.flags |= NF_ANGRY;
        }
        break;
    }
    case CK_STAND:
        rep(M_COURAGE, ok ? 1.0f : 0.3f);
        if (ok) {
            r.flags &= (u16)~NF_ANGRY;
            r.regard += 8 + np.like[M_COURAGE] * 4;
            TextCtx c;
            ctx_clear(&c, rv_hash2(np.voice, 0x57a4du));
            dlg_line(text_frame("{\"Hm. You have some nerve, I'll give you that.\"|\"All right. All right. No need for that.\"|They look at you a long moment, and then away.}", &c));
        } else {
            r.regard -= 3;
            dlg_line("\"Your voice is shaking. Go home, if you have one.\"");
        }
        break;
    case CK_BID:
        rep(M_PIETY, ok ? 1.0f : 0.3f);
        if (ok) {
            r.flags &= (u16)~NF_ANGRY;
            r.regard += 15;
            fame(FA_DEAD, 2.0f);
            dlg_line("The cold draws back from you, as a tide draws back. \"...Very well. For now.\"");
        } else {
            r.regard -= 4;
            dlg_line("The words die in the cold. \"Your God is not here.\"");
        }
        break;
    case CK_PRESS:
        rep(M_INTELLECT, ok ? 1.0f : 0.2f);
        if (ok) life_expose_lie(n);
        else dlg_line("\"I told you what I know. Believe it or not, as you like.\"");
        break;
    }
}

int npc_open_step(int n);

/* asking for help again only when there is something new in it: another
 * matter, a riddle to try again, or a refusal they might now take back */
bool help_worth(int n)
{
    const NpcRt &r = G.npc[n];
    if (fresh(r, TP_HELP)) return true;
    int s = npc_open_step(n);
    if (s < 0 || (S.step[s].flags & SF_DONE)) return false;
    if (r.help_step != s + 1) return true;
    switch (S.step[s].tmpl) {
    case T_RIDDLE: return S.npc[n].riddle >= 0;
    case T_PERSUADE: return npc_attitude(n) > r.help_att;
    default: return false;
    }
}

/* the gentler checks: a word of comfort, a prayer, a compliment */
int soft_diff(int n, int topic)
{
    const Npc &np = S.npc[n];
    switch (topic) {
    case TP_FLIRT: return (np.role == R_LOVER ? 4 : 10) + (is_ghost(n) ? 4 : 0) + (G.npc[n].flags & NF_WARY ? 4 : 0) -
                          (G.npc[n].love == LV_FOND ? 4 : 0);
    case TP_COMFORT: return npc_attitude(n) == ATT_HOSTILE ? 14 : 8;
    case TP_PRAY: return npc_attitude(n) == ATT_HOSTILE ? 14 : 8;
    default: return 10;
    }
}

void build_choices(int n)
{
    Dialog &D = G.dlg;
    D.nch = 0;
    const Npc &np = S.npc[n];
    const NpcRt &r = G.npc[n];
    int att = npc_attitude(n);
    Rng cr;
    cr.seed(rv_hash3(np.voice, (u32)(G.played * 3.0f), (u32)D.nch), "tones");
    static const int ASK_TONES[] = {TN_PLAIN, TN_KIND, TN_CHARM, TN_WIT, TN_HONEST, TN_RUDE};
    /* under arrest: nothing else is talked of */
    if (visit_arresting(n)) {
        visit_choices(n);
        return;
    }
    /* the special words first */
    if (np.role == R_LOVER && (r.flags & NF_FREED) == 0) {
        int lg = goal_of(G_LOVER);
        if (is_ghost(n) && lg >= 0 && S.goal[lg].done) {
            if (rv_word_in(S.theme->get_def("endings", ""), "reunion"))
                dlg_add(CH_ENDING, 0, 0, 0, game_knows(n) ? g_frame.fmt("\"I will not leave you again. Take me with you, %s.\"", np.p.first)
                                                          : "\"I will not leave you again. Take me with you.\"");
            if (rv_word_in(S.theme->get_def("endings", ""), "release"))
                dlg_add(CH_RELEASE, 0, 0, 0, "\"Go. Be at peace. I will be all right.\"");
        }
        if (!is_ghost(n) && lg >= 0 && S.goal[lg].done && !(r.flags & NF_FOLLOW))
            dlg_add(CH_FOLLOW, 0, 0, 0, game_knows(n) ? g_frame.fmt("\"Come with me, %s. We are leaving this place.\"", np.p.first)
                                                      : "\"Come with me. We are leaving this place.\"");
    }
    if (G.resurrected && np.role == R_LOVER && !(r.flags & NF_FOLLOW))
        dlg_add(CH_FOLLOW, 0, 0, 0, "\"Come. Lean on me. We are going home.\"");
    int bg = goal_of(G_BARGAIN);
    if (bg >= 0 && S.goal[bg].done && S.step[S.goal[bg].final_step].npc == n && !G.bargained)
        dlg_add(CH_ENDING, 1, 0, 0, "\"Very well. I will make your bargain.\"");
    if (np.role == R_HELPER && escape_ready() && !(r.flags & NF_ANGRY))
        dlg_add(CH_LEAVE, 0, 0, 0, "\"She's ready. Take me off this island.\"");
    /* what a trait might win */
    int nck = D.nch;
    check_choices(n);
    bool threat_ck = false;
    for (int k = nck; k < D.nch; ++k) threat_ck = threat_ck || D.ch[k].arg == CK_THREAT;
    /* things to give */
    for (int i = 0; i < G.ninv && D.nch < 7; ++i) {
        int t = G.inv[i];
        int d = S.thing[t].def;
        bool want = np.want >= 0 && np.want == d;
        if (want || ((item_def(d).kind == IK_GIFT || item_def(d).kind == IK_FOOD) && !is_ghost(n) && D.nch < 5))
            dlg_add(CH_GIVE, TP_GIVE, TN_KIND, t, g_frame.fmt("[Give %s]", item_def(d).name));
    }
    /* talk: each thing is asked of each person once */
    int who_tone = ASK_TONES[cr.below(6)];
    if (!(r.flags & NF_INTRO)) dlg_add(CH_TOPIC, TP_WHO, who_tone, 0, player_line(TP_WHO, who_tone));
    int it = ASK_TONES[cr.below(5)];
    if (fresh(r, TP_ISLAND)) dlg_add(CH_TOPIC, TP_ISLAND, it, 0, player_line(TP_ISLAND, it));
    /* someone to ask about, not yet asked about */
    subject_npc = -1;
    static const int ROLES[] = {R_LOVER, R_HELPER, R_WITCH, R_VILLAIN, R_GHOST, R_ELDER};
    for (int k = 0; k < 6 && subject_npc < 0; ++k) {
        int ri = ROLES[(k + (int)(G.played / 40.0f)) % 6];
        int si = S.role[ri];
        if (si >= 0 && si != n && game_knows(si) && !(r.asked_about & (1u << ri))) subject_npc = si;
    }
    if (subject_npc >= 0) {
        int at = ASK_TONES[cr.below(5)];
        dlg_add(CH_TOPIC, TP_ABOUT, at, subject_npc, player_line(TP_ABOUT, at));
    }
    int ht = att >= ATT_FRIENDLY ? TN_KIND : ASK_TONES[cr.below(5)];
    if (help_worth(n)) dlg_add(CH_TOPIC, TP_HELP, ht, 0, player_line(TP_HELP, ht));
    if (love_flirt_offered(n) && fresh(r, TP_FLIRT))
        dlg_add(CH_TOPIC, TP_FLIRT, TN_CHARM, 0, g_frame.fmt("%s%s", check_tag(M_CHARM, soft_diff(n, TP_FLIRT)), player_line(TP_FLIRT, TN_CHARM)));
    love_choices(n);
    visit_choices(n);
    int ct = is_ghost(n) ? TP_PRAY : TP_COMFORT;
    int cm = is_ghost(n) ? M_PIETY : M_KINDNESS;
    if ((is_ghost(n) || rv_streq(np.arch->id, "widow") || att == ATT_HOSTILE) && fresh(r, ct))
        dlg_add(CH_TOPIC, ct, is_ghost(n) ? TN_PIOUS : TN_KIND, 0,
                g_frame.fmt("%s%s", check_tag(cm, soft_diff(n, ct)), player_line(ct, is_ghost(n) ? TN_PIOUS : TN_KIND)));
    /* a hard word: an insult or a threat, whichever is left (a threat that
     * could win something is a Strength check, above) */
    bool ins = fresh(r, TP_INSULT), thr = fresh(r, TP_THREATEN) && !threat_ck;
    if (ins && thr) { if (cr.chance(0.5f)) thr = false; else ins = false; }
    if (ins) dlg_add(CH_TOPIC, TP_INSULT, TN_RUDE, 0, player_line(TP_INSULT, TN_RUDE));
    else if (thr) dlg_add(CH_TOPIC, TP_THREATEN, TN_THREAT, 0, player_line(TP_THREATEN, TN_THREAT));
    dlg_add(CH_BYE, TP_BYE, TN_PLAIN, 0, player_line(TP_BYE, TN_PLAIN));
}

void react(int n, int tone)
{
    int m = tone_metric(tone);
    if (m < 0) return;
    float sign = tone_sign(tone);
    rep(m, 0.6f * sign);
    if (tone == TN_THREAT) { rep(M_KINDNESS, -0.6f); rep(M_COURAGE, 0.3f); }
    if (tone == TN_LIE) rep(M_WIT, 0.3f);
    float like = S.npc[n].like[m] * sign;
    if (tone == TN_RUDE || tone == TN_THREAT) like -= 1.5f;
    if (tone == TN_KIND) like += 0.5f;
    G.npc[n].regard += like * 3.0f;
    const Rec *rr = db_rec("react", TONES[tone]);
    if (!rr) return;
    const char *key = like > 0.4f ? (tone == TN_WIT || tone == TN_CHARM ? "amused" : tone == TN_PIOUS || tone == TN_HONEST ? "moved" : "pleased")
                    : like < -0.4f ? "annoyed" : 0;
    if (key) {
        TextCtx c;
        ctx_clear(&c, rv_hash2(S.npc[n].voice, (u32)(G.played * 7.0f)));
        c.speaker = &S.npc[n].p;
        dlg_line(rec_text(rr, key, &c));
    }
}

/* asked about the island, someone who is not hostile names one of its
 * people the player has not yet heard of: how a stranger learns who to
 * ask about */
void island_mention(int n)
{
    if (npc_attitude(n) == ATT_HOSTILE) return;
    static const int ROLES[] = {R_HELPER, R_ELDER, R_WITCH, R_LOVER, R_GHOST, R_VILLAIN};
    int who = -1;
    for (int k = 0; k < 6 && who < 0; ++k) {
        int si = S.role[ROLES[(k + n) % 6]];
        if (si >= 0 && si != n && !game_knows(si) && !(G.npc[si].flags & NF_DEAD)) who = si;
    }
    if (who < 0) return;
    const Person &sp = S.npc[who].p;
    TextCtx c;
    ctx_clear(&c, rv_hash2(S.npc[n].voice, (u32)who * 17u + 3u));
    c.speaker = &S.npc[n].p;
    c.subject = &sp;
    bool home = sp.home >= 0;
    bool job = sp.job && sp.job[0] && !rv_streq(sp.job, "islander");
    const char *t;
    if (is_ghost(who))
        t = home ? "{They say|Folk say|You will hear it said that} {subject.name} {still walks|has never left us|is not at rest}, out at {subject.home}."
                 : "{They say|Folk say|You will hear it said that} {subject.name} {still walks|has never left us|is not at rest}.";
    else if (job)
        t = home ? "{You will want to meet|Folk will tell you about|If it is people you are after, there is} {subject.name}, the {subject.job}, at {subject.home}."
                 : "{You will want to meet|Folk will tell you about|If it is people you are after, there is} {subject.name}, the {subject.job}.";
    else
        t = home ? "{You will want to meet|Folk will tell you about|If it is people you are after, there is} {subject.name}, at {subject.home}."
                 : "{You will want to meet|Folk will tell you about|If it is people you are after, there is} {subject.name}.";
    dlg_line(text_frame(t, &c));
}

/* the business the story has with someone, not yet done */
int npc_open_step(int n)
{
    int s = S.npc[n].step;
    if (s >= 0 && !(S.step[s].flags & SF_DONE)) return s;
    for (int k = 0; k < S.nstep; ++k)
        if (S.step[k].npc == n && !(S.step[k].flags & SF_DONE) && S.step[k].tmpl != T_SUMMON) return k;
    return s;
}

/* asking for help: what the story has them do */
void ask_help(int n)
{
    Npc &np = S.npc[n];
    NpcRt &r = G.npc[n];
    int att = npc_attitude(n);
    int s = npc_open_step(n);
    TextCtx c;
    ctx_clear(&c, rv_hash2(np.voice, (u32)(G.played / 10.0f)));
    c.speaker = &np.p;
    if (np.role == R_HELPER && S.escape) {
        c.seed ^= 0x55u;
        dlg_line(rec_text(S.escape, "helper", &c));
        know_goal(G_ESCAPE);
        for (int k = 0; k < S.nstep; ++k)
            if (S.step[k].tmpl == T_ASSEMBLE) S.step[k].flags |= SF_KNOWN | SF_SEEN;
    }
    if (s < 0 || (S.step[s].flags & SF_DONE)) {
        if (np.role != R_HELPER) npc_say(n, att >= ATT_FRIENDLY ? "island" : "refuse");
        return;
    }
    Step &st = S.step[s];
    st.flags |= SF_SEEN | SF_KNOWN;
    switch (st.tmpl) {
    case T_PERSUADE: {
        bool keeper = st.goal < S.ngoal && S.goal[st.goal].kind == G_KEEPER;
        int need = keeper ? ATT_AFFECTION : (np.role == R_HELPER ? ATT_NEUTRAL : ATT_FRIENDLY);
        if (att >= need) {
            npc_say(n, "thanks");
            if (st.thing >= 0) inv_add(st.thing);
            if (np.gives == st.thing) np.gives = -1;
            if (keeper) dlg_line("\"Someone must keep the island when I am gone. I think it might be you.\"");
            step_done(s);
            if (np.role == R_LOVER) dlg_line("\"Yes. Yes -- take me away from here.\"");
        } else {
            npc_say(n, "refuse");
        }
        break;
    }
    case T_TRADE: case T_PAY: case T_GIVE_GHOST:
        r.flags |= NF_WANT_KNOWN;
        if (np.want >= 0) { npc_say(n, "want"); }
        else npc_say(n, "refuse");
        break;
    case T_RIDDLE:
        if (np.riddle >= 0) { open_riddle(np.riddle, n, -1); return; }
        break;
    default:
        npc_say(n, "island");
        break;
    }
}

void give(int n, int t)
{
    Npc &np = S.npc[n];
    NpcRt &r = G.npc[n];
    int d = S.thing[t].def;
    life_deed(D_KINDNESS, r.pos, n);
    if (np.want >= 0 && np.want == d && np.step >= 0 && !(S.step[np.step].flags & SF_DONE)) {
        consume(t);
        npc_say(n, "thanks");
        r.regard += 15;
        rep(M_KINDNESS, 1);
        Step &st = S.step[np.step];
        if (np.gives >= 0) {
            inv_add(np.gives);
            np.gives = -1;
        }
        step_done(np.step);
        if (np.role == R_LOVER) { r.flags |= NF_FREED; dlg_line("\"I can breathe again. Oh, I can breathe.\""); }
        (void)st;
        np.want = -1;
        return;
    }
    const ItemDef &id = item_def(d);
    if (id.kind == IK_GIFT || id.kind == IK_FOOD || id.kind == IK_TREASURE || id.kind == IK_TRINKET) {
        consume(t);
        r.regard += id.kind == IK_TREASURE ? 25.0f : 12.0f;
        rep(M_KINDNESS, 1.5f);
        npc_say(n, "thanks");
        return;
    }
    dlg_line("\"What would I want with that?\"");
}

}  // namespace

void game_dialog_open(int n);

namespace {

void talk_to(int n)
{
    Dialog &D = G.dlg;
    NpcRt &r = G.npc[n];
    const Npc &np = S.npc[n];
    rv_memset(&D, 0, sizeof D);
    D.open = true;
    D.npc = n;
    D.hs = -1;
    D.riddle = -1;
    r.flags |= NF_MET;
    mark_seen_steps(-1, n);
    if (np.role == R_GHOST || np.role == R_WITCH) know_goal(np.role == R_GHOST ? G_REST : G_BARGAIN);
    if (np.role == R_ELDER) know_goal(G_KEEPER);
    if (np.role == R_HELPER) know_goal(G_ESCAPE);
    game_npc_label(n, D.who, sizeof D.who);
    if (r.flags & NF_DEAD) { rv_strcpy(D.line, "They will never speak again.", sizeof D.line); D.nch = 0; dlg_add(CH_BYE, TP_BYE, 0, 0, "[Leave]"); return; }
    int att = npc_attitude(n);
    bool opening = n == S.open_npc && !G.opened && S.opening;
    if (!opening && !visit_pressing(n) && !life_talk_open(n)) {
        /* out of patience with the player, for now */
        D.nch = 0;
        dlg_add(CH_BYE, TP_BYE, 0, 0, "[Leave]");
        sfx("ui_open");
        return;
    }
    if (opening) {
        /* the opening: what they came down to the shore to say */
        TextCtx c;
        ctx_clear(&c, np.voice);
        c.speaker = &np.p;
        dlg_line(rec_text(S.opening, "line", &c));
        if (np.role == R_LOVER) r.flags |= NF_INTRO;
        open_done();
    } else {
        npc_say(n, att_key(att));
    }
    if (opening) {
        /* the opening speech is enough for one meeting */
    } else if (np.role == R_LOVER && !(r.flags & NF_INTRO)) {
        const char *l = rec_text(S.theme, "lover_line", 0);
        TextCtx c;
        ctx_clear(&c, np.voice);
        c.speaker = &np.p;
        l = rec_text(S.theme, "lover_line", &c);
        if (l[0]) dlg_line(g_frame.fmt("\"%s\"", l));
        r.flags |= NF_INTRO;
    } else if ((np.role == R_GHOST || np.role == R_WITCH || np.role == R_VILLAIN) && !(r.flags & NF_INTRO) && !(r.asked & 0x8000u)) {
        /* their say about themselves, the once */
        r.asked |= 0x8000u;
        const char *k = np.role == R_GHOST ? "ghost_line" : np.role == R_WITCH ? "witch_line" : "villain_line";
        TextCtx c;
        ctx_clear(&c, np.voice);
        c.speaker = &np.p;
        const char *l = rec_text(S.theme, k, &c);
        if (l[0]) dlg_line(g_frame.fmt("\"%s\"", l));
    }
    if (!opening) life_talk_lines(n);
    visit_talk(n);
    build_choices(n);
    sfx("ui_open");
}

}  // namespace

void game_dialog_open(int n) { talk_to(n); }

void game_end(const char *ending, int who)
{
    ending_who = who;
    end_game(ending);
}

void open_riddle(int riddle, int npc, int h)
{
    Dialog &D = G.dlg;
    rv_memset(&D, 0, sizeof D);
    D.open = true;
    D.npc = npc;
    D.hs = h;
    D.riddle = riddle;
    const Rec *const *rs;
    int n = db_recs("riddle", &rs);
    if (riddle < 0 || riddle >= n) { D.open = false; return; }
    const Rec *r = rs[riddle];
    rv_strcpy(D.who, npc >= 0 ? game_npc_label(npc, D.who, sizeof D.who) : (h >= 0 ? W.hs[h].name : "A riddle"), sizeof D.who);
    text_cap(D.who);
    if (npc >= 0) dlg_line("\"Answer me this, then:\"");
    for (int i = 0; i < r->count("q"); ++i) {
        char b[300];
        text_expand(b, sizeof b, r->get("q", i), 0);
        rv_strcat(D.line, i ? "\n" : (npc >= 0 ? "\n" : ""), sizeof D.line);
        rv_strcat(D.line, b, sizeof D.line);
    }
    /* the answer among the wrong ones */
    int nw = rv_min(3, r->count("w"));
    int pos = (int)(rv_hash2(S.ng.seed, (u32)riddle) % (u32)(nw + 1));
    int wi = 0;
    for (int i = 0; i <= nw; ++i) {
        if (i == pos) { dlg_add(CH_ANSWER, 0, 0, 1, r->get_def("a", "?")); D.answer = i; }
        else dlg_add(CH_ANSWER, 0, 0, 0, r->get("w", wi++));
    }
    dlg_add(CH_BYE, TP_BYE, 0, 0, "[Think on it, and come back later]");
}

namespace {

void depart_dialog()
{
    Dialog &D = G.dlg;
    rv_memset(&D, 0, sizeof D);
    D.open = true;
    D.npc = S.role[R_HELPER];
    D.hs = -1;
    D.riddle = -1;
    rv_strcpy(D.who, S.escape ? item_bare(rec_text(S.escape, "name", 0)) : "The boat", sizeof D.who);
    text_cap(D.who);
    TextCtx c;
    ctx_clear(&c, S.ng.seed);
    rv_strcpy(D.line, S.escape ? rec_text(S.escape, "ready", &c) : "She is ready.", sizeof D.line);
    dlg_add(CH_ENDING, 2, 0, 0, g_frame.fmt("[Leave %s]", S.island));
    if (goal_complete(G_KEEPER)) dlg_add(CH_ENDING, 3, 0, 0, "[Stay, and keep the island]");
    dlg_add(CH_BYE, TP_BYE, 0, 0, "[Not yet]");
}

void leave_island()
{
    /* the helper must be alive and willing */
    int h = S.role[R_HELPER];
    if (h >= 0 && (G.npc[h].flags & NF_DEAD)) { end_game("murderer"); return; }
    int lv = S.role[R_LOVER];
    bool with = lv >= 0 && (G.npc[lv].flags & NF_FOLLOW) && !(G.npc[lv].flags & NF_DEAD);
    int f = S.goal[goal_of(G_ESCAPE)].final_step;
    step_done(f);
    /* a sweetheart met on the island, come away too */
    int bel = with ? -1 : love_companion();
    if (with && G.resurrected) end_game("resurrection");
    else if (with) end_game("escape_with");
    else if (bel >= 0) {
        ending_who = bel;
        end_game(love_secret(bel) ? "escape_beloved_secret" : "escape_beloved");
    }
    else if (G.released) end_game("release");
    else if (G.rested) end_game("rest");
    else end_game("escape");
}

}  // namespace

void game_dlg_add(int kind, int arg, const char *text) { dlg_add(kind, 0, kind == CH_LOVE ? TN_CHARM : TN_PLAIN, arg, text); }
void game_dlg_line(const char *s) { dlg_line(s); }

void game_dialog_choose(int i)
{
    Dialog &D = G.dlg;
    if (!D.open || i < 0 || i >= D.nch) return;
    Choice ch = D.ch[i];
    int n = D.npc;
    snd_play_ui("ui_click", 0.8f);
    if (ch.kind == CH_BYE) {
        if (n >= 0 && D.riddle < 0 && !(G.npc[n].flags & NF_DEAD)) npc_bark(n, "bye");
        D.open = false;
        return;
    }
    if (ch.kind == CH_ANSWER) {
        int h = D.hs;
        if (ch.arg == 1) {
            sfx("fairy");
            if (h >= 0) {
                D.open = false;
                unlock(h, "Something clicks within, as if in approval.");
                for (int s = 0; s < S.nstep; ++s)
                    if (S.step[s].hs == h && S.step[s].tmpl == T_RIDDLE && S.step[s].thing >= 0) {
                        Thing &t = S.thing[S.step[s].thing];
                        if (t.where != IN_INV) inv_add(S.step[s].thing);
                    }
            } else if (n >= 0) {
                G.npc[n].flags |= NF_RIDDLE_OK;
                G.npc[n].regard += 10;
                rv_strcpy(D.line, "\"So. You are cleverer than you look.\"", sizeof D.line);
                if (S.npc[n].gives >= 0) { inv_add(S.npc[n].gives); S.npc[n].gives = -1; }
                if (S.npc[n].step >= 0) step_done(S.npc[n].step);
                D.nch = 0;
                D.riddle = -1;
                dlg_add(CH_BYE, TP_BYE, 0, 0, "[Leave]");
            }
            rep(M_INTELLECT, 2);
        } else {
            sfx("error");
            rep(M_INTELLECT, -0.5f);
            if (n >= 0) G.npc[n].regard -= 4;
            rv_strcpy(D.line, n >= 0 ? "\"No. That is not it.\"" : "Nothing happens. The words seem to mock you.", sizeof D.line);
            D.nch = 0;
            dlg_add(CH_BYE, TP_BYE, 0, 0, "[Leave]");
        }
        return;
    }
    if (ch.kind == CH_ENDING) {
        D.open = false;
        if (ch.topic == 0) end_game("reunion");
        else if (ch.topic == 1) { G.bargained = true; end_game("bargain"); }
        else if (ch.topic == 2) leave_island();
        else if (ch.topic == 3) end_game("keeper");
        return;
    }
    if (ch.kind == CH_RELEASE && n >= 0) {
        G.released = true;
        G.npc[n].flags |= NF_FREED;
        G.score += 40;
        fame(FA_DEAD, 8.0f);
        rep(M_MERCY, 3.0f);
        D.open = false;
        game_message("The cold goes out of the air. Where they stood there is only morning, or something like it.", UI_GOLD);
        sfx("fairy");
        return;
    }
    if (ch.kind == CH_FOLLOW && n >= 0) {
        G.npc[n].flags |= NF_FOLLOW;
        rep(M_LOYALTY, 2.0f);
        D.line[0] = 0;
        npc_say(n, "thanks");
        D.nch = 0;
        dlg_add(CH_BYE, TP_BYE, 0, 0, "[Go]");
        return;
    }
    if (ch.kind == CH_LEAVE) {
        int f = S.goal[goal_of(G_ESCAPE)].final_step;
        const Step &st = S.step[f];
        if (st.need >= 0 && !has_thing(st.need)) {
            bool fire = false;
            for (int k = 0; k < G.ninv; ++k) fire = fire || item_tag(S.thing[G.inv[k]].def, "fire");
            if (!fire) {
                rv_strcpy(D.line, "\"Not without fire, we don't. Bring something to light her with.\"", sizeof D.line);
                D.nch = 0;
                dlg_add(CH_BYE, TP_BYE, 0, 0, "[Leave]");
                return;
            }
        }
        depart_dialog();
        return;
    }
    if (n < 0) { D.open = false; return; }
    D.line[0] = 0;
    if (ch.kind == CH_LOVE) {
        love_chosen(n, ch.arg);
        if (!D.line[0]) npc_say(n, "bark");
        build_choices(n);
        return;
    }
    if (ch.kind == CH_VISIT) {
        visit_chosen(n, ch.arg);
        if (!D.open || G.over) return;
        if (!D.line[0]) npc_say(n, "bark");
        build_choices(n);
        return;
    }
    if (ch.kind == CH_CHECK) {
        react(n, ch.tone);
        check_chosen(n, ch.arg);
        if (!D.line[0]) npc_say(n, "bark");
        build_choices(n);
        return;
    }
    if (ch.kind == CH_GIVE) {
        give(n, ch.arg);
    } else {
        react(n, ch.tone);
        NpcRt &r = G.npc[n];
        if (ch.kind == CH_TOPIC && ch.topic < 16) r.asked |= (u16)(1u << ch.topic);
        if (ch.topic == TP_ABOUT && ch.arg >= 0 && S.npc[ch.arg].role >= 0) r.asked_about |= (u16)(1u << S.npc[ch.arg].role);
        if (ch.topic == TP_HELP) {
            r.help_step = (short)(npc_open_step(n) + 1);
            r.help_att = (s8)npc_attitude(n);
        }
        switch (ch.topic) {
        case TP_WHO: npc_say(n, "intro"); r.flags |= NF_INTRO; game_npc_label(n, D.who, sizeof D.who); break;
        case TP_ISLAND: {
            /* the islanders tell the island's past, a piece at a time */
            const Npc &np = S.npc[n];
            int b = 1 + G.told;
            bool local = np.role < 0 || np.role == R_ELDER || np.role == R_HELPER || np.role == R_CHILD;
            if (b < 3 && S.backstory[b] && S.backstory[b][0] && local && npc_attitude(n) != ATT_HOSTILE) {
                TextCtx c;
                ctx_clear(&c, rv_hash2(np.voice, (u32)b));
                c.speaker = &np.p;
                dlg_line(text_frame("{Since you ask.|Everyone here knows it, so you may as well.|They don't like it told, but I'll tell it.|You'll hear it soon enough; better from me.}", &c));
                dlg_line(text_frame(S.backstory[b], &c));
                ++G.told;
                rep(M_CURIOSITY, 1.0f);
            } else {
                npc_say(n, "island");
            }
            island_mention(n);
            break;
        }
        case TP_ABOUT: subject_npc = ch.arg; npc_say(n, "gossip"); break;
        case TP_HELP: ask_help(n); if (D.riddle >= 0) return; break;
        case TP_FLIRT: love_flirt(n); break;
        case TP_COMFORT: case TP_PRAY: {
            bool pray = ch.topic == TP_PRAY;
            int m = pray ? M_PIETY : M_KINDNESS;
            rep(m, 0.8f);
            bool ok = trait_check(m, soft_diff(n, ch.topic), rv_hash2((u32)n * 31u + 7u, (u32)ch.topic), true);
            if (ok) {
                r.regard += 8;
                rep(M_MERCY, 0.5f);
                if (pray) fame(FA_DEAD, 2.0f);
                npc_say(n, "thanks");
            } else {
                r.regard += 1;
                dlg_line(pray ? "The words seem to pass through it, as the cold passes through you." : "\"Kind of you, I'm sure. It does not help.\"");
            }
            break;
        }
        case TP_INSULT: r.regard -= 8; npc_say(n, "attacked"); life_annoy(n, 1.5f); fame(npc_fac(n), -1.5f); love_wronged(n, 0.5f); break;
        case TP_THREATEN: {
            const Npc &np = S.npc[n];
            r.regard -= 12;
            npc_say(n, "attacked");
            life_annoy(n, 2.0f);
            fame(npc_fac(n), -2.0f);
            if (np.aggressive && npc_attitude(n) == ATT_HOSTILE) r.flags |= NF_ANGRY;
            break;
        }
        default: break;
        }
    }
    if (!D.line[0]) npc_say(n, "bark");
    build_choices(n);
}

/* ----------------------------------------------------------- the code panel */

void game_code_key(int ch)
{
    if (G.popup != POP_CODE) return;
    if (ch == 8) { if (G.code_len > 0) G.code_buf[--G.code_len] = 0; return; }
    if (G.code_len >= 10) return;
    G.code_buf[G.code_len++] = (char)rv_toupper(ch);
    G.code_buf[G.code_len] = 0;
    sfx("clock_tick");
    const Hotspot &e = W.hs[G.pop_hs];
    if (G.code_len >= rv_strlen(e.code)) game_code_submit();
}

void game_code_submit()
{
    if (G.popup != POP_CODE) return;
    int h = G.pop_hs;
    Hotspot &e = W.hs[h];
    if (rv_streq(G.code_buf, e.code)) {
        G.popup = POP_NONE;
        sfx("unlock");
        unlock(h, e.lock == LK_SEQ ? "Something shifts inside with a sound like a held breath let go." : "The last dial clicks home, and the lock falls open.");
        rep(M_INTELLECT, 1.5f);
        for (int s = 0; s < S.nstep; ++s)
            if (S.step[s].hs == h && (S.step[s].tmpl == T_CONTAINER_CODE || S.step[s].tmpl == T_SEQUENCE) && S.step[s].thing < 0) step_done(s);
    } else {
        sfx("error");
        game_message("Nothing happens.", UI_DIM);
        life_code_tried(h, G.code_buf);
        G.code_len = 0;
        G.code_buf[0] = 0;
    }
}

void game_close_popup()
{
    if (G.popup == POP_ENDING) return;
    G.popup = POP_NONE;
}

/* ---------------------------------------------------------------- combat */

namespace {

void npc_dies(int n)
{
    NpcRt &r = G.npc[n];
    r.flags |= NF_DEAD;
    r.hp = 0;
    r.pose.act = ACT_DEAD;
    r.pose.t = 0;
    sfx("death");
    rep(M_KINDNESS, -10);
    rep(M_MERCY, -10);
    rep(M_STRENGTH, 3);
    char nm[80];
    game_messagef("%s is dead.", game_npc_label(n, nm, sizeof nm));
    /* those who saw it never forget it, and tell; and a death on an island
     * this small is felt by everyone */
    life_deed(D_MURDER, r.pos, n);
    for (int k = 0; k < S.nnpc; ++k)
        if (k != n && !is_ghost(k)) G.npc[k].regard -= 8;
    if (S.npc[n].gives >= 0) { inv_add(S.npc[n].gives); S.npc[n].gives = -1; }
    if (n == S.role[R_HELPER]) {
        game_message("With a sick certainty you understand what you have done: there is no one now to take you off the island.", UI_RED);
        G.pending_ending = "murderer";
        G.death_t = 8.0f;
    }
    if (n == S.role[R_LOVER]) {
        game_message("You kneel beside the one you came to save, and the island is very quiet.", UI_RED);
    }
}

/* what the player strikes with: what the cursor holds, if it will do, else
 * what is in their hand, else their fists (-1) */
int best_weapon()
{
    if (G.held >= 0 && item_def(S.thing[G.held].def).damage > 0) return G.held;
    if (G.wield >= 0 && has_thing(G.wield)) return G.wield;
    return -1;
}

}  // namespace

void game_attack(int n)
{
    if (is_animal_id(n)) { game_act(V_ATTACK, -1, n, -1); return; }
    if (n < 0 || (G.npc[n].flags & NF_DEAD)) return;
    NpcRt &r = G.npc[n];
    float d = dist2d(G.pos, r.pos);
    if (d > 2.0f) { game_act(V_ATTACK, -1, n, -1); return; }
    G.dlg.open = false;
    int w = best_weapon();
    int dmg = w >= 0 ? rv_max(1, item_def(S.thing[w].def).damage) : 1;
    G.pose.act = w >= 0 ? ACT_SWING : ACT_PUNCH;
    G.pose.t = 0;
    G.yaw = rv_atan2(r.pos.x - G.pos.x, r.pos.z - G.pos.z);
    rep(M_STRENGTH, 0.5f);
    rep(M_KINDNESS, -1.0f);
    rep(M_MERCY, -0.5f);
    /* striking someone who thought well of you */
    if (npc_attitude(n) >= ATT_FRIENDLY && !(r.flags & NF_ANGRY)) rep(M_LOYALTY, -2.0f);
    life_deed(D_VIOLENCE, r.pos, n);
    love_wronged(n, 2.0f);
    if (is_ghost(n)) {
        sfx("ghost_moan");
        if (r.flags & NF_STRUCK) {
            /* a prayer said in time, the once */
            if (r.tried[6] == 0) {
                r.tried[6] = 1;
                if (trait_check(M_PIETY, 22, rv_hash2((u32)n * 13u + 1u, 0x9e11u), true)) {
                    r.flags &= (u16)~NF_ANGRY;
                    G.hp = rv_min(G.hp, 3.0f);
                    rep(M_PIETY, 1.0f);
                    game_message("The cold closes round your heart, and you pray aloud, and it falters, and lets you go.", UI_GOLD);
                    sfx("bell_toll");
                    return;
                }
            }
            if (game_charm_holy()) {
                G.charm_spent = true;
                r.flags &= (u16)~NF_ANGRY;
                G.hp = rv_min(G.hp, 2.0f);
                game_messagef("The cold closes round your heart, and %s at your throat burns with it until it lets you go. The charm is dull now, and only metal.",
                              thing_name(G.charm));
                sfx("bell_toll");
                return;
            }
            game_message("The cold closes round your heart like a fist.", UI_RED);
            die("death.ghost");
            return;
        }
        r.flags |= NF_STRUCK | NF_ANGRY;
        G.hp -= 4;
        game_message(w >= 0 ? g_frame.fmt("%s passes through it as through smoke, and a terrible cold comes back along it into your arm.", thing_name(w))
                            : "Your fist passes through nothing, and the nothing turns to look at you.", UI_RED);
        npc_bark(n, "attacked");
        return;
    }
    if (S.npc[n].state == NS_WITCH && !(r.flags & NF_STRUCK)) {
        r.flags |= NF_STRUCK | NF_ANGRY;
        G.hp -= 3;
        sfx("fairy");
        game_message("The blow never lands. Your arm drops, numb and heavy, and she smiles.", UI_RED);
        npc_bark(n, "attacked");
        return;
    }
    sfx(w >= 0 ? "hit" : "punch");
    r.hp -= (float)dmg;
    r.flags |= NF_STRUCK;
    r.regard -= 35;
    if (S.npc[n].aggressive || S.npc[n].state == NS_UNDEAD) r.flags |= NF_ANGRY;
    npc_bark(n, "attacked");
    if (r.hp <= 0) npc_dies(n);
}

/* ---------------------------------------------------------------- acting */

namespace {

void perform(int verb, int h, int n, int thing)
{
    G.go_hs = G.go_npc = G.go_thing = -1;
    if (is_animal_id(n)) {
        V3 ap = life_animal_pos(n);
        G.yaw = rv_atan2(ap.x - G.pos.x, ap.z - G.pos.z);
        life_animal_act(n, thing >= 0 ? V_USE : verb, thing);
        return;
    }
    if (thing >= 0) { game_use_thing(thing, h, n); return; }
    if (n >= 0) {
        G.yaw = rv_atan2(G.npc[n].pos.x - G.pos.x, G.npc[n].pos.z - G.pos.z);
        switch (verb) {
        case V_ATTACK: game_attack(n); break;
        case V_LOOK: {
            char nm[80];
            const Npc &np = S.npc[n];
            TextCtx c;
            ctx_clear(&c, np.voice);
            c.subject = &np.p;
            int gf = ghost_form(n);
            game_npc_label(n, nm, sizeof nm);
            if (ghost_hidden(n)) {
                game_messagef("%s: a light so dim you might have walked past it wavers in the air, and the air about it is cold. Something breathes that is not you.", nm);
                break;
            }
            if (gf == GF_LIGHT) {
                game_messagef("%s: a cold light hangs in the air at the height of a face, and moves as a person would.", nm);
                break;
            }
            const char *how = npc_attitude(n) == ATT_HOSTILE ? "watching you with dislike" : npc_attitude(n) >= ATT_FRIENDLY ? "with a friendly look" : "wary";
            if (gf == GF_GLOW) how = "shining with a cold light of their own, and you can see the wall through them";
            else if (gf == GF_FAINT) how = "so faint that you are not sure they are there at all";
            else if (gf == GF_SEEMING && ghost_presence(n) > 0.1f) how = "and for a moment you could see through them";
            else if (gf == GF_FITFUL && ghost_presence(n) < 0.9f) how = "not quite all there, and less so as you look";
            game_messagef("%s: %s, %s-eyed, %s.", nm, np.arch->get_def("title", "a stranger"), np.p.eyes, how);
            break;
        }
        case V_PRAY: pray_at(-1, n); break;
        default: talk_to(n); break;
        }
        return;
    }
    if (h < 0) return;
    Hotspot &e = W.hs[h];
    V3 d = e.pos - G.pos;
    if (dist2d(e.pos, G.pos) > 0.2f) G.yaw = rv_atan2(d.x, d.z);
    switch (verb) {
    case V_LOOK: look_hs(h); break;
    case V_EXAMINE: examine_hs(h); break;
    case V_UNCOVER: uncover_glass(h); break;
    case V_INVOKE: invoke_glass(h); break;
    case V_READ: read_hs(h); break;
    case V_PRAY: pray_at(h, -1); break;
    case V_GO: go_stairs(h); break;
    case V_TAKE:
        for (int i = 0; i < 4; ++i)
            if (e.contents[i] >= 0) inv_add(e.contents[i]);
        G.pose.act = ACT_KNEEL;
        G.pose.t = 0;
        break;
    case V_LIGHT: {
        int f = -1;
        for (int i = 0; i < G.ninv && f < 0; ++i)
            if (item_tag(S.thing[G.inv[i]].def, "fire")) f = G.inv[i];
        if (f < 0) { game_message("You have nothing to light it with.", UI_DIM); break; }
        game_use_thing(f, h, -1);
        break;
    }
    case V_USE:
        if (e.flags & HF_STORY) {
            look_hs(h);
            if (escape_ready()) {
                int f = S.goal[goal_of(G_ESCAPE)].final_step;
                const Step &st = S.step[f];
                bool fire_ok = st.need < 0;
                for (int i = 0; i < G.ninv && !fire_ok; ++i) fire_ok = item_tag(S.thing[G.inv[i]].def, "fire");
                if (fire_ok) depart_dialog();
                else game_message("She is ready -- but she wants fire before she will go.", UI_GOLD);
            }
            break;
        }
        if (e.kind == HS_MECH && e.sub && rv_streq(e.sub, "stone")) { press_stone(h); break; }
        if (e.kind == HS_MECH && e.lock == LK_SEQ) { try_open(h); break; }
        if (e.kind == HS_MECH) {
            sfx(e.sub && rv_streq(e.sub, "bells") ? "bell_toll" : e.sub && (rv_streq(e.sub, "organ") || rv_streq(e.sub, "piano")) ? "organ" : "lever");
            look_hs(h);
            break;
        }
        try_open(h);
        break;
    case V_SEARCH:
        G.pose.act = ACT_KNEEL;
        G.pose.t = 0;
        if (e.kind == HS_GRAVE && e.lock == LK_DIG) { game_message(lock_words(LK_DIG), UI_DIM); mark_seen_steps(h, -1); break; }
        if (e.kind == HS_ALTAR && e.lock != LK_NONE) { try_open(h); break; }
        try_open(h);
        break;
    case V_UNLOCK:
        if (e.key >= 0 && has_thing(e.key)) game_use_thing(e.key, h, -1);
        break;
    case V_LOCK:
        lock_again(h);
        break;
    case V_OPEN:
    default:
        try_open(h);
        break;
    }
}

float reach_of(int h, int n, int verb = -1)
{
    if (is_animal_id(n)) return verb == V_PET ? 1.2f : 6.0f;   /* near enough to look, call or toss it something */
    bool eyes = verb == V_LOOK || verb == V_EXAMINE;            /* looking needs no hands: across a room will do */
    if (n >= 0) return eyes ? 4.0f : 1.8f;
    const Hotspot &e = W.hs[h];
    if (eyes && e.kind != HS_DOOR) return e.r + 3.6f;
    return e.r + (e.kind == HS_BOAT ? 3.5f : e.kind == HS_WATER || e.kind == HS_FIRE ? 2.2f : REACH);
}

V3 target_pos(int h, int n) { return is_animal_id(n) ? life_animal_pos(n) : n >= 0 ? G.npc[n].pos : W.hs[h].pos; }

}  // namespace

/* For testing: stand the player beside the k-th thing lying on furniture,
 * facing it. Returns its hotspot, or -1. */
int game_dev_thing(int k)
{
    if (!G.active) return -1;
    int seen = 0;
    for (int h = 0; h < W.nhs; ++h) {
        const Hotspot &e = W.hs[h];
        if (e.kind != HS_ITEM || e.area != AREA_ISLAND || (e.flags & HF_TAKEN)) continue;
        bool has = false;
        for (int j = 0; j < 4; ++j) has = has || e.contents[j] >= 0;
        if (!has) continue;
        V3 at = e.pos - v3(0, 0.25f, 0);
        if (at.y < W.T.height(at.x, at.z) + 0.3f) continue;
        if (seen++ != k) continue;
        V3 sp;
        if (!stand_spot(at, 1.5f, AREA_ISLAND, at, &sp, e.building)) return -1;
        G.area = AREA_ISLAND;
        G.pos = sp;
        G.pos.y = W.ground(sp + v3(0, 1.0f, 0), G.area);
        V3 d = flat(at - G.pos);
        G.yaw = rv_atan2(d.x, d.z);
        G.cam_yaw = G.yaw + RV_PI;
        G.npath = 0;
        G.popup = POP_NONE;
        return h;
    }
    return -1;
}

/* For testing: stand before the k-th painting (k < 1000) or the (k-1000)th
 * mirror and look at it closely; its hotspot, or -1 */
int game_dev_examine(int k)
{
    if (!G.active) return -1;
    if (k >= 3000) {
        /* read the page written backwards, as things stand */
        for (int t = 0; t < S.nthing; ++t) {
            int ni = S.thing[t].note;
            if (ni < 0 || !S.note[ni].mirror) continue;
            if (!has_thing(t)) inv_add(t);
            game_examine(t);
            return t;
        }
        return -1;
    }
    if (k >= 2000) {
        /* look into the first glass carried */
        for (int i = 0; i < G.ninv; ++i)
            if (game_is_glass(G.inv[i])) { game_look_glass(G.inv[i]); return G.inv[i]; }
        return -1;
    }
    int seen = 0;
    bool mirror = k >= 1000;
    if (mirror) k -= 1000;
    for (int h = 0; h < W.nhs; ++h) {
        const Hotspot &e = W.hs[h];
        bool is = mirror ? (e.prop == P_MIRROR || e.prop == P_CHEVAL) : e.prop == P_PAINTING;
        if (!is || seen++ != k) continue;
        V3 f = v3(rv_sin(e.yaw), 0, rv_cos(e.yaw));
        V3 at = e.pos + f * 1.3f;
        at.y = W.ground(v3(at.x, e.pos.y + 0.2f, at.z), e.area);
        V3 sp;
        if (!stand_spot(at, 1.2f, e.area, at, &sp, e.building)) sp = at;
        G.area = e.area;
        G.pos = sp;
        G.pos.y = W.ground(sp + v3(0, 0.6f, 0), G.area);
        V3 d = flat(e.pos - G.pos);
        G.yaw = rv_atan2(d.x, d.z);
        G.cam_yaw = G.yaw + RV_PI;
        G.npath = 0;
        G.popup = POP_NONE;
        game_act(V_EXAMINE, h, -1, -1);
        return h;
    }
    return -1;
}

/* For testing: the kind of building b, or -1 */
int game_dev_bkind(int b)
{
    if (!G.active || b < 0 || b >= W.nbld) return -1;
    return W.bld[b].kind;
}

/* For testing: take the k-th nearest flight of stairs that leads
 * somewhere, as if the player had walked to it. Returns its hotspot. */
int game_dev_stairs(int k)
{
    if (!G.active) return -1;
    if (k >= 100) {
        /* 100 + i: the i-th way down from the island to a crypt or a cave */
        int seen = 0;
        for (int h = 0; h < W.nhs; ++h) {
            const Hotspot &e = W.hs[h];
            if (e.kind != HS_STAIRS || e.target < 0 || e.area != AREA_ISLAND || W.hs[e.target].area == AREA_ISLAND) continue;
            if (seen++ != k - 100) continue;
            G.area = AREA_ISLAND;
            G.pos = e.pos;
            go_stairs(h);
            G.popup = POP_NONE;
            return h;
        }
        return -1;
    }
    float last = -1.0f;
    for (int pass = 0; pass <= k; ++pass) {
        int best = -1;
        float bd = 1e30f;
        for (int h = 0; h < W.nhs; ++h) {
            const Hotspot &e = W.hs[h];
            if (e.kind != HS_STAIRS || e.target < 0 || e.area != G.area) continue;
            float d = dist(e.pos, G.pos);
            if (d > last && d < bd) { bd = d; best = h; }
        }
        if (best < 0) return -1;
        last = bd;
        if (pass == k) {
            go_stairs(best);
            G.popup = POP_NONE;
            return best;
        }
    }
    return -1;
}

/* For testing: put the player a step inside the n-th building with rooms,
 * by its first outer doorway, the camera outside behind them. Returns the
 * building, or -1. */
int game_dev_visit(int n)
{
    if (!G.active) return -1;
    int seen = 0;
    if (n < 0) {
        /* -k-1: stand 5 m inland of the k-th building without rooms
         * (a wreck, a stone circle), looking at it */
        for (int b = 0; b < W.nbld; ++b) {
            const Building &B = W.bld[b];
            if (B.area != AREA_ISLAND || B.nsec != 0) continue;
            if (seen++ != -n - 1) continue;
            V3 in = flat(v3(0, 0, 0) - B.pos);
            in = len(in) > 0.1f ? norm(in) : v3(1, 0, 0);
            G.area = AREA_ISLAND;
            /* out past its solid parts, then 2.5 m more */
            float r = 3.0f;
            for (; r < 40.0f; r += 0.5f) {
                V3 p = B.pos + in * r;
                bool hit = false;
                for (int k = B.col0; k < B.col1 && !hit; ++k) {
                    const Collider &c = W.col[k];
                    if (c.off || c.area != AREA_ISLAND) continue;
                    float dx = p.x - c.x, dz = p.z - c.z;
                    float lx = dx * c.c - dz * c.s, lz = dx * c.s + dz * c.c;
                    hit = rv_fabs(lx) < c.hx + 0.3f && rv_fabs(lz) < c.hz + 0.3f;
                }
                if (!hit) break;
            }
            G.pos = B.pos + in * (r + 2.5f);
            G.pos.y = W.ground(G.pos + v3(0, 1.0f, 0), G.area);
            V3 dirn = in * -1.0f;
            G.yaw = rv_atan2(dirn.x, dirn.z);
            G.cam_yaw = G.yaw + RV_PI;
            G.npath = 0;
            G.popup = POP_NONE;
            return B.kind == BK_SHIPWRECK ? 1000 + b : B.kind == BK_DOCK ? 2000 + b : b;
        }
        return -1;
    }
    if (n >= 6000 && n < 6000 + MAX_PLACES) {
        /* 6000 + k: stand 7 m off the k-th place's middle, looking at it */
        const Place &p = W.place[n - 6000];
        if (n - 6000 >= W.nplace || !p.placed) return -1;
        V3 out = v3(0.6f, 0, 0.8f);
        for (int t = 0; t < 8; ++t) {
            float a = RV_TAU * (float)t / 8.0f;
            V3 o = v3(rv_cos(a), 0, rv_sin(a));
            V3 q = p.pos + o * 7.0f;
            q.y = W.ground(q + v3(0, 1.0f, 0), AREA_ISLAND);
            if (!W.blocked(q, 0.35f, AREA_ISLAND) && !W.deep_water(q, AREA_ISLAND)) { out = o; break; }
        }
        G.area = AREA_ISLAND;
        G.pos = p.pos + out * 7.0f;
        G.pos.y = W.ground(G.pos + v3(0, 1.0f, 0), G.area);
        G.yaw = rv_atan2(-out.x, -out.z);
        G.cam_yaw = G.yaw + RV_PI;
        G.npath = 0;
        G.popup = POP_NONE;
        return n - 6000;
    }
    if (n >= 5000) {
        /* 5000 + 2k + face: stand beside the k-th inn's signboard, looking
         * at one face of it */
        int k = (n - 5000) / 2, face = (n - 5000) % 2;
        for (int b = 0; b < W.nbld; ++b) {
            const Building &B = W.bld[b];
            if (len(B.sign_n) < 1e-4f) continue;
            if (seen++ != k) continue;
            V3 nn = norm(flat(B.sign_n)) * (face ? -1.0f : 1.0f);
            G.area = AREA_ISLAND;
            G.pos = B.sign_o + nn * 2.6f + norm(flat(B.sign_u)) * 1.2f;
            G.pos.y = W.ground(G.pos + v3(0, 1.0f, 0), G.area);
            V3 dirn = flat(B.sign_o - G.pos);
            G.yaw = rv_atan2(dirn.x, dirn.z);
            G.cam_yaw = G.yaw + RV_PI;
            G.npath = 0;
            G.popup = POP_NONE;
            return b;
        }
        return -1;
    }
    if (n >= 1000) {
        /* 1000 + 10k + side: stand well out from a side of the k-th
         * building with rooms (0 the front, 1 the east end, 2 the back,
         * 3 the west end), looking at it */
        int k = (n - 1000) / 10, side = (n - 1000) % 10;
        for (int b = 0; b < W.nbld; ++b) {
            const Building &B = W.bld[b];
            if (B.area != AREA_ISLAND || B.nsec == 0) continue;
            if (seen++ != k) continue;
            V3 fz = v3(rv_sin(B.yaw), 0, rv_cos(B.yaw)), fx = v3(rv_cos(B.yaw), 0, -rv_sin(B.yaw));
            V3 out = side == 0 ? fz : side == 1 ? fx : side == 2 ? fz * -1.0f : fx * -1.0f;
            G.area = AREA_ISLAND;
            G.pos = B.pos + out * (B.radius > 0 ? B.radius : 12.0f);
            G.pos.y = W.ground(G.pos + v3(0, 1.0f, 0), G.area);
            G.yaw = rv_atan2(-out.x, -out.z);
            G.cam_yaw = G.yaw + RV_PI;
            G.npath = 0;
            G.popup = POP_NONE;
            return b;
        }
        return -1;
    }
    for (int b = 0; b < W.nbld; ++b) {
        const Building &B = W.bld[b];
        if (B.area != AREA_ISLAND || B.nsec == 0) continue;
        if (seen++ != n) continue;
        V3 in, out;
        if (!W.outer_doorway(b, B.pos, B.pos, &in, &out)) return -1;
        V3 dirn = norm(flat(in - out));
        G.area = AREA_ISLAND;
        G.pos = in + dirn * 0.8f;
        G.pos.y = W.ground(G.pos + v3(0, 1.0f, 0), G.area);
        G.yaw = rv_atan2(dirn.x, dirn.z);
        G.cam_yaw = G.yaw + RV_PI;
        G.npath = 0;
        G.popup = POP_NONE;
        for (int i = 0; i < W.ndoor; ++i)
            if (W.door[i].building == b) W.door[i].target = 1;
        return b;
    }
    return -1;
}

/* testing: end the game now, as if dead */
int game_dev_die()
{
    if (!G.active || G.over) return 0;
    end_game("death");
    return 1;
}

/* testing: put the first n things not yet held into the bag */
int game_dev_give(int n)
{
    if (!G.active) return 0;
    int got = 0;
    /* a weapon, a light and a charm first, where the island has them */
    for (int want = 0; want < 3 && got < n; ++want)
        for (int t = 0; t < S.nthing; ++t) {
            if (S.thing[t].where == IN_INV || has_thing(t) || t == S.open_thing) continue;
            int d = S.thing[t].def;
            bool ok = want == 0 ? game_can_wield(t) : want == 1 ? (item_tag(d, "light") && item_tag(d, "fire")) : game_can_wear(t);
            if (ok) { inv_add(t); ++got; break; }
        }
    for (int t = 0; t < S.nthing && got < n; ++t)
        if (S.thing[t].where != IN_INV && !has_thing(t) && t != S.open_thing) { inv_add(t); ++got; }
    return got;
}

void game_dev_hold(int t)
{
    if (G.active && t >= 0 && t < S.nthing && !has_thing(t)) inv_add(t);
}

void game_walk_to(V3 p)
{
    G.go_hs = G.go_npc = G.go_thing = -1;
    G.npath = W.find_path(G.pos, p, G.area, G.path, 64);
    G.ipath = 0;
    G.stuck = 0;
}

void game_act(int verb, int h, int n, int thing)
{
    if (G.over || G.pending_ending) return;
    if (h < 0 && n < 0) return;
    V3 tp = target_pos(h, n);
    float reach = reach_of(h, n, verb);
    /* things above the head are reached from below; nothing is reached
     * through a wall (a door is in the wall, so either side will do) */
    float d = dist2d(G.pos, tp);
    bool doorlike = h >= 0 && (W.hs[h].kind == HS_DOOR || W.hs[h].kind == HS_BOAT);
    int tb = n >= 0 ? game_side_at(tp + v3(0, 0.3f, 0), G.area) : side_of(tp, h, G.area);
    bool same_side = doorlike || (tb == W.inside(G.pos + v3(0, 0.5f, 0), G.area, 0) && same_storey(tb, tp, h));
    if (d <= reach && same_side && rv_fabs(tp.y - G.pos.y) < 4.5f + (h >= 0 && W.hs[h].kind == HS_BOAT ? 3 : 0)) {
        perform(verb, h, n, thing);
        return;
    }
    /* walk to a point short of it, on our side */
    V3 dir = norm(flat(G.pos - tp) + v3(0.001f, 0, 0));
    if (h >= 0 && W.hs[h].kind != HS_ITEM) {
        const Hotspot &e = W.hs[h];
        V3 f = v3(rv_sin(e.yaw), 0, rv_cos(e.yaw));
        if (e.kind == HS_DOOR || e.kind == HS_CONTAINER || e.kind == HS_FIRE) dir = dot(f, dir) >= 0 ? f : f * -1.0f;
    }
    V3 at = tp + dir * (reach * 0.7f);
    /* a standing place that is clear and on the thing's side of the walls */
    if (!doorlike || W.blocked(at, 0.34f, G.area)) {
        at.y = W.ground(v3(at.x, tp.y + 0.8f, at.z), G.area);
        if (W.blocked(at, 0.34f, G.area) || W.inside(at + v3(0, 0.5f, 0), G.area, 0) != tb) {
            V3 c;
            if (stand_spot(tp, rv_min(reach * 0.8f, reach - 0.3f), G.area, G.pos, &c, tb)) at = c;
        }
    }
    game_walk_to(at);
    G.go_hs = h;
    G.go_npc = n;
    G.go_verb = verb;
    G.go_thing = thing;
}

/* ---------------------------------------------------------------- updating */

namespace {

void move_player(float dt)
{
    bool block = g_ui.focus != 0 || G.dlg.open || (G.popup != POP_NONE) || G.pending_ending || G.over;
    float fx = 0, fz = 0;
    if (!block) {
        if (g_in.down['W'] || g_in.down[KEY_UP]) fz += 1;
        if (g_in.down['S'] || g_in.down[KEY_DOWN]) fz -= 1;
        if (g_in.down['A']) fx -= 1;
        if (g_in.down['D']) fx += 1;
        if (g_in.down[KEY_LEFT]) G.cam_yaw += dt * 1.8f;
        if (g_in.down[KEY_RIGHT]) G.cam_yaw -= dt * 1.8f;
        if (g_in.down['Q']) G.cam_yaw += dt * 1.8f;
        if (g_in.down['E']) G.cam_yaw -= dt * 1.8f;
        if (g_in.pressed['Z']) { G.sneak = !G.sneak; game_message(G.sneak ? "You go carefully, keeping to the shadows." : "You walk openly.", UI_DIM); }
        /* a jump, over a fallen stone or a low wall */
        if (g_in.pressed[KEY_SPACE] && G.jump_y <= 0 && G.jump_v == 0 && G.pose.act != ACT_DEAD) {
            /* an agile player jumps higher (a third again, at the most) */
            G.jump_v = 4.7f * (1.0f + rv_clampf(G.metric[M_AGILITY], 0, 50) * 0.0035f);
            G.jump_y = 0.001f;
            snd_play("step_grass", 0.35f, 0, 1);
            /* and practice makes a little more so, now and then */
            if (G.played - G.agile_t > 30.0f) { G.agile_t = G.played; rep(M_AGILITY, 0.15f); }
        }
    }
    if (G.jump_y > 0) {
        G.jump_y += G.jump_v * dt;
        G.jump_v -= 12.0f * dt;
        if (G.jump_y <= 0) {
            G.jump_y = 0;
            G.jump_v = 0;
            snd_play("step_grass", 0.45f, 0, 1);
        }
    }
    G.run = g_in.down[KEY_SHIFT] && !G.sneak;
    float speed = G.sneak ? SNEAK : G.run ? RUN : WALK;
    if (G.hp < 3) speed *= 0.7f;
    V3 move = v3(0, 0, 0);
    if (fx != 0 || fz != 0) {
        G.npath = 0;
        G.go_hs = G.go_npc = -1;
        V3 fwd = v3(-rv_sin(G.cam_yaw), 0, -rv_cos(G.cam_yaw));
        V3 right = v3(-fwd.z, 0, fwd.x);
        move = norm(fwd * fz + right * fx) * speed;
        if (fz < 0) move = move * 0.6f;    /* stepping back is slower */
    } else if (G.npath > 0 && G.ipath < G.npath) {
        /* walking to something: stop as soon as it is in reach from this
         * side of the walls */
        if (G.go_hs >= 0 || G.go_npc >= 0) {
            int h = G.go_hs, n = G.go_npc;
            V3 tp = target_pos(h, n);
            bool doorlike = h >= 0 && (W.hs[h].kind == HS_DOOR || W.hs[h].kind == HS_BOAT);
            if (!doorlike && dist2d(G.pos, tp) <= reach_of(h, n, G.go_verb) * 0.8f && rv_fabs(tp.y - G.pos.y) < 2.5f) {
                int tb = n >= 0 ? game_side_at(tp + v3(0, 0.3f, 0), G.area) : side_of(tp, h, G.area);
                if (tb == W.inside(G.pos + v3(0, 0.5f, 0), G.area, 0)) G.npath = 0;
            }
        }
    }
    if (fx == 0 && fz == 0 && G.npath > 0 && G.ipath < G.npath) {
        V3 t = G.path[G.ipath];
        V3 d = flat(t - G.pos);
        float l = len(d);
        if (l < 0.35f) {
            ++G.ipath;
        } else {
            move = d * (speed / l);
        }
        if (G.ipath >= G.npath) G.npath = 0;
    }
    if (G.npath == 0 && (G.go_hs >= 0 || G.go_npc >= 0)) {
        int h = G.go_hs, n = G.go_npc;
        V3 tp = target_pos(h, n);
        float d = dist2d(G.pos, tp);
        bool doorlike = h >= 0 && (W.hs[h].kind == HS_DOOR || W.hs[h].kind == HS_BOAT);
        int tb = n >= 0 ? game_side_at(tp + v3(0, 0.3f, 0), G.area) : side_of(tp, h, G.area);
        bool same_side = doorlike || (tb == W.inside(G.pos + v3(0, 0.5f, 0), G.area, 0) && same_storey(tb, tp, h));
        static int chase = 0;
        if (d <= reach_of(h, n, G.go_verb) + 0.8f && same_side) { chase = 0; perform(G.go_verb, h, n, G.go_thing); }
        else if (is_animal_id(n)) {
            /* it has wandered: follow it a little way to stroke it */
            if (G.go_verb == V_PET && d < 14.0f && life_animal_live(n) && chase < 3) { ++chase; game_act(V_PET, h, n, -1); }
            else if (d < 14.0f && life_animal_live(n)) { chase = 0; perform(G.go_verb, h, n, G.go_thing); }
            else { G.go_hs = G.go_npc = -1; game_message("It keeps its distance.", UI_DIM); }
        } else { G.go_hs = G.go_npc = -1; game_message("You cannot find a way there.", UI_DIM); }
    }
    if (len(move) > 0.01f) {
        V3 old = G.pos;
        float g0 = G.pos.y;
        bool on_floor = false;
        /* the whole step, else slide along whichever way is open (a step
         * too high or a slope too steep for one way may not be for the
         * other) */
        V3 tries[3] = {move, v3(move.x, 0, 0), v3(0, 0, move.z)};
        V3 np = old;
        bool ok = false;
        for (int k = 0; k < 3 && !ok; ++k) {
            if (k > 0 && rv_fabs(k == 1 ? move.x : move.z) < 0.05f) continue;
            V3 q = old + tries[k] * dt;
            /* in the air, what is lower than the feet does not stop them */
            q.y += G.jump_y;
            people_push(&q, old, -1, G.area, 0.32f);
            W.collide(&q, 0.32f, G.area);
            q.y = old.y;
            bool of;
            float g = W.ground(q + v3(0, 0.6f + G.jump_y, 0), G.area, &of);
            bool steep = G.area == AREA_ISLAND && !of && g - g0 > 0.0f && W.T.slope(q.x, q.z) > 0.6f && G.jump_y <= 0;
            if (g - g0 > 0.65f + G.jump_y || steep) continue;
            /* landing on something higher ends the jump there */
            if (G.jump_y > 0 && g > g0 + 0.05f) { G.jump_y = rv_max(0.001f, G.jump_y - (g - g0)); }
            q.y = g;
            np = q;
            on_floor = of;
            ok = true;
        }
        /* walking a path and getting nowhere (a wall, a table): give up */
        float moved_now = dist2d(old, np);
        if (moved_now < len(move) * dt * 0.3f) G.stuck += dt;
        else G.stuck = rv_max(0.0f, G.stuck - dt);
        G.pos = np;
        /* walking to a place faces the way; the keys keep facing the view's
         * way, so A and D step sideways and S steps back */
        float want = fx != 0 || fz != 0 ? rv_atan2(-rv_sin(G.cam_yaw), -rv_cos(G.cam_yaw)) : rv_atan2(move.x, move.z);
        float dy = rv_wrap_angle(want - G.yaw);
        G.yaw += dy * clampf(dt * 10.0f, 0, 1);
        float moved = dist2d(old, np);
        G.pose.phase += (fz < 0 ? -moved : moved) / (G.run ? 1.8f : 1.3f);
        if (G.pose.phase > 1) G.pose.phase -= (float)(int)G.pose.phase;
        if (G.pose.phase < 0) G.pose.phase += 1.0f - (float)(int)G.pose.phase;
        int want_act = G.sneak ? ACT_SNEAK : G.run ? ACT_RUN : ACT_WALK;
        if (G.pose.act != want_act && G.pose.act != ACT_DEAD) { G.pose.act = want_act; G.pose.t = 0; }
        /* footsteps */
        static float step_acc;
        step_acc += moved;
        if (step_acc > (G.run ? 1.1f : 0.8f)) {
            step_acc = 0;
            int bio = G.area == AREA_ISLAND ? W.T.biome(G.pos.x, G.pos.z) : -1;
            const char *fs = on_floor ? "step_wood" : G.area != AREA_ISLAND ? "step_stone" : bio == BIO_SAND ? "step_sand" :
                             bio == BIO_SHINGLE ? "step_gravel" : bio == BIO_PATH ? "step_gravel" : bio == BIO_MARSH ? "step_mud" : "step_grass";
            snd_play(fs, G.sneak ? 0.25f : 0.5f, 0, 1);
        }
        if (G.stuck > 1.2f && G.npath > 0) { G.npath = 0; G.stuck = 0; }
    } else if (G.pose.act == ACT_WALK || G.pose.act == ACT_RUN || G.pose.act == ACT_SNEAK) {
        G.pose.act = ACT_IDLE;
        G.pose.t = 0;
    }
    if ((G.pose.act == ACT_KNEEL || G.pose.act == ACT_PUNCH || G.pose.act == ACT_SWING) && G.pose.t > 1.0f) G.pose.act = ACT_IDLE;
    /* doors open before the walker */
    for (int i = 0; i < W.ndoor; ++i) {
        Door &d = W.door[i];
        if (d.area != G.area || d.target > 0.5f) continue;
        if (dist2d(d.hinge, G.pos) > d.width + 0.9f) continue;
        if (G.npath == 0 && len(move) < 0.01f) continue;
        int h = d.hs;
        if (h >= 0 && W.hs[h].lock != LK_NONE) continue;
        d.target = 1;
        sfx(d.gate ? "gate_creak" : "door_open", 0.6f);
    }
    /* the sea */
    if (G.area == AREA_ISLAND && W.deep_water(G.pos, G.area)) {
        G.wade += dt;
        if (G.wade > 0.6f && G.warned_sea < 1) {
            char id[40];
            rv_fmt(id, sizeof id, "menace.%s", S.menace_id);
            say(id, "Something moves in the deep water. Get out.");
            G.warned_sea = 1;
            sfx("splash");
        }
        if (G.wade > 4.0f) {
            char id[40];
            rv_fmt(id, sizeof id, "death.%s", S.menace_id);
            die(id);
        }
    } else {
        G.wade = rv_max(0.0f, G.wade - dt * 0.5f);
        if (G.wade <= 0) G.warned_sea = 0;
    }
}

/* what is heard of a ghost that cannot be seen: a whisper or a breath now
 * and then, close by; and a fitful one's coming and going */
float ghost_hear_t[MAX_NPCS];
bool ghost_was_there[MAX_NPCS];

void ghost_sounds(int n, float dt)
{
    int gf = ghost_form(n);
    if (gf != GF_UNSEEN && gf != GF_FITFUL) return;
    const NpcRt &r = G.npc[n];
    if (r.area != G.area || (r.flags & NF_FREED)) return;
    float dp = dist(r.pos, G.pos);
    if (gf == GF_FITFUL) {
        bool there = ghost_presence(n) > 0.5f;
        if (there != ghost_was_there[n] && dp < 25.0f && !(G.dlg.open && G.dlg.npc == n))
            sfx_at(there ? "ghost_appear" : "ghost_vanish", r.pos, 0.55f);
        ghost_was_there[n] = there;
        if (there) return;
    }
    if (dp > 12.0f || G.dlg.open) { ghost_hear_t[n] = rv_min(ghost_hear_t[n], 4.0f); return; }
    ghost_hear_t[n] -= dt;
    if (ghost_hear_t[n] > 0) return;
    u32 h = rv_hash2((u32)n, (u32)G.played);
    static const char *const SOUNDS[4] = {"ghost_whisper", "breath", "sigh", "whisper_name"};
    sfx_at(SOUNDS[h % 4u], r.pos + v3(0, 1.5f, 0), 0.5f);
    ghost_hear_t[n] = 7.0f + (float)((h >> 8) % 12u);
}

void update_npc(int n, float dt)
{
    NpcRt &r = G.npc[n];
    const Npc &np = S.npc[n];
    r.pose.t += dt;
    if (r.bark_t > 0) r.bark_t -= dt;
    if (r.flags & NF_DEAD) { r.pose.act = ACT_DEAD; return; }
    if (r.flags & NF_HIDDEN) return;
    float target_alpha = 1.0f;
    switch (ghost_form(n)) {
    case GF_GLOW: target_alpha = 0.38f + 0.25f * g_sky.darkness + 0.08f * rv_sin(G.played * 2.1f + n); break;
    case GF_FAINT:
        /* there and not there: it comes and goes, a little more at night */
        target_alpha = 0.07f + 0.09f * g_sky.darkness + 0.05f * rv_sin(G.played * 0.9f + n) * rv_sin(G.played * 2.3f + 2.0f * n);
        break;
    case GF_SEEMING: target_alpha = 1.0f - 0.8f * ghost_presence(n); break;
    case GF_FITFUL: target_alpha = ghost_presence(n); break;
    default: break;       /* a light, or nothing: alpha is how strongly it is there */
    }
    if ((r.flags & NF_FREED) && is_ghost(n)) target_alpha = 0;
    int gfn = ghost_form(n);
    r.alpha += (target_alpha - r.alpha) * clampf(dt * (gfn == GF_SEEMING || gfn == GF_FITFUL ? 12.0f : 2.0f), 0, 1);
    ghost_sounds(n, dt);
    V3 to_p = G.pos - r.pos;
    float dp = len(flat(to_p));
    bool same = r.area == G.area;
    bool chase = same && (r.flags & NF_ANGRY) && (np.aggressive || np.state == NS_UNDEAD || is_ghost(n)) && dp < 25.0f;
    if (!(r.flags & (NF_WAIT | NF_FOLLOW)) && !chase) {
        /* nothing pressing: their own day */
        life_person(n, dt);
        return;
    }
    V3 goal = np.home_pos;
    float speed = 1.4f;
    if (r.flags & NF_WAIT) {
        goal = r.dest;                     /* waiting on the shore */
    } else if (r.area != np.area && !(r.flags & NF_FOLLOW)) {
        /* brought out of doors by the opening: home again once out of sight */
        goal = r.pos;
        if (!same || dp > 30.0f) { r.pos = np.home_pos; r.area = np.area; r.yaw = np.home_yaw; goal = r.pos; }
    }
    if (r.flags & NF_FOLLOW) {
        if (!same) { r.area = (u8)G.area; r.pos = G.pos - v3(rv_sin(G.yaw), 0, rv_cos(G.yaw)) * 1.5f; }
        goal = G.pos - norm(flat(to_p) + v3(0.001f, 0, 0)) * 1.6f;
        speed = dp > 6 ? 5.0f : 2.8f;
    } else if (chase) {
        goal = G.pos;
        speed = is_ghost(n) ? 3.5f : 3.6f;
    }
    V3 d = flat(goal - r.pos);
    float l = len(d);
    bool moving = false;
    if (l > (chase ? 1.1f : 0.4f) && !(G.dlg.open && G.dlg.npc == n)) {
        V3 np2 = r.pos + d * (rv_min(speed * dt, l) / l);
        if (!is_ghost(n)) {
            people_push(&np2, r.pos, n, r.area, 0.3f);
            W.collide(&np2, 0.32f, r.area);
        }
        np2.y = W.ground(np2 + v3(0, 0.6f, 0), r.area);
        if (is_ghost(n)) np2.y += 0.08f + 0.05f * rv_sin(G.played * 1.7f + n);
        float moved = dist2d(np2, r.pos);
        r.pos = np2;
        r.yaw = rv_atan2(d.x, d.z);
        r.pose.phase += moved / 1.3f;
        if (r.pose.phase > 1) r.pose.phase -= (float)(int)r.pose.phase;
        moving = moved > 0.001f;
    }
    int act = is_ghost(n) ? ACT_FLOAT : moving ? (speed > 3 ? ACT_RUN : ACT_WALK) : (G.dlg.open && G.dlg.npc == n ? ACT_TALK : ACT_IDLE);
    if (r.pose.act != act && !(r.pose.act == ACT_PUNCH && r.pose.t < 0.6f)) { r.pose.act = act; r.pose.t = 0; }
    /* turn to the player when near */
    if (!moving && same && dp < 7.0f) {
        float want = rv_atan2(to_p.x, to_p.z);
        r.yaw += rv_wrap_angle(want - r.yaw) * clampf(dt * 3.0f, 0, 1);
    }
    /* blows */
    if (chase && dp < 1.4f && !G.pending_ending) {
        r.attack_t -= dt;
        if (r.attack_t <= 0) {
            r.attack_t = 1.6f;
            r.pose.act = ACT_PUNCH;
            r.pose.t = 0;
            bool dead_thing = is_ghost(n) || np.state == NS_UNDEAD;
            float dmg = dead_thing ? 3.0f : 1.0f + np.hp_max * 0.15f;
            if (dead_thing && game_charm_holy()) dmg *= 0.5f;
            G.hp -= dmg;
            G.shake = 0.6f;
            sfx(is_ghost(n) ? "ghost_moan" : "punch");
            if (G.hp <= 0 && dead_thing && game_charm_holy()) {
                G.charm_spent = true;
                G.hp = 2.0f;
                r.flags &= (u16)~NF_ANGRY;
                char cn[96];
                rv_strcpy(cn, thing_name(G.charm), sizeof cn);
                text_cap(cn);
                game_messagef("%s burns cold at your throat, and what had hold of you lets go with a sound like a sob. The charm is dull now, and only metal.", cn);
                sfx("bell_toll");
            } else if (G.hp <= 0) die(is_ghost(n) ? "death.ghost" : np.state == NS_WITCH ? "death.witch" : "death.villain");
        }
    }
    if (chase && dp > 22.0f) r.flags &= (u16)~NF_ANGRY;
    /* idle words */
    r.think_t -= dt;
    if (r.think_t <= 0) {
        r.think_t = 9.0f + (float)((n * 7 + (int)G.played) % 11);
        if (same && dp < 9.0f && !G.dlg.open && !(r.flags & NF_FOLLOW)) npc_bark(n, npc_attitude(n) == ATT_HOSTILE ? "greet.hostile" : "bark");
    }
    /* a thief seen */
    (void)np;
}

/* --------------------------------------------------------------- sound */


void amb_set(int *h, const char *id, float vol)
{
    if (vol <= 0.01f) {
        if (*h >= 0) { snd_stop(*h); *h = -1; }
        return;
    }
    vol *= amb.hush;
    if (*h < 0 || !snd_playing(*h)) *h = snd_loop(id, vol, 0);
    else snd_set(*h, vol, 0);
}

const char *place_tag(int pl)
{
    if (pl < 0) return 0;
    const char *t = W.place[pl].type;
    static const char *const MAP[][2] = {
        {"church", "church"}, {"ruined_church", "church"}, {"chapel", "church"}, {"abbey", "church"},
        {"cemetery", "cemetery"}, {"graveyard", "cemetery"}, {"crypt", "crypt"}, {"mausoleum", "crypt"},
        {"tomb", "crypt"}, {"barrow", "crypt"}, {"witch_hut", "witch"}, {"fairy_circle", "fairy"},
        {"stone_circle", "fairy"}, {"castle", "castle"}, {"cave", "cave"}, {"grotto", "cave"},
        {"lighthouse", "lighthouse"}, {"docks", "docks"}, {"boathouse", "docks"}, {"shipwreck", "docks"},
        {"mansion", "mansion"}, {"garden", "mansion"}, {"village", "village"}, {"inn", "village"},
    };
    for (int i = 0; i < RV_COUNT(MAP); ++i)
        if (rv_streq(t, MAP[i][0])) return MAP[i][1];
    return 0;
}

/* a loop that runs while base is above nothing, at vol */
void amb_keep(int *h, const char *id, float base, float vol)
{
    if (base <= 0.01f) {
        if (*h >= 0) { snd_stop(*h); *h = -1; }
        return;
    }
    vol *= amb.hush;
    if (*h < 0 || !snd_playing(*h)) *h = snd_loop(id, vol, 0);
    else snd_set(*h, vol, 0);
}

float amb_rand()
{
    amb.rs = rv_hash32(amb.rs + 0x9e3779b9u);
    return rv_hashf(amb.rs);
}

/* How the sea and the wind rise and fall, each frame. Waves come in one
 * after another at no fixed beat, a set of bigger ones now and then: each
 * breaks (a quick rise and a fall) and then washes up and drags back over
 * the stones. The wind lulls and wanders, and gusts come at no fixed beat.
 * In a storm there is no rise and fall: all of it, all the time. */
void amb_shape(float dt)
{
    if (amb.storm) {
        amb.surf_k = 1.0f;
        amb.wash_k = 0.8f;
        amb.wind_k = 1.0f;
    } else {
        /* the sea */
        amb.wave_t += dt;
        if (amb.wave_t >= amb.wave_len) {
            amb.wave_t = 0;
            if (amb.set_left > 0) {
                --amb.set_left;
                amb.wave_size = 0.95f + 0.25f * amb_rand();
            } else {
                amb.wave_size = 0.5f + 0.3f * amb_rand();
                if (--amb.to_set <= 0) {
                    amb.set_left = 2 + (amb_rand() < 0.5f ? 1 : 0);
                    amb.to_set = 5 + (int)(amb_rand() * 5.0f);
                }
            }
            amb.wave_len = 6.0f + 4.5f * amb_rand() + 1.5f * amb.wave_size;
        }
        float t = amb.wave_t;
        float brk = t < 0.5f ? rv_pow(t / 0.5f, 1.5f) : rv_exp(-(t - 0.5f) / 1.1f);
        float u = t - 0.8f, wash = 0;
        if (u > 0) wash = u < 1.0f ? u : clampf(1.0f - (u - 1.0f) / rv_max(amb.wave_len - 1.8f, 0.5f), 0, 1);
        amb.surf_k = 0.22f + 0.78f * amb.wave_size * brk;
        amb.wash_k = 0.65f * amb.wave_size * wash * wash;
        /* the wind */
        amb.lull_wait -= dt;
        if (amb.lull_wait <= 0) { amb.lull_to = 0.45f + 0.35f * amb_rand(); amb.lull_wait = 6.0f + 6.0f * amb_rand(); }
        amb.lull += (amb.lull_to - amb.lull) * clampf(dt * 0.25f, 0, 1);
        float g = 0;
        if (amb.gust_len > 0) {
            amb.gust_t += dt;
            float rise = amb.gust_len * 0.35f, fall = amb.gust_len * 0.45f, gt = amb.gust_t;
            if (gt < rise) g = gt / rise;
            else if (gt < amb.gust_len - fall) g = 1;
            else g = clampf((amb.gust_len - gt) / fall, 0, 1);
            g = g * g * (3 - 2 * g);
            if (gt >= amb.gust_len) { amb.gust_len = 0; amb.gust_wait = 4.0f + 12.0f * amb_rand(); }
        } else {
            amb.gust_wait -= dt;
            if (amb.gust_wait <= 0) {
                amb.gust_t = 0;
                amb.gust_len = 3.5f + 5.0f * amb_rand();
                amb.gust_peak = 1.15f + 0.75f * amb_rand() * amb_rand();
            }
        }
        amb.wind_k = amb.lull + (amb.gust_peak - amb.lull) * g;
    }
    if (amb.surf >= 0) snd_set(amb.surf, amb.surf_base * amb.surf_k * amb.hush, 0);
    if (amb.wash >= 0) snd_set(amb.wash, amb.surf_base * amb.wash_k * amb.hush, 0);
    if (amb.wind >= 0) snd_set(amb.wind, amb.wind_base * amb.wind_k * amb.hush, 0);
}

/* every ambient loop, stopped */
void amb_stop_all()
{
    int *hs[7] = {&amb.surf, &amb.wind, &amb.rain, &amb.fire, &amb.crickets, &amb.stream, &amb.wash};
    for (int i = 0; i < 7; ++i)
        if (*hs[i] >= 0) { snd_stop(*hs[i]); *hs[i] = -1; }
}

}  // namespace

/* While the menu or the last page is up the island's sounds fade out, rather
 * than hold whatever the sea and the wind were doing at that moment. */
void game_hush(float dt)
{
    if (amb.hush <= 0) return;
    amb.hush = rv_max(0.0f, amb.hush - dt / 0.35f);
    if (amb.hush <= 0) { amb_stop_all(); amb.tick = 0; return; }
    float k = amb.hush;
    if (amb.surf >= 0) snd_set(amb.surf, amb.surf_base * amb.surf_k * k, 0);
    if (amb.wash >= 0) snd_set(amb.wash, amb.surf_base * amb.wash_k * k, 0);
    if (amb.wind >= 0) snd_set(amb.wind, amb.wind_base * amb.wind_k * k, 0);
    /* the rest are steady: a quick drop is no hardship */
    if (k < 0.5f) {
        int *hs[4] = {&amb.rain, &amb.fire, &amb.crickets, &amb.stream};
        for (int i = 0; i < 4; ++i)
            if (*hs[i] >= 0) { snd_stop(*hs[i]); *hs[i] = -1; }
    }
}

namespace {

/* the season among the island's voices: a cuckoo in spring, more gulls in
 * summer, geese going over in autumn; in winter the birds are fewer */
const char *season_voice(const char *id, bool night, bool shore, u32 h)
{
    float u = rv_hashf(h);
    switch (S.season) {
    case SEASON_SPRING: if (!night && !shore && u < 0.3f) return "cuckoo"; break;
    case SEASON_SUMMER: if (!night && u < 0.25f) return "gull"; break;
    case SEASON_AUTUMN: if (!night && u < 0.15f) return "geese"; break;
    case SEASON_WINTER:
        if (u < 0.4f && (rv_streq(id, "gull") || rv_streq(id, "crow") || rv_streq(id, "owl"))) return 0;
        break;
    default: break;
    }
    return id;
}

void update_sound(float dt, int pl)
{
    /* back from the menu: the sounds come in again, smoothly */
    if (amb.hush < 1.0f) {
        amb.hush = rv_min(1.0f, amb.hush + dt / 0.8f);
        amb.tick = 0;
    }
    amb_shape(dt);
    amb.tick -= dt;
    amb.oneshot -= dt;
    if (amb.tick > 0) return;
    amb.tick = 0.5f;
    bool out = G.area == AREA_ISLAND && W.inside(G.pos + v3(0, 0.5f, 0), G.area) < 0;
    bool night = g_sky.darkness > 0.5f;
    bool storm = g_sky.weather == WX_STORM;
    if (storm != amb.storm) {
        /* the wind changes its voice: start it afresh */
        if (amb.wind >= 0) { snd_stop(amb.wind); amb.wind = -1; }
        amb.storm = storm;
        amb_shape(0);
    }
    /* the sea: plain on the strand, a murmur inland */
    float h = W.T.height(G.pos.x, G.pos.z);
    float surf = G.area == AREA_ISLAND ? clampf(1.0f - h / 14.0f, 0, 1) * (storm ? 0.5f : 0.38f) : 0;
    if (!out) surf *= 0.35f;
    amb.surf_base = surf;
    amb_keep(&amb.surf, "surf", surf, surf * amb.surf_k);
    amb_keep(&amb.wash, "surf_wash", surf, surf * amb.wash_k);
    /* the wind: more on the heights */
    float wind = 0;
    if (G.area == AREA_ISLAND) {
        if (storm) wind = out ? 0.5f : 0.16f;
        else wind = out ? 0.07f + clampf(h / 50.0f, 0, 0.18f) : 0.035f;
    }
    amb.wind_base = wind;
    amb_keep(&amb.wind, storm ? "wind_howl" : "wind", wind, wind * amb.wind_k);
    bool wet = (g_sky.weather == WX_RAIN || storm) && !g_sky.snowing;
    amb_set(&amb.rain, storm ? "rain_heavy" : "rain", wet && G.area == AREA_ISLAND ? (out ? (storm ? 0.45f : 0.34f) : 0.15f) : 0);
    amb_set(&amb.crickets, "crickets", night && out && !wet && (S.season == SEASON_SUMMER || S.season == SEASON_AUTUMN) ? 0.08f : 0);
    /* a fire near */
    float fd = 99;
    for (int i = 0; i < W.nlight; ++i)
        if (W.light[i].on && W.light[i].flicker && W.light[i].area == G.area) fd = rv_min(fd, dist(W.light[i].pos, G.pos));
    amb_set(&amb.fire, "fire", fd < 8 ? (1.0f - fd / 8) * 0.3f : 0);
    /* now and then, something */
    if (amb.oneshot <= 0) {
        chance_seed = rv_hash32(chance_seed + 17u);
        float r = rv_hashf(chance_seed);
        amb.oneshot = 9.0f + r * 18.0f;
        const char *id = 0;
        if (G.area != AREA_ISLAND) id = r < 0.6f ? "drip" : r < 0.8f ? "rat" : "bat";
        else if (night) id = r < 0.35f ? "owl" : r < 0.55f ? "wolf" : r < 0.75f ? "bell_buoy" : "raven";
        else if (surf > 0.25f) id = r < 0.6f ? "gull" : "seal";
        else id = r < 0.4f ? "crow" : r < 0.6f ? "raven" : r < 0.8f ? "dog" : "horse";
        if (G.area == AREA_ISLAND) id = season_voice(id, night, surf > 0.25f, rv_hash32(chance_seed ^ 0x5ea5u));
        if (id) snd_play(id, 0.25f + rv_hashf(chance_seed ^ 9u) * 0.2f, rv_hashf(chance_seed ^ 3u) * 1.6f - 0.8f, 0.9f + r * 0.2f);
    }
    /* the music of the place, or of the hour */
    const char *tag = G.doom_stage >= 2 ? "danger" : place_tag(pl);
    if (!tag) tag = G.area != AREA_ISLAND ? "crypt" : night ? "night" : "day";
    if (!amb.tag || !rv_streq(tag, amb.tag)) {
        amb.tag = tag;
        const char *m = music_for(tag, rv_hash2(S.ng.seed, rv_hash_str(tag)), false);
        if (m && m[0]) music_play(m);
    }
}

void update_doom(float dt)
{
    (void)dt;
    float frac = G.played / rv_max(60.0f, S.limit);
    g_sky.doom = clampf((frac - 0.6f) / 0.4f, 0, 1);
    static const float STAGE[] = {0.75f, 0.90f, 0.97f};
    static const char *const KEY[] = {"warn1", "warn2", "warn3"};
    while (G.doom_stage < 3 && frac >= STAGE[G.doom_stage]) {
        TextCtx c;
        ctx_clear(&c, rv_hash2(S.ng.seed, (u32)G.doom_stage));
        if (S.doom) game_message(rec_text(S.doom, KEY[G.doom_stage], &c), UI_RED);
        const char *fx = S.doom ? S.doom->get("sfx") : 0;
        if (fx) sfx(fx);
        ++G.doom_stage;
        g_sky.doom_weather(G.doom_stage);
    }
    if (frac >= 1.0f && !G.over) end_game("catastrophe");
}

}  // namespace

void game_update(float dt)
{
    if (!G.active) return;
    if (dt > 0.1f) dt = 0.1f;
    cam_dt = dt;
    for (int i = 0; i < G.nmsg;) {
        G.msg[i].t -= dt;
        if (G.msg[i].t <= 0) {
            for (int k = i + 1; k < G.nmsg; ++k) G.msg[k - 1] = G.msg[k];
            --G.nmsg;
        } else ++i;
    }
    if (G.over) { game_hush(dt); return; }
    bool paused = G.popup == POP_INTRO;
    if (!paused) G.played += dt;
    G.clock = S.start_hour + G.played / 3600.0f;
    while (G.clock >= 24) G.clock -= 24;
    G.pose.t += dt;
    if (G.shake > 0) G.shake = rv_max(0.0f, G.shake - dt * 1.5f);
    if (G.pending_ending) {
        G.death_t -= dt;
        amb_shape(dt);
        if (G.death_t <= 0) end_game(G.pending_ending);
        return;
    }
    if (paused) { amb_shape(dt); return; }
    move_player(dt);
    camera_update(dt);
    life_update(dt);
    love_update(dt);
    visit_update(dt);
    if (G.over) return;
    for (int n = 0; n < S.nnpc; ++n) update_npc(n, dt);
    karma_update(dt);
    W.update(dt);
    /* healing, slowly */
    if (G.hp < G.hp_max) G.hp = rv_min(G.hp_max, G.hp + dt * 0.08f);
    if (G.hp <= 0 && !G.pending_ending) die("death.villain");
    /* where the player is */
    int pl = G.area == AREA_ISLAND ? game_place_at(G.pos) : W.area[G.area].place;
    if (pl >= 0 && pl < MAX_PLACES && pl != G.last_place) {
        G.last_place = pl;
        if (!G.visited[pl]) {
            G.visited[pl] = 1;
            rep(M_CURIOSITY, 1.0f);
            if (rv_word_in("grotto cave pond marsh stone_circle fairy_circle orchard wood holy_well", W.place[pl].type)) fame(FA_WILD, 0.7f);
            rep(M_COURAGE, G.area != AREA_ISLAND ? 1.0f : 0.2f);
            const Rec *pr = W.place[pl].rec;
            TextCtx c;
            ctx_clear(&c, rv_hash2(S.ng.seed, (u32)pl * 13u));
            game_message(W.place[pl].name, UI_GOLD);
            if (pr) {
                const char *k = g_sky.darkness > 0.6f && pr->has("night") ? "night" : "look";
                game_message(rec_text(pr, k, &c), UI_INK);
            }
        }
    }
    if (pl < 0) G.last_place = -1;
    if (G.area != AREA_ISLAND && game_dark_here() && !G.dark_warned) {
        G.dark_warned = 1;
        game_message(game_lamp() >= 0 ? "It is pitch dark, and your light is shuttered. Open it (C, or the Character window) to see."
                                       : "It is pitch dark. You will see nothing down here without a light.", UI_DIM);
    }
    /* the sky */
    g_sky.hour = G.clock;
    g_sky.underground = G.area != AREA_ISLAND;
    if (g_sky.lightning() && ((int)(G.played * 7.0f) % 97) == 0 && g_sky.flash <= 0) {
        g_sky.flash = 1.0f;
        sfx("thunder");
    }
    g_sky.update(dt, S.ng.seed);
    update_sound(dt, pl);
    update_doom(dt);
}

/* ---------------------------------------------------------------- drawing */

namespace {

MB fx;
bool fx_ok;

/* A glint over each thing lying in the open: now and then a small star
 * winks beside it, now here, now there, so it catches the eye from a
 * distance without shouting. Hidden things do not glint. */
void star(V3 c, V3 right, V3 up, float sz, Col k)
{
    /* four long tapering rays, four short ones between, a bright heart */
    fx.color(k);
    float w = sz * 0.13f;
    V3 dirs[4] = {right, up, right * -1.0f, up * -1.0f};
    for (int i = 0; i < 4; ++i) {
        V3 d = dirs[i], pp = dirs[(i + 1) & 3];
        fx.ftri(c - pp * w, c + pp * w, c + d * sz);
    }
    Col dim = k;
    dim.a *= 0.6f;
    fx.color(dim);
    float s2 = sz * 0.42f, w2 = sz * 0.08f;
    for (int i = 0; i < 4; ++i) {
        V3 d = norm(dirs[i] + dirs[(i + 1) & 3]), pp = norm(dirs[(i + 1) & 3] - dirs[i]);
        fx.ftri(c - pp * w2, c + pp * w2, c + d * s2);
    }
    Col core = k;
    core.r = core.g = core.b = 1.0f;
    fx.color(core);
    float q = sz * 0.2f;
    fx.fquad(c - up * q, c + right * q, c + up * q, c - right * q);
}

void draw_glints()
{
    if (!g_set.glints) return;
    if (game_dark_here() && G.area != AREA_ISLAND) return;
    V3 look = norm(G.cam_at - G.cam_eye);
    V3 right = norm(cross(look, v3(0, 1, 0)));
    V3 up = cross(right, look);
    bool any = false;
    for (int i = 0; i < W.nhs; ++i) {
        const Hotspot &e = W.hs[i];
        if (e.kind != HS_ITEM || e.area != G.area || (e.flags & HF_TAKEN)) continue;
        float d = dist(e.pos, G.cam_eye);
        /* the fair folk, when they like the player, show where things lie
         * from further off; when they do not, the glints come late */
        float fk = 1.0f + rv_clampf(G.stand[FA_FAIRIES], -30.0f, 50.0f) * 0.01f;
        if (d > 48.0f * fk) continue;
        bool has = false;
        for (int k = 0; k < 4; ++k) if (e.contents[k] >= 0) has = true;
        if (!has) continue;
        float fade = d < 32.0f * fk ? 1.0f : 1.0f - (d - 32.0f * fk) / (16.0f * fk);
        u32 h = rv_hash32((u32)i * 2654435761u + 17u);
        for (int k = 0; k < 3; ++k) {
            float rate = 0.42f + 0.11f * k + (float)((h >> (k * 5)) & 15) * 0.01f;
            float ph = G.played * rate + (float)((h >> (k * 8)) & 255) * (RV_TAU / 256.0f);
            float sn = rv_sin(ph);
            if (sn <= 0.35f) continue;
            float p = (sn - 0.35f) / 0.65f;
            p = p * p * p;
            /* each wink somewhere new about the thing */
            int cyc = (int)(ph / RV_TAU + 1000.0f);
            u32 hh = rv_hash32(h + (u32)k * 977u + (u32)cyc * 7919u);
            V3 off = v3(((hh & 255) / 255.0f - 0.5f) * 0.55f, 0.05f + ((hh >> 8) & 255) / 255.0f * 0.45f,
                        (((hh >> 16) & 255) / 255.0f - 0.5f) * 0.55f);
            float sz = (0.05f + 0.11f * p) * (1.0f + d * 0.035f);
            if (!any) { fx.dyn_begin(RV_UNLIT | RV_BLEND | RV_TWOSIDED); any = true; }
            star(e.pos + off, right, up, sz, col(1.0f, 0.92f, 0.66f, rv_min(1.0f, p * 1.1f) * fade * 0.9f));
        }
    }
    if (any) fx.dyn_end();
}

/* someone drawn: n is the person (for a ghost's form and colour), or -1 */
void draw_person(const CharModel *cm, V3 pos, float yaw, const Pose &p, float alpha, int n)
{
    M4 m = M4::translate(pos.x, pos.y, pos.z) * M4::rot_y(yaw);
    int gf = n >= 0 ? ghost_form(n) : -1;
    if (gf < 0) { char_draw(cm, m, p, 0, 0); return; }
    float rgb[3], tint[4];
    ghost_colour(n, rgb);
    if (gf == GF_SEEMING || gf == GF_FITFUL) {
        /* as solid as anyone, but for the moments they are not */
        if (alpha >= 0.98f) { char_draw(cm, m, p, 0, 0); return; }
        tint[0] = tint[1] = tint[2] = 1.0f;
        tint[3] = alpha;
        char_draw(cm, m, p, RV_BLEND, tint);
        return;
    }
    if (gf == GF_GLOW) {
        /* lit from within: its own colour, brighter than anything about it */
        float k = 1.05f + 0.35f * g_sky.darkness;
        for (int i = 0; i < 3; ++i) tint[i] = (0.35f + 0.65f * rgb[i]) * k;
    } else {
        for (int i = 0; i < 3; ++i) tint[i] = 0.7f + 0.3f * rgb[i];
    }
    tint[3] = alpha;
    char_draw(cm, m, p, RV_BLEND, tint);
}

/* A halo about a point, facing the camera: bright at the middle, gone at
 * the edge, added to what is behind it. */
void halo(V3 c, V3 right, V3 up, float r, const float *rgb, float a)
{
    const int SEG = 12;
    Col mid = col(rgb[0], rgb[1], rgb[2], a), rim = col(rgb[0], rgb[1], rgb[2], 0);
    V3 nrm = norm(cross(right, up));
    int ci = fx.vert(c, nrm, mid);
    for (int i = 0; i < SEG; ++i) {
        float t = i * (RV_TAU / SEG);
        fx.vert(c + right * (rv_cos(t) * r) + up * (rv_sin(t) * r), nrm, rim);
    }
    for (int i = 0; i < SEG; ++i) fx.tri(ci, ci + 1 + i, ci + 1 + (i + 1) % SEG);
}

/* where a ghost's light hangs: about the chest of one with a body, at head
 * height for a light with none, drifting */
V3 ghost_light_pos(int n)
{
    const NpcRt &r = G.npc[n];
    float h = S.npc[n].look.height;
    int gf = ghost_form(n);
    if (gf == GF_LIGHT || gf == GF_UNSEEN || gf == GF_FITFUL)
        return r.pos + v3(0.25f * rv_sin(G.played * 0.7f + n), h * 0.8f + 0.12f * rv_sin(G.played * 1.3f + n),
                          0.25f * rv_cos(G.played * 0.55f + 2.0f * n));
    return r.pos + v3(0, h * 0.6f, 0);
}

/* how strongly a ghost's light shines now, 0..1 */
float ghost_shine(int n)
{
    const NpcRt &r = G.npc[n];
    int gf = ghost_form(n);
    if (gf != GF_GLOW && gf != GF_LIGHT) return 0;
    if (!npc_visible(n) && !((r.flags & NF_FREED) && r.alpha > 0.02f && r.area == G.area)) return 0;
    float a = gf == GF_GLOW ? rv_clampf(r.alpha / 0.6f, 0, 1) : rv_clampf(r.alpha, 0, 1);
    return a * (0.45f + 0.55f * (G.area != AREA_ISLAND ? 1.0f : g_sky.darkness));
}

/* how plain the faint light of a ghost that is otherwise not seen is now,
 * 0..1: always for the unseen, and for the fitful while they are away */
float ghost_wisp(int n)
{
    const NpcRt &r = G.npc[n];
    int gf = ghost_form(n);
    if (gf != GF_UNSEEN && gf != GF_FITFUL) return 0;
    if (!npc_visible(n) || (r.flags & NF_FREED)) return 0;
    float away = gf == GF_FITFUL ? 1.0f - rv_clampf(r.alpha, 0, 1) : rv_clampf(r.alpha, 0, 1);
    return away * (0.55f + 0.45f * (G.area != AREA_ISLAND ? 1.0f : g_sky.darkness));
}

/* The glow of ghosts that shine, and the faint light of one that is not
 * otherwise seen, once the world is drawn. */
void draw_ghost_lights(V3 look)
{
    V3 right = norm(cross(look, v3(0, 1, 0)));
    V3 up = norm(cross(right, look));
    bool any = false;
    for (int n = 0; n < S.nnpc; ++n) {
        int gf = ghost_form(n);
        if (gf < 0) continue;
        const NpcRt &r = G.npc[n];
        float d = dist(r.pos, G.cam_eye);
        if (d > 90.0f) continue;
        float rgb[3];
        ghost_colour(n, rgb);
        if (gf == GF_GLOW || gf == GF_LIGHT) {
            float sh = ghost_shine(n);
            if (sh <= 0.01f) continue;
            if (!any) { fx.dyn_begin(RV_UNLIT | RV_ADDITIVE | RV_TWOSIDED | RV_NOFOG); any = true; }
            float far = 1.0f - rv_clampf((d - 40.0f) / 50.0f, 0, 1);     /* lost in the murk far off */
            V3 c = ghost_light_pos(n);
            float pulse = 0.9f + 0.1f * rv_sin(G.played * 2.7f + n);
            if (gf == GF_GLOW) {
                halo(c, right, up, 1.05f * pulse, rgb, 0.22f * sh * far);
            } else {
                /* a bright heart, a glow, and a wide faint bloom */
                float white[3] = {0.6f + 0.4f * rgb[0], 0.6f + 0.4f * rgb[1], 0.6f + 0.4f * rgb[2]};
                halo(c, right, up, 0.16f * pulse, white, 0.95f * sh * far);
                halo(c, right, up, 0.55f * pulse, rgb, 0.45f * sh * far);
                halo(c, right, up, 1.7f, rgb, 0.16f * sh * far);
            }
        } else if (gf == GF_UNSEEN || gf == GF_FITFUL) {
            /* a faint light, like that of a ghost with no body but much
             * dimmer, that wavers and breathes; lost from 45 m off */
            float wi = ghost_wisp(n);
            if (wi <= 0.01f) continue;
            float far = 1.0f - rv_clampf((d - 22.0f) / 23.0f, 0, 1);
            if (far <= 0) continue;
            if (!any) { fx.dyn_begin(RV_UNLIT | RV_ADDITIVE | RV_TWOSIDED | RV_NOFOG); any = true; }
            V3 c = ghost_light_pos(n);
            float br = 0.7f + 0.2f * rv_sin(G.played * 0.9f + n) + 0.1f * rv_sin(G.played * 4.3f + 2.0f * n);
            float a = wi * far * br;
            float pale[3] = {0.5f + 0.5f * rgb[0], 0.5f + 0.5f * rgb[1], 0.5f + 0.5f * rgb[2]};
            halo(c, right, up, 0.08f, pale, 0.7f * a);
            halo(c, right, up, 0.32f, rgb, 0.26f * a);
            halo(c, right, up, 0.8f, rgb, 0.08f * a);
        }
    }
    if (any) fx.dyn_end();
}

}  // namespace

/* ------------------------------------------------------ a place's likeness */

namespace {

struct PlaceView {
    bool ok;
    int ar;
    V3 eye, at;
};
PlaceView pview[MAX_PLACES];
u32 pview_seed;

/* how badly trees, the ground and other buildings hide c from eye */
float view_blocked(V3 eye, V3 at, int self_bld)
{
    float score = 0;
    V3 d = at - eye;
    float l2 = d.x * d.x + d.z * d.z;
    if (l2 < 1.0f) return 1e6f;
    for (int i = 0; i < W.props.n; ++i) {
        const PropInst &pi = W.props[i];
        if (pi.area != AREA_ISLAND) continue;
        const PropInfo &inf = prop_info(pi.kind);
        if (!(inf.flags & PF_TREE)) continue;
        float t = ((pi.pos.x - eye.x) * d.x + (pi.pos.z - eye.z) * d.z) / l2;
        if (t < 0.0f || t > 0.92f) continue;
        float px = eye.x + d.x * t - pi.pos.x, pz = eye.z + d.z * t - pi.pos.z;
        float canopy = rv_max(1.0f, inf.height * pi.scale * 0.32f);
        float sight_y = eye.y + d.y * t;
        if (sight_y > pi.pos.y + inf.height * pi.scale + 0.5f) continue;     /* seen over it */
        if (px * px + pz * pz < canopy * canopy) score += t < 0.3f ? 6.0f : 3.0f;
    }
    for (int k = 1; k < 10; ++k) {
        float t = k / 10.0f;
        V3 q = eye + d * t;
        if (W.T.height(q.x, q.z) > q.y - 0.3f) score += 5.0f;
    }
    for (int b = 0; b < W.nbld; ++b) {
        if (b == self_bld) continue;
        const Building &B = W.bld[b];
        if (B.area != AREA_ISLAND) continue;
        float t = ((B.pos.x - eye.x) * d.x + (B.pos.z - eye.z) * d.z) / l2;
        if (t < 0.0f || t > 0.95f) continue;
        float px = eye.x + d.x * t - B.pos.x, pz = eye.z + d.z * t - B.pos.z;
        float r = B.radius * 0.8f;
        if (px * px + pz * pz < r * r) score += 8.0f;
    }
    return score;
}

void place_vantage(int pi, PlaceView *v)
{
    const Place &pl = W.place[pi];
    v->ok = true;
    if (pl.area > AREA_ISLAND && pl.area < W.narea) {
        /* below ground: from where one comes in, looking in */
        const Area &a = W.area[pl.area];
        V3 f = v3(rv_sin(a.spawn_yaw), 0, rv_cos(a.spawn_yaw));
        v->ar = pl.area;
        v->eye = a.spawn + v3(0, 1.75f, 0) - f * 0.6f;
        v->at = a.spawn + f * 5.0f + v3(0, 0.9f, 0);
        return;
    }
    v->ar = AREA_ISLAND;
    V3 c = pl.pos;
    float r = pl.r;
    float yaw = pl.yaw;
    if (pl.building >= 0 && pl.building < W.nbld) {
        const Building &B = W.bld[pl.building];
        c = B.pos;
        r = rv_max(r * 0.6f, B.radius);
        yaw = B.yaw;
    }
    r = rv_clampf(r, 4.0f, 30.0f);
    V3 front = flat(pl.entry - c);
    if (len(front) > 0.5f) front = norm(front);
    else front = v3(rv_sin(yaw), 0, rv_cos(yaw));
    float base = W.T.height(c.x, c.z);
    if (c.y > base) base = c.y;
    V3 at = v3(c.x, base + 1.0f + r * 0.22f, c.z);
    static const float ANG[] = {0.55f, -0.55f, 0.9f, -0.9f, 0.2f, -0.2f, 1.35f, -1.35f, 1.9f, -1.9f, 2.6f, -2.6f, 3.14f};
    float best = 1e9f;
    for (int k = 0; k < (int)(sizeof ANG / sizeof ANG[0]); ++k) {
        float ca = rv_cos(ANG[k]), sa = rv_sin(ANG[k]);
        V3 dir = v3(front.x * ca + front.z * sa, 0, -front.x * sa + front.z * ca);
        float dd = r * 1.45f + 7.0f;
        V3 e = c + dir * dd;
        float g = rv_max(W.T.height(e.x, e.z), W.sea_y);
        e.y = rv_max(g + 2.0f, base + 2.5f) + dd * 0.22f;
        float sc = view_blocked(e, at, pl.building) + rv_fabs(ANG[k]) * 0.9f;
        if (sc < best) { best = sc; v->eye = e; v->at = at; }
    }
}

}  // namespace

void game_draw_place(int pi, int x, int y, int w, int h, int sw, int sh)
{
    if (pi < 0 || pi >= W.nplace || w < 4 || h < 4) return;
    if (pview_seed != S.ng.seed) { rv_memset(pview, 0, sizeof pview); pview_seed = S.ng.seed; }
    PlaceView &v = pview[pi];
    if (!v.ok) place_vantage(pi, &v);
    plat_viewport(x, sh - (y + h), w, h);
    M4 view = M4::lookat(v.eye, v.at, v3(0, 1, 0));
    M4 proj = M4::perspective(42.0f * RV_DEG, (float)w / (float)h, 0.3f, 700.0f);
    plat_camera(view.m, proj.m);
    RvLights L;
    rv_memset(&L, 0, sizeof L);
    V3 look = norm(v.at - v.eye);
    if (v.ar != AREA_ISLAND) {
        const Area &a = W.area[v.ar];
        for (int i = 0; i < 3; ++i) { L.sky[i] = a.ambient[i] + 0.16f; L.ground[i] = a.ambient[i] * 0.5f + 0.05f; }
        L.npoint = 1;
        L.ppos[0][0] = v.eye.x; L.ppos[0][1] = v.eye.y + 0.4f; L.ppos[0][2] = v.eye.z;
        L.pcol[0][0] = 1.0f; L.pcol[0][1] = 0.80f; L.pcol[0][2] = 0.50f;
        L.prange[0] = 16.0f;
        L.fog_near = 6.0f; L.fog_far = 34.0f;
    } else {
        /* a fair afternoon, the sun over the viewer's shoulder */
        L.sky[0] = 0.50f; L.sky[1] = 0.52f; L.sky[2] = 0.57f;
        L.ground[0] = 0.25f; L.ground[1] = 0.22f; L.ground[2] = 0.18f;
        L.sun[0] = 0.92f; L.sun[1] = 0.84f; L.sun[2] = 0.68f;
        V3 sd = norm(v3(-look.x * 0.6f + look.z * 0.45f, 0.75f, -look.z * 0.6f - look.x * 0.45f));
        L.sun_dir[0] = sd.x; L.sun_dir[1] = sd.y; L.sun_dir[2] = sd.z;
        L.fog[0] = 0.72f; L.fog[1] = 0.71f; L.fog[2] = 0.66f;
        L.fog_near = 70.0f; L.fog_far = 190.0f;
    }
    plat_lights(&L);
    Sky sk = g_sky;
    sk.L = L;
    W.solid = true;
    W.draw(v.eye, look, v.ar, sk, G.played, -1, v.eye);
    W.solid = false;
}

/* ------------------------------------------- the world drawn again, elsewhere */

namespace {

RvLights frame_L;          /* this frame's lights, for windows that draw the world again */
bool frame_L_ok = false;
enum { SCN_MAIN, SCN_MIRROR, SCN_STILL };

/* how a ghost shows in a looking-glass: 0 not at all, 1 as it is seen, 2 in
 * full though there is no body to see. The dead who pass for the living cast
 * no reflection; what cannot be seen, the glass shows; the rest as the
 * island's seed has it. */
int ghost_in_glass(int n)
{
    int gf = ghost_form(n);
    if (gf < 0) return 1;
    if (gf == GF_SEEMING) return 0;
    if (gf == GF_LIGHT || gf == GF_UNSEEN) return 2;
    return (rv_hash2(S.ng.seed, (u32)n * 977u + 5u) & 1u) ? 1 : 0;
}

/* the world, its things, people and animals, from eye toward at, with the
 * camera already set: the player's view, a reflection, or a still picture
 * (which leaves out the player, who would stand in the way) */
/* what lies over a glass: the crape or the wooden back of one turned to the
 * wall, or the cracks across one broken */
void draw_glass_marks(V3 eye)
{
    bool any = false;
    for (int i = 0; i < W.nmirror; ++i) {
        const Mirror &m = W.mirror[i];
        if (m.area != G.area || dist(m.c, eye) > 40.0f) continue;
        int veil = mirror_veil(i);
        bool crack = !veil && mirror_cracked(i);
        if (!veil && !crack) continue;
        if (!any) { fx.dyn_begin(RV_TWOSIDED); any = true; }
        if (veil) {
            /* grown a little past the frame; crape hangs lower in the middle */
            Col k = veil == 1 ? col(0.07f, 0.065f, 0.07f, 1) : col(0.30f, 0.21f, 0.13f, 1);
            V3 o = m.nrm * (veil == 1 ? 0.03f : 0.02f);
            float grow = veil == 1 ? 1.16f : 1.06f;
            int c = fx.vert(m.c + o, m.nrm, k);
            int first = -1, prev = -1;
            float ymin = 1e9f;
            for (int j = 0; j < m.n; ++j) ymin = rv_min(ymin, m.pt[j].y);
            for (int j = 0; j < m.n; ++j) {
                V3 p = m.c + (m.pt[j] - m.c) * grow + o;
                if (veil == 1 && m.pt[j].y < ymin + 0.05f) p.y -= 0.14f;
                int v = fx.vert(p, m.nrm, k);
                if (first < 0) first = v;
                if (prev >= 0) fx.tri(c, prev, v);
                prev = v;
            }
            fx.tri(c, prev, first);
        } else {
            /* from a point off the middle to the rim, and across */
            u32 hsh = rv_hash2(S.ng.seed, (u32)i * 977u);
            V3 up = v3(0, 1, 0), right = norm(cross(m.nrm, up));
            V3 o = m.nrm * 0.017f;
            V3 c = m.c + right * (((float)(hsh & 255) / 255.0f - 0.5f) * m.rad * 0.5f) + up * (((float)((hsh >> 8) & 255) / 255.0f - 0.5f) * m.rad * 0.5f) + o;
            Col k = col(0.85f, 0.88f, 0.9f, 1);
            for (int j = 0; j < m.n; j += 2) {
                V3 e = m.pt[j] + o;
                V3 mid = (c + e) * 0.5f + right * (((float)((hsh >> (j % 24)) & 15) / 15.0f - 0.5f) * 0.05f);
                V3 segs[3] = {c, mid, e};
                for (int q = 0; q < 2; ++q) {
                    V3 a = segs[q], b = segs[q + 1];
                    V3 side = norm(cross(b - a, m.nrm)) * 0.004f;
                    int i0 = fx.vert(a - side, m.nrm, k), i1 = fx.vert(a + side, m.nrm, k);
                    int i2 = fx.vert(b + side, m.nrm, k), i3 = fx.vert(b - side, m.nrm, k);
                    fx.tri(i0, i1, i2);
                    fx.tri(i0, i2, i3);
                }
            }
        }
    }
    if (any) fx.dyn_end();
}

struct GroundAt { float y; bool terrain; };

float ground_at(float x, float z, void *u)
{
    const GroundAt *g = (const GroundAt *)u;
    return g->terrain ? W.T.height(x, z) : g->y;
}

}  // namespace

void shadow_under(MB &b, V3 p, int area, float rx, float rz, float yaw, float alpha)
{
    float gy = W.ground(p + v3(0, 0.4f, 0), area);
    float above = p.y - gy;
    if (above > 8.0f || above < -0.5f) return;
    if (above > 0) {
        alpha *= 1.0f - above / 8.0f;
        rx *= 1.0f + above * 0.1f;
        rz *= 1.0f + above * 0.1f;
    }
    GroundAt g;
    g.y = gy;
    g.terrain = area == AREA_ISLAND && rv_fabs(W.T.height(p.x, p.z) - gy) < 0.08f;
    if (g.terrain && gy < 0.02f) return;      /* the sea */
    b.blob(v3(p.x, gy, p.z), rx, rz, yaw, alpha, 8, ground_at, &g, g.terrain ? 0.06f : 0.03f);
}

namespace {

/* the soft shadows of what moves, and of things lying about: the living, not
 * the dead who walk (a ghost casts none, though it may pass for living) */
/* Things made standing up that lie on their backs when put down: a slab
 * thinner front to back than it is wide or tall (books, letters, keys,
 * knives, a spade), but not what stands on its own foot. */
bool lies_flat(const char *id, const Model *m)
{
    static const char *const STANDS[] = { "toy_boat", "gin", "laudanum", "holy_water", "tin_soldier",
                                          "gauge_glass", "pressure_gauge", 0 };
    for (int i = 0; STANDS[i]; ++i)
        if (rv_streq(id, STANDS[i])) return false;
    float dx = m->bmax.x - m->bmin.x, dy = m->bmax.y - m->bmin.y, dz = m->bmax.z - m->bmin.z;
    return dy > 0.03f && dz < 0.5f * dy && dz < 0.7f * dx;
}

void draw_shadows(V3 eye)
{
    bool any = false;
    for (int n = 0; n < S.nnpc; ++n) {
        const NpcRt &r = G.npc[n];
        if (is_ghost(n) || !npc_visible(n) || dist(r.pos, eye) > 40.0f) continue;
        if (game_dark_here() && dist(r.pos, G.pos) > 3.0f) continue;
        if (!any) { fx.dyn_begin(RV_UNLIT | RV_BLEND | RV_TWOSIDED); any = true; }
        shadow_under(fx, r.pos, r.area, 0.34f, 0.26f, r.yaw, 0.34f);
    }
    if (G.model_ok) {
        if (!any) { fx.dyn_begin(RV_UNLIT | RV_BLEND | RV_TWOSIDED); any = true; }
        shadow_under(fx, G.pos + v3(0, G.jump_y, 0), G.area, 0.34f, 0.26f, G.yaw, 0.34f);
    }
    for (int i = 0; i < W.nhs; ++i) {
        const Hotspot &e = W.hs[i];
        if (e.kind != HS_ITEM || e.area != G.area || (e.flags & HF_TAKEN)) continue;
        if (dist(e.pos, eye) > 30.0f) continue;
        if (game_dark_here() && G.area != AREA_ISLAND && dist(e.pos, G.pos) > 3.0f) continue;
        int t = -1;
        for (int k = 0; k < 4 && t < 0; ++k) t = e.contents[k];
        if (t < 0) continue;
        Model *m = model_get(item_def(S.thing[t].def).model);
        if (!m) continue;
        float sc = rv_min(1.0f, 0.45f / rv_max(0.1f, m->radius));
        float r = rv_clampf(m->radius * sc * 0.9f, 0.12f, 0.35f);
        float base = e.pos.y - 0.25f;
        float gy = W.ground(v3(e.pos.x, base + 0.3f, e.pos.z), e.area);
        if (!any) { fx.dyn_begin(RV_UNLIT | RV_BLEND | RV_TWOSIDED); any = true; }
        if (base - gy > 0.1f) fx.blob(v3(e.pos.x, base, e.pos.z), r, r * 0.8f, e.yaw, 0.26f, 8, 0, 0, 0.012f);   /* on a table */
        else shadow_under(fx, v3(e.pos.x, gy, e.pos.z), e.area, r, r * 0.8f, e.yaw, 0.26f);
    }
    if (!any) { fx.dyn_begin(RV_UNLIT | RV_BLEND | RV_TWOSIDED); any = true; }
    life_shadows(fx);
    fx.dyn_end();
}

void draw_scene(V3 eye, V3 at, int mode, bool sky_depth)
{
    V3 keep_eye = G.cam_eye, keep_at = G.cam_at;
    G.cam_eye = eye;
    G.cam_at = at;
    V3 look = norm(at - eye);
    if (G.area == AREA_ISLAND) {
        fx.dyn_begin(RV_UNLIT | RV_NOFOG | RV_BLEND | (sky_depth ? 0 : RV_NODEPTH));
        g_sky.draw(fx, eye);
        fx.dyn_end();
    }
    int ib = mode == SCN_MAIN ? W.inside(G.pos + v3(0, 0.5f, 0), G.area) : -1;
    W.solid = mode != SCN_MAIN;
    W.draw(eye, look, G.area, g_sky, G.played, ib, G.pos + v3(0, 1.2f, 0));
    W.solid = false;
    draw_shadows(eye);
    /* things lying about */
    if (!game_dark_here() || G.area == AREA_ISLAND) {
        for (int i = 0; i < W.nhs; ++i) {
            const Hotspot &e = W.hs[i];
            if (e.kind != HS_ITEM || e.area != G.area || (e.flags & HF_TAKEN)) continue;
            if (dist(e.pos, eye) > 60.0f) continue;
            int t = -1;
            for (int k = 0; k < 4 && t < 0; ++k) t = e.contents[k];
            if (t < 0) continue;
            const char *mid = item_def(S.thing[t].def).model;
            Model *m = model_get(mid);
            if (!m) continue;
            float sc = 0.45f / rv_max(0.1f, m->radius);
            if (sc > 1.0f) sc = 1.0f;
            M4 mm;
            if (lies_flat(mid, m)) {
                /* a book, a letter, a key: on its back, cover up */
                float cy = (m->bmin.y + m->bmax.y) * 0.5f;
                float y0 = e.pos.y - 0.25f - m->bmin.z * sc;
                mm = M4::translate(e.pos.x, y0, e.pos.z) * M4::rot_y(e.yaw) * M4::rot_x(-RV_PI * 0.5f) *
                     M4::scale(sc, sc, sc) * M4::translate(0, -cy, 0);
            } else {
                float y0 = e.pos.y - 0.25f - m->bmin.y * sc;
                mm = M4::translate(e.pos.x, y0, e.pos.z) * M4::rot_y(e.yaw) * M4::scale(sc, sc, sc);
            }
            m->g.draw(&mm, 0);
        }
    }
    draw_glass_marks(eye);
    /* people */
    for (int n = 0; n < S.nnpc; ++n) {
        NpcRt &r = G.npc[n];
        if (!npc_visible(n) && !((r.flags & NF_FREED) && r.alpha > 0.02f && r.area == G.area)) continue;
        if (dist(r.pos, eye) > 90.0f) continue;
        int gf = ghost_form(n);
        int glass = mode == SCN_MIRROR ? ghost_in_glass(n) : 1;
        if (glass == 0) continue;
        if (glass == 1) {
            if (gf == GF_LIGHT || gf == GF_UNSEEN) continue;      /* no body to see */
            if (gf == GF_FITFUL && r.alpha < 0.02f) continue;      /* away just now */
        }
        if (game_dark_here() && dist(r.pos, G.pos) > 3.0f && gf != GF_GLOW && glass != 2) continue;
        if (!r.model_ok) { char_build(&r.model, S.npc[n].look); r.model_ok = true; }
        if (glass == 2) {
            /* in the glass, whole: pale and cold */
            float rgb[3], tint[4];
            ghost_colour(n, rgb);
            for (int k = 0; k < 3; ++k) tint[k] = (0.5f + 0.5f * rgb[k]) * 1.1f;
            tint[3] = 0.6f;
            M4 m = M4::translate(r.pos.x, r.pos.y, r.pos.z) * M4::rot_y(r.yaw);
            char_draw(&r.model, m, r.pose, RV_BLEND, tint);
        } else {
            draw_person(&r.model, r.pos, r.yaw, r.pose, r.alpha, n);
        }
    }
    if (mode != SCN_STILL && G.model_ok) draw_person(&G.model, G.pos + v3(0, G.jump_y, 0), G.yaw, G.pose, 1, -1);
    life_draw();
    if (mode == SCN_MAIN) draw_glints();
    draw_ghost_lights(look);
    if (G.area == AREA_ISLAND && mode == SCN_MAIN && ib < 0 && g_sky.falling()) {
        fx.dyn_begin(RV_UNLIT | RV_BLEND | RV_TWOSIDED);
        g_sky.draw_fall(fx, eye, G.played, W.q.detail);
        fx.dyn_end();
    }
    G.cam_eye = keep_eye;
    G.cam_at = keep_at;
}

/* ---------------------------------------------------------------- mirrors
 * One looking-glass a frame shows what is before it: the nearest worth it,
 * on the player's storey, facing the camera. Its world is drawn first,
 * turned about the glass and clipped by it, inside the glass's rectangle on
 * the screen; then the depth is cleared, the glass is marked in depth alone,
 * and the scene is drawn over it as usual, so that only what stands before
 * the glass covers the reflection. */

/* a point to the screen: false when behind the camera */
bool to_screen(const M4 &vp, V3 p, int w, int h, float *sx, float *sy)
{
    float cx = vp.m[0] * p.x + vp.m[4] * p.y + vp.m[8] * p.z + vp.m[12];
    float cy = vp.m[1] * p.x + vp.m[5] * p.y + vp.m[9] * p.z + vp.m[13];
    float cw = vp.m[3] * p.x + vp.m[7] * p.y + vp.m[11] * p.z + vp.m[15];
    if (cw < 0.02f) return false;
    *sx = (cx / cw * 0.5f + 0.5f) * (float)w;
    *sy = (cy / cw * 0.5f + 0.5f) * (float)h;
    return true;
}

/* the glass's rectangle on the screen, in window pixels from the bottom
 * left, for a view at vx, vy of vw by vh: false when it is not on it */
bool mirror_rect(const Mirror &m, const M4 &vp, int vx, int vy, int vw, int vh, int *rect)
{
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    bool all = false;
    for (int k = 0; k < m.n && !all; ++k) {
        float sx, sy;
        if (!to_screen(vp, m.pt[k], vw, vh, &sx, &sy)) { all = true; break; }
        x0 = rv_min(x0, sx); x1 = rv_max(x1, sx);
        y0 = rv_min(y0, sy); y1 = rv_max(y1, sy);
    }
    if (all) { x0 = 0; y0 = 0; x1 = (float)vw; y1 = (float)vh; }
    x0 = rv_max(0.0f, x0 - 2.0f); y0 = rv_max(0.0f, y0 - 2.0f);
    x1 = rv_min((float)vw, x1 + 2.0f); y1 = rv_min((float)vh, y1 + 2.0f);
    if (x1 - x0 < 3.0f || y1 - y0 < 3.0f) return false;
    rect[0] = vx + (int)x0; rect[1] = vy + (int)y0;
    rect[2] = (int)(x1 + 0.99f) - (int)x0; rect[3] = (int)(y1 + 0.99f) - (int)y0;
    return true;
}

int pick_mirror(const M4 &vp, int w, int h, int *rect)
{
    if (!g_set.reflections || W.nmirror == 0) return -1;
    int pb = W.inside(G.pos + v3(0, 0.5f, 0), G.area);
    int best = -1;
    float barea = 0;
    for (int i = 0; i < W.nmirror; ++i) {
        const Mirror &m = W.mirror[i];
        if (m.area != G.area || (m.bld >= 0 && m.bld != pb) || mirror_veil(i)) continue;
        if (dist(m.c, G.pos) > 14.0f || m.c.y < G.pos.y - 1.2f || m.c.y > G.pos.y + 3.2f) continue;
        if (dot(m.nrm, G.cam_eye - m.c) < 0.05f) continue;
        int r[4];
        if (!mirror_rect(m, vp, 0, 0, w, h, r)) continue;
        float a = (float)r[2] * (float)r[3];
        if (a <= barea) continue;
        barea = a;
        best = i;
        for (int k = 0; k < 4; ++k) rect[k] = r[k];
    }
    return best;
}

/* the glass, as a fan from its middle, pushed out toward the room by `out` */
void mirror_glass_tris(const Mirror &m, float out, Col k)
{
    V3 o = m.nrm * out;
    int c = fx.vert(m.c + o, m.nrm, k);
    int first = -1, prev = -1;
    for (int i = 0; i < m.n; ++i) {
        int v = fx.vert(m.pt[i] + o, m.nrm, k);
        if (first < 0) first = v;
        if (prev >= 0) fx.tri(c, prev, v);
        prev = v;
    }
    if (prev >= 0 && first >= 0) fx.tri(c, prev, first);
}

/* the world seen in the glass: a turned camera, a near plane on the glass */
void draw_mirror_world(const Mirror &m, const M4 &view, const M4 &proj, const int *rect, V3 eye, V3 at)
{
    V3 n = m.nrm;
    float d = dot(n, m.c);
    M4 R = M4::identity();
    R.m[0] = 1 - 2 * n.x * n.x; R.m[1] = -2 * n.x * n.y;    R.m[2] = -2 * n.x * n.z;
    R.m[4] = -2 * n.y * n.x;    R.m[5] = 1 - 2 * n.y * n.y; R.m[6] = -2 * n.y * n.z;
    R.m[8] = -2 * n.z * n.x;    R.m[9] = -2 * n.z * n.y;    R.m[10] = 1 - 2 * n.z * n.z;
    R.m[12] = 2 * d * n.x;      R.m[13] = 2 * d * n.y;      R.m[14] = 2 * d * n.z;
    M4 rv = view * R;
    /* the glass's plane in the turned camera's space (it keeps lengths, so a
     * plane goes as its normal and a point on it), then the near plane of
     * the projection laid along it (Lengyel's oblique frustum) */
    V3 nc = rv.dir(n), pc = rv.point(m.c);
    float C[4] = {nc.x, nc.y, nc.z, -dot(nc, pc)};
    M4 P = proj;
    if (C[3] < 0.0f) {
        float q[4];
        q[0] = ((C[0] > 0 ? 1.0f : C[0] < 0 ? -1.0f : 0.0f) + P.m[8]) / P.m[0];
        q[1] = ((C[1] > 0 ? 1.0f : C[1] < 0 ? -1.0f : 0.0f) + P.m[9]) / P.m[5];
        q[2] = -1.0f;
        q[3] = (1.0f + P.m[10]) / P.m[14];
        float cq = C[0] * q[0] + C[1] * q[1] + C[2] * q[2] + C[3] * q[3];
        if (rv_fabs(cq) > 1e-6f) {
            float k = 2.0f / cq;
            P.m[2] = C[0] * k; P.m[6] = C[1] * k; P.m[10] = C[2] * k + 1.0f; P.m[14] = C[3] * k;
        }
    }
    plat_scissor(rect[0], rect[1], rect[2], rect[3]);
    plat_camera(rv.m, P.m);
    plat_winding(1);
    /* what the glass can show is the room before it: no further */
    float keep_view = W.q.view;
    W.q.view = rv_min(W.q.view, 70.0f);
    draw_scene(R.point(eye), R.point(at), SCN_MIRROR, false);
    W.q.view = keep_view;
    plat_winding(0);
    plat_scissor(0, 0, 0, 0);
}

/* a view with a looking-glass in it: the glass's world, then the scene over
 * it (the viewport is set and cleared already) */
void draw_with_mirror(const Mirror &m, const int *rect, V3 eye, V3 at, const M4 &view, const M4 &proj, int mode, Col clear)
{
    draw_mirror_world(m, view, proj, rect, eye, at);
    /* the room over it: depth afresh, the glass marked in depth alone */
    plat_clear(0, 0, 0, 0, 1);
    plat_camera(view.m, proj.m);
    fx.dyn_begin(RV_UNLIT | RV_NOFOG | RV_NOCOLOR | RV_TWOSIDED);
    mirror_glass_tris(m, 0.015f, col(0, 0, 0, 1));
    fx.dyn_end();
    /* what was cleared to, behind everything but the glass */
    M4 id = M4::identity();
    plat_camera(id.m, id.m);
    fx.dyn_begin(RV_UNLIT | RV_NOFOG | RV_TWOSIDED);
    V3 up = v3(0, 0, 1);
    int a = fx.vert(v3(-1, -1, 0.9999f), up, clear), b = fx.vert(v3(1, -1, 0.9999f), up, clear);
    int c = fx.vert(v3(1, 1, 0.9999f), up, clear), e = fx.vert(v3(-1, 1, 0.9999f), up, clear);
    fx.tri(a, b, c);
    fx.tri(a, c, e);
    fx.dyn_end();
    plat_camera(view.m, proj.m);
    draw_scene(eye, at, mode, true);
    /* a breath of silvering on the glass */
    fx.dyn_begin(RV_UNLIT | RV_BLEND | RV_TWOSIDED);
    mirror_glass_tris(m, 0.015f, col(0.78f, 0.84f, 0.88f, 0.10f));
    fx.dyn_end();
}

/* a portrait's sitter, made for the window that shows it */
CharModel paint_model;
int paint_model_hs = -1;
bool paint_model_ok = false;

void sitter_look(const Painting &pt, Look *lk)
{
    if (pt.npc >= 0) { *lk = S.npc[pt.npc].look; return; }
    const Person *p = painting_sitter(&pt);
    Rng r;
    r.seed(rv_hash2(S.ng.seed, (u32)pt.person * 131u + 7u), "sitter");
    int sex = p ? p->sex : r.below(2);
    int age = p ? rv_clamp(pt.year - p->born, 16, 90) : r.range(25, 60);
    int dress;
    bool grand = p && p->title[0] && (rv_streq(p->title, "Sir") || rv_streq(p->title, "Lady") || rv_streq(p->title, "Lord"));
    if (p && p->born < 1480) dress = sex ? DR_LADY : DR_KNIGHT;
    else if (grand || (p && p->born < 1770)) dress = sex ? DR_LADY : DR_GENTLEMAN;
    else dress = sex ? (r.chance(0.3f) ? DR_MOURNING : DR_DRESS) : DR_FROCK_COAT;
    look_random(lk, r, sex, age, dress, -1);
}

}  // namespace

void painting_sky(int light, float *top, float *bottom)
{
    static const float T[4][3] = {{0.46f, 0.55f, 0.64f}, {0.42f, 0.30f, 0.30f}, {0.04f, 0.05f, 0.10f}, {0.22f, 0.23f, 0.25f}};
    static const float B[4][3] = {{0.78f, 0.76f, 0.68f}, {0.92f, 0.62f, 0.38f}, {0.10f, 0.12f, 0.18f}, {0.40f, 0.41f, 0.42f}};
    int l = rv_clamp(light, 0, 3);
    for (int i = 0; i < 3; ++i) { top[i] = T[l][i]; bottom[i] = B[l][i]; }
}

void painting_plate(int h, char *out, int cap)
{
    const Painting *pt = story_painting(h);
    out[0] = 0;
    if (!pt) return;
    char yr[24];
    if (pt->roman) roman_year(pt->year, yr, sizeof yr);
    else rv_fmt(yr, sizeof yr, "%d", pt->year);
    rv_fmt(out, cap, "%s, %s", pt->title, yr);
}

/* looking into a glass: from where the player stands before it, at the
 * height of their eyes, with them in it */
bool draw_into_mirror(int h, int x, int y, int w, int ht, int sh)
{
    int mi = -1;
    for (int i = 0; i < W.nmirror && mi < 0; ++i)
        if (W.mirror[i].hs == h) mi = i;
    if (mi < 0 || !g_set.reflections || mirror_veil(mi)) return false;
    const Mirror &m = W.mirror[mi];
    V3 keep_pos = G.pos;
    float keep_yaw = G.yaw;
    /* stand square before it, an arm's length and a little off */
    V3 f = flat(m.nrm);
    if (len(f) < 0.1f) return false;
    f = norm(f);
    V3 stand = m.c + f * 1.25f;
    V3 side = v3(f.z, 0, -f.x);
    stand = stand + side * 0.18f;
    stand.y = W.ground(v3(stand.x, m.c.y + 0.3f, stand.z), m.area);
    G.pos = stand;
    V3 d = flat(m.c - stand);
    G.yaw = rv_atan2(d.x, d.z);
    float eye_h = G.model_ok ? G.model.height * 0.93f : 1.55f;
    V3 eye = stand + v3(0, eye_h, 0) - f * 0.05f;
    V3 at = m.c;
    plat_viewport(x, sh - (y + ht), w, ht);
    Col clear = m.area != AREA_ISLAND ? col(0.01f, 0.01f, 0.012f, 1) : col(g_sky.L.fog[0], g_sky.L.fog[1], g_sky.L.fog[2], 1);
    plat_clear(clear.r, clear.g, clear.b, 1, 1);
    M4 view = M4::lookat(eye, at, v3(0, 1, 0));
    M4 proj = M4::perspective(50.0f * RV_DEG, (float)w / (float)ht, 0.08f, 900.0f);
    plat_camera(view.m, proj.m);
    RvLights L = frame_L_ok ? frame_L : g_sky.L;
    /* a candle's worth of light about the face */
    int j = L.npoint < RV_MAX_POINT_LIGHTS ? L.npoint++ : RV_MAX_POINT_LIGHTS - 1;
    V3 lp = stand + v3(0, eye_h + 0.2f, 0) + f * 0.4f - side * 0.5f;
    L.ppos[j][0] = lp.x; L.ppos[j][1] = lp.y; L.ppos[j][2] = lp.z;
    L.pcol[j][0] = 0.62f; L.pcol[j][1] = 0.52f; L.pcol[j][2] = 0.38f;
    L.prange[j] = 5.0f;
    plat_lights(&L);
    int rect[4];
    if (mirror_rect(m, proj * view, x, sh - (y + ht), w, ht, rect)) draw_with_mirror(m, rect, eye, at, view, proj, SCN_STILL, clear);
    else draw_scene(eye, at, SCN_STILL, false);
    G.pos = keep_pos;
    G.yaw = keep_yaw;
    return true;
}

/* a glass held up before the face: the player's own face in it, and what
 * stands behind them */
void game_draw_hand_glass(int x, int y, int w, int ht, int sh)
{
    if (!G.active || w < 4 || ht < 4) return;
    int t = G.pop_glass;
    bool black = t >= 0 && t < S.nthing && rv_streq(item_def(S.thing[t].def).id, "obsidian_mirror");
    V3 f = v3(rv_sin(G.yaw), 0, rv_cos(G.yaw));
    V3 right = v3(f.z, 0, -f.x);
    float eye_h = G.model_ok ? G.model.height * 0.93f : 1.55f;
    V3 eye = G.pos + v3(0, eye_h, 0) + f * 0.02f;
    Mirror m;
    m.c = eye + f * 0.34f + v3(0, -0.02f, 0) + right * 0.02f;
    m.nrm = f * -1.0f;
    m.n = MIRROR_PTS;
    float rx = black ? 0.10f : 0.085f, ry = black ? 0.10f : 0.115f;
    for (int i = 0; i < m.n; ++i) {
        float a = (float)i / (float)m.n * RV_TAU;
        m.pt[i] = m.c + right * (rv_cos(a) * rx) + v3(0, rv_sin(a) * ry, 0);
    }
    m.rad = ry;
    m.hs = -1;
    m.bld = (short)W.inside(G.pos + v3(0, 0.5f, 0), G.area);
    m.area = (u8)G.area;
    plat_viewport(x, sh - (y + ht), w, ht);
    Col clear = G.area != AREA_ISLAND ? col(0.01f, 0.01f, 0.012f, 1) : col(g_sky.L.fog[0], g_sky.L.fog[1], g_sky.L.fog[2], 1);
    plat_clear(clear.r, clear.g, clear.b, 1, 1);
    M4 view = M4::lookat(eye, m.c, v3(0, 1, 0));
    M4 proj = M4::perspective(42.0f * RV_DEG, (float)w / (float)ht, 0.05f, 900.0f);
    plat_camera(view.m, proj.m);
    RvLights L = frame_L_ok ? frame_L : g_sky.L;
    int j = L.npoint < RV_MAX_POINT_LIGHTS ? L.npoint++ : RV_MAX_POINT_LIGHTS - 1;
    V3 lp = eye + f * 0.3f + right * 0.3f + v3(0, 0.2f, 0);
    L.ppos[j][0] = lp.x; L.ppos[j][1] = lp.y; L.ppos[j][2] = lp.z;
    L.pcol[j][0] = 0.55f; L.pcol[j][1] = 0.47f; L.pcol[j][2] = 0.36f;
    L.prange[j] = 4.0f;
    plat_lights(&L);
    int rect[4];
    if (g_set.reflections && mirror_rect(m, proj * view, x, sh - (y + ht), w, ht, rect)) draw_with_mirror(m, rect, eye, m.c, view, proj, SCN_STILL, clear);
    else draw_scene(eye, m.c, SCN_STILL, false);
    /* the black glass gives back less, and darker */
    if (black) {
        fx.dyn_begin(RV_UNLIT | RV_BLEND | RV_TWOSIDED);
        mirror_glass_tris(m, 0.016f, col(0.02f, 0.02f, 0.03f, 0.6f));
        fx.dyn_end();
    }
    /* the rim of it, silver or carved wood, in the hand */
    fx.dyn_begin(RV_TWOSIDED);
    Col k = black ? col(0.22f, 0.14f, 0.08f, 1) : col(0.72f, 0.72f, 0.70f, 1);
    for (int i = 0; i < m.n; ++i) {
        V3 a = m.pt[i], b = m.pt[(i + 1) % m.n];
        V3 a2 = m.c + (a - m.c) * 1.14f, b2 = m.c + (b - m.c) * 1.14f;
        int i0 = fx.vert(a + m.nrm * 0.004f, m.nrm, k), i1 = fx.vert(b + m.nrm * 0.004f, m.nrm, k);
        int i2 = fx.vert(b2 + m.nrm * 0.004f, m.nrm, k), i3 = fx.vert(a2 + m.nrm * 0.004f, m.nrm, k);
        fx.tri(i0, i1, i2);
        fx.tri(i0, i2, i3);
    }
    fx.dyn_end();
}

void game_draw_spot(int h, int x, int y, int w, int ht, int sw, int sh)
{
    if (h < 0 || h >= W.nhs || w < 4 || ht < 4 || !G.active) return;
    const Hotspot &e = W.hs[h];
    if (draw_into_mirror(h, x, y, w, ht, sh)) return;
    /* from in front of it: the way a thing on a wall faces, else the side the
     * player came to it from */
    V3 f = v3(rv_sin(e.yaw), 0, rv_cos(e.yaw));
    bool on_wall = e.prop >= 0 && (prop_info(e.prop).flags & PF_WALL);
    if (!on_wall) {
        V3 tp = flat(G.pos - e.pos);
        if (len(tp) > 0.2f) f = norm(tp);
    }
    float size = rv_max(e.h, e.r * 2.0f);
    float want = rv_clampf(size * 1.25f + 0.6f, 1.2f, 6.0f);
    /* back from it until a wall is in the way */
    float dd = rv_min(want, e.r + 0.35f);
    for (float t = e.r + 0.35f; t <= want; t += 0.15f) {
        V3 p = e.pos + f * t;
        p.y = rv_max(p.y, W.ground(v3(p.x, e.pos.y + 1.0f, p.z), e.area) + 0.4f);
        if (W.blocked(v3(p.x, p.y - 0.4f, p.z), 0.14f, e.area)) break;
        dd = t;
    }
    V3 eye = e.pos + f * dd + v3(0, size * 0.2f + 0.12f, 0);
    float gy = W.ground(v3(eye.x, eye.y + 0.5f, eye.z), e.area);
    if (eye.y < gy + 0.5f) eye.y = gy + 0.5f;
    plat_viewport(x, sh - (y + ht), w, ht);
    const float *fog = g_sky.L.fog;
    if (e.area != AREA_ISLAND) plat_clear(0.01f, 0.01f, 0.012f, 1, 1);
    else plat_clear(fog[0], fog[1], fog[2], 1, 1);
    M4 view = M4::lookat(eye, e.pos, v3(0, 1, 0));
    M4 proj = M4::perspective(48.0f * RV_DEG, (float)w / (float)ht, 0.08f, 900.0f);
    plat_camera(view.m, proj.m);
    RvLights L = frame_L_ok ? frame_L : g_sky.L;
    /* a soft light from where we stand, to see it by */
    int j = L.npoint < RV_MAX_POINT_LIGHTS ? L.npoint++ : RV_MAX_POINT_LIGHTS - 1;
    L.ppos[j][0] = eye.x; L.ppos[j][1] = eye.y + 0.3f; L.ppos[j][2] = eye.z;
    L.pcol[j][0] = 0.50f; L.pcol[j][1] = 0.46f; L.pcol[j][2] = 0.40f;
    L.prange[j] = dd + 3.0f;
    plat_lights(&L);
    draw_scene(eye, e.pos, SCN_STILL, false);
}

void game_draw_painting(int h, int x, int y, int w, int ht, int sw, int sh)
{
    const Painting *pt = story_painting(h);
    if (!pt || w < 4 || ht < 4) return;
    plat_viewport(x, sh - (y + ht), w, ht);
    plat_clear(0, 0, 0, 0, 1);
    RvLights L;
    rv_memset(&L, 0, sizeof L);
    L.fog_near = 400; L.fog_far = 800;
    if (pt->kind == PK_PORTRAIT) {
        if (paint_model_hs != h) {
            if (paint_model_ok) char_free(&paint_model);
            Look lk;
            sitter_look(*pt, &lk);
            char_build(&paint_model, lk);
            paint_model_ok = true;
            paint_model_hs = h;
        }
        const CharModel &cm = paint_model;
        float neck = cm.pivot[PART_HEAD].y;
        float top = rv_max(neck + 0.28f, cm.height + 0.04f), bottom = neck - 0.62f;
        float cy = (top + bottom) * 0.5f, half = (top - bottom) * 0.5f;
        float fov = 24.0f * RV_DEG, aspect = (float)w / (float)ht;
        float d = half / rv_tan(fov * 0.5f) * 1.04f;
        if (aspect < 0.8f) d /= aspect * 1.25f;
        M4 view = M4::lookat(v3(0.0f, cy + 0.03f, d), v3(0, cy, 0), v3(0, 1, 0));
        M4 proj = M4::perspective(fov, aspect, 0.05f, 30.0f);
        plat_camera(view.m, proj.m);
        /* lit from high on one side, the rest in shadow */
        L.sky[0] = 0.20f; L.sky[1] = 0.16f; L.sky[2] = 0.12f;
        L.ground[0] = 0.05f; L.ground[1] = 0.04f; L.ground[2] = 0.03f;
        L.sun[0] = 1.00f; L.sun[1] = 0.86f; L.sun[2] = 0.64f;
        V3 sd = norm(v3(-0.65f, 0.55f, 0.55f));
        L.sun_dir[0] = sd.x; L.sun_dir[1] = sd.y; L.sun_dir[2] = sd.z;
        plat_lights(&L);
        Pose p;
        rv_memset(&p, 0, sizeof p);
        p.act = ACT_IDLE;
        M4 m = M4::rot_y(0.32f);
        char_draw(&cm, m, p, 0, 0);
        return;
    }
    if (pt->kind == PK_STILL) {
        M4 view = M4::lookat(v3(0, 0.36f, 1.15f), v3(0, 0.10f, 0), v3(0, 1, 0));
        M4 proj = M4::perspective(30.0f * RV_DEG, (float)w / (float)ht, 0.05f, 20.0f);
        plat_camera(view.m, proj.m);
        L.sky[0] = 0.16f; L.sky[1] = 0.13f; L.sky[2] = 0.10f;
        L.ground[0] = 0.06f; L.ground[1] = 0.05f; L.ground[2] = 0.04f;
        L.sun[0] = 1.0f; L.sun[1] = 0.84f; L.sun[2] = 0.60f;
        V3 sd = norm(v3(-0.7f, 0.6f, 0.45f));
        L.sun_dir[0] = sd.x; L.sun_dir[1] = sd.y; L.sun_dir[2] = sd.z;
        plat_lights(&L);
        int n = 0;
        for (int k = 0; k < 3; ++k) n += pt->item[k] >= 0;
        int i = 0;
        for (int k = 0; k < 3; ++k) {
            if (pt->item[k] < 0) continue;
            Model *m = model_get(item_def(pt->item[k]).model);
            if (!m) { ++i; continue; }
            float sc = 0.15f / rv_max(0.04f, m->radius);
            float px = n == 1 ? 0.0f : -0.3f + 0.6f * (float)i / (float)(n - 1);
            float pz = (i & 1) ? -0.12f : 0.04f;
            M4 mm = M4::translate(px, -m->bmin.y * sc, pz) * M4::rot_y(0.5f + 1.1f * (float)k) * M4::scale(sc, sc, sc);
            m->g.draw(&mm, 0);
            ++i;
        }
        return;
    }
    /* a view: a place, or the island from the sea */
    V3 eye, at;
    int ar = AREA_ISLAND;
    if (pt->place >= 0 && pt->place < W.nplace) {
        if (pview_seed != S.ng.seed) { rv_memset(pview, 0, sizeof pview); pview_seed = S.ng.seed; }
        PlaceView &v = pview[pt->place];
        if (!v.ok) place_vantage(pt->place, &v);
        eye = v.eye; at = v.at; ar = v.ar;
    } else {
        float a = rv_hashf(rv_hash2(S.ng.seed, (u32)h)) * RV_TAU;
        float D = W.T.half * 0.8f;
        eye = v3(rv_cos(a) * D, W.sea_y + 6.0f, rv_sin(a) * D);
        at = v3(0, W.sea_y + 14.0f, 0);
    }
    V3 look = norm(at - eye);
    M4 view = M4::lookat(eye, at, v3(0, 1, 0));
    M4 proj = M4::perspective(42.0f * RV_DEG, (float)w / (float)ht, 0.3f, 1400.0f);
    plat_camera(view.m, proj.m);
    float top[3], bot[3];
    painting_sky(pt->light, top, bot);
    static const float SKY[4][3] = {{0.50f, 0.52f, 0.57f}, {0.40f, 0.31f, 0.30f}, {0.10f, 0.12f, 0.20f}, {0.26f, 0.28f, 0.30f}};
    static const float GND[4][3] = {{0.25f, 0.22f, 0.18f}, {0.15f, 0.10f, 0.08f}, {0.03f, 0.04f, 0.06f}, {0.10f, 0.10f, 0.10f}};
    static const float SUN[4][3] = {{0.92f, 0.84f, 0.68f}, {1.00f, 0.55f, 0.26f}, {0.34f, 0.40f, 0.58f}, {0.25f, 0.27f, 0.30f}};
    static const float SUNY[4] = {0.75f, 0.16f, 0.5f, 0.6f};
    static const float FOG[4][2] = {{70, 200}, {60, 240}, {40, 180}, {18, 120}};
    int l = rv_clamp((int)pt->light, 0, 3);
    float D = pt->place < 0 ? dist(eye, at) : 0;
    for (int i = 0; i < 3; ++i) { L.sky[i] = SKY[l][i]; L.ground[i] = GND[l][i]; L.sun[i] = SUN[l][i]; L.fog[i] = bot[i]; }
    V3 sd = norm(v3(-look.x * 0.6f + look.z * 0.45f, SUNY[l], -look.z * 0.6f - look.x * 0.45f));
    if (l == PL_DUSK) sd = norm(v3(look.x * 0.8f + look.z * 0.5f, SUNY[l], look.z * 0.8f - look.x * 0.5f));
    L.sun_dir[0] = sd.x; L.sun_dir[1] = sd.y; L.sun_dir[2] = sd.z;
    L.fog_near = FOG[l][0] + D * 0.6f; L.fog_far = FOG[l][1] + D * 1.2f;
    plat_lights(&L);
    Sky sk = g_sky;
    sk.L = L;
    W.solid = true;
    W.draw(eye, look, ar, sk, G.played, -1, eye);
    W.solid = false;
}

void game_draw(int w, int h)
{
    if (!G.active) return;
    M4 view, proj;
    game_camera(&view, &proj, w, h);
    if (!fx_ok) { fx.init(&g_perm, 4000, 12000); fx_ok = true; }
    plat_viewport(0, 0, w, h);
    float *fog = g_sky.L.fog;
    if (G.area != AREA_ISLAND) plat_clear(0.01f, 0.01f, 0.012f, 1, 1);
    else plat_clear(fog[0], fog[1], fog[2], 1, 1);
    plat_camera(view.m, proj.m);
    /* the lights: the player's own, then the nearest lamps */
    RvLights L = g_sky.L;
    if (G.area != AREA_ISLAND) {
        const Area &a = W.area[G.area];
        for (int i = 0; i < 3; ++i) { L.sky[i] = a.ambient[i] + 0.02f; L.ground[i] = a.ambient[i] * 0.5f; L.sun[i] = 0; }
        L.fog[0] = L.fog[1] = L.fog[2] = 0.0f;
        L.fog_near = 2.0f;
        L.fog_far = game_has_light() ? 26.0f : 9.0f;
    }
    L.npoint = 0;
    bool lamp = game_has_light() && (G.area != AREA_ISLAND || g_sky.darkness > 0.35f);
    if (lamp) {
        float fl = 0.92f + 0.08f * rv_sin(G.played * 13.0f) * rv_sin(G.played * 7.3f);
        L.ppos[0][0] = G.pos.x; L.ppos[0][1] = G.pos.y + 1.4f; L.ppos[0][2] = G.pos.z;
        L.pcol[0][0] = 1.0f * fl; L.pcol[0][1] = 0.78f * fl; L.pcol[0][2] = 0.45f * fl;
        L.prange[0] = 11.0f;
        L.npoint = 1;
    } else if (G.area == AREA_ISLAND && g_sky.darkness > 0.25f && W.inside(G.pos + v3(0, 0.5f, 0), G.area) >= 0) {
        /* indoors after dark without a lamp: a faint fill about the player,
         * enough to see them and the room's shapes by (the underground
         * stays as dark as the story wants it) */
        float k = rv_min(1.0f, (g_sky.darkness - 0.25f) * 2.0f) * 0.55f;
        L.ppos[0][0] = G.pos.x; L.ppos[0][1] = G.pos.y + 2.2f; L.ppos[0][2] = G.pos.z;
        L.pcol[0][0] = 0.62f * k; L.pcol[0][1] = 0.64f * k; L.pcol[0][2] = 0.72f * k;
        L.prange[0] = 6.5f;
        L.npoint = 1;
    }
    {
        /* the nearest lamps and shining ghosts; a ghost's own light is
         * numbered from GHOST up */
        const int GHOST = 1 << 20;
        int best[4] = {-1, -1, -1, -1};
        float bd[4] = {1e9f, 1e9f, 1e9f, 1e9f};
        for (int i = 0; i < W.nlight + S.nnpc; ++i) {
            float d;
            int id = i;
            if (i < W.nlight) {
                const Light &l = W.light[i];
                if (l.area != G.area || !l.on) continue;
                d = dist(l.pos, G.pos);
                if (d > l.range + 25.0f) continue;
            } else {
                int n = i - W.nlight;
                if (ghost_shine(n) <= 0.02f || G.npc[n].area != G.area) continue;
                d = dist(G.npc[n].pos, G.pos);
                if (d > 40.0f) continue;
                d -= 6.0f;        /* it is the thing to see: before a lamp as far */
                id = GHOST + n;
            }
            for (int k = 0; k < 4; ++k)
                if (d < bd[k]) {
                    for (int j = 3; j > k; --j) { bd[j] = bd[j - 1]; best[j] = best[j - 1]; }
                    bd[k] = d; best[k] = id;
                    break;
                }
        }
        for (int k = 0; k < 4 && L.npoint < RV_MAX_POINT_LIGHTS; ++k) {
            if (best[k] < 0) break;
            int j = L.npoint++;
            if (best[k] >= GHOST) {
                int n = best[k] - GHOST;
                float rgb[3], sh = ghost_shine(n) * (0.9f + 0.1f * rv_sin(G.played * 2.7f + n));
                ghost_colour(n, rgb);
                V3 c = ghost_light_pos(n);
                float k2 = ghost_form(n) == GF_LIGHT ? 1.1f : 0.85f;
                L.ppos[j][0] = c.x; L.ppos[j][1] = c.y; L.ppos[j][2] = c.z;
                for (int q = 0; q < 3; ++q) L.pcol[j][q] = rgb[q] * sh * k2;
                L.prange[j] = ghost_form(n) == GF_LIGHT ? 9.0f : 7.0f;
                continue;
            }
            const Light &l = W.light[best[k]];
            float fl = l.flicker ? 0.85f + 0.15f * rv_sin(G.played * 9.0f + (float)best[k]) : 1.0f;
            L.ppos[j][0] = l.pos.x; L.ppos[j][1] = l.pos.y; L.ppos[j][2] = l.pos.z;
            L.pcol[j][0] = l.col[0] * fl; L.pcol[j][1] = l.col[1] * fl; L.pcol[j][2] = l.col[2] * fl;
            L.prange[j] = l.range;
        }
    }
    plat_lights(&L);
    frame_L = L;
    frame_L_ok = true;
    int rect[4];
    int mi = pick_mirror(proj * view, w, h, rect);
    if (mi < 0) {
        draw_scene(G.cam_eye, G.cam_at, SCN_MAIN, false);
        return;
    }
    Col clear = G.area != AREA_ISLAND ? col(0.01f, 0.01f, 0.012f, 1) : col(fog[0], fog[1], fog[2], 1);
    draw_with_mirror(W.mirror[mi], rect, G.cam_eye, G.cam_at, view, proj, SCN_MAIN, clear);
}
