/* Revenant Risen: the text database parser.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_data.h"

namespace {

enum { HASH = 8192, MAX_TYPES = 64 };

Rec **recs;
int nrecs, caprecs;
List **lists;
int nlists, caplists;
int rec_hash[HASH];     /* index + 1 into recs, 0 empty */
int list_hash[HASH];

struct TypeIndex { const char *type; const Rec **r; int n; };
TypeIndex types[MAX_TYPES];
int ntypes;

u32 key_hash(const char *type, const char *id) { return rv_hash2(rv_hash_str(type), rv_hash_str(id)); }

Rec **find_slot(const char *type, const char *id, int *slot)
{
    u32 h = key_hash(type, id) & (HASH - 1);
    while (rec_hash[h]) {
        Rec *r = recs[rec_hash[h] - 1];
        if (!rv_strcmp(r->type, type) && !rv_strcmp(r->id, id)) { *slot = (int)h; return &recs[rec_hash[h] - 1]; }
        h = (h + 1) & (HASH - 1);
    }
    *slot = (int)h;
    return 0;
}

void add_rec(Rec *r)
{
    int slot;
    Rec **p = find_slot(r->type, r->id, &slot);
    if (p) { *p = r; return; }      /* a later record replaces the earlier */
    if (nrecs == caprecs) {
        Rec **n = g_perm.make<Rec *>(caprecs * 2);
        rv_memcpy(n, recs, sizeof(Rec *) * (u32)nrecs);
        recs = n;
        caprecs *= 2;
    }
    if (nrecs >= HASH * 3 / 4) rv_fatal("data: too many records");
    recs[nrecs++] = r;
    rec_hash[slot] = nrecs;
}

List *get_list(const char *id)
{
    u32 h = rv_hash_str(id) & (HASH - 1);
    while (list_hash[h]) {
        List *l = lists[list_hash[h] - 1];
        if (!rv_strcmp(l->id, id)) return l;
        h = (h + 1) & (HASH - 1);
    }
    if (nlists == caplists) {
        List **n = g_perm.make<List *>(caplists * 2);
        rv_memcpy(n, lists, sizeof(List *) * (u32)nlists);
        lists = n;
        caplists *= 2;
    }
    List *l = g_perm.make<List>();
    l->id = g_perm.dup(id);
    l->cap = 16;
    l->e = g_perm.make<const char *>(l->cap);
    lists[nlists++] = l;
    list_hash[h] = nlists;
    return l;
}

void list_add(List *l, const char *s)
{
    if (l->n == l->cap) {
        const char **n = g_perm.make<const char *>(l->cap * 2);
        rv_memcpy(n, l->e, sizeof(char *) * (u32)l->n);
        l->e = n;
        l->cap *= 2;
    }
    l->e[l->n++] = s;
}

/* a value keeps "\n" escapes as real line breaks */
char *unescape(const char *s, int n)
{
    char *d = (char *)g_perm.alloc((u32)n + 1);
    int j = 0;
    for (int i = 0; i < n; ++i) {
        if (s[i] == '\\' && i + 1 < n && s[i + 1] == 'n') { d[j++] = '\n'; ++i; }
        else d[j++] = s[i];
    }
    d[j] = 0;
    return d;
}

void close_rec(Rec *cur, Field *fields, int nf)
{
    cur->f = g_perm.make<Field>(nf);
    rv_memcpy(cur->f, fields, sizeof(Field) * (u32)nf);
    cur->nf = nf;
    add_rec(cur);
}

}  /* namespace */

void db_init()
{
    nrecs = 0;
    caprecs = 1024;
    recs = g_perm.make<Rec *>(caprecs);
    nlists = 0;
    caplists = 256;
    lists = g_perm.make<List *>(caplists);
    rv_memset(rec_hash, 0, sizeof rec_hash);
    rv_memset(list_hash, 0, sizeof list_hash);
    ntypes = 0;
}

void db_add(const char *name, const char *text, int len)
{
    int pos = 0, line = 0, nf = 0;
    Rec *cur = 0;
    List *curlist = 0;
    static Field fields[1024];

    while (pos < len) {
        int start = pos;
        while (pos < len && text[pos] != '\n') ++pos;
        int a = start, b = pos;
        if (pos < len) ++pos;
        ++line;
        while (a < b && rv_isspace(text[a])) ++a;
        while (b > a && rv_isspace(text[b - 1])) --b;
        if (a == b || text[a] == '#') continue;

        if (text[a] == '@') {
            if (cur) { close_rec(cur, fields, nf); cur = 0; }
            curlist = 0;
            nf = 0;
            int t0 = a + 1, t1 = t0;
            while (t1 < b && !rv_isspace(text[t1])) ++t1;
            int i0 = t1;
            while (i0 < b && rv_isspace(text[i0])) ++i0;
            if (t1 - t0 == 4 && !rv_strncmp(text + t0, "list", 4)) {
                char idbuf[128];
                int n = rv_min(b - i0, 127);
                rv_memcpy(idbuf, text + i0, (u32)n);
                idbuf[n] = 0;
                curlist = get_list(idbuf);
            } else {
                cur = g_perm.make<Rec>();
                cur->type = g_perm.dupn(text + t0, t1 - t0);
                cur->id = g_perm.dupn(text + i0, b - i0);
            }
            continue;
        }
        if (curlist) { list_add(curlist, unescape(text + a, b - a)); continue; }
        if (!cur) continue;
        int c = a;
        while (c < b && text[c] != ':') ++c;
        if (c == b) { rv_log("%s:%d: line without a key", name, line); continue; }
        int v = c + 1;
        while (v < b && rv_isspace(text[v])) ++v;
        int k1 = c;
        while (k1 > a && rv_isspace(text[k1 - 1])) --k1;
        if (nf < RV_COUNT(fields)) {
            fields[nf].key = g_perm.dupn(text + a, k1 - a);
            fields[nf].val = unescape(text + v, b - v);
            ++nf;
        }
    }
    if (cur) close_rec(cur, fields, nf);
}

