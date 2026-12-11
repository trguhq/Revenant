/* Revenant: the text database parser.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_data.h"

#define DATA_HASH 8192
#define MAX_TYPES 64

static RvRec **recs;
static int nrecs, caprecs;
static RvList **lists;
static int nlists, caplists;
static int rec_hash[DATA_HASH];    /* index + 1 into recs, 0 empty */
static int list_hash[DATA_HASH];

typedef struct { const char *type; RvRec **r; int n; } TypeIndex;
static TypeIndex types[MAX_TYPES];
static int ntypes;

static u32 key_hash(const char *type, const char *id)
{
    return rv_hash2(rv_hash_str(type), rv_hash_str(id));
}

void rv_data_init(void)
{
    nrecs = 0; caprecs = 1024;
    recs = (RvRec **)rv_alloc(&g_perm, sizeof(RvRec *) * (u32)caprecs);
    nlists = 0; caplists = 256;
    lists = (RvList **)rv_alloc(&g_perm, sizeof(RvList *) * (u32)caplists);
    rv_memset(rec_hash, 0, sizeof rec_hash);
    rv_memset(list_hash, 0, sizeof list_hash);
    ntypes = 0;
}

static RvRec **find_slot(const char *type, const char *id, int *slot)
{
    u32 h = key_hash(type, id) & (DATA_HASH - 1);
    while (rec_hash[h]) {
        RvRec *r = recs[rec_hash[h] - 1];
        if (!rv_strcmp(r->type, type) && !rv_strcmp(r->id, id)) { *slot = (int)h; return &recs[rec_hash[h] - 1]; }
        h = (h + 1) & (DATA_HASH - 1);
    }
    *slot = (int)h;
    return NULL;
}

RvRec *rv_rec(const char *type, const char *id)
{
    int slot;
    RvRec **p;
    if (!type || !id) return NULL;
    p = find_slot(type, id, &slot);
    return p ? *p : NULL;
}

static void add_rec(RvRec *r)
{
    int slot;
    RvRec **p = find_slot(r->type, r->id, &slot);
    if (p) { *p = r; return; }      /* a later record replaces the earlier */
    if (nrecs == caprecs) {
        RvRec **n = (RvRec **)rv_alloc(&g_perm, sizeof(RvRec *) * (u32)caprecs * 2);
        rv_memcpy(n, recs, sizeof(RvRec *) * (u32)nrecs);
        recs = n;
        caprecs *= 2;
    }
    if (nrecs >= DATA_HASH * 3 / 4) rv_fatal("data: too many records");
    recs[nrecs++] = r;
    rec_hash[slot] = nrecs;
}

RvList *rv_list(const char *id)
{
    u32 h = rv_hash_str(id) & (DATA_HASH - 1);
    while (list_hash[h]) {
        RvList *l = lists[list_hash[h] - 1];
        if (!rv_strcmp(l->id, id)) return l;
        h = (h + 1) & (DATA_HASH - 1);
    }
    return NULL;
}

static RvList *get_list(const char *id)
{
    u32 h = rv_hash_str(id) & (DATA_HASH - 1);
    RvList *l;
    while (list_hash[h]) {
        l = lists[list_hash[h] - 1];
        if (!rv_strcmp(l->id, id)) return l;
        h = (h + 1) & (DATA_HASH - 1);
    }
    if (nlists == caplists) {
        RvList **n = (RvList **)rv_alloc(&g_perm, sizeof(RvList *) * (u32)caplists * 2);
        rv_memcpy(n, lists, sizeof(RvList *) * (u32)nlists);
        lists = n;
        caplists *= 2;
    }
    l = (RvList *)rv_alloc(&g_perm, sizeof(RvList));
    l->id = rv_strdup(&g_perm, id);
    l->cap = 16;
    l->e = (const char **)rv_alloc(&g_perm, sizeof(char *) * (u32)l->cap);
    lists[nlists++] = l;
    list_hash[h] = nlists;
    return l;
}

