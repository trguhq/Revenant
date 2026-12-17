/* Revenant Risen: making the story. A theme and region are drawn from the
 * seed; a cast is chosen to fit them; the world is generated with the
 * places the story needs; then each goal (always the escape, and others as
 * the theme allows) is worked backward into a web of puzzles bound to the
 * world's hotspots and people, which is played through by a simple solver
 * to make sure it can be finished.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_story.h"
#include "rv_props.h"

Story g_story;

namespace {

World &W = g_world_data;
Rng R;

const char *const TMPL[T_COUNT] = {
    "found", "hidden", "container_key", "container_code", "door_key", "force", "dig", "dark", "combine", "trade",
    "persuade", "fish", "reach", "sequence", "riddle", "give_ghost", "cut", "fill", "burn", "summon", "pay",
    "assemble", "signal"
};

const u8 TMPL_POINTS[T_COUNT] = {5, 10, 15, 20, 15, 10, 15, 15, 10, 15, 20, 15, 10, 25, 20, 20, 10, 15, 10, 30, 10, 20, 50};

const char *const METRIC[M_COUNT] = {"curiosity", "kindness", "intellect", "stealth", "strength", "wit", "charm",
                                     "piety", "courage", "honesty", "agility", "mercy", "loyalty", "larceny"};

}  // namespace

const char *tmpl_name(int t) { return t >= 0 && t < T_COUNT ? TMPL[t] : "?"; }
const char *metric_name(int m) { return m >= 0 && m < M_COUNT ? METRIC[m] : "?"; }

/* the body, then the mind, then the manner and the heart, then the soul */
const int SHOWN_TRAIT[N_SHOWN] = {M_STRENGTH, M_AGILITY, M_STEALTH, M_INTELLECT, M_WIT, M_CHARM, M_KINDNESS,
                                  M_COURAGE, M_PIETY};

int metric_by_name(const char *w)
{
    for (int m = 0; m < M_COUNT; ++m)
        if (rv_streq(w, METRIC[m])) return m;
    /* the names the player sees */
    static const struct { const char *w; int m; } ALIAS[] = {
        {"cleverness", M_INTELLECT}, {"cunning", M_WIT}, {"valor", M_COURAGE}, {"valour", M_COURAGE},
        {"stealing", M_LARCENY}, {"theft", M_LARCENY},
    };
    for (int k = 0; k < (int)RV_COUNT(ALIAS); ++k)
        if (rv_streq(w, ALIAS[k].w)) return ALIAS[k].m;
    return -1;
}

void newgame_defaults(NewGame *ng)
{
    ng->seed = 1;
    ng->difficulty = 1;
    ng->size = 1;
    ng->theme = -1;
    ng->region = -1;
    ng->hours = 0;
    ng->season = -1;
    ng->continent = -1;
}

const Person *role_person(int role)
{
    Story &S = g_story;
    if (role < 0 || role >= R_COUNT) return 0;
    if (role == R_PLAYER) return &S.player;
    if (S.role[role] >= 0) return &S.npc[S.role[role]].p;
    if (S.role_person[role] >= 0) return &S.person[S.role_person[role]];
    return 0;
}

Npc *role_npc(int role)
{
    Story &S = g_story;
    if (role < 0 || role >= R_COUNT || S.role[role] < 0) return 0;
    return &S.npc[S.role[role]];
}

int story_grave_person(int h)
{
    Story &S = g_story;
    for (int i = 0; i < S.ngrave; ++i)
        if (S.grave_hs[i] == h) return S.grave_person[i];
    return -1;
}

const Painting *story_painting(int h)
{
    Story &S = g_story;
    for (int i = 0; i < S.npaint; ++i)
        if (S.paint[i].hs == h) return &S.paint[i];
    return 0;
}

const Person *painting_sitter(const Painting *p)
{
    Story &S = g_story;
    if (!p || p->kind != PK_PORTRAIT) return 0;
    if (p->npc >= 0 && p->npc < S.nnpc) return &S.npc[p->npc].p;
    if (p->person >= 0 && p->person < S.nperson) return &S.person[p->person];
    return 0;
}

void roman_year(int y, char *out, int cap)
{
    static const int V[] = {1000, 900, 500, 400, 100, 90, 50, 40, 10, 9, 5, 4, 1};
    static const char *const N[] = {"M", "CM", "D", "CD", "C", "XC", "L", "XL", "X", "IX", "V", "IV", "I"};
    out[0] = 0;
    for (int i = 0; i < 13; ++i)
        while (y >= V[i]) { rv_strcat(out, N[i], cap); y -= V[i]; }
}

