/* Revenant Risen: the player's nature and standing. See rv_karma.h.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_karma.h"
#include "rv_ui.h"

int g_karma_said;

namespace {

Game &G = g_game;
Story &S = g_story;

/* what each calling makes of a person, before the five points they spend
 * themselves: ten among the shown traits, and the hidden ones */
const signed char CALLING[CALL_COUNT][M_COUNT] = {
    /* cur kin int ste str wit cha pie val hon agi mer loy lar */
    {1, 1, 1, 0, 1, 1, 3, 0, 2, 3, 1, 2, 3, 0},    /* gentleman or lady: charm and nerve */
    {5, 1, 4, 1, 0, 2, 1, 1, 0, 3, 0, 1, 1, 0},    /* scholar: a clever head */
    {2, 3, 3, 0, 1, 0, 1, 0, 2, 2, 0, 4, 2, 0},    /* doctor: kind and clever */
    {1, 3, 1, 0, 0, 0, 1, 4, 1, 4, 0, 4, 2, 0},    /* cleric: piety */
    {4, 1, 1, 1, 0, 2, 3, 0, 0, 1, 2, 2, 1, 1},    /* artist: charm and a light foot */
    {1, 0, 0, 1, 3, 1, 0, 0, 3, 2, 2, 1, 3, 1},    /* sailor: strong and bold */
    {5, 0, 2, 1, 0, 3, 2, 1, 1, 0, 0, 1, 1, 1},    /* spiritualist: cunning, and the patter */
    {1, 2, 0, 2, 0, 1, 1, 2, 2, 2, 0, 2, 5, 0},    /* widow or widower: loyal, and quiet */
};

/* in the words of the day: valour, not valor; guile, not cunning;
 * intellect, not cleverness; nimbleness, not agility */
const char *const LABEL[M_COUNT] = {"Curiosity", "Kindness", "Intellect", "Stealth", "Strength", "Guile", "Charm",
                                    "Piety", "Valour", "Honesty", "Nimbleness", "Mercy", "Loyalty", "Light fingers"};

const char *const ABOUT[M_COUNT] = {
    "",
    "The good you do others. The kind warm to it; comfort comes better from it.",
    "A quick mind: catching a falsehood, pressing a point, seeing what is hidden.",
    "Going unseen and unheard. Fewer eyes catch what you do.",
    "Forcing what is shut, and making a threat good.",
    "Tricks and falsehoods, and getting away with them. Those who prize honesty grow wary of it.",
    "Winning people over, and talking them round.",
    "Prayer, and standing before the dead.",
    "Nerve: standing your ground when it would be easier not to.",
    "",
    "Climbing, reaching and leaping.",
    "", "", "",
};

const char *const TRAIT_WORD[5] = {"little", "some", "moderate", "ample", "exceptional"};
const char *const STAND_WORD[7] = {"enemy", "hostile", "suspicious", "neutral", "cordial", "friendly", "allies"};
const char *const FAC_LABEL[FA_COUNT] = {"Men", "Women", "The dead", "Witches", "The fair folk", "Beasts", "The wild"};
/* in a sentence: "The dead now regard you as cordial." */
const char *const FAC_SUBJ[FA_COUNT] = {"The men of the island", "The women of the island", "The dead", "The witches",
                                        "The fair folk", "The beasts of the island", "The wild places"};

/* the words last told, to tell only of a change (not saved: a game loaded
 * starts from the words as they stand) */
s8 said_trait[M_COUNT], said_fac[FA_COUNT], said_npc[MAX_NPCS];
float karma_t;
bool started;

/* a level with a little give at the edges, so a value on a boundary does
 * not flicker between two words */
int settle(int cur, float v, float give, int (*lvf)(float))
{
    int up = lvf(v - give), dn = lvf(v + give);
    if (up > cur) return up;
    if (dn < cur) return dn;
    return cur;
}

float npc_stand_value(int n) { return npc_regard(n); }

int npc_lvf(float v)
{
    return v < -45 ? 0 : v < -20 ? 1 : v < -6 ? 2 : v < 8 ? 3 : v < 20 ? 4 : v < 60 ? 5 : 6;
}

}  // namespace

const char *trait_label(int m) { return m >= 0 && m < M_COUNT ? LABEL[m] : "?"; }
const char *trait_about(int m) { return m >= 0 && m < M_COUNT ? ABOUT[m] : ""; }

