/* Revenant Risen: falling in love. See rv_love.h.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_love.h"
#include "rv_karma.h"
#include "rv_life.h"
#include "rv_ui.h"

namespace {

Game &G = g_game;
Story &S = g_story;

float love_t;

enum { LA_DECLARE = 1, LA_PROPOSE, LA_COME };
const int TOPIC_FLIRT = 7;   /* rv_game.cpp's TP_FLIRT: the bit in NpcRt.asked */

bool is_ghost(int n) { return S.npc[n].state == NS_GHOST; }

/* sworn to God: they will not be courted */
bool vowed(int n)
{
    const char *id = S.npc[n].arch->id;
    return rv_streq(id, "ghost_nun") || rv_streq(id, "ghost_monk");
}

void tell(int n, const char *fmt, Col c)
{
    char nm[80], b[200];
    game_npc_label(n, nm, sizeof nm);
    text_cap(nm);
    rv_fmt(b, sizeof b, fmt, nm);
    game_message(b, c);
}

/* their answer: from their own record, their kind's, or the island's */
void answer(int n, const char *key, const char *fallback)
{
    TextCtx c;
    ctx_clear(&c, rv_hash3(S.npc[n].voice, rv_hash_str(key), (u32)(G.played / 20.0f)));
    const char *s = life_line(n, key, &c);
    if (!s || !s[0]) s = fallback;
    char q[400];
    rv_fmt(q, sizeof q, "\"%s\"", s);
    game_dlg_line(q);
}

/* the player's words, one of a few, fixed for this person */
const char *pick(int n, const char *const *lines, int count, u32 salt)
{
    return lines[rv_hash3(S.npc[n].voice, salt, S.ng.seed) % (u32)count];
}

/* another who loves the player hears of a new love: it is over */
void jealousy(int n)
{
    for (int k = 0; k < S.nnpc; ++k) {
        if (k == n) continue;
        NpcRt &r = G.npc[k];
        if ((r.flags & NF_DEAD) || (r.love != LV_SWEETHEARTS && r.love != LV_BETROTHED)) continue;
        r.love = LV_ESTRANGED;
        r.regard -= 25;
        r.flags &= (u16)~NF_FOLLOW;
        tell(k, "Word of it will reach %s before long. Whatever was between you is over.", UI_RED);
    }
}

/* a love that must be hidden, said where it might be seen */
void watched(int n)
{
    if (!love_secret(n)) return;
    int eyes = life_eyes(G.npc[n].pos, n);
    if (eyes <= 0) {
        answer(n, "love.secret", "No one must know. Do you understand me? No one.");
        return;
    }
    answer(n, "love.seen", "Not here -- not where we can be seen. Are you mad?");
    G.npc[n].regard -= 4;
    life_deed(D_SCANDAL, G.npc[n].pos, n);
}

/* near enough, and in the same place, for the player to read their face */
bool in_sight(int n)
{
    const NpcRt &r = G.npc[n];
    if (G.dlg.open && G.dlg.npc == n) return true;
    if (r.area != G.area || (r.flags & NF_HIDDEN)) return false;
    float dx = r.pos.x - G.pos.x, dz = r.pos.z - G.pos.z;
    return dx * dx + dz * dz < 8.0f * 8.0f && rv_fabs(r.pos.y - G.pos.y) < 3.0f;
}

}  // namespace

bool npc_adult(int n)
{
    if (n < 0 || n >= S.nnpc) return false;
    const Npc &np = S.npc[n];
    const char *id = np.arch->id;
    if (np.role == R_CHILD || rv_streq(id, "child") || rv_streq(id, "ghost_child")) return false;
    return np.p.age >= 18;
}

bool love_possible(int n)
{
    if (!npc_adult(n) || vowed(n)) return false;
    const Npc &np = S.npc[n];
    bool same = np.p.sex == G.who.sex;
    return same ? np.drawn == 1 : np.drawn == 0;
}

bool love_secret(int n)
{
    return n >= 0 && n < S.nnpc && S.npc[n].p.sex == G.who.sex;
}

int love_of(int n) { return n >= 0 && n < S.nnpc ? (int)G.npc[n].love : (int)LV_NONE; }

/* What the player has learned of someone's heart, or 0 while nothing is
 * known: whether they could love the player at all is not on show until
 * the player has asked, or has seen it in their face. */
