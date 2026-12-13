/* Revenant Risen: the item database, and template text: {role.field},
 * {list:id}, {a|b|c} and the story's names, filled in as text is shown.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_story.h"

/* ---------------------------------------------------------------- items */

namespace {

ItemDef *defs;
int ndefs;
struct Recipe { short a, b, c, keep; };
Recipe *recipes;
int nrecipes;

const char *const KIND_NAMES[IK_COUNT] = {"quest", "tool", "trinket", "treasure", "gift", "weapon", "food", "note"};

}  // namespace

const char *const CLASS_NAMES[IC_NCLASS] = {"key", "tool", "part", "light", "paper", "book", "food", "drink",
                                            "clothing", "jewellery", "weapon", "keepsake", "toy", "trinket", "treasure", "money",
                                            "gift", "flower", "holy", "magic", "remedy", "poison", "quest"};

void items_init()
{
    const Rec *const *rs;
    int n = db_recs("item", &rs);
    defs = g_perm.make<ItemDef>(n + 1);
    ndefs = 0;
    for (int i = 0; i < n; ++i) {
        const Rec *r = rs[i];
        ItemDef &d = defs[ndefs++];
        d.rec = r;
        d.id = r->id;
        d.name = r->get_def("name", r->id);
        d.model = r->get_def("model", "crate");
        d.desc = r->get_def("desc", "");
        d.examine = r->get_def("examine", d.desc);
        d.tags = r->get_def("tags", "");
        d.verbs = r->get_def("verbs", "");
        d.points = r->geti("points", 0);
        d.damage = r->geti("damage", 0);
        d.kind = IK_TOOL;
        const char *k = r->get("kind");
        for (int j = 0; k && j < IK_COUNT; ++j)
            if (rv_streq(k, KIND_NAMES[j])) d.kind = j;
        /* its classes; without a class line, what its kind suggests */
        d.classes = 0;
        const char *cl = r->get("class");
        char w[24];
        for (int j = 0; cl && rv_word(cl, j, w, sizeof w); ++j) {
            int c = -1;
            for (int q = 0; q < IC_NCLASS - 1 && c < 0; ++q)
                if (rv_streq(w, CLASS_NAMES[q])) c = q;
            if (c < 0) rv_log("items: %s has an unknown class '%s'", d.id, w);
            else d.classes |= 1u << c;
        }
        if (!d.classes) {
            static const u32 BY_KIND[IK_COUNT] = {IC_KEEPSAKE, IC_TOOL, IC_TRINKET, IC_TREASURE, IC_GIFT, IC_WEAPON, IC_FOOD, IC_PAPER};
            d.classes = BY_KIND[d.kind];
        }
    }
    const List *l = db_list("combine");
    nrecipes = 0;
    recipes = g_perm.make<Recipe>(l ? l->n + 1 : 1);
    for (int i = 0; l && i < l->n; ++i) {
        char a[48], b[48], eq[8], c[48], kw[8], k[48];
        const char *s = l->e[i];
        if (!rv_word(s, 0, a, sizeof a) || !rv_word(s, 1, b, sizeof b) || !rv_word(s, 2, eq, sizeof eq) ||
            !rv_word(s, 3, c, sizeof c) || !rv_streq(eq, "="))
            continue;
        Recipe &rc = recipes[nrecipes];
        rc.a = (short)item_by_id(a);
        rc.b = (short)item_by_id(b);
        rc.c = (short)item_by_id(c);
        rc.keep = -1;
        if (rv_word(s, 4, kw, sizeof kw) && rv_streq(kw, "keep") && rv_word(s, 5, k, sizeof k)) rc.keep = (short)item_by_id(k);
        if (rc.a < 0 || rc.b < 0 || rc.c < 0) { rv_log("combine: bad recipe '%s'", s); continue; }
        ++nrecipes;
    }
    rv_log("items: %d, recipes %d", ndefs, nrecipes);
}

int item_count() { return ndefs; }
const ItemDef &item_def(int i) { return defs[rv_clamp(i, 0, ndefs - 1)]; }

int item_by_id(const char *id)
{
    for (int i = 0; i < ndefs; ++i)
        if (rv_streq(defs[i].id, id)) return i;
    return -1;
}

bool item_tag(int d, const char *tag) { return d >= 0 && d < ndefs && rv_word_in(defs[d].tags, tag); }
bool item_verb(int d, const char *verb) { return d >= 0 && d < ndefs && rv_word_in(defs[d].verbs, verb); }