namespace {

Story &S = g_story;

/* ------------------------------------------------------------- choosing */

const Rec *pick_rec(const char *type, Rng &r)
{
    const Rec *const *rs;
    int n = db_recs(type, &rs);
    return n ? rs[r.below(n)] : 0;
}


const char *pick_culture(Rng &r)
{
    int tot = 0;
    for (int i = 0; i < S.nculture; ++i) tot += S.culture_w[i];
    if (tot <= 0) return "english";
    int k = r.below(tot);
    for (int i = 0; i < S.nculture; ++i) {
        k -= S.culture_w[i];
        if (k < 0) return S.culture[i];
    }
    return S.culture[0];
}

void make_name(Person *p, const char *culture, Rng &r)
{
    char id[64];
    rv_fmt(id, sizeof id, "first.%s.%s", p->sex ? "female" : "male", culture);
    const char *f = db_pick(id, r);
    if (!f) { rv_fmt(id, sizeof id, "first.%s.english", p->sex ? "female" : "male"); f = db_pick(id, r); }
    rv_fmt(id, sizeof id, "last.%s", culture);
    const char *l = db_pick(id, r);
    if (!l) l = db_pick("last.english", r);
    rv_strcpy(p->first, f ? f : (p->sex ? "Mary" : "John"), sizeof p->first);
    rv_strcpy(p->last, l ? l : "Smith", sizeof p->last);
}

const char *const EYES[] = {"grey", "blue", "brown", "green", "hazel", "dark", "pale"};
const char *const HAIR[] = {"dark", "fair", "auburn", "black", "brown", "red", "golden", "grey"};

/* a menace's id -> how the text names it */
const char *menace_words(const char *id)
{
    if (rv_streq(id, "sharks")) return "the sharks";
    if (rv_streq(id, "drowned")) return "the drowned";
    if (rv_streq(id, "serpent")) return "the sea-serpent";
    if (rv_streq(id, "kelpie")) return "the kelpie";
    if (rv_streq(id, "sirens")) return "the sirens";
    if (rv_streq(id, "orca")) return "the killer whales";
    if (rv_streq(id, "eels")) return "the great eels";
    return "the sharks";
}

const char *const MONTHS[12] = {"January", "February", "March", "April", "May", "June", "July", "August",
                                "September", "October", "November", "December"};
/* the months of each season, spring to winter */
const u8 SEASON_MONTHS[SEASON_COUNT][3] = {{2, 3, 4}, {5, 6, 7}, {8, 9, 10}, {11, 0, 1}};

/* a theme's weight in the island's season: 2 unless its "season" line says
 * otherwise (never less than 1, so no story is ruled out by the weather) */
int theme_weight(const Rec *t)
{
    float w = rec_season_weight(t, "season", S.season, 2.0f);
    return rv_clamp((int)(w + 0.5f), 1, 9);
}

/* ...and on the island's side of the ocean: a story whose "continent" line
 * names the other one is not told here */
int theme_weight(const Rec *t, bool american)
{
    const char *c = t->get("continent");
    if (c && rv_streq(c, "america") != american) return 0;
    return theme_weight(t);
}

/* one of a record's lines for key, with those for key.<season> among them:
 * one draw from r, as Rec::pick makes */
const char *pick_seasonal(const Rec *rec, const char *key, Rng &r)
{
    char sk[48];
    rv_fmt(sk, sizeof sk, "%s.%s", key, season_name(S.season));
    int n = rec->count(key), ns = rec->count(sk);
    if (!ns) return rec->pick(key, r);
    int k = r.below(n + ns);
    return k < n ? rec->get(key, k) : rec->get(sk, k - n);
}

/* a list's entry chosen by a hash, or 0 */
const char *list_hashed(const char *id, u32 h)
{
    const List *l = db_list(id);
    return l && l->n ? l->e[h % (u32)l->n] : 0;
}

/* The catastrophe, again: the season's own are favoured. The theme's
 * choice (made above, from the story's own draws) is weighed with the
 * rest by a stream of its own, so nothing after it moves: each doom of the
 * theme's counts 2, and each doom adds its weight for the season ("season:
 * winter 4"); a doom that happens only in some seasons ("only: winter") is
 * never chosen out of them. */
void season_doom(const NewGame &ng)
{
    const Rec *const *ds;
    int nd = db_recs("doom", &ds);
    if (nd <= 0) return;
    const char *tl = S.theme ? S.theme->get_def("doom", "") : "";
    float *wt = g_frame.make<float>(nd);
    float tot = 0;
    for (int i = 0; i < nd; ++i) {
        float w = (rv_word_in(tl, ds[i]->id) ? 2.0f : 0.0f) + rec_season_weight(ds[i], "season", S.season, 0.0f);
        if (!rec_season_ok(ds[i], "only", S.season)) w = 0;
        wt[i] = rv_max(0.0f, w);
        tot += wt[i];
    }
    if (tot <= 0) return;
    Rng dr;
    dr.seed(ng.seed, "doom.season");
    float x = dr.f() * tot;
    for (int i = 0; i < nd; ++i) {
        x -= wt[i];
        if (x < 0 || i == nd - 1) {
            if (wt[i] > 0) S.doom = ds[i];
            break;
        }
    }
}

/* ------------------------------------------------------------- the cast */

struct Plan {
    const char *types[MAX_PLACES];
    int ntypes;
};
Plan P;

bool plan_has(const char *t)
{
    for (int i = 0; i < P.ntypes; ++i)
        if (rv_streq(P.types[i], t)) return true;
    return false;
}

void plan_add(const char *t)
{
    if (!t || P.ntypes >= MAX_PLACES - 1) return;
    if (!rv_streq(t, "cottage") && plan_has(t)) return;
    if (!db_rec("place", t)) return;
    P.types[P.ntypes++] = t;
}

/* the place types an archetype may live at; writes the first one the plan
 * has, or adds its first */
const char *home_for(const Rec *a, bool add)
{
    const char *h = a ? a->get("home") : 0;
    if (!h) return "village";
    char w[32];
    for (int k = 0; rv_word(h, k, w, sizeof w); ++k) {
        for (int i = 0; i < P.ntypes; ++i)
            if (rv_streq(P.types[i], w)) return P.types[i];
    }
    if (!rv_word(h, 0, w, sizeof w)) return "village";
    if (add) {
        plan_add(g_perm.dup(w));
        for (int i = 0; i < P.ntypes; ++i)
            if (rv_streq(P.types[i], w)) return P.types[i];
    }
    return 0;
}

bool arch_used(const Rec *a)
{
    for (int i = 0; i < S.nnpc; ++i)
        if (S.npc[i].arch == a) return true;
    return false;
}

int add_npc(const Rec *a, int role, int sex_want)
{
    if (!a || S.nnpc >= MAX_NPCS) return -1;
    Npc &n = S.npc[S.nnpc];
    rv_memset(&n, 0, sizeof n);
    n.arch = a;
    n.role = (short)role;
    Rng r;
    r.seed(rv_hash2(S.ng.seed, (u32)S.nnpc * 7919u + 17u), "npc");
    const char *sx = a->get_def("sex", "any");
    int sex = rv_streq(sx, "m") ? 0 : rv_streq(sx, "f") ? 1 : (sex_want >= 0 ? sex_want : r.below(2));
    n.p.sex = (u8)sex;
    const char *age = a->get_def("age", "25 60");
    char w[16];
    int a0 = rv_word(age, 0, w, sizeof w) ? rv_atoi(w) : 25;
    int a1 = rv_word(age, 1, w, sizeof w) ? rv_atoi(w) : a0 + 30;
    n.p.age = (u8)r.range(a0, rv_max(a0, a1));
    const char *st = a->get_def("state", "living");
    n.state = rv_streq(st, "ghost") ? NS_GHOST : rv_streq(st, "witch") ? NS_WITCH : rv_streq(st, "undead") ? NS_UNDEAD : NS_LIVING;
    const char *era = a->get_def("era", "victorian");
    bool old = rv_streq(era, "medieval") || rv_streq(era, "ancient");
    /* nobody on an island shares a first name with another, so that a name
     * spoken always means one person */
    for (int tries = 0; tries < 12; ++tries) {
        make_name(&n.p, old ? "medieval" : pick_culture(r), r);
        if (old && !db_list("first.male.medieval")) make_name(&n.p, pick_culture(r), r);
        bool clash = false;
        for (int j = 0; j < S.nnpc && !clash; ++j)
            clash = &S.npc[j] != &n && rv_streq(S.npc[j].p.first, n.p.first);
        if (!clash) break;
    }
    int back = n.state == NS_GHOST ? (old ? r.range(300, 650) : rv_streq(era, "georgian") ? r.range(60, 130) : r.range(2, 40)) : 0;
    n.p.died = (short)(back ? S.year - back : 0);
    n.p.born = (short)((back ? S.year - back : S.year) - n.p.age);
    n.p.job = a->get_def("job", "islander");
    /* about one grown person in ten is drawn to their own sex (a hash of
     * its own, so the rest of the island is as it was); the story's
     * beloved is made for the player */
    n.drawn = (u8)(role != R_LOVER && n.p.age >= 18 && rv_hashf(rv_hash3(S.ng.seed, (u32)S.nnpc, 0x6c6f7665u)) < 0.1f);
    n.p.eyes = EYES[r.below(RV_COUNT(EYES))];
    n.p.hair = HAIR[r.below(RV_COUNT(HAIR))];
    /* how they are addressed */
    const char *id = a->id;
    const char *t = "";
    if (rv_streq(id, "vicar") || rv_streq(id, "curate")) t = "Rev.";
    else if (rv_streq(id, "doctor") || rv_streq(id, "mad_scientist")) t = "Dr.";
    else if (rv_streq(id, "sea_captain") || rv_streq(id, "ghost_captain")) t = "Captain";
    else if (rv_streq(id, "lord") || rv_streq(id, "ghost_knight")) t = "Sir";
    else if (rv_streq(id, "lady") || rv_streq(id, "ghost_lady")) t = "Lady";
    else if (rv_streq(id, "ghost_nun")) t = "Sister";
    else if (rv_streq(id, "ghost_monk") || rv_streq(id, "hermit")) t = "Brother";
    else if (rv_streq(id, "witch") || rv_streq(id, "wise_woman") || rv_streq(id, "ghost_witch")) t = sex ? "Mother" : "Old";
    else if (rv_streq(id, "child") || rv_streq(id, "ghost_child") || rv_streq(id, "creature")) t = "";
    else if (old) t = "";
    else if (sex) t = (n.p.age > 26 && r.chance(0.7f)) ? "Mrs." : "Miss";
    else t = "Mr.";
    if (rv_streq(id, "creature")) { rv_strcpy(n.p.first, "the", sizeof n.p.first); rv_strcpy(n.p.last, "Creature", sizeof n.p.last); }
    rv_strcpy(n.p.title, t, sizeof n.p.title);
    /* how they look */
    /* a part either sex may play can dress each its own way (dress.f, hat.f) */
    bool fdress = sex && a->count("dress.f");
    int dress = dress_by_name(a->get_def(fdress ? "dress.f" : "dress", ""));
    const char *hk = sex && a->count("hat.f") ? "hat.f" : "hat";
    int nh = a->count(hk);
    int hat = nh ? hat_by_name(a->get(hk, r.below(nh))) : -1;
    look_random(&n.look, r, sex, n.p.age, dress, hat < 0 ? HAT_NONE : hat);
    /* colours the part demands: a bride's ivory, a groom's black and white */
    const char *cols = a->get_def("colors", "");
    if (cols[0]) {
        u32 *slot[3] = {&n.look.main_col, &n.look.trim_col, &n.look.lower_col};
        char cw[12];
        for (int k = 0; k < 3 && rv_word(cols, k, cw, sizeof cw); ++k) *slot[k] = rv_hex(cw);
    }
    n.p.hair = hair_word(n.look.hair_col);   /* told as drawn */
    /* what they like in a person */
    const char *lk = a->get_def("like", "");
    for (int k = 0; rv_word(lk, k, w, sizeof w); k += 2) {
        char v[8];
        if (!rv_word(lk, k + 1, v, sizeof v)) break;
        int m = metric_by_name(w);
        if (m >= 0) n.like[m] = (float)rv_atoi(v);
    }
    n.aggressive = a->geti("aggressive", 0) != 0;
    n.hp_max = (float)a->geti("hp", 4);
    n.base = 0;
    n.want = n.gives = n.step = n.riddle = -1;
    n.place = -1;
    n.voice = r.next();
    if (role >= 0) S.role[role] = (short)S.nnpc;
    return S.nnpc++;
}

const Rec *arch(const char *id) { return id ? db_rec("npc", id) : 0; }

const Rec *arch_pick(const char *const *ids, int n)
{
    const Rec *c[16];
    int k = 0;
    for (int i = 0; i < n && k < 16; ++i) {
        const Rec *a = arch(ids[i]);
        if (a && !arch_used(a)) c[k++] = a;
    }
    return k ? c[R.below(k)] : 0;
}

void plan_cast()
{
    const Rec *th = S.theme;
    int psex = S.player.sex;
    /* the helper, by the way off */
    const char *eid = S.escape->id;
    static const char *const H_LAUNCH[] = {"engineer", "boatwright"};
    static const char *const H_CUTTER[] = {"smuggler", "sea_captain", "fisherman"};
    static const char *const H_FERRY[] = {"ferryman"};
    static const char *const H_ROW[] = {"fisherman", "boatwright", "fishwife"};
    static const char *const H_SIGNAL[] = {"keeper"};
    static const char *const H_BALLOON[] = {"engineer", "naturalist", "photographer"};
    const char *vill = th->get_def("villain", "none");
    const Rec *h = 0;
    for (int tries = 0; tries < 2 && !h; ++tries) {
        if (rv_streq(eid, "steam_launch")) h = arch_pick(H_LAUNCH, 2);
        else if (rv_streq(eid, "cutter")) h = arch_pick(H_CUTTER, 3);
        else if (rv_streq(eid, "ferry")) h = arch_pick(H_FERRY, 1);
        else if (rv_streq(eid, "signal")) h = arch_pick(H_SIGNAL, 1);
        else if (rv_streq(eid, "balloon")) h = arch_pick(H_BALLOON, 3);
        else h = arch_pick(H_ROW, 3);
        if (h && rv_streq(h->id, vill)) h = 0;
    }
    if (!h) h = arch("fisherman");
    add_npc(h, R_HELPER, -1);

    /* the beloved */
    const char *lv = th->get_def("lover", "none");
    int lsex = 1 - psex;
    if (rv_streq(lv, "ghost")) {
        const Rec *a = R.chance(0.5f) ? arch(lsex ? "ghost_bride" : "ghost_groom") : 0;
        if (!a) a = arch("ghost_lover");
        int i = add_npc(a, R_LOVER, lsex);
        if (i >= 0) S.npc[i].base = 30;
    } else if (!rv_streq(lv, "none")) {
        static const char *const LM[] = {"poet", "painter", "naturalist", "photographer", "doctor", "sea_captain", "bridegroom"};
        static const char *const LF[] = {"governess", "lady", "painter", "poet", "photographer", "widow", "bride"};
        const Rec *c[8];
        int k = 0;
        for (int i = 0; i < 7; ++i) {
            const Rec *a = arch(lsex ? LF[i] : LM[i]);
            if (!a || arch_used(a) || rv_streq(a->id, vill)) continue;
            const char *sx = a->get_def("sex", "any");
            if ((lsex && rv_streq(sx, "m")) || (!lsex && rv_streq(sx, "f"))) continue;
            c[k++] = a;
        }
        if (k) {
            int i = add_npc(c[R.below(k)], R_LOVER, lsex);
            if (i >= 0) S.npc[i].base = rv_streq(lv, "cursed") ? 10 : 25;
        }
    }
    /* the witch */
    const char *wt = th->get_def("witch", "none");
    if (!rv_streq(wt, "none")) {
        const Rec *a = rv_streq(wt, "dead") ? arch("ghost_witch") : rv_streq(wt, "good") && R.chance(0.5f) ? arch("wise_woman") : arch("witch");
        if (a && !arch_used(a)) {
            int i = add_npc(a, R_WITCH, 1);
            if (i >= 0) S.npc[i].base = rv_streq(wt, "evil") ? -15 : rv_streq(wt, "good") ? 10 : 0;
        }
    }
    /* the villain and the principal ghost */
    if (!rv_streq(vill, "none")) {
        const Rec *a = arch(vill);
        if (a && !arch_used(a)) {
            int i = add_npc(a, R_VILLAIN, -1);
            if (i >= 0) S.npc[i].base = -10;
        }
    }
    const char *gh = th->get_def("ghost", "none");
    if (!rv_streq(gh, "none")) {
        const Rec *a = arch(gh);
        if (a && !arch_used(a)) add_npc(a, R_GHOST, -1);
    }
    /* the keeper of the island's lore */
    static const char *const EL[] = {"vicar", "wise_woman", "hermit", "curate", "keeper", "innkeeper"};
    for (int i = 0; i < 6 && S.role[R_ELDER] < 0; ++i) {
        const Rec *a = arch(EL[i]);
        if (a && !arch_used(a) && !rv_streq(a->id, vill)) add_npc(a, R_ELDER, -1);
    }
    if (R.chance(0.4f)) {
        const Rec *a = R.chance(0.5f) ? arch("ghost_child") : arch("child");
        if (a && !arch_used(a)) add_npc(a, R_CHILD, -1);
    }
    /* islanders */
    static const char *const EX[] = {"innkeeper", "fisherman", "fishwife", "sexton", "gravedigger", "maid", "butler",
                                     "widow", "naturalist", "governess", "sea_captain", "keeper", "doctor", "poet",
                                     "ghost_sailor", "ghost_lady", "ghost_monk", "photographer", "hermit", "curate",
                                     "bride", "bridegroom", "ghost_bride", "ghost_groom"};
    int want = 3 + S.ng.size + R.below(2);
    int tries = 0;
    while (want > 0 && tries++ < 40) {
        const Rec *a = arch(EX[R.below(RV_COUNT(EX))]);
        if (!a || arch_used(a) || rv_streq(a->id, vill)) continue;
        /* a wedding party is a story in itself: now and then, not always */
        bool wedding = rv_streq(a->get_def("job", ""), "bride") || rv_streq(a->get_def("job", ""), "bridegroom");
        if (wedding && !R.chance(0.25f)) continue;
        add_npc(a, -1, -1);
        --want;
    }
    /* regulars at the inn, on most islands: an old sailor, a farmhand, a
     * pedlar who lodges there (the inn is then sure to be built) */
    static const char *const PATRONS[] = {"old_salt", "farmhand", "pedlar"};
    if (R.chance(0.65f)) {
        int np = 1 + (S.ng.size > 0 && R.chance(0.6f) ? 1 : 0);
        int order[3] = {0, 1, 2};
        R.shuffle(order, 3);
        for (int i = 0; i < 3 && np > 0 && S.nnpc < MAX_NPCS - 1; ++i) {
            const Rec *a = arch(PATRONS[order[i]]);
            if (!a || arch_used(a) || rv_streq(a->id, vill)) continue;
            add_npc(a, -1, -1);
            --np;
        }
    }
    /* someone from the mainland, partway through the stay, on about a third
     * of islands: the law, or one sent to fetch the player home (rv_visit).
     * A roll of its own, so islands without one are as they were. */
    S.visitor = -1;
    S.visit_at = -1;
    S.visit_stay = 0;
    Rng V;
    V.seed(S.ng.seed, "visitor");
    if (S.nnpc < MAX_NPCS && V.chance(0.35f)) {
        static const char *const VIS[] = {"constable", "constable", "inspector", "inquiry_agent", "coroner", "excise_officer"};
        const Rec *a = arch(VIS[V.below(RV_COUNT(VIS))]);
        int i = a && !arch_used(a) ? add_npc(a, -1, -1) : -1;
        if (i >= 0) {
            S.npc[i].visitor = 1;
            S.visitor = (short)i;
            S.visit_at = 0.25f + 0.3f * V.f();
            S.visit_stay = (float)(25 + V.below(16)) * 60.0f;
        }
    }
}

/* ------------------------------------------------------------ the places */

void plan_places()
{
    P.ntypes = 0;
    plan_add("docks");
    plan_add("village");
    char w[32];
    const char *tp = S.theme->get_def("places", "");
    for (int k = 0; rv_word(tp, k, w, sizeof w); ++k) plan_add(g_perm.dup(w));
    if (rv_streq(S.escape->id, "signal") && !plan_has("hill") && !plan_has("lighthouse")) plan_add(R.chance(0.5f) ? "hill" : "lighthouse");
    plan_add("cottage");
    bool regulars = false;
    for (int i = 0; i < S.nnpc; ++i) regulars = regulars || S.npc[i].arch->geti("patron", 0);
    if (regulars || R.chance(0.6f)) plan_add("inn");
    /* homes of the cast */
    for (int i = 0; i < S.nnpc; ++i) home_for(S.npc[i].arch, true);
    /* and then the island fills out */
    static const char *const POOL[] = {"church", "cemetery", "well", "woods", "beach", "cliffs", "hill", "pond",
                                       "fisher_hut", "windmill", "stone_circle", "fairy_circle", "marsh", "orchard",
                                       "wayside_cross", "standing_stone", "holy_well", "boathouse", "shipwreck",
                                       "ruined_church", "cave", "gibbet", "folly", "hermitage", "lighthouse", "castle",
                                       "chapel", "mausoleum", "crypt", "garden", "mansion", "cottage", "bridge"};
    int target = 18 + S.ng.size * 6 + R.below(4);
    int order[RV_COUNT(POOL)];
    for (int i = 0; i < RV_COUNT(POOL); ++i) order[i] = i;
    R.shuffle(order, RV_COUNT(POOL));
    for (int i = 0; i < RV_COUNT(POOL) && P.ntypes < target; ++i) {
        const char *t = POOL[order[i]];
        if ((rv_streq(t, "crypt") || rv_streq(t, "mausoleum")) && !plan_has("cemetery") && !plan_has("church")) continue;
        if (rv_streq(t, "garden") && !plan_has("mansion")) continue;
        if (rv_streq(t, "fisher_hut") && !plan_has("pond")) plan_add("pond");
        plan_add(t);
    }
    if (plan_has("crypt") && !plan_has("church") && !plan_has("chapel") && !plan_has("mausoleum") && !plan_has("cemetery"))
        plan_add("church");
    if (plan_has("mausoleum") && !plan_has("cemetery")) plan_add("cemetery");
    if (plan_has("cemetery") && !plan_has("church") && !plan_has("chapel") && !plan_has("ruined_church")) plan_add("church");
    /* a second cottage for a village */
    if (S.ng.size > 0) plan_add("cottage");
    plan_add("well");
}

void name_places()
{
    /* the village and the church first: other names speak of them */
    for (int pass = 0; pass < 3; ++pass)
        for (int i = 0; i < W.nplace; ++i) {
            Place &p = W.place[i];
            bool vil = rv_streq(p.type, "village");
            bool ch = rv_streq(p.type, "church") || rv_streq(p.type, "chapel") || rv_streq(p.type, "abbey") ||
                      rv_streq(p.type, "ruined_church");
            if ((pass == 0) != vil) continue;
            if (pass == 1 && !ch) continue;
            if (pass == 2 && (vil || ch)) continue;
            TextCtx c;
            ctx_clear(&c, rv_hash2(S.ng.seed, (u32)i * 131u + 7u));
            text_expand(p.name, sizeof p.name, p.rec ? p.rec->pick("name", R) : p.type, &c);
            if (!p.name[0]) rv_strcpy(p.name, p.type, sizeof p.name);
            if (vil) rv_strcpy(S.village, p.name, sizeof S.village);
            if (ch && !S.church[0]) rv_strcpy(S.church, p.name, sizeof S.church);
        }
    if (!S.village[0]) {
        TextCtx c;
        ctx_clear(&c, S.ng.seed);
        const char *v = db_pick("village.name", R);
        text_expand(S.village, sizeof S.village, v ? v : "the village", &c);
    }
    if (!S.church[0]) rv_fmt(S.church, sizeof S.church, "St. %s's", S.saint);
}

/* --------------------------------------------------------- the dead */

int add_person(const char *culture, int sex, int born, int died)
{
    if (S.nperson >= MAX_PERSONS) return -1;
    Person &p = S.person[S.nperson];
    rv_memset(&p, 0, sizeof p);
    p.sex = (u8)sex;
    Rng r;
    r.seed(rv_hash2(S.ng.seed, (u32)S.nperson * 2654435761u), "dead");
    make_name(&p, culture ? culture : pick_culture(r), r);
    p.born = (short)born;
    p.died = (short)died;
    p.age = (u8)rv_clamp(died - born, 0, 110);
    p.home = -1;
    p.eyes = EYES[r.below(RV_COUNT(EYES))];
    p.hair = HAIR[r.below(RV_COUNT(HAIR))];
    p.job = "islander";
    return S.nperson++;
}

void bury(int h, int person)
{
    if (S.ngrave >= (int)RV_COUNT(S.grave_hs)) return;
    S.grave_hs[S.ngrave] = (short)h;
    S.grave_person[S.ngrave] = (short)person;
    ++S.ngrave;
    const Person &p = S.person[person];
    W.hs[h].name = g_world.fmt("the grave of %s %s", p.first, p.last);
}

/* -------------------------------------------------------- the puzzles */

struct Ctx {
    short forbid[8];
    int nforbid;
    bool no_dark;
    int depth;
    int goal;
    short parent;
};

u8 *used;              /* hotspots taken by a step: 1 taken, 2 a shared spring */
bool share_ok;         /* the pick may return a shared spring */
short *bld_gate;       /* the door step locking each building, or -1 */
short light_step;      /* the step giving the light for dark places */
short light_thing;
short tool_thing[16];  /* a tool already in the story for each verb */
int max_depth;
short *clue_sitter;    /* painting hotspot -> the sitter chosen for its clue: npc, or 1000 + person; -1 */

const char *const VERBS[] = {"open", "force", "dig", "light", "cut", "fill", "fish", "reach", "pay", "burn"};

int verb_index(const char *v)
{
    for (int i = 0; i < RV_COUNT(VERBS); ++i)
        if (rv_streq(VERBS[i], v)) return i;
    return 0;
}

int new_thing(int def, bool quest)
{
    if (S.nthing >= MAX_THINGS || def < 0) return -1;
    Thing &t = S.thing[S.nthing];
    t.def = (short)def;
    t.where = IN_NOWHERE;
    t.at = -1;
    t.step = -1;
    t.note = -1;
    t.quest = quest;
    t.name = 0;
    return S.nthing++;
}


int new_step(int tmpl, const Ctx &c, int thing, int hs)
{
    if (S.nstep >= MAX_STEPS) return -1;
    Step &s = S.step[S.nstep];
    rv_memset(&s, 0, sizeof s);
    s.tmpl = (u8)tmpl;
    s.goal = (u8)c.goal;
    s.depth = (u8)c.depth;
    s.points = (u8)rv_min(255, TMPL_POINTS[tmpl] * (2 + S.ng.difficulty) / 2);
    s.thing = (short)thing;
    s.hs = (short)hs;
    s.npc = -1;
    s.need = s.need2 = -1;
    s.clue = s.clue_hs = -1;
    s.parent = c.parent;
    s.riddle = -1;
    if (thing >= 0) S.thing[thing].step = (short)S.nstep;
    if (hs >= 0) used[hs] = 1;
    return S.nstep++;
}

void add_pre(int s, int p)
{
    if (s < 0 || p < 0 || s == p) return;
    Step &st = S.step[s];
    for (int i = 0; i < st.npre; ++i)
        if (st.pre[i] == p) return;
    if (st.npre < 4) st.pre[st.npre++] = (short)p;
}

void put_in(int thing, int h)
{
    if (thing < 0 || h < 0) return;
    Hotspot &e = W.hs[h];
    for (int i = 0; i < 4; ++i)
        if (e.contents[i] < 0) {
            e.contents[i] = (short)thing;
            S.thing[thing].where = IN_HS;
            S.thing[thing].at = (short)h;
            return;
        }
}

/* the building whose door keeps a hotspot: its own, or the one over the
 * stairs down to its area */
int gate_bld(int h)
{
    const Hotspot &e = W.hs[h];
    if (e.area == AREA_ISLAND) return e.building;
    for (int i = 0; i < W.nhs; ++i) {
        const Hotspot &s = W.hs[i];
        if (s.kind == HS_STAIRS && s.area == AREA_ISLAND && s.target >= 0 && W.hs[s.target].area == e.area) return s.building;
    }
    return -1;
}

bool forbidden(const Ctx &c, int h)
{
    int b = gate_bld(h);
    for (int i = 0; i < c.nforbid; ++i)
        if (c.forbid[i] == b && b >= 0) return true;
    if (c.no_dark && W.hs[h].area != AREA_ISLAND && W.area[W.hs[h].area].dark) return true;
    return false;
}

int obtain(int thing, Ctx c);

/* a step placed at a hotspot depends on the doors and the dark around it */
void gate(int s, int h, Ctx c)
{
    if (h < 0) return;
    int b = gate_bld(h);
    if (b >= 0 && bld_gate[b] >= 0) add_pre(s, bld_gate[b]);
    const Hotspot &e = W.hs[h];
    if (e.area != AREA_ISLAND && W.area[e.area].dark) {
        if (light_step < 0 && light_thing >= 0) {
            Ctx lc = c;
            lc.no_dark = true;
            lc.depth = rv_max(1, max_depth - 1);
            lc.parent = -1;
            light_step = (short)obtain(light_thing, lc);
        }
        if (light_step >= 0) add_pre(s, light_step);
    }
}

/* hotspots that will do, chosen at random */
int pick_hs(const Ctx &c, int kind, const char *const *subs, int nsubs, bool unlocked, bool island_only)
{
    int cand[256], n = 0;
    for (int i = 0; i < W.nhs && n < 256; ++i) {
        const Hotspot &e = W.hs[i];
        if (e.kind != kind || (e.flags & HF_STORY)) continue;
        if (used[i] && !(used[i] == 2 && share_ok)) continue;
        if (unlocked && e.lock != LK_NONE) continue;
        if (island_only && e.area != AREA_ISLAND) continue;
        if (forbidden(c, i)) continue;
        if (nsubs) {
            bool ok = false;
            for (int k = 0; k < nsubs && !ok; ++k) ok = e.sub && rv_streq(e.sub, subs[k]);
            if (!ok) continue;
        }
        cand[n++] = i;
    }
    return n ? cand[R.below(n)] : -1;
}

/* an item of a kind for a need: one with this verb, or tag */
int def_with(const char *verb, const char *tag, int kind_pref)
{
    int cand[256], n = 0;
    for (int pass = 0; pass < 2 && !n; ++pass)
        for (int i = 0; i < item_count() && n < 256; ++i) {
            const ItemDef &d = item_def(i);
            if (verb && !rv_word_in(d.verbs, verb)) continue;
            if (tag && !rv_word_in(d.tags, tag)) continue;
            if (pass == 0 && kind_pref >= 0 && d.kind != kind_pref) continue;
            cand[n++] = i;
        }
    return n ? cand[R.below(n)] : -1;
}

/* one of a list of item ids that exists, chosen at random */
int def_pref(const char *ids)
{
    int cand[32], n = 0;
    char w[48];
    for (int k = 0; rv_word(ids, k, w, sizeof w) && n < 32; ++k) {
        int d = item_by_id(w);
        if (d >= 0) cand[n++] = d;
    }
    return n ? cand[R.below(n)] : -1;
}

/* a key no other lock uses, that looks the part: the boathouse key opens
 * the boathouse and nothing else, a desk has a little desk key, and the
 * rest take a plain iron, brass, silver or skeleton key. b is the building
 * whose door it opens, or h the container it opens. */
bool key_free(int d)
{
    if (d < 0) return false;
    for (int t = 0; t < S.nthing; ++t)
        if (S.thing[t].def == d) return false;
    return true;
}

int key_for(int b, int h)
{
    static const char *const DOOR[][2] = {
        {"church", "key_church"}, {"ruined_church", "key_church"}, {"chapel", "key_church"}, {"abbey", "key_church"},
        {"crypt", "key_crypt"}, {"mausoleum", "key_mausoleum"}, {"boathouse", "key_boathouse"},
        {"lighthouse", "key_lighthouse"}, {"castle", "key_cell"}, {"witch_hut", "key_bone"}};
    static const char *const BOX[][2] = {
        {"desk", "key_desk"}, {"bureau", "key_desk"}, {"writing_desk", "key_desk"}, {"secretaire", "key_desk"},
        {"jewel_box", "key_jewel"}, {"jewel_case", "key_jewel"}, {"casket", "key_jewel"}, {"workbox", "key_jewel"},
        {"clock", "key_clock"}, {"longcase", "key_clock"}};
    int d = -1;
    if (b >= 0 && W.bld[b].place >= 0) {
        const char *ty = W.place[W.bld[b].place].type;
        for (int i = 0; i < RV_COUNT(DOOR) && d < 0; ++i)
            if (rv_streq(ty, DOOR[i][0])) d = item_by_id(DOOR[i][1]);
    }
    if (h >= 0) {
        const Hotspot &e = W.hs[h];
        for (int i = 0; i < RV_COUNT(BOX) && d < 0; ++i)
            if (e.sub && rv_streq(e.sub, BOX[i][0])) d = item_by_id(BOX[i][1]);
        int pl = e.place;
        if (d < 0 && pl >= 0 && rv_streq(W.place[pl].type, "witch_hut")) d = item_by_id("key_bone");
    }
    if (key_free(d)) return d;
    static const char *const PLAIN[] = {"key_iron", "key_brass", "key_silver", "key_skeleton"};
    int cand[4], n = 0;
    for (int i = 0; i < RV_COUNT(PLAIN); ++i) {
        int k = item_by_id(PLAIN[i]);
        if (key_free(k)) cand[n++] = k;
    }
    if (n) return cand[R.below(n)];
    return item_by_id("key_iron");
}

int tool_for(const char *verb, Ctx c)
{
    int v = verb_index(verb);
    if (tool_thing[v] >= 0) return tool_thing[v];
    int d = def_with(verb, 0, IK_TOOL);
    if (d < 0) return -1;
    int t = new_thing(d, true);
    tool_thing[v] = (short)t;
    obtain(t, c);
    return t;
}

/* the thing a note is written on, named for its heading so that two
 * letters are not the same letter */
int note_thing(int ni, bool needed)
{
    const Note &nt = S.note[ni];
    const char *kind = nt.rec->get_def("kind", "letter");
    static const char *const PAPER[][2] = {
        {"diary", "diary"}, {"letter", "letter"}, {"sermon", "sermon"}, {"ledger", "ledger"}, {"will", "will"},
        {"prayer", "prayer_card"}, {"recipe", "scroll"}, {"log", "ships_log"}, {"poem", "letter"},
        {"notice", "clipping"}, {"clipping", "clipping"}, {"inscription", "rubbing"}
    };
    int d = -1;
    for (int i = 0; i < RV_COUNT(PAPER) && d < 0; ++i)
        if (rv_streq(kind, PAPER[i][0])) d = item_by_id(PAPER[i][1]);
    if (d < 0) d = def_with(0, "paper", IK_NOTE);
    if (d < 0) d = def_with(0, 0, IK_NOTE);
    int t = new_thing(d, needed);
    if (t < 0) return -1;
    S.thing[t].note = (short)ni;
    {
        TextCtx tc;
        note_ctx(ni, &tc);
        char title[160];
        text_expand(title, sizeof title, nt.rec->get_def("title", ""), &tc);
        static const char *const NOUN[][2] = {
            {"diary", "diary"}, {"letter", "letter"}, {"sermon", "sermon"}, {"ledger", "ledger"}, {"will", "will"},
            {"prayer", "prayer card"}, {"recipe", "scrap"}, {"log", "log"}, {"poem", "poem"},
            {"notice", "paper"}, {"clipping", "cutting"}, {"inscription", "rubbing"}
        };
        const char *kn = "paper";
        for (int i = 0; i < RV_COUNT(NOUN); ++i)
            if (rv_streq(kind, NOUN[i][0])) kn = NOUN[i][1];
        if (title[0]) S.thing[t].name = g_world.fmt("the %s \"%s\"", kn, title);
    }
    return t;
}

/* a note carrying a clue, which itself must be found */
int clue_note(const char *use, int step, Ctx c, const char *code, const char *spot, const char *spotm,
              const char *place, const char *item, const char *seq, bool needed)
{
    if (S.nnote >= MAX_NOTES) return -1;
    const Rec *const *rs;
    int n = db_recs("note", &rs);
    const Rec *cand[64];
    int k = 0;
    for (int pass = 0; pass < 2 && !k; ++pass)
        for (int i = 0; i < n && k < 64; ++i) {
            if (!rv_streq(rs[i]->get_def("use", ""), use)) continue;
            /* a paper of the other side of the ocean is not found here */
            const char *cc = rs[i]->get("continent");
            if (cc && rv_streq(cc, "america") != S.american) continue;
            /* each note once, while there are others to choose */
            bool used = false;
            for (int j = 0; j < S.nnote && pass == 0; ++j) used = used || S.note[j].rec == rs[i];
            if (!used) cand[k++] = rs[i];
        }
    if (!k) return -1;
    Note &nt = S.note[S.nnote];
    rv_memset(&nt, 0, sizeof nt);
    nt.rec = cand[R.below(k)];
    nt.step = (short)step;
    nt.author = -1;
    nt.seed = R.next();
    if (code) rv_strcpy(nt.code, code, sizeof nt.code);
    nt.spot = spot; nt.spotm = spotm; nt.place = place; nt.item = item; nt.seq = seq;
    int ni = S.nnote++;
    int t = note_thing(ni, needed);
    if (t < 0) return -1;
    Ctx nc = c;
    nc.depth = rv_max(c.depth + 1, max_depth);   /* clues are found, not won */
    if (needed) {
        int s = obtain(t, nc);
        if (step >= 0 && s >= 0) add_pre(step, s);
    } else {
        obtain(t, nc);
    }
    return t;
}

const char *hs_place_name(int h)
{
    int p = W.hs[h].place;
    return p >= 0 ? W.place[p].name : S.island;
}

/* under a roof: in a building's roofed room, not a yard */
bool roofed_at(V3 p)
{
    int sec = -1;
    int b = W.inside(p + v3(0, 0.05f, 0), AREA_ISLAND, &sec);
    return b >= 0 && sec >= 0 && !W.bld[b].sec[sec].roofless;
}

/* papers: letters, diaries, books, which are kept on desks and in drawers */
bool thing_paper(int t)
{
    int d = S.thing[t].def;
    return item_def(d).kind == IK_NOTE || item_tag(d, "paper") || item_tag(d, "book");
}

/* too long for a mantelpiece or a washstand */
bool thing_big(int t)
{
    int d = S.thing[t].def;
    return item_tag(d, "reach") || item_tag(d, "boat_part") || item_tag(d, "weapon") || item_tag(d, "force");
}

/* how likely it is kept indoors, rather than lost or thrown down outside */
float thing_indoors(int t)
{
    int d = S.thing[t].def;
    if (thing_paper(t)) return 0.9f;
    if (item_tag(d, "holy")) return 0.85f;
    if (item_def(d).kind == IK_FOOD) return 0.75f;
    if (item_tag(d, "herb") || item_tag(d, "flower")) return 0.3f;
    if (item_tag(d, "sea") || item_tag(d, "boat_part")) return 0.4f;
    return 0.7f;
}

bool item_room(V3 at)
{
    for (int i = 0; i < W.nhs; ++i)
        if (W.hs[i].kind == HS_ITEM && W.hs[i].area == AREA_ISLAND && dist(W.hs[i].pos - v3(0, 0.25f, 0), at) < 0.32f) return false;
    return true;
}

/* on a piece of furniture fit for the thing: indoors a desk, a table, a
 * dresser, a mantelpiece or an altar; outdoors a bench, a chest tomb, a
 * barrel or a crate. At the place, or (indoors) anywhere on the island. */
int surface_spot(int place, const Ctx &c, int thing, bool indoors)
{
    int def = S.thing[thing].def;
    bool paper = thing_paper(thing), big = thing_big(thing), holy = item_tag(def, "holy");
    /* first at the place; then, for a thing kept indoors, anywhere */
    for (int pass = 0; pass < (indoors ? 2 : 1); ++pass) {
        int cand[200], wt[200], n = 0, tot = 0;
        for (int i = 0; i < W.surfs.n && n < 200; ++i) {
            const Surface &u = W.surfs[i];
            if (u.area != AREA_ISLAND || (pass == 0) != (u.place == place)) continue;
            if (roofed_at(u.pos) != indoors) continue;
            if (!(u.flags & (paper ? SU_PAPER : SU_THINGS))) continue;
            if (big && (u.flags & SU_SMALL)) continue;
            int b = W.inside(u.pos + v3(0, 0.05f, 0), AREA_ISLAND);
            bool bad = false;
            for (int k = 0; k < c.nforbid; ++k) bad = bad || (b >= 0 && c.forbid[k] == b);
            if (bad) continue;
            int w = 2;
            if (holy && (u.flags & SU_HOLY)) w = 12;
            else if (u.prop == P_ALTAR || u.prop == P_LECTERN) w = paper ? 2 : 1;
            else if (paper && (u.prop == P_DESK || u.prop == P_TABLE)) w = 6;
            cand[n] = i;
            wt[n] = w;
            tot += w;
            ++n;
        }
        for (int tries = 0; tries < 10 && n; ++tries) {
            int k = R.below(tot), pick = 0;
            for (int i = 0; i < n; ++i) { k -= wt[i]; if (k < 0) { pick = i; break; } }
            const Surface &u = W.surfs[cand[pick]];
            float cs = rv_cos(u.yaw), sn = rv_sin(u.yaw);
            for (int j = 0; j < 4; ++j) {
                float a = R.f(-0.85f, 0.85f) * u.hx, b = R.f(-0.85f, 0.85f) * u.hz;
                V3 at = u.pos + v3(a * cs + b * sn, 0, -a * sn + b * cs);
                if (!item_room(at)) continue;
                int h = W.add_hotspot(HS_ITEM, at + v3(0, 0.25f, 0), 0.45f, 0.7f, thing_name(thing), u.place, AREA_ISLAND);
                if (h < 0) return -1;
                W.hs[h].building = (short)W.inside(at + v3(0, 0.05f, 0), AREA_ISLAND);
                /* squared to the furniture, more or less */
                W.hs[h].yaw = u.yaw + (R.chance(0.5f) ? RV_PI * 0.5f : 0) + R.f(-0.3f, 0.3f);
                used[h] = 1;
                return h;
            }
        }
    }
    return -1;
}

int open_ground(int place, const Ctx &c, int thing);

/* where to lay a thing at a place: most things where someone would have
 * left them, on a desk or a table or a shelf; some lost or thrown down
 * outside */
int ground_spot(int place, const Ctx &c, int thing)
{
    if (place < 0) return -1;
    int h = -1;
    bool want_in = R.chance(thing_indoors(thing));
    if (want_in) h = surface_spot(place, c, thing, true);
    if (h < 0 && R.chance(0.35f)) h = surface_spot(place, c, thing, false);
    if (h < 0) h = open_ground(place, c, thing);
    if (h < 0) h = surface_spot(place, c, thing, true);
    return h;
}

/* on the ground at a place, out of doors: lost, dropped or thrown away */
int open_ground(int place, const Ctx &c, int thing)
{
    if (place < 0) return -1;
    const Place &pl = W.place[place];
    /* beside something in it, or out in the open */
    int anchors[64], n = 0;
    for (int i = 0; i < W.nhs && n < 64; ++i) {
        const Hotspot &e = W.hs[i];
        if (e.place != place || e.area != AREA_ISLAND) continue;
        if (e.kind == HS_DOOR || e.kind == HS_STAIRS || e.kind == HS_WATER || e.kind == HS_BOAT || e.kind == HS_ITEM) continue;
        if (forbidden(c, i)) continue;
        anchors[n++] = i;
    }
    V3 at;
    int bld = -1;
    for (int tries = 0; tries < 12; ++tries) {
        if (n && R.chance(0.7f)) {
            const Hotspot &e = W.hs[anchors[R.below(n)]];
            V3 f = v3(rv_sin(e.yaw), 0, rv_cos(e.yaw));
            at = e.pos + f * (e.r + 0.6f) + v3(R.f(-0.6f, 0.6f), 0, R.f(-0.6f, 0.6f));
            bld = e.building;
        } else {
            float a = R.f(0, RV_TAU), d = R.f(1.5f, rv_max(3.0f, pl.r * 0.6f + 3.0f));
            V3 base = pl.entry;
            if (len(base) < 0.01f) base = pl.pos;
            at = base + v3(rv_cos(a) * d, 0, rv_sin(a) * d);
            bld = -1;
        }
        at.y = W.ground(at + v3(0, 1.5f, 0), AREA_ISLAND);
        if (W.T.height(at.x, at.z) < 0.4f && at.y < 0.6f) continue;
        if (roofed_at(at)) continue;
        if (W.blocked(at, 0.3f, AREA_ISLAND)) continue;
        bool crowded = false;
        for (int i = 0; i < W.nhs && !crowded; ++i)
            crowded = W.hs[i].kind == HS_ITEM && W.hs[i].area == AREA_ISLAND && dist2d(W.hs[i].pos, at) < 1.3f;
        if (crowded) continue;
        int h = W.add_hotspot(HS_ITEM, at + v3(0, 0.25f, 0), 0.45f, 0.7f, thing_name(thing), place, AREA_ISLAND);
        if (h < 0) return -1;
        (void)bld;
        W.hs[h].building = (short)W.inside(at, AREA_ISLAND);
        W.hs[h].yaw = R.f(0, RV_TAU);
        used[h] = 1;
        return h;
    }
    return -1;
}

int random_place(const Ctx &c)
{
    int cand[MAX_PLACES], n = 0;
    for (int i = 0; i < W.nplace; ++i) {
        const Place &p = W.place[i];
        if (!p.placed || p.r <= 0) continue;
        if (rv_streq(p.type, "docks") && R.chance(0.7f)) continue;
        bool bad = false;
        for (int k = 0; k < c.nforbid; ++k) bad = bad || (p.building >= 0 && p.building == c.forbid[k]);
        if (!bad) cand[n++] = i;
    }
    return n ? cand[R.below(n)] : -1;
}

/* ---- the templates ---- */

int t_found(int thing, Ctx c)
{
    /* a paper is as likely put away in a drawer as left out */
    if (thing_paper(thing) && R.chance(0.4f)) {
        static const char *const DRAWERS[] = {"desk", "dresser", "cabinet", "wardrobe", "sea_chest", "smugglers_chest"};
        int h = pick_hs(c, HS_CONTAINER, DRAWERS, RV_COUNT(DRAWERS), true, true);
        if (h >= 0) {
            used[h] = 1;
            put_in(thing, h);
            int s = new_step(T_HIDDEN, c, thing, h);
            gate(s, h, c);
            return s;
        }
    }
    for (int tries = 0; tries < 6; ++tries) {
        int h = ground_spot(random_place(c), c, thing);
        if (h < 0) continue;
        put_in(thing, h);
        int s = new_step(T_FOUND, c, thing, h);
        gate(s, h, c);
        return s;
    }
    return -1;
}

int t_hidden(int thing, Ctx c)
{
    int h = pick_hs(c, HS_SPOT, 0, 0, true, false);
    if (h < 0) return -1;
    W.hs[h].flags |= HF_HIDDEN * 0;
    put_in(thing, h);
    int s = new_step(T_HIDDEN, c, thing, h);
    gate(s, h, c);
    if (S.ng.difficulty > 0 || R.chance(0.5f)) {
        const Rec *sp = db_rec("spot", W.hs[h].sub ? W.hs[h].sub : "");
        const char *spot = sp ? text_frame(sp->pick("name", R), 0) : W.hs[h].name;
        const char *spotm = sp ? sp->pick("metaphor", R) : "where no one looks";
        S.step[s].clue = (short)clue_note("clue_spot", s, c, 0, g_world.dup(spot), spotm, hs_place_name(h),
                                          thing_name(thing), 0, false);
    }
    return s;
}

int t_container_key(int thing, Ctx c)
{
    static const char *const no[] = {"jars"};
    (void)no;
    int h = pick_hs(c, HS_CONTAINER, 0, 0, true, false);
    if (h < 0) return -1;
    int kd = key_for(-1, h);
    if (kd < 0) return -1;
    put_in(thing, h);
    int s = new_step(T_CONTAINER_KEY, c, thing, h);
    gate(s, h, c);
    int key = new_thing(kd, true);
    W.hs[h].lock = LK_KEY;
    W.hs[h].key = (short)key;
    S.step[s].need = (short)key;
    Ctx kc = c;
    kc.depth++;
    kc.parent = (short)s;
    obtain(key, kc);
    return s;
}

/* a portrait hanging in the same building and area as hotspot h, free for a
 * clue, or -1 */
int portrait_near(int h)
{
    const Hotspot &e = W.hs[h];
    if (e.building < 0) return -1;
    int cand[16], n = 0;
    for (int i = 0; i < W.nhs && n < 16; ++i) {
        const Hotspot &p = W.hs[i];
        if (p.prop != P_PAINTING || p.building != e.building || p.area != e.area || used[i] || clue_sitter[i] >= 0) continue;
        int kind;
        float w, ht;
        painting_shape(p.seed, &kind, &w, &ht);
        if (kind == PK_PORTRAIT) cand[n++] = i;
    }
    return n ? cand[R.below(n)] : -1;
}

/* someone to have sat for a portrait whose year is a code, and that year */
int clue_sitter_pick(int *year)
{
    int cand[24], n = 0;
    if (S.role_person[R_FOUNDER] >= 0) cand[n++] = 1000 + S.role_person[R_FOUNDER];
    for (int i = 0; i < S.nnpc && n < 24; ++i)
        if (S.npc[i].state == NS_GHOST && S.npc[i].p.born > 1000) cand[n++] = i;
    for (int i = 0; i < S.nperson && n < 24; ++i) {
        const Person &p = S.person[i];
        if (p.died && p.died - p.born >= 20 && p.born > 1000 && i != S.role_person[R_FOUNDER]) cand[n++] = 1000 + i;
    }
    if (!n) return -1;
    int pick = cand[R.below(n)];
    const Person &p = pick >= 1000 ? S.person[pick - 1000] : S.npc[pick].p;
    int last = p.died ? p.died : S.year - 1;
    int y0 = p.born + 18, y1 = rv_min(last, p.born + 60);
    if (y1 < y0) y1 = y0;
    *year = rv_clamp(R.range(y0, y1), 1000, 9999);
    return pick;
}

int t_container_code(int thing, Ctx c)
{
    int h = pick_hs(c, HS_CONTAINER, 0, 0, true, false);
    if (h < 0) return -1;
    put_in(thing, h);
    int s = new_step(T_CONTAINER_CODE, c, thing, h);
    gate(s, h, c);
    Step &st = S.step[s];
    int nd = S.ng.difficulty == 0 ? 3 : 4;
    /* a portrait in the same house may keep the number: the year it was
     * painted, on its plate */
    int ph = nd == 4 && R.chance(0.6f) ? portrait_near(h) : -1;
    int year = 0, sit = ph >= 0 ? clue_sitter_pick(&year) : -1;
    if (ph >= 0 && sit >= 0) {
        rv_fmt(st.code, sizeof st.code, "%d", year);
        W.hs[h].lock = LK_CODE;
        rv_strcpy(W.hs[h].code, st.code, sizeof W.hs[h].code);
        st.clue_hs = (short)ph;
        clue_sitter[ph] = (short)sit;
        return s;
    }
    for (int i = 0; i < nd; ++i) st.code[i] = (char)('0' + (i == 0 ? R.range(1, 9) : R.below(10)));
    st.code[nd] = 0;
    W.hs[h].lock = LK_CODE;
    rv_strcpy(W.hs[h].code, st.code, sizeof W.hs[h].code);
    Ctx nc = c;
    nc.parent = (short)s;
    st.clue = (short)clue_note("clue_code", s, nc, st.code, 0, 0, hs_place_name(h), W.hs[h].name, 0, true);
    if (S.step[s].clue < 0) return -1;
    return s;
}

int t_door_key(int thing, Ctx c)
{
    /* a building with a door, not yet locked, with somewhere inside */
    int cand[MAX_BUILDINGS], n = 0;
    for (int b = 0; b < W.nbld; ++b) {
        if (bld_gate[b] >= 0) continue;
        bool bad = false;
        for (int k = 0; k < c.nforbid; ++k) bad = bad || c.forbid[k] == b;
        if (bad) continue;
        bool door = false, inner = false;
        for (int i = 0; i < W.nhs; ++i) {
            const Hotspot &e = W.hs[i];
            if (e.building != b || e.area != AREA_ISLAND) continue;
            if (e.kind == HS_DOOR && e.door >= 0 && !W.door[e.door].gate && e.lock == LK_NONE) door = true;
            if (!used[i] && e.lock == LK_NONE && (e.kind == HS_CONTAINER || e.kind == HS_SPOT)) inner = true;
        }
        /* the escape's own shed is never locked away from the helper */
        if (door && inner && !rv_streq(W.place[W.bld[b].place].type, "docks")) cand[n++] = b;
    }
    if (!n) return -1;
    int b = cand[R.below(n)];
    int inner[64], ni = 0;
    for (int i = 0; i < W.nhs && ni < 64; ++i) {
        const Hotspot &e = W.hs[i];
        if (e.building == b && e.area == AREA_ISLAND && !used[i] && e.lock == LK_NONE && (e.kind == HS_CONTAINER || e.kind == HS_SPOT))
            inner[ni++] = i;
    }
    int h = inner[R.below(ni)];
    int kd = key_for(b, -1);
    if (kd < 0) return -1;
    put_in(thing, h);
    int s = new_step(T_DOOR_KEY, c, thing, h);
    int key = new_thing(kd, true);
    S.step[s].need = (short)key;
    int door_hs = -1;
    for (int i = 0; i < W.nhs; ++i) {
        Hotspot &e = W.hs[i];
        if (e.building == b && e.kind == HS_DOOR && e.area == AREA_ISLAND) {
            e.lock = LK_KEY;
            e.key = (short)key;
            if (door_hs < 0) door_hs = i;
        }
    }
    S.step[s].clue_hs = (short)door_hs;
    /* everything already in it waits on the door */
    for (int k = 0; k < S.nstep; ++k)
        if (k != s && S.step[k].hs >= 0 && gate_bld(S.step[k].hs) == b) add_pre(k, s);
    bld_gate[b] = (short)s;
    Ctx kc = c;
    kc.depth++;
    kc.parent = (short)s;
    if (kc.nforbid < 8) kc.forbid[kc.nforbid++] = (short)b;
    obtain(key, kc);
    return s;
}

int t_tool_lock(int tmpl, int thing, Ctx c, int kind, const char *const *subs, int nsubs, int lock, const char *verb)
{
    int h = pick_hs(c, kind, subs, nsubs, true, lock != LK_DIG);
    if (h < 0) return -1;
    Ctx tc = c;
    tc.depth++;
    put_in(thing, h);
    int s = new_step(tmpl, c, thing, h);
    gate(s, h, c);
    W.hs[h].lock = (u8)lock;
    tc.parent = (short)s;
    int tool = tool_for(verb, tc);
    if (tool < 0) return -1;
    S.step[s].need = (short)tool;
    return s;
}

int t_dark(int thing, Ctx c)
{
    if (c.no_dark || light_thing < 0) return -1;
    int cand[64], n = 0;
    for (int i = 0; i < W.nhs && n < 64; ++i) {
        const Hotspot &e = W.hs[i];
        if (e.area == AREA_ISLAND || !W.area[e.area].dark || used[i] || e.lock != LK_NONE) continue;
        if (e.kind != HS_SPOT && e.kind != HS_CONTAINER && e.kind != HS_GRAVE) continue;
        if (forbidden(c, i)) continue;
        cand[n++] = i;
    }
    if (!n) return -1;
    int h = cand[R.below(n)];
    put_in(thing, h);
    int s = new_step(T_DARK, c, thing, h);
    if (W.hs[h].kind == HS_GRAVE) W.hs[h].lock = LK_NONE;
    gate(s, h, c);
    return s;
}

int t_combine(int thing, Ctx c)
{
    int a, b, keep;
    if (!item_recipe(S.thing[thing].def, &a, &b, &keep)) return -1;
    int s = new_step(T_COMBINE, c, thing, -1);
    Ctx ic = c;
    ic.depth++;
    ic.parent = (short)s;
    int ta = -1, tb = -1;
    /* a tool already in hand serves */
    for (int t = 0; t < S.nthing; ++t) {
        if (S.thing[t].def == a && S.thing[t].step >= 0 && ta < 0 && keep == a) ta = t;
        if (S.thing[t].def == b && S.thing[t].step >= 0 && tb < 0 && keep == b) tb = t;
    }
    if (ta < 0) { ta = new_thing(a, true); obtain(ta, ic); }
    if (tb < 0) { tb = new_thing(b, true); obtain(tb, ic); }
    S.step[s].need = (short)ta;
    S.step[s].need2 = (short)tb;
    return s;
}

int free_npc(bool ghost, bool living)
{
    int cand[MAX_NPCS], n = 0;
    for (int i = 0; i < S.nnpc; ++i) {
        const Npc &np = S.npc[i];
        if (np.gives >= 0 || np.want >= 0 || np.step >= 0) continue;
        if (np.role == R_LOVER || np.role == R_HELPER || np.visitor) continue;
        if (np.place < 0) continue;
        bool g = np.state == NS_GHOST;
        if ((g && !ghost) || (!g && !living)) continue;
        if (np.area != AREA_ISLAND) continue;
        cand[n++] = i;
    }
    return n ? cand[R.below(n)] : -1;
}

int t_npc_give(int tmpl, int thing, Ctx c)
{
    bool ghost = tmpl == T_GIVE_GHOST;
    int ni = free_npc(ghost, !ghost);
    if (ni < 0) return -1;
    Npc &np = S.npc[ni];
    int s = new_step(tmpl, c, thing, -1);
    S.step[s].npc = (short)ni;
    np.step = (short)s;
    np.gives = (short)thing;
    if (thing >= 0) { S.thing[thing].where = IN_NPC; S.thing[thing].at = (short)ni; }
    Ctx wc = c;
    wc.depth++;
    wc.parent = (short)s;
    int wd = -1;
    if (tmpl == T_TRADE) {
        wd = def_with(0, 0, IK_GIFT);
        if (R.chance(0.3f)) { int f = def_with(0, 0, IK_FOOD); if (f >= 0) wd = f; }
    } else if (tmpl == T_PAY) {
        wd = def_with("pay", 0, -1);
    } else if (tmpl == T_GIVE_GHOST) {
        wd = def_with(0, "ghost_gift", -1);
    }
    if (tmpl == T_PERSUADE) return s;
    if (tmpl == T_RIDDLE) {
        const Rec *const *rs;
        int n = db_recs("riddle", &rs);
        if (n) np.riddle = S.step[s].riddle = (short)R.below(n);
        return s;
    }
    if (wd < 0) return -1;
    np.want = (short)wd;
    int wt = new_thing(wd, true);
    S.step[s].need = (short)wt;
    obtain(wt, wc);
    return s;
}

int t_sequence(int thing, Ctx c)
{
    /* the stones of a circle, or a mechanism that takes a sequence */
    static const char *const MECH[] = {"organ", "piano", "clock", "bells", "sundial"};
    int altar = -1, h = -1;
    for (int i = 0; i < W.nhs; ++i) {
        const Hotspot &e = W.hs[i];
        if (e.kind == HS_ALTAR && e.sub && rv_streq(e.sub, "stones") && !used[i] && !forbidden(c, i)) altar = i;
    }
    Step tmp;
    rv_memset(&tmp, 0, sizeof tmp);
    const char *seq = 0;
    char code[12];
    if (altar >= 0 && R.chance(0.6f)) {
        int nstones = 0;
        for (int i = 0; i < W.nhs; ++i)
            if (W.hs[i].kind == HS_MECH && W.hs[i].place == W.hs[altar].place && W.hs[i].sub && rv_streq(W.hs[i].sub, "stone")) ++nstones;
        if (nstones < 3) altar = -1;
        else {
            int len = S.ng.difficulty == 0 ? 3 : 4;
            static const char *const ORD[] = {"first", "second", "third", "fourth", "fifth", "sixth"};
            char words[128];
            words[0] = 0;
            for (int i = 0; i < len; ++i) {
                int k = R.below(rv_min(6, nstones));
                if (i > 0 && code[i - 1] == '1' + k) k = (k + 1) % rv_min(6, nstones);
                code[i] = (char)('1' + k);
                rv_strcat(words, i ? (i == len - 1 ? " and then the " : ", the ") : "the ", sizeof words);
                rv_strcat(words, ORD[k], sizeof words);
            }
            code[len] = 0;
            seq = g_world.dup(words);
            h = altar;
        }
    }
    if (h < 0) {
        h = pick_hs(c, HS_MECH, MECH, RV_COUNT(MECH), true, false);
        if (h < 0) return -1;
        const char *sub = W.hs[h].sub;
        if (rv_streq(sub, "organ") || rv_streq(sub, "piano")) {
            static const char *const WORDS[] = {"cage", "face", "bead", "dead", "fade", "deaf", "babe", "bade", "egg", "add",
                                                "dab", "beef", "cafe", "gage", "aged", "faced"};
            const char *w = WORDS[R.below(RV_COUNT(WORDS))];
            int k = 0;
            for (; w[k] && k < 8; ++k) code[k] = (char)rv_toupper(w[k]);
            code[k] = 0;
            seq = g_world.fmt("the notes that spell '%s'", w);
        } else if (rv_streq(sub, "clock") || rv_streq(sub, "sundial")) {
            int hh = R.range(1, 12), mm = R.below(4) * 15;
            rv_fmt(code, sizeof code, "%02d%02d", hh, mm);
            static const char *const HN[] = {"twelve", "one", "two", "three", "four", "five", "six", "seven", "eight",
                                             "nine", "ten", "eleven", "twelve"};
            seq = mm == 0 ? g_world.fmt("%s o'clock", HN[hh]) : mm == 15 ? g_world.fmt("a quarter past %s", HN[hh])
                : mm == 30 ? g_world.fmt("half past %s", HN[hh]) : g_world.fmt("a quarter to %s", HN[hh % 12 + 1]);
            if (mm == 45) rv_fmt(code, sizeof code, "%02d%02d", hh, mm);
        } else {
            int len = S.ng.difficulty == 0 ? 3 : 4;
            char words[64];
            words[0] = 0;
            for (int i = 0; i < len; ++i) {
                code[i] = (char)('1' + R.below(6));
                char d[4] = {code[i], 0, 0, 0};
                rv_strcat(words, i ? "-" : "", sizeof words);
                rv_strcat(words, d, sizeof words);
            }
            code[len] = 0;
            seq = g_world.fmt("the bells rung %s", words);
        }
    }
    put_in(thing, h);
    int s = new_step(T_SEQUENCE, c, thing, h);
    gate(s, h, c);
    rv_strcpy(S.step[s].code, code, sizeof S.step[s].code);
    W.hs[h].lock = LK_SEQ;
    rv_strcpy(W.hs[h].code, code, sizeof W.hs[h].code);
    Ctx nc = c;
    nc.parent = (short)s;
    S.step[s].clue = (short)clue_note("clue_sequence", s, nc, code, 0, 0, hs_place_name(h), W.hs[h].name, seq, true);
    if (S.step[s].clue < 0) return -1;
    return s;
}

int t_riddle_lock(int thing, Ctx c)
{
    int h = pick_hs(c, HS_CONTAINER, 0, 0, true, false);
    if (h < 0) return -1;
    const Rec *const *rs;
    int n = db_recs("riddle", &rs);
    if (!n) return -1;
    put_in(thing, h);
    int s = new_step(T_RIDDLE, c, thing, h);
    gate(s, h, c);
    S.step[s].riddle = (short)R.below(n);
    W.hs[h].lock = LK_RIDDLE;
    return s;
}

int t_fill(int thing, Ctx c)
{
    if (!item_tag(S.thing[thing].def, "liquid")) return -1;
    bool holy = item_tag(S.thing[thing].def, "holy");
    static const char *const HOLY[] = {"holy", "font"};
    share_ok = true;    /* a spring serves many fillings, but nothing else */
    int h = pick_hs(c, HS_WATER, holy ? HOLY : 0, holy ? 2 : 0, true, false);
    share_ok = false;
    if (h < 0) return -1;
    int s = new_step(T_FILL, c, thing, h);
    used[h] = 2;
    gate(s, h, c);
    Ctx tc = c;
    tc.depth++;
    tc.parent = (short)s;
    int d = def_with("fill", 0, -1);
    if (d < 0) return -1;
    int v = new_thing(d, true);
    S.step[s].need = (short)v;
    obtain(v, tc);
    return s;
}

int obtain(int thing, Ctx c)
{
    if (thing < 0) return -1;
    if (S.thing[thing].step >= 0) return S.thing[thing].step;
    int def = S.thing[thing].def;
    int a, b, keep;
    bool recipe = item_recipe(def, &a, &b, &keep);
    bool deep = c.depth >= max_depth;
    struct Opt { int t; int w; };
    Opt opts[24];
    int no = 0;
    int d = S.ng.difficulty;
#define OPT(tt, ww) do { if ((ww) > 0) { opts[no].t = (tt); opts[no].w = (ww); ++no; } } while (0)
    if (recipe && c.depth < max_depth + 1) OPT(T_COMBINE, 12);
    if (item_tag(def, "liquid")) OPT(T_FILL, 10);
    OPT(T_FOUND, deep ? 6 : (d == 0 ? 4 : 2));
    OPT(T_HIDDEN, deep ? 5 : 3);
    if (!deep) {
        OPT(T_CONTAINER_KEY, 3);
        OPT(T_CONTAINER_CODE, 2 + d);
        OPT(T_DOOR_KEY, 2);
        OPT(T_FORCE, 2);
        OPT(T_DIG, 2);
        OPT(T_DARK, 2);
        OPT(T_TRADE, 2);
        OPT(T_PAY, 1);
        OPT(T_PERSUADE, 1);
        OPT(T_FISH, 1);
        OPT(T_REACH, 1);
        OPT(T_CUT, 1);
        OPT(T_BURN, 1);
        OPT(T_SEQUENCE, 1 + (d > 0));
        OPT(T_RIDDLE, 1);
        OPT(T_GIVE_GHOST, 2);
    }
#undef OPT
    for (int tries = 0; tries < 12 && no > 0; ++tries) {
        int tot = 0;
        for (int i = 0; i < no; ++i) tot += opts[i].w;
        int k = R.below(tot), pick = 0;
        for (int i = 0; i < no; ++i) { k -= opts[i].w; if (k < 0) { pick = i; break; } }
        int t = opts[pick].t;
        opts[pick] = opts[--no];
        static const char *const DIGS[] = {"headstone", "celtic_cross", "grave_mound", "obelisk", "statue_base", "grave"};
        static const char *const HIGH[] = {"bell_frame", "rafter", "birds_nest", "chimney", "organ_pipe"};
        static const char *const OUTS[] = {"hollow_tree", "beehive", "rabbit_hole", "drain", "boat_hull", "lobster_pot", "loose_stone"};
        int s = -1;
        int mark_steps = S.nstep, mark_things = S.nthing;
        switch (t) {
        case T_FOUND: s = t_found(thing, c); break;
        case T_HIDDEN: s = t_hidden(thing, c); break;
        case T_CONTAINER_KEY: s = t_container_key(thing, c); break;
        case T_CONTAINER_CODE: s = t_container_code(thing, c); break;
        case T_DOOR_KEY: s = t_door_key(thing, c); break;
        case T_FORCE: s = t_tool_lock(T_FORCE, thing, c, HS_CONTAINER, 0, 0, LK_FORCE, "force"); break;
        case T_DIG: s = t_tool_lock(T_DIG, thing, c, HS_GRAVE, DIGS, RV_COUNT(DIGS), LK_DIG, "dig"); break;
        case T_DARK: s = t_dark(thing, c); break;
        case T_COMBINE: s = t_combine(thing, c); break;
        case T_TRADE: case T_PAY: case T_PERSUADE: case T_GIVE_GHOST: s = t_npc_give(t, thing, c); break;
        case T_FISH: s = t_tool_lock(T_FISH, thing, c, HS_WATER, 0, 0, LK_FISH, "fish"); break;
        case T_REACH: s = t_tool_lock(T_REACH, thing, c, HS_SPOT, HIGH, RV_COUNT(HIGH), LK_REACH, "reach"); break;
        case T_CUT: s = t_tool_lock(T_CUT, thing, c, HS_SPOT, OUTS, RV_COUNT(OUTS), LK_CUT, "cut"); break;
        case T_BURN: s = t_tool_lock(T_BURN, thing, c, HS_SPOT, OUTS, RV_COUNT(OUTS), LK_BURN, "burn"); break;
        case T_SEQUENCE: s = t_sequence(thing, c); break;
        case T_RIDDLE: s = R.chance(0.5f) ? t_riddle_lock(thing, c) : t_npc_give(T_RIDDLE, thing, c); break;
        case T_FILL: s = t_fill(thing, c); break;
        default: break;
        }
        if (s >= 0) return s;
        /* undo what a failed template began (things and steps are only added) */
        if (S.nstep > mark_steps || S.nthing > mark_things) {
            /* leave them: they are harmless orphans unless they hold the thing */
            if (S.thing[thing].step >= 0) return S.thing[thing].step;
        }
    }
    /* last resort: lying somewhere */
    int s = t_found(thing, c);
    if (s < 0) {
        int h = ground_spot(W.find_place("docks") >= 0 ? W.find_place("docks") : 0, c, thing);
        if (h >= 0) { put_in(thing, h); s = new_step(T_FOUND, c, thing, h); }
    }
    return s;
}

/* ------------------------------------------------------------- goals */

int vehicle_hs()
{
    for (int i = 0; i < W.nhs; ++i)
        if ((W.hs[i].flags & HF_STORY) && (W.hs[i].kind == HS_BOAT || W.hs[i].kind == HS_FIRE) && W.hs[i].sub &&
            rv_streq(W.hs[i].sub, S.escape->id))
            return i;
    return -1;
}

Ctx root_ctx(int goal)
{
    Ctx c;
    rv_memset(&c, 0, sizeof c);
    c.goal = goal;
    c.parent = -1;
    return c;
}

int add_goal(int kind, const char *ending)
{
    if (S.ngoal >= MAX_GOALS) return -1;
    Goal &g = S.goal[S.ngoal];
    rv_memset(&g, 0, sizeof g);
    g.kind = (u8)kind;
    g.final_step = -1;
    g.ending = ending;
    return S.ngoal++;
}

void goal_root(int g, int s)
{
    if (g < 0 || s < 0) return;
    Goal &G = S.goal[g];
    if (G.nroot < 8) G.root[G.nroot++] = (short)s;
}

bool theme_ending(const char *e) { return rv_word_in(S.theme->get_def("endings", "escape"), e); }

void make_escape()
{
    int g = add_goal(G_ESCAPE, "escape");
    int vh = vehicle_hs();
    if (vh < 0) { rv_log("story: no escape vehicle"); return; }
    int nparts = 2 + S.ng.difficulty;
    int defs[16], nd = 0;
    for (int i = 0; i < item_count() && nd < 16; ++i)
        if (item_tag(i, "boat_part") && item_tag(i, S.escape->id)) defs[nd++] = i;
    R.shuffle(defs, nd);
    Ctx c = root_ctx(g);
    short asm_steps[8];
    int na = 0;
    for (int i = 0; i < nparts && i < nd; ++i) {
        int t = new_thing(defs[i], true);
        Ctx ac = c;
        int a = new_step(T_ASSEMBLE, ac, -1, vh);
        S.step[a].need = (short)t;
        ac.parent = (short)a;
        obtain(t, ac);
        goal_root(g, a);
        asm_steps[na++] = (short)a;
    }
    used[vh] = 0;
    /* the helper must be willing */
    Npc *h = role_npc(R_HELPER);
    int hs_step = -1;
    if (h) {
        hs_step = new_step(T_PERSUADE, c, -1, -1);
        S.step[hs_step].npc = S.role[R_HELPER];
        S.step[hs_step].points = 10;
        h->step = (short)hs_step;
        goal_root(g, hs_step);
    }
    /* and off */
    int f = new_step(T_SIGNAL, c, -1, vh);
    for (int i = 0; i < na; ++i) add_pre(f, asm_steps[i]);
    if (hs_step >= 0) add_pre(f, hs_step);
    const char *e = S.escape->id;
    if (rv_streq(e, "signal") || rv_streq(e, "balloon") || rv_streq(e, "steam_launch")) {
        Ctx fc = c;
        fc.parent = (short)f;
        int fire = tool_for("light", fc);
        if (fire >= 0) S.step[f].need = (short)fire;
    }
    S.goal[g].final_step = (short)f;
}

void make_lover()
{
    Npc *lv = role_npc(R_LOVER);
    if (!lv) return;
    bool ghost = lv->state == NS_GHOST;
    const char *lstate = S.theme->get_def("lover", "none");
    const char *ending = ghost ? (theme_ending("reunion") ? "reunion" : theme_ending("release") ? "release" : 0)
                               : (theme_ending("escape_with") ? "escape_with" : 0);
    if (!ending && !theme_ending("resurrection")) return;
    int g = add_goal(G_LOVER, ending ? ending : "escape_with");
    Ctx c = root_ctx(g);
    int li = S.role[R_LOVER];
    if (ghost) {
        /* bring the keepsake to the grave, and the ghost comes */
        int gh = S.lover_grave;
        if (gh < 0) gh = pick_hs(c, HS_GRAVE, 0, 0, true, true);
        if (gh < 0) gh = pick_hs(c, HS_ALTAR, 0, 0, true, true);
        int d = def_pref("wedding_ring engagement_ring locket locket_hair lock_of_hair bridal_veil miniature love_letters pressed_flower music_box_playing dance_card glove");
        if (d < 0) d = def_with(0, "ghost_gift", -1);
        if (gh < 0 || d < 0) return;
        int t = new_thing(d, true);
        int s = new_step(T_SUMMON, c, -1, gh);
        used[gh] = 1;
        S.step[s].need = (short)t;
        S.step[s].npc = (short)li;
        gate(s, gh, c);
        Ctx kc = c;
        kc.parent = (short)s;
        kc.depth = 0;
        obtain(t, kc);
        lv->init_flags |= NF_HIDDEN;
        goal_root(g, s);
        S.goal[g].final_step = (short)s;
    } else {
        int s;
        if (rv_streq(lstate, "cursed")) {
            /* a cure, given to the beloved */
            int d = def_pref("herb_posy holy_water witch_bottle_sealed mandrake_powder hag_stone dagger_blessed");
            if (d < 0) d = def_with(0, "herb", -1);
            if (d < 0) d = def_with(0, "holy", -1);
            int t = new_thing(d, true);
            s = new_step(T_GIVE_GHOST, c, -1, -1);
            S.step[s].npc = (short)li;
            S.step[s].need = (short)t;
            lv->want = (short)d;
            Ctx kc = c;
            kc.parent = (short)s;
            obtain(t, kc);
        } else {
            s = new_step(T_PERSUADE, c, -1, -1);
            S.step[s].npc = (short)li;
            S.step[s].points = 40;
        }
        lv->step = (short)s;
        goal_root(g, s);
        S.goal[g].final_step = (short)s;
    }
}

void make_resurrection()
{
    Npc *lv = role_npc(R_LOVER);
    if (!lv || !theme_ending("resurrection")) return;
    int g = add_goal(G_RESURRECT, "resurrection");
    Ctx c = root_ctx(g);
    static const char *const ALT[] = {"stones", "under_altar", "fairy", "tomb"};
    int altar = pick_hs(c, HS_ALTAR, ALT, 3, false, false);
    if (altar < 0) altar = pick_hs(c, HS_ALTAR, 0, 0, false, false);
    if (altar < 0) return;
    int s = new_step(T_SUMMON, c, -1, altar);
    S.step[s].npc = S.role[R_LOVER];
    S.step[s].points = 60;
    gate(s, altar, c);
    Ctx kc = c;
    kc.parent = (short)s;
    const char *tags[3] = {"necro", "galvanic", "bone"};
    int need[2] = {-1, -1};
    int k = 0;
    for (int i = 0; i < 3 && k < 2; ++i) {
        int d = def_with(0, tags[(i + R.below(3)) % 3], -1);
        if (d < 0) continue;
        if (k == 1 && S.thing[need[0]].def == d) continue;
        need[k] = new_thing(d, true);
        obtain(need[k], kc);
        ++k;
    }
    S.step[s].need = (short)need[0];
    S.step[s].need2 = (short)need[1];
    goal_root(g, s);
    S.goal[g].final_step = (short)s;
}

void make_rest()
{
    if (!theme_ending("rest")) return;
    int g = add_goal(G_REST, "rest");
    Ctx c = root_ctx(g);
    static const char *const ALT[] = {"under_altar"};
    int altar = pick_hs(c, HS_ALTAR, ALT, 1, false, false);
    if (altar < 0) altar = pick_hs(c, HS_GRAVE, 0, 0, false, true);
    if (altar < 0) return;
    int s = new_step(T_SUMMON, c, -1, altar);
    S.step[s].points = 50;
    gate(s, altar, c);
    Ctx kc = c;
    kc.parent = (short)s;
    int bd = def_pref("skull bone_dust relic");
    if (bd < 0) bd = def_with(0, "bone", -1);
    int hd = def_pref("holy_water bible rosary crucifix wafer");
    if (hd < 0) hd = def_with(0, "holy", -1);
    if (bd >= 0) { int t = new_thing(bd, true); S.step[s].need = (short)t; obtain(t, kc); }
    if (hd >= 0) { int t = new_thing(hd, true); S.step[s].need2 = (short)t; obtain(t, kc); }
    int ghost = S.role[R_GHOST] >= 0 ? S.role[R_GHOST] : S.role[R_LOVER];
    S.step[s].npc = (short)ghost;
    goal_root(g, s);
    S.goal[g].final_step = (short)s;
}

void make_bargain()
{
    if (!theme_ending("bargain")) return;
    int who = S.role[R_WITCH] >= 0 ? S.role[R_WITCH] : S.role[R_VILLAIN];
    if (who < 0) return;
    Npc &np = S.npc[who];
    if (np.want >= 0 || np.gives >= 0) return;
    int g = add_goal(G_BARGAIN, "bargain");
    Ctx c = root_ctx(g);
    int d = def_pref("lock_of_hair wedding_ring death_mask locket_hair mourning_brooch bridal_veil grimoire_complete skull love_letters");
    if (d < 0) d = def_with(0, "love", -1);
    if (d < 0) d = def_with(0, 0, IK_TREASURE);
    if (d < 0) return;
    int t = new_thing(d, true);
    int s = new_step(T_TRADE, c, -1, -1);
    S.step[s].npc = (short)who;
    S.step[s].need = (short)t;
    S.step[s].points = 30;
    np.want = (short)d;
    np.step = (short)s;
    Ctx kc = c;
    kc.parent = (short)s;
    obtain(t, kc);
    goal_root(g, s);
    S.goal[g].final_step = (short)s;
}

void make_keeper()
{
    if (!theme_ending("keeper")) return;
    int who = S.role[R_ELDER];
    if (who < 0) return;
    int g = add_goal(G_KEEPER, "keeper");
    Ctx c = root_ctx(g);
    int s = new_step(T_PERSUADE, c, -1, -1);
    S.step[s].npc = (short)who;
    S.step[s].points = 40;
    if (S.npc[who].step < 0) S.npc[who].step = (short)s;
    goal_root(g, s);
    S.goal[g].final_step = (short)s;
}

/* -------------------------------------------------- the optional finds */

void scatter_finds()
{
    Ctx c = root_ctx(0);
    c.depth = 99;
    c.goal = 0xff;
    int n = 10 + S.ng.size * 5 + R.below(4);
    for (int i = 0; i < n; ++i) {
        int d = def_with(0, 0, R.chance(0.3f) ? IK_TREASURE : IK_TRINKET);
        if (d < 0) break;
        int t = new_thing(d, false);
        if (t < 0) break;
        /* in a spot, a grave, a box, or on the ground */
        int h = -1;
        int roll = R.below(4);
        if (roll == 0) h = pick_hs(c, HS_SPOT, 0, 0, false, false);
        else if (roll == 1) { h = pick_hs(c, HS_GRAVE, 0, 0, false, true); if (h >= 0 && W.hs[h].lock == LK_NONE) W.hs[h].lock = LK_DIG; }
        else if (roll == 2) h = pick_hs(c, HS_CONTAINER, 0, 0, false, false);
        if (h < 0) h = ground_spot(random_place(c), c, t);
        if (h < 0) continue;
        used[h] = 1;
        put_in(t, h);
    }
    /* a weapon or two about the place: a poker by a hearth, a boathook in
     * a shed, a sabre on a wall, for anyone who will not use their fists */
    int nwpn = 1 + R.below(2);
    for (int i = 0; i < nwpn; ++i) {
        int d = def_with(0, "weapon", IK_WEAPON);
        if (d < 0) break;
        int t = new_thing(d, false);
        if (t < 0) break;
        int h = pick_hs(c, R.chance(0.6f) ? HS_CONTAINER : HS_SPOT, 0, 0, false, false);
        if (h < 0) h = ground_spot(random_place(c), c, t);
        if (h < 0) continue;
        used[h] = 1;
        put_in(t, h);
    }
    /* a hand-glass on a dressing table, where the house keeps looking-glasses */
    int hand = item_by_id("hand_mirror");
    for (int i = 0; i < S.nthing && hand >= 0; ++i)
        if (S.thing[i].def == hand) hand = -1;
    if (W.nmirror > 0 && hand >= 0 && R.chance(0.75f)) {
        int d = hand;
        int h = -1;
        for (int i = 0; i < W.nhs && h < 0; ++i)
            if (W.hs[i].kind == HS_CONTAINER && W.hs[i].sub && rv_streq(W.hs[i].sub, "dresser") && !used[i]) h = i;
        int t = d >= 0 && h >= 0 ? new_thing(d, false) : -1;
        if (t >= 0) { used[h] = 1; put_in(t, h); }
    }
    /* a little food about the houses: a loaf on a kitchen table, a herring
     * in the fisherman's hut, cheese at the inn. A hungry cat or a wary dog
     * may be won with it. */
    {
        static const char *const HOMES[] = {"inn", "cottage", "fisher_hut", "mansion", "lighthouse", "village", "docks", "farm",
                                            "rectory", "witch_hut"};
        static const char *const FOOD[] = {"bread", "cheese", "apple", "seed_cake", "bread_cheese", "honey", "herring"};
        int homes[32], nh = 0;
        for (int i = 0; i < W.nplace && nh < 32; ++i)
            for (int k = 0; k < RV_COUNT(HOMES); ++k)
                if (W.place[i].placed && rv_streq(W.place[i].type, HOMES[k])) { homes[nh++] = i; break; }
        int nf = nh ? 2 + R.below(2) : 0;
        for (int i = 0; i < nf; ++i) {
            int pl = homes[R.below(nh)];
            bool sea = rv_streq(W.place[pl].type, "fisher_hut") || rv_streq(W.place[pl].type, "docks");
            int d = item_by_id(sea && R.chance(0.7f) ? "herring" : FOOD[R.below(RV_COUNT(FOOD))]);
            int t = d >= 0 ? new_thing(d, false) : -1;
            if (t < 0) break;
            int h = ground_spot(pl, c, t);
            if (h < 0) continue;
            used[h] = 1;
            put_in(t, h);
        }
    }
    /* notes about the island's past, and its secret */
    static const char *const USES[] = {"lore", "lore", "lore", "warning", "clue_witch", "clue_lover", "lore", "warning"};
    int nn = 6 + S.ng.size * 2 + R.below(2);
    for (int i = 0; i < nn; ++i) {
        const char *use = USES[R.below(RV_COUNT(USES))];
        if (rv_streq(use, "clue_witch") && S.role[R_WITCH] < 0) use = "lore";
        if (rv_streq(use, "clue_lover") && S.role[R_LOVER] < 0) use = "lore";
        int t = clue_note(use, -1, c, 0, 0, 0, 0, 0, 0, false);
        (void)t;
    }
}

/* ------------------------------------------------------------- the cast in the world */

/* Where someone is found at home: inside the house, or out about its
 * grounds; by the door only when neither will do (false). */
bool home_in(const Place &p, V3 *out)
{
    /* somewhere on the ground floor of one of its rooms */
    int b = p.building;
    const Building &B = W.bld[b];
    for (int t = 0; t < 16; ++t) {
        const Section &sc = B.sec[R.below(B.nsec)];
        float hw = sc.w * 0.5f - 0.9f, hd = sc.d * 0.5f - 0.9f;
        if (hw < 0.2f || hd < 0.2f) continue;
        M4 m = M4::translate(B.pos.x, B.pos.y, B.pos.z) * M4::rot_y(B.yaw) * M4::translate(sc.c.x, sc.c.y, sc.c.z) *
               M4::rot_y(sc.yaw);
        V3 q = m.point(v3(R.f(-hw, hw), 0.0f, R.f(-hd, hd)));
        q.y = W.ground(q + v3(0, 1.0f, 0), AREA_ISLAND);
        if (rv_fabs(q.y - (B.pos.y + sc.c.y)) > 1.2f) continue;           /* not up a stair */
        if (W.inside(q + v3(0, 0.5f, 0), AREA_ISLAND, 0) != b) continue;
        if (W.blocked(q, 0.45f, AREA_ISLAND)) continue;
        *out = q;
        return true;
    }
    return false;
}

bool home_about(const Place &p, V3 *out)
{
    /* out about the place: in its garden, among its stones, by its wall,
     * or out a little way from a small one */
    float rr = rv_max(p.r, 7.0f);
    for (int t = 0; t < 16; ++t) {
        float a = R.f(0, RV_TAU), d = R.f(0.3f, 0.95f) * rr;
        V3 q = p.pos + v3(rv_cos(a) * d, 0, rv_sin(a) * d);
        q.y = W.ground(q + v3(0, 1.0f, 0), AREA_ISLAND);
        if (W.deep_water(q, AREA_ISLAND) || W.T.slope(q.x, q.z) > 0.45f) continue;
        if (dist2d(q, p.entry) < 3.5f) continue;                            /* not on the step */
        int ib = W.inside(q + v3(0, 0.5f, 0), AREA_ISLAND, 0);
        if (ib >= 0 && ib != p.building) continue;   /* not shut in someone else's house */
        if (W.blocked(q, 0.45f, AREA_ISLAND)) continue;
        *out = q;
        return true;
    }
    return false;
}

bool home_spot(const Place &p, const Npc &n, V3 *out)
{
    bool ghost = n.state == NS_GHOST || n.state == NS_UNDEAD;
    int b = p.building;
    bool house = b >= 0 && W.bld[b].nsec > 0;
    bool in_first = house && R.f() < (ghost ? 0.45f : 0.55f);
    if (in_first && home_in(p, out)) return true;
    if (home_about(p, out)) return true;
    return house && !in_first && home_in(p, out);
}

void place_people()
{
    for (int i = 0; i < S.nnpc; ++i) {
        Npc &n = S.npc[i];
        const char *ht = home_for(n.arch, false);
        int pl = -1;
        /* prefer a home no one else has */
        for (int k = 0; k < W.nplace; ++k)
            if (rv_streq(W.place[k].type, ht ? ht : "village") && W.place[k].placed) {
                bool taken = false;
                for (int j = 0; j < i; ++j) taken = taken || S.npc[j].place == k;
                if (!taken || pl < 0) pl = k;
                if (!taken) break;
            }
        if (pl < 0) pl = W.find_place("village");
        if (pl < 0) pl = 0;
        n.place = (short)pl;
        n.p.home = (short)pl;
        const Place &p = W.place[pl];
        n.area = AREA_ISLAND;
        V3 at = p.entry;
        if (len(at) < 0.01f) at = p.pos;
        if (p.area >= 0 && p.r <= 0 && (n.state == NS_GHOST || n.state == NS_UNDEAD)) {
            /* a crypt's ghost keeps to the crypt */
            const Area &a = W.area[p.area];
            n.area = (u8)p.area;
            /* in the room itself, on from the foot of the way in */
            V3 inw = v3(rv_sin(a.spawn_yaw), 0, rv_cos(a.spawn_yaw));
            float across = R.f(-1.5f, 1.5f), on = R.f(5.0f, 9.0f);
            at = a.spawn + v3(inw.z, 0, -inw.x) * across + inw * on;
        } else if (!home_spot(p, n, &at)) {
            float side = R.chance(0.5f) ? 1.0f : -1.0f;
            V3 out = v3(rv_sin(p.yaw), 0, rv_cos(p.yaw));
            V3 rt = v3(out.z, 0, -out.x);
            at = at + rt * (side * R.f(1.5f, 3.0f)) + out * R.f(0.5f, 2.5f);
        }
        for (int k = 0; k < 6; ++k) {
            W.collide(&at, 0.4f, n.area);
            if (!W.deep_water(at, n.area)) break;
            at = at + (p.pos - at) * 0.3f;
        }
        at.y = W.ground(at + v3(0, 1.0f, 0), n.area);
        n.home_pos = at;
        V3 d = (len(p.pos - at) > 0.5f ? at - p.pos : v3(0, 0, 1));
        n.home_yaw = rv_atan2(d.x, d.z);
    }
}

void make_founder()
{
    int founder = add_person(pick_culture(R), R.chance(0.75f) ? 0 : 1, S.year - R.range(150, 260), 0);
    if (founder < 0) return;
    Person &f = S.person[founder];
    f.died = (short)(f.born + R.range(48, 84));
    f.age = (u8)(f.died - f.born);
    rv_strcpy(f.title, f.sex ? "Lady" : "Sir", sizeof f.title);
    f.job = "lord of the island";
    S.role_person[R_FOUNDER] = (short)founder;
}

void make_graves()
{
    for (int i = 0; i < W.nhs; ++i) {
        Hotspot &e = W.hs[i];
        if (e.kind != HS_GRAVE) continue;
        int died = S.year - R.range(1, 160);
        int age = R.chance(0.25f) ? R.range(0, 12) : R.range(18, 90);
        int pi = add_person(0, R.below(2), died - age, died);
        if (pi < 0) break;
        bury(i, pi);
    }
    /* the founder lies in the best tomb */
    int founder = S.role_person[R_FOUNDER];
    if (founder >= 0) {
        const Person &f = S.person[founder];
        for (int i = 0; i < W.nhs; ++i)
            if (W.hs[i].kind == HS_GRAVE && W.hs[i].sub && (rv_streq(W.hs[i].sub, "tomb") || rv_streq(W.hs[i].sub, "tomb_chest"))) {
                for (int k = 0; k < S.ngrave; ++k)
                    if (S.grave_hs[k] == i) S.grave_person[k] = (short)founder;
                W.hs[i].name = g_world.fmt("the tomb of %s %s %s", f.title, f.first, f.last);
                break;
            }
    }
    /* the beloved's grave, if the beloved is dead */
    Npc *lv = role_npc(R_LOVER);
    S.lover_grave = -1;
    if (lv && lv->state == NS_GHOST) {
        for (int i = 0; i < W.nhs && S.lover_grave < 0; ++i) {
            const Hotspot &e = W.hs[i];
            if (e.kind == HS_GRAVE && e.area == AREA_ISLAND && e.sub && (rv_streq(e.sub, "headstone") || rv_streq(e.sub, "celtic_cross") || rv_streq(e.sub, "grave_angel") || rv_streq(e.sub, "statue_base")))
                S.lover_grave = i;
        }
        if (S.lover_grave >= 0) {
            int li = S.role[R_LOVER];
            for (int k = 0; k < S.ngrave; ++k)
                if (S.grave_hs[k] == S.lover_grave) {
                    /* the beloved is a person among the npcs: point the grave at a copy */
                    int pi = S.nperson < MAX_PERSONS ? S.nperson++ : -1;
                    if (pi >= 0) { S.person[pi] = S.npc[li].p; S.grave_person[k] = (short)pi; }
                }
            W.hs[S.lover_grave].name = g_world.fmt("the grave of %s %s", S.npc[li].p.first, S.npc[li].p.last);
        }
    }
}

/* ----------------------------------------------------------- checking */


bool ready_with(const u8 *done, int s)
{
    const Step &st = S.step[s];
    int needs[2] = {st.need, st.need2};
    for (int k = 0; k < 2; ++k) {
        int t = needs[k];
        if (t < 0) continue;
        int ps = S.thing[t].step;
        if (ps < 0 || !done[ps]) return false;
    }
    for (int i = 0; i < st.npre; ++i)
        if (!done[st.pre[i]]) return false;
    /* a step that waits on its clue */
    if (st.clue >= 0 && (st.tmpl == T_CONTAINER_CODE || st.tmpl == T_SEQUENCE)) {
        int ps = S.thing[st.clue].step;
        if (ps >= 0 && !done[ps]) return false;
    }
    return true;
}

bool solve(u8 *done, char *why, int cap)
{
    rv_memset(done, 0, (u32)S.nstep);
    for (bool moved = true; moved;) {
        moved = false;
        for (int s = 0; s < S.nstep; ++s)
            if (!done[s] && ready_with(done, s)) { done[s] = 1; moved = true; }
    }
    for (int g = 0; g < S.ngoal; ++g) {
        int f = S.goal[g].final_step;
        if (f >= 0 && !done[f]) {
            int s = f;
            for (int guard = 0; guard < 64; ++guard) {
                const Step &st = S.step[s];
                int next = -1;
                int needs[2] = {st.need, st.need2};
                for (int k = 0; k < 2 && next < 0; ++k)
                    if (needs[k] >= 0 && S.thing[needs[k]].step >= 0 && !done[S.thing[needs[k]].step]) next = S.thing[needs[k]].step;
                for (int i = 0; i < st.npre && next < 0; ++i)
                    if (!done[st.pre[i]]) next = st.pre[i];
                if (next < 0) break;
                s = next;
            }
            if (why) rv_fmt(why, cap, "goal %d stuck at step %d (%s)", g, s, TMPL[S.step[s].tmpl]);
            return false;
        }
    }
    return true;
}

/* The most quest things a greedy player could be carrying at once: one who
 * takes everything that can be had for nothing before using anything. A
 * thing is carried from the step that yields it until every step that needs
 * it is done (the game then leaves it behind); lights are carried for good. */
int carry_peak(u8 *done)
{
    rv_memset(done, 0, (u32)S.nstep);
    int peak = 0;
    for (int guard = 0; guard < MAX_STEPS; ++guard) {
        int pick = -1;
        for (int s = 0; s < S.nstep; ++s) {
            if (done[s] || !ready_with(done, s)) continue;
            if (S.step[s].need < 0 && S.step[s].need2 < 0) { pick = s; break; }
            if (pick < 0) pick = s;
        }
        if (pick < 0) break;
        done[pick] = 1;
        int held = 0;
        for (int t = 0; t < S.nthing; ++t) {
            const Thing &th = S.thing[t];
            if (!th.quest || th.note >= 0 || th.step < 0 || !done[th.step]) continue;
            bool needed = false, spent = true;
            for (int s = 0; s < S.nstep; ++s)
                if (S.step[s].need == t || S.step[s].need2 == t) {
                    needed = true;
                    if (!done[s]) spent = false;
                }
            if (!needed || !spent || item_tag(th.def, "light")) ++held;
        }
        if (held > peak) peak = held;
    }
    return peak;
}

}  // namespace

