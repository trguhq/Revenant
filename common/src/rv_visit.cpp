/* Revenant Risen: a visitor from the mainland. See rv_visit.h.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_visit.h"
#include "rv_karma.h"
#include "rv_life.h"
#include "rv_ui.h"
#include "rv_audio.h"

namespace {

Game &G = g_game;
Story &S = g_story;
World &W = g_world_data;

enum { VF_DENIED = 64, VF_PLEADED = 128 };

int who() { return S.visitor >= 0 && S.visitor < S.nnpc ? S.visitor : -1; }
const char *kind_id() { int n = who(); return n >= 0 ? S.npc[n].arch->id : ""; }
bool is_kind(const char *k) { return rv_streq(kind_id(), k); }

/* "a police constable": how the island speaks of them */
const char *noun()
{
    int n = who();
    return n >= 0 ? S.npc[n].arch->get_def("noun", "a man from the mainland") : "someone";
}

/* where they land, and leave from */
V3 landing()
{
    int d = W.find_place("docks");
    if (d >= 0 && W.place[d].placed) return W.place[d].entry;
    return S.npc[who()].home_pos;
}

void message(const char *fmt, const char *a, const char *b, Col c)
{
    char t[300];
    rv_fmt(t, sizeof t, fmt, a, b);
    text_cap(t);
    game_message(t, c);
}

/* a line of theirs for key, filled in */
const char *line_of(int n, const char *key)
{
    TextCtx c;
    ctx_clear(&c, rv_hash3(S.npc[n].voice, rv_hash_str(key), S.ng.seed));
    int v = G.visit.victim;
    if (v != 0xff && v < S.nnpc) c.subject = &S.npc[v].p;
    const char *s = life_line(n, key, &c);
    return s && s[0] ? s : 0;
}

void say(int n, const char *key, const char *fallback)
{
    const char *s = line_of(n, key);
    char q[500];
    rv_fmt(q, sizeof q, "\"%s\"", s ? s : fallback);
    game_dlg_line(q);
}

/* what the law makes of a deed */
int verdict_of(int deed)
{
    switch (deed) {
    case D_MURDER: return VD_MURDER;
    case D_VIOLENCE: return VD_VIOLENT;
    case D_GRAVE: case D_DESECRATE: return VD_GRAVE;
    case D_THEFT: case D_BREAK: return VD_PETTY;
    case D_TRESPASS: case D_CRUELTY: case D_WITCHCRAFT: case D_SCANDAL: return VD_ODD;
    default: return VD_CLEAN;
    }
}

/* the deed, as the key their words are under */
const char *meet_key(int deed)
{
    return deed < 0 ? "visit.meet.clean" : g_frame.fmt("visit.meet.%s", deed_name(deed));
}

void arrive()
{
    int n = who();
    if (n < 0) return;
    NpcRt &r = G.npc[n];
    r.flags &= (u16)~NF_HIDDEN;
    life_put(n, landing(), AREA_ISLAND);
    G.visit.stage = VS_HERE;
    G.visit.t = 0;
    G.visit.ask_t = 3.0f;
    life_inquire(n, 30.0f);
    message("A boat has put in at the docks: %s has come over from %s.", noun(), S.town, UI_GOLD);
    snd_play("ship_bell", 0.8f);
}

void depart()
{
    int n = who();
    if (n < 0) return;
    NpcRt &r = G.npc[n];
    if (!(r.flags & NF_DEAD)) {
        r.flags |= NF_HIDDEN;
        r.flags &= (u16)~(NF_FOLLOW | NF_ANGRY);
        message("The boat that brought %s puts out from the docks, bound for %s.", noun(), S.town, UI_DIM);
    }
    G.visit.stage = VS_GONE;
}

void shout(int n, const char *key, const char *fallback)
{
    char nm[80];
    game_npc_label(n, nm, sizeof nm);
    const char *s = line_of(n, key);
    char t[300];
    rv_fmt(t, sizeof t, "%s: \"%s\"", nm, s ? s : fallback);
    text_cap(t);
    game_message(t, UI_RED);
}