int item_combine(int a, int b, int *keep)
{
    for (int i = 0; i < nrecipes; ++i) {
        const Recipe &r = recipes[i];
        if ((r.a == a && r.b == b) || (r.a == b && r.b == a)) {
            if (keep) *keep = r.keep;
            return r.c;
        }
    }
    return -1;
}

bool item_recipe(int def, int *a, int *b, int *keep)
{
    for (int i = 0; i < nrecipes; ++i)
        if (recipes[i].c == def) {
            *a = recipes[i].a;
            *b = recipes[i].b;
            *keep = recipes[i].keep;
            return true;
        }
    return false;
}

/* ---------------------------------------------------------------- text */

void ctx_clear(TextCtx *c, u32 seed)
{
    rv_memset(c, 0, sizeof *c);
    c->seed = seed;
}

void text_cap(char *s)
{
    if (s && s[0]) s[0] = (char)rv_toupper(s[0]);
}

const char *item_bare(const char *name)
{
    if (!name) return "";
    if (rv_starts(name, "a ")) return name + 2;
    if (rv_starts(name, "an ")) return name + 3;
    if (rv_starts(name, "the ")) return name + 4;
    if (rv_starts(name, "some ")) return name + 5;
    return name;
}

const char *person_name(const Person *p, char *buf, int cap)
{
    if (!p) { rv_strcpy(buf, "someone", cap); return buf; }
    if (p->title[0]) rv_fmt(buf, cap, "%s %s %s", p->title, p->first, p->last);
    else rv_fmt(buf, cap, "%s %s", p->first, p->last);
    return buf;
}