/* ------------------------------------------------------------- making it */

namespace {

Hotspot *hs_snap;
int nhs_snap;
u8 *done_buf;

void plan_story(const NewGame &ng)
{
    const Rec *const *rs;
    /* the season first: from a hash of the seed, drawing nothing from R */
    S.season = ng.season >= 0 && ng.season < SEASON_COUNT ? ng.season : season_of_seed(ng.seed);
    S.snow = season_snow(ng.seed, S.season);
    g_season = S.season;
    g_snow = S.snow;
    /* Europe or North America, by a draw of its own (two islands in five
     * are American), unless the player named a region or a continent */
    bool am = ng.continent >= 0 ? ng.continent == 1 : rv_hash2(ng.seed, 0xa3e21cau) % 5u < 2u;
    {
        const Rec *const *rg0;
        int nr = db_recs("region", &rg0);
        if (ng.region >= 0 && ng.region < nr) am = rv_streq(rg0[ng.region]->get_def("continent", "europe"), "america");
    }
    int n = db_recs("theme", &rs);
    if (ng.theme >= 0 && ng.theme < n) S.theme = rs[ng.theme];
    else if (n) {
        /* weighted by the season, with the one draw the plain choice made */
        int tot = 0;
        for (int i = 0; i < n; ++i) tot += theme_weight(rs[i], am);
        int x = R.below(rv_max(tot, 1));
        S.theme = rs[n - 1];
        for (int i = 0; i < n; ++i) {
            x -= theme_weight(rs[i], am);
            if (x < 0) { S.theme = rs[i]; break; }
        }
    } else S.theme = 0;
    n = db_recs("region", &rs);
    {
        /* then a region on that side */
        const Rec *in[48];
        int nin = 0;
        for (int i = 0; i < n && nin < 48; ++i)
            if (rv_streq(rs[i]->get_def("continent", "europe"), "america") == am) in[nin++] = rs[i];
        int pick = n ? R.below(n) : 0;       /* the draw the region always took */
        if (ng.region >= 0 && ng.region < n) S.region = rs[ng.region];
        else if (nin) S.region = in[pick % nin];
        else S.region = n ? rs[pick] : 0;
        S.american = S.region ? rv_streq(S.region->get_def("continent", "europe"), "america") : am;
    }
    const Rec *rg = S.region;
    /* when */
    const char *yr = rg ? rg->get_def("years", "1837 1899") : "1837 1899";
    char w[32];
    int y0 = rv_word(yr, 0, w, sizeof w) ? rv_atoi(w) : 1837;
    int y1 = rv_word(yr, 1, w, sizeof w) ? rv_atoi(w) : 1899;
    S.year = R.range(y0, rv_max(y0, y1));
    /* a month of the season, with the draw the month always took */
    int m = SEASON_MONTHS[S.season][R.below(12) % 3];
    S.month_no = m;
    rv_strcpy(S.month, MONTHS[m], sizeof S.month);
    {
        /* the feast of the month and the look of the season, by hashes of their own */
        char lid[32];
        static const char *const ML[12] = {"january", "february", "march", "april", "may", "june", "july", "august",
                                           "september", "october", "november", "december"};
        rv_fmt(lid, sizeof lid, "feast.%s", ML[m]);
        S.feast = list_hashed(lid, rv_hash2(ng.seed, 0xfea57u));
        if (!S.feast) S.feast = "the feast";
        /* the season's paragraphs and the month's together */
        rv_fmt(lid, sizeof lid, "arrive.%s", season_name(S.season));
        const List *ls = db_list(lid);
        rv_fmt(lid, sizeof lid, "arrive.%s", ML[m]);
        const List *lm = db_list(lid);
        int ns = ls ? ls->n : 0, nm = lm ? lm->n : 0;
        S.season_line = 0;
        if (ns + nm > 0) {
            int k = (int)(rv_hash2(ng.seed, 0xa441e5u) % (u32)(ns + nm));
            S.season_line = k < ns ? ls->e[k] : lm->e[k - ns];
        }
    }
    S.start_hour = (float)(R.below(24 * 12)) / 12.0f;
    int hours = ng.hours > 0 ? rv_clamp(ng.hours, 1, 12) : R.range(2, 8);
    S.limit = (float)hours * 3600.0f;
    /* who the island's people are */
    S.nculture = 0;
    for (int i = 0; rg && i < rg->count("culture") && S.nculture < 8; ++i) {
        const char *c = rg->get("culture", i);
        char nm[32], wt[8];
        if (!rv_word(c, 0, nm, sizeof nm)) continue;
        S.culture[S.nculture] = g_perm.dup(nm);
        S.culture_w[S.nculture] = rv_word(c, 1, wt, sizeof wt) ? rv_atoi(wt) : 1;
        ++S.nculture;
    }
    if (!S.nculture) { S.culture[0] = "english"; S.culture_w[0] = 1; S.nculture = 1; }
    /* names */
    char lid[64];
    rv_fmt(lid, sizeof lid, "saint.%s", rg ? rg->id : "england");
    const char *saint = db_pick(lid, R);
    if (!saint) saint = db_pick("saint.england", R);
    rv_strcpy(S.saint, saint ? saint : "Brendan", sizeof S.saint);
    rv_strcpy(S.town, rg ? rg->pick("town", R) : "Penzance", sizeof S.town);
    rv_strcpy(S.sea, rg ? rg->get_def("sea", "the sea") : "the sea", sizeof S.sea);
    rv_strcpy(S.coast, rg ? rg->get_def("coast", "the coast") : "the coast", sizeof S.coast);
    const char *men = rg ? rg->pick("menace", R) : "sharks";
    rv_strcpy(S.menace_id, men ? men : "sharks", sizeof S.menace_id);
    rv_strcpy(S.menace, menace_words(S.menace_id), sizeof S.menace);
    const char *ship = db_pick("ship", R);
    rv_strcpy(S.ship, ship ? ship : "Mary Rose", sizeof S.ship);
    TextCtx c;
    ctx_clear(&c, R.next());
    text_expand(S.island, sizeof S.island, rg ? rg->pick("island", R) : "the island", &c);
    /* the way off */
    n = db_recs("escape", &rs);
    S.escape = n ? rs[R.below(n)] : 0;
    if (S.escape && rv_word_in(S.theme->get_def("places", ""), "lighthouse") && R.chance(0.3f) && db_rec("escape", "signal"))
        S.escape = db_rec("escape", "signal");
    /* how it ends if time runs out */
    const char *dp = S.theme->get_def("doom", "");
    int nd = rv_nwords(dp);
    S.doom = 0;
    for (int k = 0; k < 4 && !S.doom && nd; ++k) {
        rv_word(dp, R.below(nd), w, sizeof w);
        S.doom = db_rec("doom", w);
    }
    if (!S.doom) S.doom = pick_rec("doom", R);
    season_doom(ng);
    /* the words of it */
    S.title = S.theme->get_def("title", "Revenant");
    S.motive = pick_seasonal(S.theme, "motive", R);
    S.intro = pick_seasonal(S.theme, "intro", R);
    for (int i = 0; i < 3; ++i) S.backstory[i] = S.theme->get("backstory", i);
    S.secret = S.theme->pick("secret", R);
    S.player.born = (short)(S.year - S.player.age);
    S.player.died = 0;
}

bool make_puzzles(int attempt)
{
    /* back to the world as it was before any puzzle */
    W.nhs = nhs_snap;
    rv_memcpy(W.hs, hs_snap, sizeof(Hotspot) * nhs_snap);
    S.nthing = S.nstep = S.nnote = S.ngoal = 0;
    for (int i = 0; i < S.nnpc; ++i) {
        Npc &n = S.npc[i];
        n.want = n.gives = n.step = n.riddle = -1;
        n.init_flags = 0;
    }
    R.seed(rv_hash2(S.ng.seed, (u32)attempt * 7919u), "puzzles");
    rv_memset(used, 0, MAX_HOTSPOTS);
    rv_memset(clue_sitter, 0xff, sizeof(short) * MAX_HOTSPOTS);
    share_ok = false;
    for (int b = 0; b < MAX_BUILDINGS; ++b) bld_gate[b] = -1;
    for (int i = 0; i < 16; ++i) tool_thing[i] = -1;
    light_step = -1;
    max_depth = 2 + S.ng.difficulty;
    int ld = item_by_id("lantern_lit");
    if (ld < 0) ld = def_with(0, "light", -1);
    light_thing = (short)(ld >= 0 ? new_thing(ld, true) : -1);
    make_escape();
    make_lover();
    make_resurrection();
    make_rest();
    make_bargain();
    make_keeper();
    scatter_finds();
    char why[128];
    bool ok = solve(done_buf, why, sizeof why);
    if (!ok) rv_log("story: attempt %d: %s", attempt, why);
    return ok;
}

/* no more than this many quest things in hand at once, where it can be helped */
const int CARRY_MAX = 8;

/* where the sea leaves the player: a beach, the wreck or the docks, a step
 * inland from the water */
void make_spawn()
{
    /* the landing: a beach, a wreck or the quay, whichever has the most of
     * the island in sight of it, so the first minutes are not spent in an
     * empty corner */
    int start = -1;
    float best = -1e9f;
    for (int i = 0; i < W.nplace; ++i) {
        const Place &p = W.place[i];
        if (!p.placed || p.area > 0) continue;
        bool beach = rv_streq(p.type, "beach"), wreck = rv_streq(p.type, "shipwreck"), docks = rv_streq(p.type, "docks");
        if (!beach && !wreck && !docks) continue;
        float sc = beach ? 1.0f : wreck ? 0.8f : 0.0f;
        for (int j = 0; j < W.nplace; ++j) {
            if (j == i || !W.place[j].placed || W.place[j].area > 0) continue;
            float d = dist2d(p.pos, W.place[j].pos);
            if (d < 70.0f) sc += 1.0f;
            else if (d < 110.0f) sc += 0.4f;
        }
        if (sc > best) { best = sc; start = i; }
    }
    if (start < 0) start = 0;
    const Place &sp = W.place[start];
    V3 at = len(sp.entry) > 0.01f ? sp.entry : sp.pos;
    V3 inland = norm(v3(-at.x, 0, -at.z) + v3(0.001f, 0, 0));
    for (int k = 0; k < 40 && (W.T.height(at.x, at.z) < 0.5f || W.blocked(at, 0.35f, AREA_ISLAND)); ++k) at = at + inland * 1.5f;
    at.y = W.ground(at + v3(0, 2, 0), AREA_ISLAND);
    S.spawn_place = (short)start;
    S.spawn_pos = at;
    S.spawn_yaw = rv_atan2(inland.x, inland.z);
}

const char *const GOAL_ID[G_COUNT] = {"escape", "lover", "rest", "bargain", "resurrect", "keeper"};
const char *const ROLE_ID[R_COUNT] = {"player", "lover", "helper", "witch", "villain", "ghost", "elder", "child", "founder"};

int role_id(const char *w)
{
    for (int r = 0; r < R_COUNT; ++r)
        if (rv_streq(w, ROLE_ID[r])) return r;
    return -1;
}

/* for "by: thing a b c": one of those items the story has no other use for, or -1 */
int opening_def(const Rec *o, bool choose)
{
    char w[32];
    const char *by = o->get_def("by", "note");
    if (!rv_word(by, 0, w, sizeof w) || !rv_streq(w, "thing")) return -1;
    int cand[16], n = 0;
    for (int k = 1; rv_word(by, k, w, sizeof w) && n < 16; ++k) {
        int d = item_by_id(w);
        if (d < 0) continue;
        bool taken = false;
        for (int t = 0; t < S.nthing && !taken; ++t) taken = S.thing[t].def == d;
        if (!taken) cand[n++] = d;
    }
    if (!n) return -2;
    return choose ? cand[R.below(n)] : cand[0];
}

/* the person an opening has wait on the shore, -1 for none, -2 if it cannot be had */
int opening_npc(const Rec *o)
{
    char w[32];
    const char *by = o->get_def("by", "note");
    if (!rv_word(by, 0, w, sizeof w) || !rv_streq(w, "npc")) return -1;
    if (!rv_word(by, 1, w, sizeof w)) return -2;
    int r = role_id(w);
    int n = r >= 0 ? S.role[r] : -1;
    if (n < 0 || n >= S.nnpc) return -2;
    if (S.npc[n].init_flags & (NF_HIDDEN | NF_DEAD)) return -2;
    return n;
}

bool opening_fits(const Rec *o, int kind)
{
    if (!rv_streq(o->get_def("goal", ""), GOAL_ID[kind])) return false;
    const char *needs = o->get_def("needs", "");
    char w[32];
    for (int k = 0; rv_word(needs, k, w, sizeof w); ++k) {
        int r = role_id(w);
        if (r < 0 || (S.role[r] < 0 && S.role_person[r] < 0)) return false;
    }
    const char *esc = o->get_def("escapes", 0);
    if (esc && (!S.escape || !rv_word_in(esc, S.escape->id))) return false;
    return opening_npc(o) != -2 && opening_def(o, false) != -2;
}

/* lay a thing on the ground a few steps from where the player wakes */
bool lay_at_feet(int t)
{
    V3 fwd = v3(rv_sin(S.spawn_yaw), 0, rv_cos(S.spawn_yaw)), side = v3(fwd.z, 0, -fwd.x);
    V3 at = S.spawn_pos;
    for (int tries = 0; tries < 8; ++tries) {
        V3 c = S.spawn_pos + fwd * (2.2f + 0.3f * tries) + side * (tries & 1 ? -0.8f : 0.8f);
        c.y = W.ground(c + v3(0, 1.5f, 0), AREA_ISLAND);
        if (!W.blocked(c, 0.3f, AREA_ISLAND) && W.T.height(c.x, c.z) > 0.3f) { at = c; break; }
    }
    int h = W.add_hotspot(HS_ITEM, at + v3(0, 0.25f, 0), 0.45f, 0.7f, thing_name(t), S.spawn_place, AREA_ISLAND);
    if (h < 0) return false;
    W.hs[h].building = -1;
    W.hs[h].yaw = R.f(0, RV_TAU);
    put_in(t, h);
    return true;
}

/* The first quest, and what gives it: a person waiting where the player
 * comes ashore, or a paper lying there. Every other goal starts unknown. */
/* "the old mill" -> "The Old Mill" */
void title_words(char *s)
{
    bool start = true;
    for (char *c = s; *c; ++c) {
        if (start && *c >= 'a' && *c <= 'z') {
            /* the little words stay small, but for the first */
            bool small = c != s && (rv_strncmp(c, "of ", 3) == 0 || rv_strncmp(c, "the ", 4) == 0 || rv_strncmp(c, "at ", 3) == 0 ||
                                    rv_strncmp(c, "on ", 3) == 0 || rv_strncmp(c, "by ", 3) == 0 || rv_strncmp(c, "in ", 3) == 0);
            if (!small) *c = (char)(*c - 'a' + 'A');
        }
        start = *c == ' ';
    }
}

/* every painting's subject: whose face, which view, what lies on the table.
 * A portrait that keeps a code's year has its sitter already. */
/* now and then one hand on the island writes backwards, as Leonardo did:
 * the page is to be held up to a looking-glass */
void make_mirror_writing()
{
    bool glass = W.nmirror > 0;
    int hm = item_by_id("hand_mirror"), om = item_by_id("obsidian_mirror");
    for (int t = 0; t < S.nthing && !glass; ++t) glass = S.thing[t].def == hm || S.thing[t].def == om;
    if (!glass) return;
    Rng M;
    M.seed(S.ng.seed, "mirror writing");
    if (!M.chance(0.65f)) return;
    int open_note = S.open_thing >= 0 ? S.thing[S.open_thing].note : -1;
    int cand[MAX_NOTES], k = 0;
    for (int pass = 0; pass < 2 && !k; ++pass)
        for (int i = 0; i < S.nnote; ++i) {
            if (i == open_note || rv_streq(S.note[i].rec->get_def("font", "roman"), "gothic")) continue;
            /* a clue the story leans on first, when there is one */
            if (pass == 0 && S.note[i].step < 0) continue;
            cand[k++] = i;
        }
    if (!k) return;
    S.note[cand[M.below(k)]].mirror = true;
}

void make_paintings()
{
    Rng P;
    P.seed(S.ng.seed, "paintings");
    S.npaint = 0;
    /* sitters, the most telling first: the beloved, the dead who walk, the
     * founder, the dead of the churchyard, then the living */
    int sit[40], nsit = 0;
    int lover = S.role[R_LOVER];
    if (lover >= 0) sit[nsit++] = lover;
    for (int i = 0; i < S.nnpc && nsit < 40; ++i)
        if (i != lover && S.npc[i].state == NS_GHOST) sit[nsit++] = i;
    if (S.role_person[R_FOUNDER] >= 0) sit[nsit++] = 1000 + S.role_person[R_FOUNDER];
    int first_dead = nsit;
    for (int i = 0; i < S.nperson && nsit < 34; ++i) {
        const Person &p = S.person[i];
        if (i == S.role_person[R_FOUNDER] || !p.died || p.died - p.born < 16) continue;
        sit[nsit++] = 1000 + i;
    }
    /* a few of the dead, in a seeded order */
    for (int i = nsit - 1; i > first_dead; --i) {
        int j = first_dead + P.below(i - first_dead + 1);
        rv_swap(sit[i], sit[j]);
    }
    if (nsit > first_dead + 4) nsit = first_dead + 4;
    for (int i = 0; i < S.nnpc && nsit < 40; ++i)
        if (i != lover && S.npc[i].state != NS_GHOST && !S.npc[i].visitor && S.npc[i].p.age >= 30) sit[nsit++] = i;
    int next_sit = 0;
    u8 taken[MAX_NPCS + MAX_PERSONS];
    rv_memset(taken, 0, sizeof taken);
    /* views */
    int views[MAX_PLACES], nview = 0;
    for (int i = 0; i < W.nplace; ++i)
        if (W.place[i].placed && W.place[i].area <= 0 && W.place[i].name[0]) views[nview++] = i;
    int wreck = -1;
    for (int i = 0; i < W.nplace && wreck < 0; ++i)
        if (W.place[i].placed && W.place[i].type && rv_streq(W.place[i].type, "shipwreck")) wreck = i;
    static const char *const STILL[3][5] = {{"skull", "hourglass", "candlestick", "pocket_watch", "bible"},
                                            {"bread", "apple", "bottle", "clay_pipe", "candle"},
                                            {"rose", "lily", "shell", "raven_feather", "letter"}};
    static const char *const STILL_TITLE[3][2] = {{"Vanitas", "Memento Mori"}, {"A Still Life with Bread", "The Table Laid"},
                                                  {"Flowers in a Glass", "Still Life with a Shell"}};
    for (int h = 0; h < W.nhs && S.npaint < MAX_PAINTINGS; ++h) {
        const Hotspot &e = W.hs[h];
        if (e.prop != P_PAINTING) continue;
        Painting &pt = S.paint[S.npaint++];
        rv_memset(&pt, 0, sizeof pt);
        pt.hs = (short)h;
        int kind;
        float pw, ph;
        painting_shape(e.seed, &kind, &pw, &ph);
        pt.kind = (u8)kind;
        pt.npc = pt.person = pt.place = pt.step = -1;
        pt.item[0] = pt.item[1] = pt.item[2] = -1;
        pt.roman = P.chance(S.ng.difficulty == 2 ? 0.5f : 0.25f);
        pt.year = (short)(S.year - P.range(2, 60));
        if (kind == PK_PORTRAIT) {
            int who = -1;
            /* a code's portrait */
            for (int s = 0; s < S.nstep && who < 0; ++s) {
                const Step &st = S.step[s];
                if (st.clue_hs == h && st.clue < 0 && st.tmpl == T_CONTAINER_CODE && clue_sitter[h] >= 0) {
                    who = clue_sitter[h];
                    pt.step = (short)s;
                    pt.year = (short)rv_atoi(st.code);
                    pt.roman = S.ng.difficulty == 2;
                }
            }
            for (; who < 0 && next_sit < nsit; ++next_sit) {
                int c = sit[next_sit];
                int ti = c >= 1000 ? MAX_NPCS + (c - 1000) : c;
                if (ti < MAX_NPCS + MAX_PERSONS && !taken[ti]) who = c;
            }
            if (who < 0) {
                /* an ancestor no one remembers */
                who = S.nperson < MAX_PERSONS ? 1000 + S.nperson : -1;
                if (who >= 0) {
                    int born = S.year - P.range(90, 220);
                    int pi = add_person(0, P.below(2), born, born + P.range(30, 80));
                    who = pi >= 0 ? 1000 + pi : -1;
                }
            }
            if (who >= 0) {
                int ti = who >= 1000 ? MAX_NPCS + (who - 1000) : who;
                if (ti < MAX_NPCS + MAX_PERSONS) taken[ti] = 1;
                if (who >= 1000) pt.person = (short)(who - 1000); else pt.npc = (short)who;
                const Person *p = painting_sitter(&pt);
                if (pt.step < 0 && p) {
                    int last = p->died ? p->died : S.year - 1;
                    int y0 = p->born + 18, y1 = rv_min(last, p->born + 55);
                    if (y1 < y0) y1 = y0;
                    pt.year = (short)P.range(y0, y1);
                }
                char nm[80];
                rv_strcpy(pt.title, p ? person_name(p, nm, sizeof nm) : "A Lady of the House", sizeof pt.title);
            }
        } else if (kind == PK_STILL) {
            int set = P.below(3);
            int n = 0;
            for (int k = 0; k < 5 && n < 3; ++k) {
                if (P.chance(0.35f) && 5 - k > 3 - n) continue;
                int d = item_by_id(STILL[set][k]);
                if (d >= 0) pt.item[n++] = (short)d;
            }
            rv_strcpy(pt.title, STILL_TITLE[set][P.below(2)], sizeof pt.title);
            pt.light = PL_DUSK;
        } else if (kind == PK_SEA) {
            if (wreck >= 0 && P.chance(0.6f)) {
                pt.place = (short)wreck;
                wreck = -1;   /* one picture of her is enough */
                pt.light = P.chance(0.7f) ? PL_STORM : PL_DUSK;
                rv_fmt(pt.title, sizeof pt.title, "The Wreck of the %s", S.ship);
                pt.year = (short)rv_min(S.year - 1, (int)pt.year);
            } else {
                pt.place = -1;
                static const u8 L[4] = {PL_DUSK, PL_DAY, PL_STORM, PL_NIGHT};
                pt.light = L[P.below(4)];
                char isl[64];
                rv_strcpy(isl, S.island, sizeof isl);
                title_words(isl);
                static const char *const F[4] = {"%s at Evening", "%s from the Sea", "A Gale off %s", "%s by Moonlight"};
                rv_fmt(pt.title, sizeof pt.title, F[pt.light == PL_DUSK ? 0 : pt.light == PL_DAY ? 1 : pt.light == PL_STORM ? 2 : 3], isl);
            }
        } else {
            pt.place = nview ? (short)views[P.below(nview)] : -1;
            int r = P.below(10);
            pt.light = r < 4 ? PL_DAY : r < 7 ? PL_DUSK : r < 9 ? PL_NIGHT : PL_STORM;
            char pn[64];
            rv_strcpy(pn, pt.place >= 0 ? W.place[pt.place].name : S.island, sizeof pn);
            title_words(pn);
            static const char *const F[4] = {"View of %s", "%s at Dusk", "%s by Moonlight", "%s in a Storm"};
            if (pt.light == PL_DAY && rv_strncmp(pn, "The ", 4) == 0) pn[0] = 't';   /* "View of the Mill" */
            rv_fmt(pt.title, sizeof pt.title, F[pt.light], pn);
        }
    }
}

void make_opening()
{
    S.opening = 0;
    S.open_goal = S.open_npc = S.open_thing = -1;
    for (int g = 0; g < S.ngoal; ++g) S.goal[g].known = false;
    const Rec *const *rs;
    int n = db_recs("opening", &rs);
    R.seed(S.ng.seed, "opening");
    /* which goal: the way off most often, the heart next */
    int gw[MAX_GOALS], total = 0;
    for (int g = 0; g < S.ngoal; ++g) {
        int k = S.goal[g].kind;
        bool any = false;
        for (int i = 0; i < n && !any; ++i) any = opening_fits(rs[i], k);
        gw[g] = !any ? 0 : k == G_ESCAPE ? 4 : k == G_LOVER ? 3 : 2;
        total += gw[g];
    }
    if (!total) {
        /* nothing in the data fits: the way off is simply known */
        for (int g = 0; g < S.ngoal; ++g)
            if (S.goal[g].kind == G_ESCAPE) S.goal[g].known = true;
        return;
    }
    int pick = R.below(total), g = 0;
    while (g < S.ngoal && pick >= gw[g]) pick -= gw[g++];
    const Rec *cand[64];
    int k = 0;
    for (int i = 0; i < n && k < 64; ++i)
        if (opening_fits(rs[i], S.goal[g].kind)) cand[k++] = rs[i];
    const Rec *o = cand[R.below(k)];
    S.opening = o;
    rv_log("story: opens with %s", o->id);
    S.open_goal = (short)g;
    int np = opening_npc(o);
    if (np >= 0) {
        S.open_npc = (short)np;
        return;
    }
    /* a thing at the player's feet */
    int od = opening_def(o, true);
    if (od >= 0) {
        int t = new_thing(od, false);
        if (t < 0 || !lay_at_feet(t)) { S.goal[g].known = true; return; }
        S.open_thing = (short)t;
        return;
    }
    /* a paper at the player's feet */
    if (S.nnote >= MAX_NOTES) { S.goal[g].known = true; return; }
    Note &nt = S.note[S.nnote];
    rv_memset(&nt, 0, sizeof nt);
    nt.rec = o;
    nt.step = -1;
    nt.author = -1;
    nt.seed = R.next();
    int ni = S.nnote++;
    int t = note_thing(ni, false);
    if (t < 0 || !lay_at_feet(t)) { S.goal[g].known = true; return; }
    S.open_thing = (short)t;
}

}  // namespace