bool trait_shown(int m)
{
    for (int k = 0; k < N_SHOWN; ++k)
        if (SHOWN_TRAIT[k] == m) return true;
    return false;
}

/* a calling's strong suit with a few of the player's own points is "some" or
 * "moderate" at the start; a game spent leaning on a trait makes it "ample";
 * "exceptional" is hard won */
int trait_level(float v) { return v < 3 ? 0 : v < 8 ? 1 : v < 16 ? 2 : v < 30 ? 3 : 4; }
const char *trait_word(int lv) { return TRAIT_WORD[rv_clamp(lv, 0, 4)]; }
int trait_lv(int m) { return m >= 0 && m < M_COUNT ? trait_level(G.metric[m]) : 0; }

int calling_trait(int calling, int m)
{
    if (m < 0 || m >= M_COUNT) return 0;
    return CALLING[rv_clamp(calling, 0, (int)CALL_COUNT - 1)][m];
}

int char_spent(const Character &c)
{
    int n = 0;
    for (int k = 0; k < N_SHOWN; ++k) n += c.spend[k];
    return n;
}

void trait_start(const Character &c, float *out)
{
    for (int m = 0; m < M_COUNT; ++m) out[m] = (float)calling_trait(c.calling, m);
    int left = FREE_POINTS;
    for (int k = 0; k < N_SHOWN; ++k) {
        int p = rv_min((int)c.spend[k], left);
        out[SHOWN_TRAIT[k]] += (float)p;
        left -= p;
    }
    /* points never spent (a character made before there were any) go where
     * the calling leans, one at a time */
    for (int guard = 0; left > 0 && guard < 64; ++guard) {
        int best = -1, bv = -1;
        for (int k = 0; k < N_SHOWN; ++k) {
            int m = SHOWN_TRAIT[k];
            int v = calling_trait(c.calling, m) * 4 - (int)out[m] + calling_trait(c.calling, m);
            if (v > bv) { bv = v; best = m; }
        }
        if (best < 0) break;
        out[best] += 1;
        --left;
    }
}

const char *fac_label(int f) { return f >= 0 && f < FA_COUNT ? FAC_LABEL[f] : "?"; }

int stand_level(float v) { return v < -30 ? 0 : v < -15 ? 1 : v < -5 ? 2 : v < 5 ? 3 : v < 15 ? 4 : v < 30 ? 5 : 6; }
const char *stand_word(int lv) { return STAND_WORD[rv_clamp(lv, 0, 6)]; }

void fame(int f, float amount)
{
    if (f < 0 || f >= FA_COUNT || !G.active) return;
    G.stand[f] = rv_clampf(G.stand[f] + amount, -50.0f, 50.0f);
}

int fac_of_sex(int sex) { return sex ? FA_WOMEN : FA_MEN; }

int npc_fac(int n)
{
    if (n < 0 || n >= S.nnpc) return -1;
    const Npc &np = S.npc[n];
    if (np.state == NS_GHOST || np.state == NS_UNDEAD) return FA_DEAD;
    if (np.state == NS_WITCH) return FA_WITCHES;
    return fac_of_sex(np.p.sex);
}

int npc_stand_level(int n)
{
    if (n < 0 || n >= S.nnpc) return 3;
    int lv = npc_lvf(npc_stand_value(n));
    if (G.npc[n].flags & NF_ANGRY) lv = rv_min(lv, 1);
    return lv;
}

float trait_odds(int m, int diff)
{
    float v = m >= 0 && m < M_COUNT ? G.metric[m] : 0;
    return rv_clampf(0.5f + (v - (float)diff) * 0.05f, 0.05f, 0.95f);
}

bool trait_check(int m, int diff, u32 salt, bool report)
{
    float p = trait_odds(m, diff);
    u32 h = rv_hash3(S.ng.seed ^ 0x6b61726du, salt, (u32)m * 131u + (u32)trait_lv(m) * 7u + (u32)diff);
    bool ok = rv_hashf(h) < p;
    if (report && trait_shown(m)) {
        char b[80];
        rv_fmt(b, sizeof b, "%s check: %s.", LABEL[m], ok ? "passed" : "failed");
        game_message(b, ok ? UI_GOLD : UI_DIM);
    }
    return ok;
}