void flee()
{
    int n = who();
    G.visit.flags |= VF_FLED | VF_CHASED;
    G.visit.chase_t = 0;
    G.npc[n].flags |= NF_ANGRY;
    shout(n, "visit.run", "Stop! Stop, I say!");
    snd_play("handbell", 0.8f);
}

void caught()
{
    game_message("A hand falls on your shoulder, and does not let go.", UI_RED);
    game_end("arrested", G.visit.victim != 0xff ? (int)G.visit.victim : -1);
}

/* the odds of a check, as a tag before the words */
const char *tagged(int m, int diff, const char *words) { return g_frame.fmt("%s%s", check_tag(m, diff), words); }

int deny_diff() { return 14 + (is_kind("inspector") ? 8 : 0) + (G.npc[who()].flags & NF_WARY ? 4 : 0); }
int plead_diff() { return 16 + (is_kind("inspector") ? 4 : 0); }
int lie_diff() { return 12 + (is_kind("inspector") ? 6 : 0); }

bool guilty()
{
    return G.visit.verdict == VD_MURDER && !(G.visit.flags & VF_CLEARED);
}

bool offers_passage(int n)
{
    int vd = G.visit.verdict, att = npc_attitude(n);
    if (guilty() || att == ATT_HOSTILE) return false;
    if (is_kind("inquiry_agent")) return true;
    if (is_kind("excise_officer")) return vd <= VD_PETTY;
    if (is_kind("constable")) return vd <= VD_ODD && att >= ATT_FRIENDLY;
    return false;
}

/* the first step the tracker shows, for a word of help */
int open_step()
{
    char lines[16][200];
    int ind[16], st[16];
    int k = game_tracker(lines, ind, st, 16);
    for (int i = 0; i < k; ++i)
        if (st[i] >= 0 && st[i] < S.nstep && !step_is_done(st[i])) return st[i];
    return -1;
}

}  // namespace

bool visit_is(int n) { return n >= 0 && n == who(); }
bool visit_pressing(int n) { return visit_is(n) && G.visit.stage == VS_HERE && (!(G.visit.flags & VF_MET) || guilty()); }
bool visit_arresting(int n) { return visit_is(n) && G.visit.stage == VS_HERE && (G.visit.flags & VF_MET) && guilty(); }
bool visit_here() { return who() >= 0 && G.visit.stage == VS_HERE; }
const char *visit_kind() { return who() >= 0 ? kind_id() : 0; }

void visit_new()
{
    rv_memset(&G.visit, 0, sizeof G.visit);
    G.visit.victim = 0xff;
    int n = who();
    if (n < 0) return;
    G.visit.stage = VS_COMING;
    G.npc[n].flags |= NF_HIDDEN;
}

void visit_arrive_now()
{
    if (who() >= 0 && G.visit.stage == VS_COMING) arrive();
}