static bool story_make_(const NewGame &ng, const Person &player, const Look &look, int calling, const Quality &q);

bool story_make(const NewGame &ng, const Person &player, const Look &look, int calling, const Quality &q)
{
    int was = text_learn(0);
    bool ok = story_make_(ng, player, look, calling, q);
    text_learn(was);
    return ok;
}

static bool story_make_(const NewGame &ng, const Person &player, const Look &look, int calling, const Quality &q)
{
    if (item_count() == 0) items_init();
    rv_memset(&S, 0, sizeof S);
    S.ng = ng;
    S.player = player;
    S.player_look = look;
    S.calling = calling;
    for (int r = 0; r < R_COUNT; ++r) { S.role[r] = -1; S.role_person[r] = -1; }
    S.lover_grave = -1;
    R.seed(ng.seed, "story");
    plan_story(ng);
    if (!S.theme || !S.escape) { rv_log("story: no themes or escapes in the data"); return false; }
    plan_cast();
    plan_places();
    W.escape = S.escape->id;
    build_style_for(S.region, S.american, &W.style);
    /* a little smaller than they were, and more varied: each size spans a
     * range, and the land is low and marshy, rolling, or high and steep */
    float radius = (ng.size == 0 ? 160.0f : ng.size == 1 ? 200.0f : 250.0f) * R.f(0.9f, 1.1f);
    int relief = R.below(10);
    float hmax = relief < 2 ? R.f(22.0f, 32.0f) : relief < 7 ? R.f(36.0f, 54.0f) : R.f(58.0f, 78.0f);
    Rng names;
    names.seed(ng.seed, "names");
    W.generate(ng.seed, radius, hmax, P.types, P.ntypes, S.region ? S.region->get_def("flora", 0) : 0, q, names);
    make_founder();
    name_places();
    paint_inn_signs(W, ng.seed);
    make_graves();
    place_people();
    used = g_world.make<u8>(MAX_HOTSPOTS);
    clue_sitter = g_world.make<short>(MAX_HOTSPOTS);
    bld_gate = g_world.make<short>(MAX_BUILDINGS);
    done_buf = g_world.make<u8>(MAX_STEPS);
    hs_snap = g_world.make<Hotspot>(MAX_HOTSPOTS);
    nhs_snap = W.nhs;
    rv_memcpy(hs_snap, W.hs, sizeof(Hotspot) * W.nhs);
    /* the first solvable attempt that asks no more than CARRY_MAX things to be
     * carried at once; failing that, the solvable one that asks least */
    bool ok = false;
    int best = -1, best_peak = 1 << 20, last = -1;
    for (int a = 0; a < 24; ++a) {
        last = a;
        if (!make_puzzles(a)) continue;
        int pk = carry_peak(done_buf);
        if (pk < best_peak) { best = a; best_peak = pk; }
        if (pk <= CARRY_MAX) break;
        rv_log("story: attempt %d asks %d things carried at once", a, pk);
    }
    if (best >= 0) ok = best == last ? true : make_puzzles(best);
    if (!ok) { rv_log("story: no solvable story for seed %u", ng.seed); return false; }
    S.carry = best_peak;
    make_spawn();
    {
        int vh = vehicle_hs();
        rv_strcpy(S.vehicle, vh >= 0 ? W.hs[vh].name : "the boat", sizeof S.vehicle);
        int vp = vh >= 0 ? W.hs[vh].place : -1;
        rv_strcpy(S.vehicle_place, vp >= 0 ? W.place[vp].name : "the jetty", sizeof S.vehicle_place);
    }
    make_opening();
    make_paintings();
    make_mirror_writing();
    /* the trees and plants grow last, so that nothing above stepped round
     * them (how thickly they grow is a setting): round every thing laid
     * out, where the player wakes, and where each person lives */
    {
        V3 keep[MAX_NPCS + 1];
        int nk = 0;
        keep[nk++] = S.spawn_pos;
        for (int i = 0; i < S.nnpc; ++i)
            if (S.npc[i].area == AREA_ISLAND) keep[nk++] = S.npc[i].home_pos;
        W.finish(keep, nk);
    }
    /* everything there is to score */
    int pts = 0;
    for (int s = 0; s < S.nstep; ++s) pts += S.step[s].points;
    for (int t = 0; t < S.nthing; ++t) {
        const ItemDef &d = item_def(S.thing[t].def);
        if (!S.thing[t].quest && (d.kind == IK_TRINKET || d.kind == IK_TREASURE)) pts += d.points;
        if (S.thing[t].note >= 0) pts += 5;
    }
    S.max_points = pts;
    for (int i = 0; i < S.nnpc; ++i) S.person[S.nperson < MAX_PERSONS ? S.nperson : 0] = S.npc[i].p;
    rv_log("story: %s on %s, %d npcs, %d steps, %d things, %d notes, %d goals", S.title, S.island, S.nnpc, S.nstep,
           S.nthing, S.nnote, S.ngoal);
    return true;
}