const char *odds_word(float p)
{
    return p >= 0.8f ? "likely" : p >= 0.6f ? "fair" : p >= 0.4f ? "even" : p >= 0.2f ? "doubtful" : "a long shot";
}

const char *check_tag(int m, int diff)
{
    static char b[4][48];
    static int k;
    k = (k + 1) & 3;
    rv_fmt(b[k], sizeof b[k], "[%s, %s] ", LABEL[m], odds_word(trait_odds(m, diff)));
    return b[k];
}

void karma_start()
{
    for (int m = 0; m < M_COUNT; ++m) said_trait[m] = (s8)trait_level(G.metric[m]);
    for (int f = 0; f < FA_COUNT; ++f) said_fac[f] = (s8)stand_level(G.stand[f]);
    for (int n = 0; n < MAX_NPCS; ++n) said_npc[n] = n < S.nnpc ? (s8)npc_stand_level(n) : 3;
    karma_t = 0;
    started = true;
}

void karma_update(float dt)
{
    if (!started || !G.active) return;
    karma_t += dt;
    if (karma_t < 0.5f) return;
    karma_t = 0;
    char b[200];
    /* no more is told at once than the console has lines free, or the
     * first of a great change would be pushed off unread by the rest of it:
     * what does not fit is told on a later pass */
    int room = MAX_MSG - G.nmsg;
    /* the traits shown */
    for (int k = 0; k < N_SHOWN; ++k) {
        int m = SHOWN_TRAIT[k];
        int lv = settle(said_trait[m], G.metric[m], 0.25f, trait_level);
        if (lv == said_trait[m] || room <= 0) continue;
        bool up = lv > said_trait[m];
        said_trait[m] = (s8)lv;
        if (up) rv_fmt(b, sizeof b, "Your %s is now %s.", LABEL[m], TRAIT_WORD[lv]);
        else rv_fmt(b, sizeof b, "Your %s has fallen to %s.", LABEL[m], TRAIT_WORD[lv]);
        game_message(b, up ? UI_GOLD : UI_RED);
        --room;
        ++g_karma_said;
    }
    /* the hidden ones change their word unannounced */
    for (int m = 0; m < M_COUNT; ++m)
        if (!trait_shown(m)) said_trait[m] = (s8)trait_level(G.metric[m]);
    /* the kinds of being */
    for (int f = 0; f < FA_COUNT; ++f) {
        int lv = settle(said_fac[f], G.stand[f], 0.5f, stand_level);
        if (lv == said_fac[f] || room <= 0) continue;
        bool up = lv > said_fac[f];
        said_fac[f] = (s8)lv;
        rv_fmt(b, sizeof b, "%s now regard you as %s.", FAC_SUBJ[f], STAND_WORD[lv]);
        game_message(b, up ? UI_GOLD : UI_RED);
        --room;
        ++g_karma_said;
    }
    /* the people the player has met: at most two told at once, so a deed
     * felt by everyone does not fill the console, and a line for the rest
     * (so not until there are three lines free) */
    if (room < 3) return;
    int told = 0, more = 0;
    for (int n = 0; n < S.nnpc && n < MAX_NPCS; ++n) {
        const NpcRt &r = G.npc[n];
        int lv = npc_stand_level(n);
        if (r.flags & NF_DEAD) { said_npc[n] = (s8)lv; continue; }
        int cur = said_npc[n];
        int nl = (r.flags & NF_ANGRY) ? lv : settle(cur, npc_stand_value(n), 1.5f, npc_lvf);
        if (r.flags & NF_ANGRY) nl = rv_min(nl, 1);
        if (nl == cur) continue;
        said_npc[n] = (s8)nl;
        if (!(r.flags & NF_MET)) continue;
        if (told >= 2) { ++more; continue; }
        char nm[80];
        game_npc_label(n, nm, sizeof nm);
        text_cap(nm);
        rv_fmt(b, sizeof b, "%s now regards you as %s.", nm, STAND_WORD[nl]);
        game_message(b, nl > cur ? UI_GOLD : UI_RED);
        ++told;
        ++g_karma_said;
    }
    if (more) {
        rv_fmt(b, sizeof b, more == 1 ? "And one other thinks differently of you now." : "And %d others think differently of you now.", more);
        game_message(b, UI_DIM);
    }
}
