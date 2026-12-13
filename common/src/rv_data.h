/* Revenant Risen: the text database (the text files in common/data).
 * See docs/data-format.md.
 * GPL-3.0-or-later; see LICENSE.
 */
#ifndef RV_DATA_H
#define RV_DATA_H

#include "rv_base.h"

struct Field { const char *key, *val; };

struct Rec {
    const char *type, *id;
    Field *f;
    int nf;
    const char *get(const char *key, int n = 0) const;
    const char *get_def(const char *key, const char *def) const { const char *v = get(key); return v ? v : def; }
    int count(const char *key) const;
    const char *pick(const char *key, Rng &r) const;
    float getf(const char *key, float def) const;
    int geti(const char *key, int def) const;
    bool has(const char *key) const { return get(key) != 0; }
};

struct List {
    const char *id;
    const char **e;
    int n, cap;
    const char *pick(Rng &r) const { return n ? e[r.below(n)] : 0; }
};

void db_init();
void db_add(const char *name, const char *text, int len);
void db_done();                             /* after the last file */

const Rec *db_rec(const char *type, const char *id);
int db_recs(const char *type, const Rec *const **out);
const Rec *db_random(const char *type, Rng &r);
const List *db_list(const char *id);
const char *db_pick(const char *list_id, Rng &r);

/* a weight by season from a record's line "key: autumn 3 winter 0": the
 * number after the season's name, or def when the line or the season is
 * not there */
float rec_season_weight(const Rec *r, const char *key, int season, float def);
/* whether a line of season names ("only: winter spring") allows the season;
 * true when the record has no such line */
bool rec_season_ok(const Rec *r, const char *key, int season);

/* key=value pairs inside a value: "inst=organ vol=0.5" */
float kv_f(const char *s, const char *key, float def);
bool kv_s(const char *s, const char *key, char *out, int cap);

#endif