static void list_add(RvList *l, const char *s)
{
    if (l->n == l->cap) {
        const char **n = (const char **)rv_alloc(&g_perm, sizeof(char *) * (u32)l->cap * 2);
        rv_memcpy(n, l->e, sizeof(char *) * (u32)l->n);
        l->e = n;
        l->cap *= 2;
    }
    l->e[l->n++] = s;
}

/* Values keep "\n" escapes as real line breaks. */
static char *unescape(const char *s, int n)
{
    char *d = (char *)rv_alloc(&g_perm, (u32)n + 1);
    int i, j = 0;
    for (i = 0; i < n; ++i) {
        if (s[i] == '\\' && i + 1 < n && s[i + 1] == 'n') { d[j++] = '\n'; ++i; }
        else d[j++] = s[i];
    }
    d[j] = 0;
    return d;
}

void rv_data_add(const char *name, const char *text, int len)
{
    int pos = 0, line = 0;
    RvRec *cur = NULL;
    RvList *curlist = NULL;
    RvField fields[512];
    int nf = 0;

    while (pos < len) {
        int start = pos, end, a, b;
        while (pos < len && text[pos] != '\n') ++pos;
        end = pos;
        if (pos < len) ++pos;
        ++line;
        a = start; b = end;
        while (a < b && rv_isspace(text[a])) ++a;
        while (b > a && rv_isspace(text[b - 1])) --b;
        if (a == b || text[a] == '#') continue;

        if (text[a] == '@') {
            int t0 = a + 1, t1, i0, i1;
            if (cur) {
                cur->f = (RvField *)rv_alloc(&g_perm, sizeof(RvField) * (u32)(nf ? nf : 1));
                rv_memcpy(cur->f, fields, sizeof(RvField) * (u32)nf);
                cur->nf = nf;
                add_rec(cur);
                cur = NULL;
            }
            curlist = NULL;
            nf = 0;
            t1 = t0;
            while (t1 < b && !rv_isspace(text[t1])) ++t1;
            i0 = t1;
            while (i0 < b && rv_isspace(text[i0])) ++i0;
            i1 = b;
            if (t1 - t0 == 4 && !rv_strncmp(text + t0, "list", 4)) {
                char *id = rv_strndup(&g_frame, text + i0, i1 - i0);
                curlist = get_list(id);
            } else {
                cur = (RvRec *)rv_alloc(&g_perm, sizeof(RvRec));
                cur->type = rv_strndup(&g_perm, text + t0, t1 - t0);
                cur->id = rv_strndup(&g_perm, text + i0, i1 - i0);
            }
            continue;
        }
        if (curlist) {
            list_add(curlist, unescape(text + a, b - a));
            continue;
        }
        if (cur) {
            int c = a, v;
            while (c < b && text[c] != ':') ++c;
            if (c == b) { rv_log("%s:%d: line without key", name, line); continue; }
            v = c + 1;
            while (v < b && rv_isspace(text[v])) ++v;
            {
                int k1 = c;
                while (k1 > a && rv_isspace(text[k1 - 1])) --k1;
                if (nf < RV_COUNT(fields)) {
                    fields[nf].key = rv_strndup(&g_perm, text + a, k1 - a);
                    fields[nf].val = unescape(text + v, b - v);
                    ++nf;
                }
            }
        }
    }
    if (cur) {
        cur->f = (RvField *)rv_alloc(&g_perm, sizeof(RvField) * (u32)(nf ? nf : 1));
        rv_memcpy(cur->f, fields, sizeof(RvField) * (u32)nf);
        cur->nf = nf;
        add_rec(cur);
    }
}

void rv_data_done(void)
{
    int i, t;
    ntypes = 0;
    for (i = 0; i < nrecs; ++i) {
        for (t = 0; t < ntypes; ++t) if (!rv_strcmp(types[t].type, recs[i]->type)) break;
        if (t == ntypes && ntypes < MAX_TYPES) { types[ntypes].type = recs[i]->type; types[ntypes].n = 0; ++ntypes; }
        if (t < ntypes) types[t].n++;
    }
    for (t = 0; t < ntypes; ++t) {
        types[t].r = (RvRec **)rv_alloc(&g_perm, sizeof(RvRec *) * (u32)(types[t].n + 1));
        types[t].n = 0;
    }
    for (i = 0; i < nrecs; ++i)
        for (t = 0; t < ntypes; ++t)
            if (!rv_strcmp(types[t].type, recs[i]->type)) { types[t].r[types[t].n++] = recs[i]; break; }
    rv_log("data: %d records of %d types, %d lists", nrecs, ntypes, nlists);
}