bool story_solve_check(char *why, int cap, bool verbose)
{
    (void)verbose;
    u8 *done = g_frame.make<u8>(MAX_STEPS);
    return solve(done, why, cap);
}

/* ------------------------------------------------------------- queries */

bool step_ready(int s)
{
    if (s < 0) return false;
    const Step &st = S.step[s];
    int needs[2] = {st.need, st.need2};
    for (int k = 0; k < 2; ++k) {
        int t = needs[k];
        if (t < 0) continue;
        int ps = S.thing[t].step;
        if (ps >= 0 && !(S.step[ps].flags & SF_DONE)) return false;
    }
    for (int i = 0; i < st.npre; ++i)
        if (!(S.step[st.pre[i]].flags & SF_DONE)) return false;
    return true;
}

int step_frontier(int s)
{
    for (int guard = 0; guard < 64 && s >= 0; ++guard) {
        const Step &st = S.step[s];
        if (st.flags & SF_DONE) return -1;
        int next = -1;
        int needs[3] = {st.need, st.need2, (st.tmpl == T_CONTAINER_CODE || st.tmpl == T_SEQUENCE) ? st.clue : -1};
        for (int k = 0; k < 3 && next < 0; ++k) {
            int t = needs[k];
            if (t < 0) continue;
            int ps = S.thing[t].step;
            if (ps >= 0 && !(S.step[ps].flags & SF_DONE)) next = ps;
        }
        for (int i = 0; i < st.npre && next < 0; ++i)
            if (!(S.step[st.pre[i]].flags & SF_DONE)) next = st.pre[i];
        if (next < 0) return s;
        s = next;
    }
    return s;
}