namespace {

/* the gendered words, written in their male form in the data */
const char *const GENDER[][2] = {
    {"he", "she"}, {"him", "her"}, {"his", "her"}, {"hers", "hers"}, {"himself", "herself"}, {"man", "woman"},
    {"boy", "girl"}, {"sir", "madam"}, {"lord", "lady"}, {"husband", "wife"}, {"son", "daughter"},
    {"brother", "sister"}, {"fiance", "fiancee"}, {"widower", "widow"}, {"men", "women"}, {"father", "mother"},
    {"king", "queen"}, {"gentleman", "lady"}, {"master", "mistress"}, {"lad", "lass"}
};

TextHeardFn g_heard;
int g_learn = 1;

const Person *ctx_person(const char *role, const TextCtx *c)
{
    if (rv_streq(role, "speaker")) return c ? c->speaker : 0;
    if (rv_streq(role, "subject")) return c ? c->subject : 0;
    if (rv_streq(role, "dead")) return c ? c->dead : 0;
    static const char *const R[R_COUNT] = {"player", "lover", "helper", "witch", "villain", "ghost", "elder", "child", "founder"};
    for (int i = 0; i < R_COUNT; ++i)
        if (rv_streq(role, R[i])) return role_person(i);
    return 0;
}

void put(char *out, int cap, int *n, const char *s, bool capf)
{
    if (!s) return;
    bool first = true;
    while (*s && *n < cap - 1) {
        char ch = *s++;
        if (first && capf) ch = (char)rv_toupper(ch);
        first = false;
        out[(*n)++] = ch;
    }
    out[*n] = 0;
}

const char *person_field(const Person *p, const char *f, char *buf, int cap)
{
    if (!p) return "someone";
    if (!f[0] || rv_streq(f, "name")) return person_name(p, buf, cap);
    if (rv_streq(f, "first")) return p->first;
    if (rv_streq(f, "last")) return p->last;
    if (rv_streq(f, "full")) { rv_fmt(buf, cap, "%s %s", p->first, p->last); return buf; }
    if (rv_streq(f, "title")) return p->title[0] ? p->title : (p->sex ? "Miss" : "Mr.");
    if (rv_streq(f, "age")) { rv_fmt(buf, cap, "%d", p->age); return buf; }
    if (rv_streq(f, "born")) { rv_fmt(buf, cap, "%d", p->born); return buf; }
    if (rv_streq(f, "died")) { rv_fmt(buf, cap, "%d", p->died ? p->died : g_story.year); return buf; }
    if (rv_streq(f, "job")) return p->job ? p->job : "islander";
    if (rv_streq(f, "home")) {
        if (p->home >= 0 && p->home < g_world_data.nplace) return g_world_data.place[p->home].name;
        return g_story.village;
    }
    if (rv_streq(f, "eyes")) return p->eyes ? p->eyes : "grey";
    if (rv_streq(f, "hair")) return p->hair ? p->hair : "dark";
    for (int i = 0; i < RV_COUNT(GENDER); ++i)
        if (rv_streq(f, GENDER[i][0])) return GENDER[i][p->sex ? 1 : 0];
    return "";
}

/* an entry of list id, or of id.<season>: the season's entries count
 * twice over, so the time of year shows through; with only, the season's
 * list alone (falling back on the plain one when it has none) */
const char *season_entry(const char *id, u32 h, bool only)
{
    char sid[64];
    rv_fmt(sid, sizeof sid, "%s.%s", id, season_name(g_story.season));
    const List *l = db_list(id), *ls = db_list(sid);
    int n = l && !only ? l->n : 0, ns = ls ? ls->n : 0;
    if (only && !ns) n = l ? l->n : 0;
    if (n + ns <= 0) return 0;
    u32 k = h % (u32)(n + 2 * ns);
    return (int)k < n ? l->e[k] : ls->e[((int)k - n) / 2];
}

const char *global(const char *k, char *buf, int cap, const TextCtx *c)
{
    const Story &S = g_story;
    if (rv_streq(k, "island")) return S.island;
    if (rv_streq(k, "region")) return S.coast;
    if (rv_streq(k, "sea")) return S.sea;
    if (rv_streq(k, "town")) return S.town;
    if (rv_streq(k, "year")) { rv_fmt(buf, cap, "%d", S.year); return buf; }
    if (rv_streq(k, "season")) return season_name(S.season);
    if (rv_streq(k, "month")) return S.month;
    if (rv_streq(k, "feast") || rv_streq(k, "season_feast")) return S.feast ? S.feast : "the feast";
    if (rv_streq(k, "snow")) return S.season == SEASON_WINTER && S.snow >= 0.5f ? "snow" : "frost";
    if (rv_streq(k, "church")) return S.church;
    if (rv_streq(k, "law")) {
        /* the words the police speak in: "Stop, in the Queen's name!" */
        const char *l = S.region ? S.region->get_def("law", "republic") : "republic";
        if (rv_streq(l, "crown")) return S.year >= 1837 && S.year <= 1901 ? "in the Queen's name" : "in the King's name";
        if (rv_streq(l, "king")) return "in the King's name";
        return "in the name of the law";
    }
    if (rv_streq(k, "village")) return S.village;
    if (rv_streq(k, "saint")) return S.saint;
    if (rv_streq(k, "menace")) return S.menace;
    if (rv_streq(k, "ship")) return S.ship;
    if (rv_streq(k, "vehicle")) return S.vehicle[0] ? S.vehicle : "the boat";
    if (rv_streq(k, "vehicle_place")) return S.vehicle_place[0] ? S.vehicle_place : "the jetty";
    if (rv_streq(k, "landing")) return S.spawn_place >= 0 && S.spawn_place < g_world_data.nplace ? g_world_data.place[S.spawn_place].name : "the shore";
    if (rv_streq(k, "hour")) return "this hour";
    if (!c) return 0;
    if (rv_streq(k, "item")) return item_bare(c->item);
    if (rv_streq(k, "item.a")) return c->item;
    if (rv_streq(k, "target")) return item_bare(c->target);
    if (rv_streq(k, "place")) return c->place;
    if (rv_streq(k, "spot")) return c->spot;
    if (rv_streq(k, "spotm")) return c->spotm;
    if (rv_streq(k, "code")) return c->code;
    if (rv_streq(k, "seq")) return c->seq;
    if (rv_streq(k, "want")) return c->want;
    if (rv_streq(k, "tool")) return item_bare(c->tool);
    if (rv_streq(k, "answer")) return c->answer;
    return 0;
}

int expand(char *out, int cap, int n, const char *t, const TextCtx *c, u32 *rs, int depth);

void expand_brace(char *out, int cap, int *n, const char *in, int len, const TextCtx *c, u32 *rs, int depth)
{
    char key[96];
    if (len >= (int)sizeof key) len = (int)sizeof key - 1;
    rv_memcpy(key, in, (u32)len);
    key[len] = 0;
    /* alternatives */
    int bars = 0;
    for (int i = 0; i < len; ++i) bars += key[i] == '|';
    if (bars) {
        *rs = rv_hash32(*rs + 0x51ed27u);
        int pick = (int)(*rs % (u32)(bars + 1));
        const char *s = key;
        for (int i = 0; i < pick; ++i) s = rv_strstr(s, "|") + 1;
        const char *e = rv_strstr(s, "|");
        int sl = e ? (int)(e - s) : rv_strlen(s);
        char alt[96];
        rv_memcpy(alt, s, (u32)sl);
        alt[sl] = 0;
        *n = expand(out, cap, *n, alt, c, rs, depth + 1);
        return;
    }
    bool capf = key[0] >= 'A' && key[0] <= 'Z';
    char low[96];
    for (int i = 0; i <= len; ++i) low[i] = (char)rv_tolower(key[i]);
    char buf[160];
    if (rv_starts(low, "list:") || rv_starts(low, "seasonal:")) {
        /* {list:id} draws from the list and from id.<season> as well;
         * {seasonal:id} from id.<season> alone */
        bool only = low[0] == 's';
        const char *id = low + (only ? 9 : 5);
        *rs = rv_hash32(*rs + 0x2c1b3c6du);
        const char *e = season_entry(id, *rs, only);
        if (e) {
            char tmp[512];
            int m = expand(tmp, sizeof tmp, 0, e, c, rs, depth + 1);
            (void)m;
            put(out, cap, n, tmp, capf);
        }
        return;
    }
    const char *g = global(low, buf, sizeof buf, c);
    if (g) { put(out, cap, n, g, capf); return; }
    /* role.field */
    char role[32], field[32];
    const char *dot = rv_strstr(low, ".");
    if (dot) {
        int rl = (int)(dot - low);
        if (rl >= (int)sizeof role) rl = (int)sizeof role - 1;
        rv_memcpy(role, low, (u32)rl);
        role[rl] = 0;
        rv_strcpy(field, dot + 1, sizeof field);
    } else {
        rv_strcpy(role, low, sizeof role);
        field[0] = 0;
    }
    const Person *p = ctx_person(role, c);
    if (p) {
        if (g_learn && g_heard && (!field[0] || rv_streq(field, "name") || rv_streq(field, "first") ||
                                   rv_streq(field, "last") || rv_streq(field, "full")))
            g_heard(p);
        put(out, cap, n, person_field(p, field, buf, sizeof buf), capf);
        return;
    }
    /* unknown: leave a plain word rather than braces */
    put(out, cap, n, dot ? dot + 1 : low, capf);
}

int expand(char *out, int cap, int n, const char *t, const TextCtx *c, u32 *rs, int depth)
{
    if (!t || depth > 6) return n;
    while (*t && n < cap - 1) {
        if (*t == '{') {
            const char *e = rv_strstr(t, "}");
            if (!e) break;
            expand_brace(out, cap, &n, t + 1, (int)(e - t - 1), c, rs, depth);
            t = e + 1;
        } else if (*t == '\\' && t[1] == 'n') {
            out[n++] = '\n';
            t += 2;
        } else {
            out[n++] = *t++;
        }
    }
    out[n] = 0;
    return n;
}

}  // namespace