const char *love_word(int n)
{
    if (!npc_adult(n)) return 0;
    bool sec = love_secret(n);
    switch (love_of(n)) {
    case LV_FOND: return "Taken with you";
    case LV_COURTING: return sec ? "Courting, in secret" : "Courting";
    case LV_SWEETHEARTS: return sec ? "Sweethearts, in secret" : "Sweethearts";
    case LV_BETROTHED: return sec ? "Pledged to you, in secret" : "Betrothed to you";
    case LV_ESTRANGED: return "Estranged";
    case LV_DECLINED: return "Not to be courted";
    default: {
        /* a word of courtship turned aside, but not refused */
        u8 t = G.npc[n].tried[7];
        return t != 0 && t != 0xff ? "Not yet won" : 0;
    }
    }
}

float love_regard(int n)
{
    switch (love_of(n)) {
    case LV_COURTING: return 8;
    case LV_SWEETHEARTS: return 22;
    case LV_BETROTHED: return 32;
    case LV_ESTRANGED: return -15;
    default: return 0;
    }
}

void love_new() { love_t = 0; }

void love_update(float dt)
{
    if (!G.active || G.over) return;
    love_t += dt;
    if (love_t < 0.5f) return;
    love_t = 0;
    for (int n = 0; n < S.nnpc; ++n) {
        NpcRt &r = G.npc[n];
        if (r.flags & NF_DEAD) continue;
        int att = npc_attitude(n);
        if (r.love == LV_NONE && (r.flags & NF_MET) && love_possible(n) && att == ATT_AFFECTION && in_sight(n)) {
            /* it shows in their face, when the player is there to see it */
            r.love = LV_FOND;
            r.asked &= (u16)~(1u << TOPIC_FLIRT);   /* a word turned aside before may be tried again */
            tell(n, S.npc[n].p.sex == 0 ? "%s holds your eye a moment longer than is needful. He is taken with you."
                                        : "%s holds your eye a moment longer than is needful. She is taken with you.", UI_GOLD);
        } else if (r.love == LV_FOND && att < ATT_FRIENDLY) {
            r.love = LV_NONE;
        } else if (r.love >= LV_COURTING && r.love <= LV_BETROTHED && att == ATT_HOSTILE) {
            r.love = LV_ESTRANGED;
            r.flags &= (u16)~NF_FOLLOW;
            tell(n, "%s will have no more of you.", UI_RED);
        }
    }
}

bool love_flirt_offered(int n)
{
    if (n < 0 || n >= S.nnpc || !npc_adult(n)) return false;
    int lv = love_of(n);
    if (lv >= LV_COURTING) return false;
    /* turned aside: not again until the player's charm has grown (the
     * same slot keeps a declaration of love that failed, later on) */
    if (G.npc[n].tried[7] == (u8)(trait_lv(M_CHARM) + 1)) return false;
    return S.npc[n].role == R_LOVER || lv == LV_FOND || npc_attitude(n) >= ATT_FRIENDLY;
}

void love_flirt(int n)
{
    NpcRt &r = G.npc[n];
    rep(M_CHARM, 0.5f);
    if (!love_possible(n)) {
        /* they cannot love the player: a kind no, or, from one who is not
         * so made, the shock of the age */
        r.love = LV_DECLINED;
        if (love_secret(n) && !vowed(n)) {
            r.regard -= 10;
            answer(n, "court.shocked", "I -- no. I will forget you said that. I advise you to do the same.");
            life_deed(D_SCANDAL, r.pos, n);
        } else {
            r.regard -= 1;
            answer(n, vowed(n) ? "court.vowed" : "court.no", vowed(n) ? "I am promised elsewhere, and long ago." : "You are kind. But no -- it cannot be.");
        }
        return;
    }
    int diff = 10 + (is_ghost(n) ? 4 : 0) + (r.flags & NF_WARY ? 4 : 0) - (S.npc[n].role == R_LOVER ? 6 : 0) -
               (r.love == LV_FOND ? 4 : 0);
    bool ok = trait_check(M_CHARM, diff, rv_hash2((u32)n * 31u + 5u, 7u), true);
    if (ok) {
        r.regard += 6;
        r.love = LV_COURTING;
        r.tried[7] = 0;
        fame(npc_fac(n), 0.5f);
        answer(n, "court.yes", "Oh. Well. I should not mind if you said that again.");
        watched(n);
    } else {
        r.regard -= 2;
        r.tried[7] = (u8)(trait_lv(M_CHARM) + 1);
        r.asked &= (u16)~(1u << TOPIC_FLIRT);   /* offered again once the player's charm has grown */
        answer(n, "court.later", "Hush. You hardly know me.");
    }
}