namespace {

void step_ctx(int s, TextCtx *c)
{
    const Step &st = S.step[s];
    ctx_clear(c, rv_hash2(S.ng.seed, (u32)s * 977u));
    if (st.thing >= 0) c->item = thing_name(st.thing);
    else if (st.need >= 0) c->item = thing_name(st.need);
    if (st.need >= 0) { c->tool = thing_name(st.need); c->want = c->tool; }
    if (st.hs >= 0) {
        const Hotspot &e = W.hs[st.hs];
        c->target = e.name;
        c->place = e.place >= 0 ? W.place[e.place].name : S.island;
        const Rec *sp = e.sub ? db_rec("spot", e.sub) : 0;
        if (sp) {
            c->spot = e.name;
            c->spotm = sp->get_def("metaphor", "");
        } else {
            c->spot = e.name;
            c->spotm = "where few would look";
        }
    }
    if (st.npc >= 0) {
        const Npc &n = S.npc[st.npc];
        c->subject = &n.p;
        if (!c->place && n.place >= 0) c->place = W.place[n.place].name;
        if (!c->target) c->target = n.p.first;
    }
    if (st.tmpl == T_DOOR_KEY && st.clue_hs >= 0) {
        c->target = W.hs[st.clue_hs].name;
        int pl = W.hs[st.clue_hs].place;
        if (pl >= 0) c->place = W.place[pl].name;
    }
    if (!c->place) c->place = S.island;
    if (!c->target) c->target = "it";
    if (!c->item) c->item = "something";
}

}  // namespace