int text_expand(char *out, int cap, const char *tmpl, const TextCtx *c)
{
    u32 rs = c ? c->seed : 0x1234u;
    out[0] = 0;
    int n = expand(out, cap, 0, tmpl, c, &rs, 0);
    /* "a" before a vowel sound, where the text was joined */
    for (int i = 0; i + 2 < n; ++i) {
        if ((i == 0 || out[i - 1] == ' ') && (out[i] == 'a' || out[i] == 'A') && out[i + 1] == ' ') {
            char nx = (char)rv_tolower(out[i + 2]);
            if ((nx == 'a' || nx == 'e' || nx == 'i' || nx == 'o') && n < cap - 1) {
                rv_memmove(out + i + 2, out + i + 1, (u32)(n - i));
                out[i + 1] = 'n';
                ++n;
            }
        }
    }
    return n;
}

const char *text_frame(const char *tmpl, const TextCtx *c)
{
    char *b = (char *)g_frame.alloc(1024);
    text_expand(b, 1024, tmpl, c);
    return b;
}

const char *rec_text(const Rec *r, const char *key, const TextCtx *c)
{
    if (!r) return "";
    /* the lines for key.<season> are among them, and count twice */
    char sk[64];
    rv_fmt(sk, sizeof sk, "%s.%s", key, season_name(g_story.season));
    int n = r->count(key), ns = r->count(sk);
    if (!n && !ns) return "";
    u32 s = rv_hash2(c ? c->seed : 0, rv_hash_str(key));
    if (!ns) return text_frame(r->get(key, (int)(s % (u32)n)), c);
    int k = (int)(s % (u32)(n + 2 * ns));
    return text_frame(k < n ? r->get(key, k) : r->get(sk, (k - n) / 2), c);
}

const char *season_line(const char *list_id, u32 h)
{
    return season_entry(list_id, h, false);
}

void text_set_heard(TextHeardFn fn) { g_heard = fn; }

int text_learn(int on)
{
    int was = g_learn;
    g_learn = on;
    return was;
}