void love_choices(int n)
{
    const Npc &np = S.npc[n];
    const NpcRt &r = G.npc[n];
    if (r.flags & NF_DEAD) return;
    int att = npc_attitude(n);
    bool sec = love_secret(n);
    if (r.love == LV_COURTING && att >= ATT_FRIENDLY && r.tried[7] != (u8)(trait_lv(M_CHARM) + 1)) {
        static const char *const L[] = {
            "I had not meant to say it. I love you.",
            "I think of nothing but you, and I would have you know it.",
            "Since I came ashore there has been one thing on this island worth the staying for. It is you.",
        };
        int diff = att == ATT_AFFECTION ? 6 : 14;
        game_dlg_add(CH_LOVE, LA_DECLARE, g_frame.fmt("%s%s", check_tag(M_CHARM, diff), pick(n, L, 3, 11)));
    }
    if (r.love == LV_SWEETHEARTS && att == ATT_AFFECTION) {
        if (sec) {
            game_dlg_add(CH_LOVE, LA_PROPOSE,
                         "\"No church would hear it, so let there be no church. Make your vow to me, here, and I will make mine.\"");
        } else {
            const char *W[3] = {"\"Marry me. When we are away from here, marry me.\"",
                                G.who.sex == 0 ? "\"Will you be my wife?\""
                                               : "\"Will you be my husband? I know it is for you to ask. I am asking all the same.\"",
                                "\"I have nothing to offer but myself, and a long way home. Marry me.\""};
            game_dlg_add(CH_LOVE, LA_PROPOSE, pick(n, W, 3, 12));
        }
    }
    if ((r.love == LV_SWEETHEARTS || r.love == LV_BETROTHED) && !is_ghost(n) && np.state != NS_UNDEAD &&
        np.role != R_LOVER && !(r.flags & NF_FOLLOW) && np.role != R_HELPER)
        game_dlg_add(CH_LOVE, LA_COME, game_knows(n) ? g_frame.fmt("\"Come away with me, %s. When I leave this island, I would not leave alone.\"", np.p.first)
                                                    : "\"Come away with me. When I leave this island, I would not leave alone.\"");
}

void love_chosen(int n, int what)
{
    NpcRt &r = G.npc[n];
    G.dlg.line[0] = 0;
    if (what == LA_DECLARE) {
        int diff = npc_attitude(n) == ATT_AFFECTION ? 6 : 14;
        bool ok = trait_check(M_CHARM, diff, rv_hash2((u32)n * 37u + 3u, 0x10e5u), true);
        if (ok) {
            jealousy(n);
            r.love = LV_SWEETHEARTS;
            r.regard += 12;
            r.tried[7] = 0xff;
            G.score += 25;
            rep(M_CHARM, 1.0f);
            answer(n, is_ghost(n) ? "love.yes.ghost" : "love.yes", "And I you. God help us both, I love you too.");
            tell(n, "%s loves you.", UI_GOLD);
            watched(n);
        } else {
            r.regard -= 3;
            r.tried[7] = (u8)(trait_lv(M_CHARM) + 1);
            answer(n, "love.no", "Do not say it. Not yet. Not here.");
        }
    } else if (what == LA_PROPOSE) {
        r.love = LV_BETROTHED;
        r.regard += 10;
        G.score += 40;
        rep(M_LOYALTY, 1.5f);
        if (love_secret(n)) {
            answer(n, "love.vow", "Then I vow it. Whatever they call it, wherever we go, I am yours.");
            tell(n, "You and %s are pledged to each other, in secret.", UI_GOLD);
            watched(n);
        } else {
            answer(n, is_ghost(n) ? "love.wed.ghost" : "love.wed", "Yes. Yes, with all my heart.");
            tell(n, "You are betrothed to %s.", UI_GOLD);
        }
    } else if (what == LA_COME) {
        r.flags |= NF_FOLLOW;
        rep(M_LOYALTY, 2.0f);
        answer(n, "love.come", "Anywhere. Only do not leave me behind.");
    }
}

void love_wronged(int n, float how)
{
    if (n < 0 || n >= S.nnpc) return;
    NpcRt &r = G.npc[n];
    if (r.love < LV_COURTING || r.love > LV_BETROTHED) return;
    if (how < 1.0f && r.love >= LV_SWEETHEARTS) { r.regard -= 6; return; }   /* a sharp word is forgiven, once or twice */
    r.love = LV_ESTRANGED;
    r.flags &= (u16)~NF_FOLLOW;
    tell(n, "Whatever was between you and %s is over.", UI_RED);
}

int love_companion()
{
    for (int n = 0; n < S.nnpc; ++n) {
        const NpcRt &r = G.npc[n];
        if ((r.flags & NF_FOLLOW) && !(r.flags & NF_DEAD) && (r.love == LV_SWEETHEARTS || r.love == LV_BETROTHED)) return n;
    }
    return -1;
}

void love_set(int n, int lv)
{
    if (n >= 0 && n < S.nnpc) G.npc[n].love = (u8)lv;
}