namespace {

/* the step that takes what s yields, or -1 when it is a goal's own need */
int step_user(int s)
{
    const Step &st = S.step[s];
    /* a note that is another step's clue serves that step */
    for (int p = 0; p < S.nstep && st.thing >= 0; ++p)
        if (p != s && S.step[p].clue == st.thing) return p;
    /* a light wanted before a step in the dark */
    if (st.thing >= 0 && item_tag(S.thing[st.thing].def, "light"))
        for (int p = 0; p < S.nstep; ++p)
            for (int k = 0; k < S.step[p].npre; ++k)
                if (S.step[p].pre[k] == s && S.step[p].hs >= 0 && W.hs[S.step[p].hs].area != AREA_ISLAND) return p;
    if (st.parent >= 0) return st.parent;
    if (st.thing < 0) return -1;
    for (int p = 0; p < S.nstep; ++p) {
        const Step &u = S.step[p];
        if (p != s && (u.need == st.thing || u.need2 == st.thing || u.clue == st.thing)) return p;
    }
    return -1;
}

/* why a thing is wanted: by the step that uses it ("to dig at the grave of
 * Lucien Marsh"), or by the goal it serves ("for the steam launch") */
void step_why(int s, char *out, int cap)
{
    out[0] = 0;
    const Step &st = S.step[s];
    int p = step_user(s);
    const char *t = 0;
    TextCtx c;
    bool light = st.thing >= 0 && item_tag(S.thing[st.thing].def, "light") && p >= 0 && S.step[p].hs >= 0 &&
                 W.hs[S.step[p].hs].area != AREA_ISLAND && S.step[p].need != st.thing && S.step[p].need2 != st.thing;
    if (light) {
        step_ctx(p, &c);
        t = "to see by in the dark below {place}";
    } else if (p >= 0 && st.thing >= 0 && S.step[p].clue == st.thing && S.step[p].tmpl != T_CONTAINER_CODE &&
        S.step[p].tmpl != T_SEQUENCE) {
        /* a note that tells where a thing lies */
        step_ctx(p, &c);
        t = S.step[p].tmpl == T_HIDDEN ? "it tells where {item.a} is hidden" : "it tells of {item.a}";
    } else if (p >= 0) {
        step_ctx(p, &c);
        const Step &u = S.step[p];
        switch (u.tmpl) {
        case T_DIG: t = "to dig at the {target}"; break;
        case T_CONTAINER_KEY: t = "to unlock the {target}"; break;
        case T_CONTAINER_CODE: t = "for the lock on the {target}"; break;
        case T_DOOR_KEY: t = "to get inside {place}"; break;
        case T_FORCE: t = "to force open the {target}"; break;
        case T_CUT: t = "to cut a way into the {target}"; break;
        case T_BURN: t = "to burn a way into the {target}"; break;
        case T_REACH: t = "to reach up to the {target}"; break;
        case T_FISH: t = "to fish in the {target}"; break;
        case T_DARK: t = "to light the dark below {place}"; break;
        case T_TRADE: t = "to trade with {subject.name}"; break;
        case T_PAY: t = "to pay {subject.name}"; break;
        case T_PERSUADE: t = "to win over {subject.name}"; break;
        case T_GIVE_GHOST: t = "for {subject.name}"; break;
        case T_COMBINE: t = "to make {item.a}"; break;
        case T_FILL: t = "to fill at the {target}"; break;
        case T_SEQUENCE: t = "for the secret of the {target}"; break;
        case T_RIDDLE: t = "for the riddle"; break;
        case T_SUMMON: t = "for what must be done at the {target}"; break;
        case T_ASSEMBLE: t = "to mend {vehicle}"; break;
        case T_SIGNAL: t = "to signal from {place}"; break;
        default: break;
        }
        /* a step that only gives up a thing (a find, a search) says what
         * that thing is for instead */
        if (!t && (u.tmpl == T_FOUND || u.tmpl == T_HIDDEN) && u.thing >= 0 && u.thing != st.thing) {
            step_why(p, out, cap);
            return;
        }
    } else if (st.goal != 0xff && st.goal < S.ngoal) {
        ctx_clear(&c, rv_hash2(S.ng.seed, (u32)s));
        /* not "win the trust of Janna, for Janna" */
        int gk = S.goal[st.goal].kind;
        const Npc *who = gk == G_LOVER || gk == G_RESURRECT ? role_npc(R_LOVER)
                         : gk == G_BARGAIN ? (role_npc(R_WITCH) ? role_npc(R_WITCH) : role_npc(R_VILLAIN)) : 0;
        if (who && st.npc >= 0 && &S.npc[st.npc] == who) return;
        switch (gk) {
        case G_ESCAPE: t = "for {vehicle}"; break;
        case G_LOVER: t = "for {lover.first}"; break;
        case G_REST: t = "to lay the dead to rest"; break;
        case G_BARGAIN: t = role_npc(R_WITCH) ? "for the bargain with {witch.name}" : "for the bargain with {villain.name}"; break;
        case G_RESURRECT: t = "to raise the dead"; break;
        case G_KEEPER: t = "to earn your keeping"; break;
        default: break;
        }
    }
    if (t) text_expand(out, cap, t, &c);
}

}  // namespace

