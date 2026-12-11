/* Revenant: the text database (common/data/*.txt). See docs/data-format.md.
 * GPL-3.0-or-later; see LICENSE.
 */
#ifndef RV_DATA_H
#define RV_DATA_H

#include "rv_base.h"

typedef struct { const char *key, *val; } RvField;

typedef struct RvRec {
    const char *type, *id;
    RvField *f;
    int nf;
} RvRec;

typedef struct {
    const char *id;
    const char **e;
    int n, cap;
} RvList;

void rv_data_init(void);
void rv_data_add(const char *name, const char *text, int len);
void rv_data_done(void);           /* after the last file: index by type */

RvRec *rv_rec(const char *type, const char *id);
int rv_recs(const char *type, RvRec ***out);
RvRec *rv_rec_random(const char *type, RvRng *r);

const char *rv_get(const RvRec *r, const char *key);
const char *rv_get_def(const RvRec *r, const char *key, const char *def);
int rv_count(const RvRec *r, const char *key);
const char *rv_get_n(const RvRec *r, const char *key, int n);
const char *rv_pick(const RvRec *r, const char *key, RvRng *rng);
float rv_getf(const RvRec *r, const char *key, float def);
int rv_geti(const RvRec *r, const char *key, int def);

RvList *rv_list(const char *id);
const char *rv_list_pick(const char *id, RvRng *rng);

/* key=value pairs inside a value: "inst=organ vol=0.5" */
float rv_kv_f(const char *s, const char *key, float def);
int rv_kv_s(const char *s, const char *key, char *out, int cap);

/* the n-th space-separated word of s, into out; returns 0 past the end */
int rv_word(const char *s, int n, char *out, int cap);
int rv_nwords(const char *s);

#endif
