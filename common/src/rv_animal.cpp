/* Revenant Arisen: the island's animals as models (placeholder shapes: a
 * body and a head for each kind, until the real models are made).
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_animal.h"

namespace {

struct KindInfo {
    const char *name;
    float len, hgt;
    u32 col, head_col;
    int nvar;
};

const KindInfo KINDS[AN_COUNT] = {
    {"crow", 0.45f, 0.22f, 0x141418, 0x101012, 1},
    {"cat", 0.50f, 0.28f, 0x121214, 0x121214, 1},
    {"bat", 0.12f, 0.06f, 0x2a2220, 0x2a2220, 1},
    {"rat", 0.25f, 0.08f, 0x5a4c40, 0x5a4c40, 1},
    {"owl", 0.25f, 0.35f, 0x8a6a44, 0xd8c8a8, 1},
    {"gull", 0.45f, 0.30f, 0xe8e8e4, 0xf4f4f0, 1},
    {"sheep", 1.10f, 0.75f, 0xd8d2c0, 0x2a2420, 2},
    {"dog", 0.90f, 0.60f, 0x6a4a2a, 0x6a4a2a, 3},
    {"hare", 0.45f, 0.30f, 0x8a6a48, 0x8a6a48, 2},
    {"toad", 0.12f, 0.06f, 0x5a5a30, 0x5a5a30, 1},
    {"swan", 0.90f, 0.80f, 0xf2f2ee, 0xf2f2ee, 1},
    {"grim", 1.20f, 0.85f, 0x0c0c0e, 0x0c0c0e, 1},
};

struct Built {
    Group body, head;
    bool ok;
};
Built g_built[AN_COUNT];
MB ab;
bool ab_ok;

}  // namespace

int animal_variants(int kind) { return kind >= 0 && kind < AN_COUNT ? KINDS[kind].nvar : 1; }
float animal_length(int kind) { return kind >= 0 && kind < AN_COUNT ? KINDS[kind].len : 0.5f; }
float animal_height(int kind) { return kind >= 0 && kind < AN_COUNT ? KINDS[kind].hgt : 0.3f; }
const char *animal_name(int kind) { return kind >= 0 && kind < AN_COUNT ? KINDS[kind].name : "?"; }

int animal_by_name(const char *s)
{
    for (int k = 0; k < AN_COUNT; ++k)
        if (s && rv_streq(s, KINDS[k].name)) return k;
    return -1;
}

void animals_build(int detail)
{
    if (!ab_ok) { ab.init(&g_perm, 4000, 12000); ab_ok = true; }
    MB &b = ab;
    for (int k = 0; k < AN_COUNT; ++k) {
        const KindInfo &K = KINDS[k];
        b.reset();
        b.hex(K.col);
        b.box(-K.len * 0.2f, K.hgt * 0.35f, -K.len * 0.5f, K.len * 0.2f, K.hgt * 0.9f, K.len * 0.35f);
        b.finish(&g_built[k].body);
        b.reset();
        b.hex(K.head_col);
        b.box(-K.len * 0.1f, -K.len * 0.1f, -K.len * 0.1f, K.len * 0.1f, K.len * 0.1f, K.len * 0.15f);
        b.finish(&g_built[k].head);
        g_built[k].ok = true;
    }
    (void)detail;
}

void animals_free()
{
    for (int k = 0; k < AN_COUNT; ++k)
        if (g_built[k].ok) { g_built[k].body.free(); g_built[k].head.free(); g_built[k].ok = false; }
}

M4 animal_mouth(int kind, const M4 &world, const AnimalPose &p)
{
    const KindInfo &K = KINDS[kind < 0 || kind >= AN_COUNT ? 0 : kind];
    return world * M4::translate(0, K.hgt * 0.95f, K.len * 0.5f);
}

void animal_draw(int kind, int variant, const M4 &world, const AnimalPose &p, int flags, const float *tint)
{
    if (kind < 0 || kind >= AN_COUNT || !g_built[kind].ok) return;
    const KindInfo &K = KINDS[kind];
    float bob = (p.act == AA_FLY || p.act == AA_GLIDE) ? 0 : 0.01f * rv_sin(p.t * 3.0f);
    M4 m = world * M4::translate(0, bob, 0);
    g_built[kind].body.draw(&m, flags, tint);
    float down = (p.act == AA_PECK || p.act == AA_GRAZE) ? -K.hgt * 0.6f : 0;
    M4 h = world * M4::translate(0, K.hgt * 0.95f + down, K.len * 0.4f) * M4::rot_y(p.look) * M4::rot_x(-p.look_up);
    g_built[kind].head.draw(&h, flags, tint);
    (void)variant;
}