int step_task(int s, char *out, int cap)
{
    if (s < 0) { out[0] = 0; return -1; }
    const Step &st = S.step[s];
    TextCtx c;
    step_ctx(s, &c);
    bool seen = (st.flags & (SF_SEEN | SF_KNOWN)) != 0;
    const char *t = "Find {item.a}.";
    switch (st.tmpl) {
    case T_FOUND: t = seen ? "Pick up {item.a} at {place}." : "Find {item.a}."; break;
    case T_HIDDEN: t = seen ? "Search the {target} at {place}." : "Find {item.a}; it is hidden somewhere."; break;
    case T_CONTAINER_KEY: t = seen ? "Open the {target}: it wants a key." : "Find {item.a}."; break;
    case T_CONTAINER_CODE: t = seen ? "Open the {target}: it has a combination lock." : "Find {item.a}."; break;
    case T_DOOR_KEY: t = seen ? "Get inside {place}: the {target} is locked." : "Find {item.a}."; break;
    case T_FORCE: t = seen ? "Force open the {target}." : "Find {item.a}."; break;
    case T_DIG: t = seen ? "Dig at the {target}." : "Find {item.a}."; break;
    case T_DARK: t = seen ? "Search the dark below {place}." : "Find {item.a}."; break;
    case T_COMBINE: t = "Make {item.a} from what you carry."; break;
    case T_TRADE: t = (st.goal != 0xff && st.thing < 0) ? "Bring {subject.name} {want}." : seen ? "{Subject.name} will trade for {want}." : "Find {item.a}."; break;
    case T_PAY: t = seen ? "{Subject.name} wants paying." : "Find {item.a}."; break;
    case T_PERSUADE: t = st.thing < 0 ? "Win the trust of {subject.name}." : seen ? "Win the trust of {subject.name}." : "Find {item.a}."; break;
    case T_FISH: t = seen ? "Fish in the {target}." : "Find {item.a}."; break;
    case T_REACH: t = seen ? "Reach up to the {target}." : "Find {item.a}."; break;
    case T_SEQUENCE: t = seen ? "Work out the secret of the {target}." : "Find {item.a}."; break;
    case T_RIDDLE: t = seen ? "Answer the riddle." : "Find {item.a}."; break;
    case T_GIVE_GHOST: t = st.thing < 0 ? "Bring {subject.name} {want}." : seen ? "{Subject.name} longs for something." : "Find {item.a}."; break;
    case T_CUT: t = seen ? "Cut a way into the {target}." : "Find {item.a}."; break;
    case T_FILL: t = "Fill a vessel at the {target}."; break;
    case T_BURN: t = seen ? "Burn a way into the {target}." : "Find {item.a}."; break;
    case T_SUMMON: t = "Bring what is needed to the {target}."; break;
    case T_ASSEMBLE: t = "Fit {tool.a} to {target}."; break;
    case T_SIGNAL: t = "Set out from {place}."; break;
    default: break;
    }
    if (st.tmpl == T_ASSEMBLE) {
        /* tool.a is not a template field: spell it */
        char buf[160];
        rv_fmt(buf, sizeof buf, "Fit %s to %s.", c.tool ? c.tool : "the part", c.target);
        text_expand(out, cap, buf, &c);
    } else {
        text_expand(out, cap, t, &c);
    }
    /* and why: a thing to find is for something; a deed gives up something */
    char why[160];
    why[0] = 0;
    bool fetch = rv_starts(t, "Find") || rv_starts(t, "Pick up") || rv_starts(t, "Make");
    if (fetch) step_why(s, why, sizeof why);
    else if (st.thing < 0 && (st.tmpl == T_PERSUADE || st.tmpl == T_TRADE || st.tmpl == T_PAY || st.tmpl == T_FILL ||
                              st.tmpl == T_SUMMON))
        step_why(s, why, sizeof why);
    else if (st.thing >= 0 && st.tmpl != T_COMBINE && st.tmpl != T_ASSEMBLE && st.tmpl != T_SIGNAL && !rv_strstr(t, "{item"))
        rv_fmt(why, sizeof why, "for %s", thing_name(st.thing));
    int n = rv_strlen(out);
    if (why[0] && n > 1 && n + rv_strlen(why) + 4 < cap) {
        if (out[n - 1] == '.') out[--n] = 0;
        bool colon = rv_strstr(out, ":") != 0 || rv_strstr(out, ";") != 0 || rv_starts(why, "it ");
        rv_strcat(out, colon ? " -- " : ", ", cap);
        rv_strcat(out, why, cap);
        rv_strcat(out, ".", cap);
    }
    text_cap(out);
    return st.thing;
}

void step_hint(int s, int level, char *out, int cap)
{
    out[0] = 0;
    if (s < 0) return;
    const Step &st = S.step[s];
    const Rec *h = db_rec("hint", TMPL[st.tmpl]);
    TextCtx c;
    step_ctx(s, &c);
    /* a code kept by a portrait's year */
    const Painting *pt = st.tmpl == T_CONTAINER_CODE && st.clue < 0 && st.clue_hs >= 0 ? story_painting(st.clue_hs) : 0;
    if (pt && painting_sitter(pt) && db_rec("hint", "code_portrait")) {
        h = db_rec("hint", "code_portrait");
        c.dead = painting_sitter(pt);
    }
    char key[4] = {'h', (char)('1' + rv_clamp(level, 0, 2)), 0, 0};
    if (!h || !h->has(key)) { rv_strcpy(out, "Look about you, and think on what you have found.", cap); return; }
    int n = h->count(key);
    text_expand(out, cap, h->get(key, (int)(rv_hash2(S.ng.seed, (u32)s) % (u32)n)), &c);
    /* the last hint gives a code or order outright */
    if (level >= 2 && st.code[0] && (st.tmpl == T_CONTAINER_CODE || st.tmpl == T_SEQUENCE)) {
        rv_strcat(out, " (", cap);
        rv_strcat(out, st.code, cap);
        rv_strcat(out, ")", cap);
    }
}

u32 story_hash()
{
    u32 h = rv_hash_str(S.island);
    for (int s = 0; s < S.nstep; ++s)
        h = rv_hash3(h, (u32)S.step[s].tmpl * 4099u + (u32)S.step[s].hs, (u32)(S.step[s].thing >= 0 ? S.thing[S.step[s].thing].def : 0xffff));
    for (int i = 0; i < S.nnpc; ++i) h = rv_hash2(h, rv_hash_str(S.npc[i].p.first) ^ rv_hash_str(S.npc[i].p.last));
    return h;
}

void story_summary(char *out, int cap)
{
    rv_fmt(out, cap, "%-26s %-10s %-12s %2d npc %3d steps %3d things %d goals",
           S.title ? S.title : "?", S.region ? S.region->id : "?", S.escape ? S.escape->id : "?", S.nnpc, S.nstep,
           S.nthing, S.ngoal);
}

void story_dump()
{
    rv_log("== %s: %s, %d (%s), %s", S.title, S.island, S.year, S.region ? S.region->id : "", S.escape->id);
    for (int i = 0; i < S.nnpc; ++i) {
        const Npc &n = S.npc[i];
        rv_log("  npc %d %-14s %s %s %s at %s%s", i, n.arch->id, n.p.title, n.p.first, n.p.last,
               n.place >= 0 ? W.place[n.place].type : "-", n.role >= 0 ? " (role)" : "");
    }
    for (int g = 0; g < S.ngoal; ++g) rv_log("  goal %d kind %d ending %s final %d", g, S.goal[g].kind, S.goal[g].ending, S.goal[g].final_step);
    for (int s = 0; s < S.nstep; ++s) {
        const Step &st = S.step[s];
        char task[200];
        step_task(s, task, sizeof task);
        rv_log("  step %3d g%d d%d %-14s %-30s need %s%s%s  <- %d", s, st.goal, st.depth, TMPL[st.tmpl],
               st.thing >= 0 ? item_def(S.thing[st.thing].def).id : "-",
               st.need >= 0 ? item_def(S.thing[st.need].def).id : "-", st.need2 >= 0 ? " + " : "",
               st.need2 >= 0 ? item_def(S.thing[st.need2].def).id : "", st.parent);
        rv_log("           %s", task);
    }
}

const char *thing_name(int t)
{
    if (t < 0 || t >= S.nthing) return "nothing";
    return S.thing[t].name ? S.thing[t].name : item_def(S.thing[t].def).name;
}

void note_ctx(int ni, TextCtx *c)
{
    const Note &nt = S.note[ni];
    ctx_clear(c, nt.seed);
    c->code = nt.code[0] ? nt.code : 0;
    c->spot = nt.spot;
    c->spotm = nt.spotm;
    c->place = nt.place;
    c->item = nt.item;
    c->seq = nt.seq;
}