void visit_update(float dt)
{
    if (!G.active || G.over) return;
    int n = who();
    if (n < 0) return;
    VisitRt &v = G.visit;
    NpcRt &r = G.npc[n];
    if (v.stage == VS_COMING) {
        if (G.played >= S.visit_at * S.limit) arrive();
        return;
    }
    if (v.stage != VS_HERE) return;
    if (r.flags & NF_DEAD) { v.stage = VS_GONE; return; }
    v.t += dt;
    bool talking = G.dlg.open && G.dlg.npc == n;
    bool same = r.area == G.area;
    float d = dist2d(r.pos, G.pos);
    bool level = rv_fabs(r.pos.y - G.pos.y) < 2.2f;   /* not a floor apart */
    /* asking about, as they go */
    v.ask_t -= dt;
    if (v.ask_t <= 0) {
        v.ask_t = 4.0f;
        life_inquire(n, 10.0f);
        /* worse news of the player than when they met: they will have it out again */
        int vic = -1, worst = life_worst_known(n, &vic);
        int vd = verdict_of(worst);
        if ((v.flags & VF_MET) && vd > (int)v.verdict && !talking) {
            v.flags &= (u8)~(VF_MET | VF_ANSWERED | (vd == VD_MURDER ? VF_CLEARED : 0));
        }
        /* murder known: they come for the player now, not in their own time */
        if (vd == VD_MURDER && !(v.flags & VF_MET)) v.t = rv_max(v.t, 40.0f);
    }
    /* after a fugitive */
    if ((v.flags & VF_FLED) && guilty()) {
        v.chase_t += dt;
        if (same && level && d < 1.5f && G.popup == POP_NONE) { caught(); return; }
        if (same && d < 45.0f) life_chase(n, 1.0f);
        if (v.chase_t > 120.0f || (same && d > 70.0f) || (!same && v.chase_t > 40.0f)) {
            shout(n, "visit.lost", "You can run, but there is only so much island!");
            v.flags &= (u8)~VF_FLED;
            v.t = rv_max(v.t, S.visit_stay - 20.0f);   /* gone for help, and soon */
        }
        return;
    }
    /* told they are under arrest, and walked away from it; or, having lost
     * the player once, seen again close by */
    if ((v.flags & VF_MET) && guilty() && !talking && !(v.flags & VF_FLED) &&
        (!(v.flags & VF_CHASED) || (same && d < 8.0f && v.t < S.visit_stay - 5.0f))) {
        flee();
        return;
    }
    /* seek the player out, once they have asked about a little */
    if (!(v.flags & VF_MET) && v.t > 40.0f && same && d < 30.0f && !talking && !G.dlg.open && G.popup == POP_NONE) {
        life_seek(n, 3.0f);
        if (d <= 2.9f) game_dialog_open(n);
    }
    if (v.t > S.visit_stay && !talking && !(r.flags & NF_FOLLOW)) depart();
}

void visit_talk(int n)
{
    if (!visit_is(n) || G.visit.stage != VS_HERE) return;
    VisitRt &v = G.visit;
    int vic = -1, worst = life_worst_known(n, &vic);
    if (v.flags & VF_MET) {
        /* nothing worse heard since they had their say: an arrest still
         * stands, and anything else is talk as with anyone */
        if (verdict_of(worst) <= (int)v.verdict) {
            if (guilty()) {
                G.dlg.line[0] = 0;
                say(n, "visit.again", "There you are. You'll come with me now, and no more nonsense.");
            }
            return;
        }
        v.flags &= (u8)~(VF_ANSWERED | VF_DENIED | VF_PLEADED);
    }
    v.verdict = (u8)verdict_of(worst);
    v.victim = (u8)(vic >= 0 && vic < S.nnpc ? vic : 0xff);
    if (v.verdict == VD_MURDER) v.flags &= (u8)~VF_CLEARED;
    v.flags |= VF_MET;
    G.dlg.line[0] = 0;
    say(n, meet_key(worst), worst < 0 ? "A word, if you please. You'll be the stranger they speak of." : "I have been hearing things about you.");
}

void visit_choices(int n)
{
    if (!visit_is(n) || G.visit.stage != VS_HERE || !(G.visit.flags & VF_MET)) return;
    VisitRt &v = G.visit;
    bool man = G.who.sex == 0;
    if (guilty()) {
        game_dlg_add(CH_VISIT, VA_QUIET, "[Go with them quietly]");
        if (!(v.flags & VF_DENIED))
            game_dlg_add(CH_VISIT, VA_DENY, tagged(M_WIT, deny_diff(), man ? "\"You have the wrong man. Ask anyone where I was.\""
                                                                           : "\"You have the wrong woman. Ask anyone where I was.\""));
        if (!(v.flags & VF_PLEADED))
            game_dlg_add(CH_VISIT, VA_PLEAD, tagged(M_CHARM, plead_diff(), "\"It is not what they say. Hear me out, for pity's sake.\""));
        game_dlg_add(CH_VISIT, VA_RUN, "[Run for it]");
        return;
    }
    if (v.verdict >= VD_PETTY && !(v.flags & VF_ANSWERED)) {
        game_dlg_add(CH_VISIT, VA_SORRY, "\"You are right, and I am ashamed of it. It will not happen again.\"");
        game_dlg_add(CH_VISIT, VA_LIE, tagged(M_WIT, lie_diff(), "\"Lies, every word. Someone on this island has it in for me.\""));
    }
    if (!(v.flags & VF_HELPED) && v.verdict <= VD_ODD && npc_attitude(n) != ATT_HOSTILE)
        game_dlg_add(CH_VISIT, VA_HELP, "\"I am trying to get off this island. Is there anything you can tell me?\"");
    if (offers_passage(n))
        game_dlg_add(CH_VISIT, VA_PASSAGE, is_kind("inquiry_agent") ? "[Go back to the mainland with them]" : "\"Is there room in your boat for one more?\"");
}