void db_done()
{
    ntypes = 0;
    for (int i = 0; i < nrecs; ++i) {
        int t;
        for (t = 0; t < ntypes; ++t) if (!rv_strcmp(types[t].type, recs[i]->type)) break;
        if (t == ntypes && ntypes < MAX_TYPES) { types[ntypes].type = recs[i]->type; types[ntypes].n = 0; ++ntypes; }
        if (t < ntypes) types[t].n++;
    }
    for (int t = 0; t < ntypes; ++t) {
        types[t].r = g_perm.make<const Rec *>(types[t].n + 1);
        types[t].n = 0;
    }
    for (int i = 0; i < nrecs; ++i)
        for (int t = 0; t < ntypes; ++t)
            if (!rv_strcmp(types[t].type, recs[i]->type)) { types[t].r[types[t].n++] = recs[i]; break; }
    rv_log("data: %d records of %d types, %d lists", nrecs, ntypes, nlists);
}

const Rec *db_rec(const char *type, const char *id)
{
    int slot;
    if (!type || !id) return 0;
    Rec **p = find_slot(type, id, &slot);
    return p ? *p : 0;
}

int db_recs(const char *type, const Rec *const **out)
{
    for (int t = 0; t < ntypes; ++t)
        if (!rv_strcmp(types[t].type, type)) { *out = types[t].r; return types[t].n; }
    *out = 0;
    return 0;
}

const Rec *db_random(const char *type, Rng &r)
{
    const Rec *const *a;
    int n = db_recs(type, &a);
    return n ? a[r.below(n)] : 0;
}

const List *db_list(const char *id)
{
    u32 h = rv_hash_str(id) & (HASH - 1);
    while (list_hash[h]) {
        List *l = lists[list_hash[h] - 1];
        if (!rv_strcmp(l->id, id)) return l;
        h = (h + 1) & (HASH - 1);
    }
    return 0;
}

const char *db_pick(const char *id, Rng &r)
{
    const List *l = db_list(id);
    return l ? l->pick(r) : 0;
}

const char *Rec::get(const char *key, int n) const
{
    for (int i = 0; i < nf; ++i)
        if (!rv_strcmp(f[i].key, key)) { if (n == 0) return f[i].val; --n; }
    return 0;
}

int Rec::count(const char *key) const
{
    int n = 0;
    for (int i = 0; i < nf; ++i) if (!rv_strcmp(f[i].key, key)) ++n;
    return n;
}

const char *Rec::pick(const char *key, Rng &r) const
{
    int n = count(key);
    return n ? get(key, r.below(n)) : 0;
}

float rec_season_weight(const Rec *r, const char *key, int season, float def)
{
    const char *v = r ? r->get(key) : 0;
    if (!v) return def;
    const char *nm = season_name(season);
    char w[24], k[16];
    for (int i = 0; rv_word(v, i, w, sizeof w); ++i) {
        if (!rv_streq(w, nm)) continue;
        return rv_word(v, i + 1, k, sizeof k) && (rv_isdigit(k[0]) || k[0] == '.') ? rv_atof(k) : def;
    }
    return def;
}

bool rec_season_ok(const Rec *r, const char *key, int season)
{
    const char *v = r ? r->get(key) : 0;
    return !v || rv_word_in(v, season_name(season));
}

float Rec::getf(const char *key, float def) const { const char *v = get(key); return v ? rv_atof(v) : def; }
int Rec::geti(const char *key, int def) const { const char *v = get(key); return v ? rv_atoi(v) : def; }

static const char *kv_find(const char *s, const char *key)
{
    int n = rv_strlen(key);
    if (!s) return 0;
    const char *p = s;
    while (*p) {
        while (*p && rv_isspace(*p)) ++p;
        if (!rv_strncmp(p, key, n) && p[n] == '=') return p + n + 1;
        while (*p && !rv_isspace(*p)) ++p;
    }
    return 0;
}

float kv_f(const char *s, const char *key, float def)
{
    const char *v = kv_find(s, key);
    return v ? rv_atof(v) : def;
}

bool kv_s(const char *s, const char *key, char *out, int cap)
{
    const char *v = kv_find(s, key);
    int n = 0;
    if (!v) { if (cap) out[0] = 0; return false; }
    while (v[n] && !rv_isspace(v[n]) && n < cap - 1) { out[n] = v[n]; ++n; }
    out[n] = 0;
    return true;
}