int rv_recs(const char *type, RvRec ***out)
{
    int t;
    for (t = 0; t < ntypes; ++t)
        if (!rv_strcmp(types[t].type, type)) { *out = types[t].r; return types[t].n; }
    *out = NULL;
    return 0;
}

RvRec *rv_rec_random(const char *type, RvRng *r)
{
    RvRec **a;
    int n = rv_recs(type, &a);
    return n ? a[rv_randi(r, n)] : NULL;
}

const char *rv_get(const RvRec *r, const char *key) { return rv_get_n(r, key, 0); }

const char *rv_get_def(const RvRec *r, const char *key, const char *def)
{
    const char *v = rv_get(r, key);
    return v ? v : def;
}

int rv_count(const RvRec *r, const char *key)
{
    int i, n = 0;
    if (!r) return 0;
    for (i = 0; i < r->nf; ++i) if (!rv_strcmp(r->f[i].key, key)) ++n;
    return n;
}

const char *rv_get_n(const RvRec *r, const char *key, int n)
{
    int i;
    if (!r) return NULL;
    for (i = 0; i < r->nf; ++i)
        if (!rv_strcmp(r->f[i].key, key)) { if (n == 0) return r->f[i].val; --n; }
    return NULL;
}

const char *rv_pick(const RvRec *r, const char *key, RvRng *rng)
{
    int n = rv_count(r, key);
    if (!n) return NULL;
    return rv_get_n(r, key, rv_randi(rng, n));
}

float rv_getf(const RvRec *r, const char *key, float def)
{
    const char *v = rv_get(r, key);
    return v ? rv_atof(v) : def;
}

int rv_geti(const RvRec *r, const char *key, int def)
{
    const char *v = rv_get(r, key);
    return v ? rv_atoi(v) : def;
}

const char *rv_list_pick(const char *id, RvRng *rng)
{
    RvList *l = rv_list(id);
    if (!l || !l->n) return NULL;
    return l->e[rv_randi(rng, l->n)];
}

static const char *kv_find(const char *s, const char *key)
{
    int n = rv_strlen(key);
    const char *p = s;
    if (!s) return NULL;
    while (*p) {
        while (*p && rv_isspace(*p)) ++p;
        if (!rv_strncmp(p, key, n) && p[n] == '=') return p + n + 1;
        while (*p && !rv_isspace(*p)) ++p;
    }
    return NULL;
}

float rv_kv_f(const char *s, const char *key, float def)
{
    const char *v = kv_find(s, key);
    return v ? rv_atof(v) : def;
}

int rv_kv_s(const char *s, const char *key, char *out, int cap)
{
    const char *v = kv_find(s, key);
    int n = 0;
    if (!v) { if (cap) out[0] = 0; return 0; }
    while (v[n] && !rv_isspace(v[n]) && n < cap - 1) { out[n] = v[n]; ++n; }
    out[n] = 0;
    return 1;
}

int rv_word(const char *s, int n, char *out, int cap)
{
    int k = 0;
    if (cap) out[0] = 0;
    if (!s) return 0;
    while (*s) {
        while (*s && rv_isspace(*s)) ++s;
        if (!*s) break;
        if (n == 0) {
            while (*s && !rv_isspace(*s) && k < cap - 1) out[k++] = *s++;
            out[k] = 0;
            return 1;
        }
        while (*s && !rv_isspace(*s)) ++s;
        --n;
    }
    return 0;
}

int rv_nwords(const char *s)
{
    int n = 0;
    if (!s) return 0;
    while (*s) {
        while (*s && rv_isspace(*s)) ++s;
        if (!*s) break;
        ++n;
        while (*s && !rv_isspace(*s)) ++s;
    }
    return n;
}