void visit_chosen(int n, int what)
{
    if (!visit_is(n)) return;
    VisitRt &v = G.visit;
    NpcRt &r = G.npc[n];
    G.dlg.line[0] = 0;
    switch (what) {
    case VA_QUIET:
        G.dlg.open = false;
        game_end("arrested", v.victim != 0xff ? (int)v.victim : -1);
        return;
    case VA_DENY:
    case VA_PLEAD: {
        bool deny = what == VA_DENY;
        v.flags |= deny ? VF_DENIED : VF_PLEADED;
        int m = deny ? M_WIT : M_CHARM;
        bool ok = trait_check(m, deny ? deny_diff() : plead_diff(), rv_hash3(S.ng.seed, (u32)n, deny ? 0xd31u : 0x91eu), true);
        if (deny) { rep(M_WIT, 0.6f); rep(M_HONESTY, -0.8f); }
        else rep(M_CHARM, 0.5f);
        if (ok) {
            v.flags |= VF_CLEARED;
            v.verdict = VD_VIOLENT;   /* not murder, then; but they will not forget it */
            v.flags |= VF_ANSWERED;
            if (deny) r.flags |= NF_WARY;
            say(n, deny ? "visit.doubt" : "visit.pity", "Perhaps I have been misled. Mind how you go. I shall be watching.");
        } else {
            r.regard -= 4;
            say(n, "visit.not_fooled", "Save your breath for the magistrate.");
        }
        break;
    }
    case VA_RUN:
        G.dlg.open = false;
        flee();
        return;
    case VA_SORRY:
        v.flags |= VF_ANSWERED;
        r.regard += 6;
        rep(M_HONESTY, 1.0f);
        say(n, "visit.accept", "Well. That is more than most say. See that it doesn't.");
        break;
    case VA_LIE: {
        v.flags |= VF_ANSWERED;
        rep(M_WIT, 0.5f);
        rep(M_HONESTY, -0.6f);
        bool ok = trait_check(M_WIT, lie_diff(), rv_hash3(S.ng.seed, (u32)n, 0x11eu), true);
        if (ok) { r.regard += 2; say(n, "visit.believed", "Is that so? Island talk, then. I have heard worse of better."); }
        else { r.regard -= 8; r.flags |= NF_WARY; say(n, "visit.not_believed", "I have been lied to by professionals. You are not one."); }
        break;
    }
    case VA_HELP: {
        v.flags |= VF_HELPED;
        int s = open_step();
        if (s < 0) { say(n, "visit.help.none", "I know no more of this place than you do. Less, I dare say."); break; }
        say(n, "visit.help", "I have asked about, and I will tell you what I heard.");
        /* a word of help, freely given: the hint without its cost (an
         * inspector, who has a nose for such things, gives two) */
        int give = is_kind("inspector") ? 2 : 1;
        for (int k = 0; k < give && S.step[s].hints < 3; ++k) {
            int sc = G.score;
            game_hint(s);
            G.score = sc;
        }
        rep(M_CURIOSITY, 0.5f);
        break;
    }
    case VA_PASSAGE:
        G.dlg.open = false;
        game_end(is_kind("inquiry_agent") ? "fetched_home" : "taken_off", -1);
        return;
    default: break;
    }
}
