/* Revenant Risen: the library of stock models drawn from basic shapes.
 * Every prop stands on y = 0, faces +z and is measured in metres; things
 * that hang on a wall (PF_WALL) have their back at z = 0 and their lowest
 * edge at y = 0. A seed varies each one; the builder's detail sets how
 * round things are. Trees and plants are kept cheap: a wood is hundreds of
 * them, and the slowest machine draws two or three thousand triangles.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_props.h"

namespace {

const float PI = RV_PI;
const float HPI = RV_PI * 0.5f;

/* faces of MB::box */
enum { F_NX = 1, F_PX = 2, F_NY = 4, F_PY = 8, F_NZ = 16, F_PZ = 32, F_ALL = 63, F_NOBOT = 59, F_SIDES = 51 };

const PropInfo INFO[] = {
    /* trees */
    {"oak", 0.6f, 11.0f, PF_TREE | PF_BLOCK},
    {"yew", 0.7f, 8.0f, PF_TREE | PF_BLOCK},
    {"pine", 0.35f, 13.0f, PF_TREE | PF_BLOCK},
    {"fir", 0.45f, 11.0f, PF_TREE | PF_BLOCK},
    {"birch", 0.25f, 10.0f, PF_TREE | PF_BLOCK},
    {"willow", 0.55f, 8.0f, PF_TREE | PF_BLOCK},
    {"hawthorn", 0.3f, 5.0f, PF_TREE | PF_BLOCK},
    {"apple", 0.3f, 5.0f, PF_TREE | PF_BLOCK},
    {"cypress", 0.7f, 12.0f, PF_TREE | PF_BLOCK},
    {"dead_tree", 0.35f, 8.0f, PF_TREE | PF_BLOCK},
    /* small plants */
    {"gorse", 0.7f, 1.0f, PF_PLANT},
    {"heather", 0.6f, 0.45f, PF_PLANT},
    {"bramble", 0.7f, 0.8f, PF_PLANT},
    {"fern", 0.5f, 0.7f, PF_PLANT},
    {"reed", 0.3f, 1.6f, PF_PLANT},
    {"bush", 0.7f, 1.3f, PF_PLANT},
    {"hedge", 0.5f, 1.6f, PF_SEGMENT | PF_BLOCK},
    {"rose", 0.4f, 0.9f, PF_PLANT},
    {"toadstool", 0.1f, 0.2f, PF_PLANT},
    {"grass", 0.2f, 0.4f, PF_PLANT},
    {"flowers", 0.2f, 0.45f, PF_PLANT},
    {"woodflowers", 0.2f, 0.45f, PF_PLANT},
    /* stone */
    {"rock", 0.5f, 0.7f, PF_BLOCK},
    {"boulder", 1.3f, 2.2f, PF_BLOCK},
    {"sea_stack", 3.5f, 14.0f, PF_BLOCK},
    {"pebbles", 0.3f, 0.1f, 0},
    /* the dead */
    {"headstone", 0.35f, 0.95f, PF_GRAVE | PF_BLOCK},
    {"celtic_cross", 0.4f, 1.8f, PF_GRAVE | PF_BLOCK},
    {"grave_angel", 0.55f, 2.3f, PF_GRAVE | PF_BLOCK},
    {"tomb_chest", 1.0f, 1.0f, PF_GRAVE | PF_BLOCK},
    {"obelisk", 0.6f, 3.2f, PF_GRAVE | PF_BLOCK},
    {"grave_mound", 0.9f, 0.35f, PF_GRAVE},
    {"grave_open", 1.0f, 0.5f, PF_GRAVE | PF_BLOCK},
    {"iron_rail", 0.05f, 1.15f, PF_SEGMENT | PF_BLOCK},
    {"skull", 0.1f, 0.2f, 0},
    {"bones", 0.4f, 0.1f, 0},
    /* old stones */
    {"standing_stone", 0.7f, 3.3f, PF_BLOCK},
    {"trilithon", 1.8f, 4.3f, PF_BLOCK},
    {"small_stone", 0.4f, 1.0f, PF_BLOCK},
    {"altar_stone", 1.2f, 1.0f, PF_BLOCK},
    /* outdoors */
    {"fence", 0.1f, 1.1f, PF_SEGMENT | PF_BLOCK},
    {"stone_wall", 0.35f, 1.25f, PF_SEGMENT | PF_BLOCK},
    {"gate", 1.0f, 1.3f, PF_BLOCK},
    {"lamp_post", 0.2f, 3.6f, PF_BLOCK | PF_LIGHT},
    {"bench", 0.8f, 0.9f, PF_BLOCK | PF_SEAT},
    {"well", 1.0f, 2.7f, PF_BLOCK | PF_OPEN},
    {"wayside_cross", 0.5f, 3.0f, PF_BLOCK},
    {"gibbet", 0.3f, 4.6f, PF_BLOCK | PF_OPEN},
    {"cart", 1.3f, 1.4f, PF_BLOCK | PF_OPEN},
    {"barrel", 0.35f, 0.9f, PF_BLOCK | PF_OPEN},
    {"crate", 0.4f, 0.7f, PF_BLOCK | PF_OPEN},
    {"rowboat", 1.5f, 0.8f, PF_BLOCK},
    {"anchor", 0.6f, 2.0f, PF_BLOCK},
    {"net_rack", 0.3f, 2.1f, PF_BLOCK},
    {"lobster_pot", 0.35f, 0.5f, PF_OPEN},
    {"buoy", 0.5f, 1.9f, PF_BLOCK},
    {"bollard", 0.2f, 0.7f, PF_BLOCK},
    {"signpost", 0.15f, 2.7f, PF_BLOCK},
    {"haystack", 1.8f, 3.6f, PF_BLOCK},
    {"beehive", 0.4f, 1.1f, PF_BLOCK | PF_OPEN},
    {"scarecrow", 0.3f, 2.1f, PF_BLOCK},
    {"statue", 0.6f, 2.7f, PF_BLOCK},
    {"sundial", 0.35f, 1.1f, PF_BLOCK},
    {"urn", 0.4f, 1.3f, PF_BLOCK | PF_OPEN},
    {"fountain", 2.0f, 2.5f, PF_BLOCK},
    {"woodpile", 0.9f, 1.1f, PF_BLOCK},
    {"mast", 0.3f, 10.0f, PF_BLOCK},
    {"hull_rib", 0.2f, 3.0f, 0},
    {"lantern", 0.15f, 0.45f, PF_LIGHT},
    /* rooms */
    {"table", 0.8f, 0.76f, PF_ROOM | PF_BLOCK},
    {"chair", 0.3f, 1.0f, PF_ROOM | PF_SEAT},
    {"bed", 1.1f, 2.2f, PF_ROOM | PF_BLOCK},
    {"pew", 1.5f, 1.0f, PF_ROOM | PF_BLOCK | PF_SEAT},
    {"altar", 1.0f, 1.6f, PF_ROOM | PF_BLOCK},
    {"bookshelf", 0.6f, 2.2f, PF_ROOM | PF_BLOCK | PF_OPEN},
    {"fireplace", 0.9f, 1.45f, PF_ROOM | PF_BLOCK | PF_LIGHT},
    {"clock", 0.3f, 2.1f, PF_ROOM | PF_BLOCK | PF_OPEN},
    {"piano", 0.8f, 1.35f, PF_ROOM | PF_BLOCK},
    {"organ", 1.5f, 3.6f, PF_ROOM | PF_BLOCK},
    {"coffin", 0.9f, 0.5f, PF_ROOM | PF_BLOCK | PF_OPEN},
    {"chest", 0.5f, 0.6f, PF_ROOM | PF_BLOCK | PF_OPEN},
    {"candlestick", 0.1f, 0.45f, PF_ROOM | PF_LIGHT},
    {"candelabra", 0.3f, 1.75f, PF_ROOM | PF_BLOCK | PF_LIGHT},
    {"cauldron", 0.45f, 0.8f, PF_ROOM | PF_BLOCK | PF_OPEN},
    {"painting", 0.1f, 0.95f, PF_ROOM | PF_WALL},
    {"mirror", 0.1f, 1.25f, PF_ROOM | PF_WALL},
    {"lectern", 0.4f, 1.3f, PF_ROOM | PF_BLOCK},
    {"font", 0.55f, 1.05f, PF_ROOM | PF_BLOCK | PF_OPEN},
    {"saint", 0.4f, 1.9f, PF_ROOM | PF_BLOCK},
    {"sarcophagus", 1.1f, 1.1f, PF_ROOM | PF_BLOCK | PF_OPEN},
    {"desk", 0.7f, 0.95f, PF_ROOM | PF_BLOCK | PF_OPEN},
    {"wardrobe", 0.7f, 2.15f, PF_ROOM | PF_BLOCK | PF_OPEN},
    {"stove", 0.5f, 2.5f, PF_ROOM | PF_BLOCK | PF_LIGHT},
    {"bell", 0.8f, 2.0f, PF_ROOM | PF_BLOCK},
    {"shelf_jars", 0.12f, 0.55f, PF_ROOM | PF_WALL | PF_OPEN},
    {"rug", 0.0f, 0.01f, PF_ROOM},
    {"cupboard", 0.6f, 1.85f, PF_ROOM | PF_BLOCK | PF_OPEN},
    {"globe", 0.4f, 1.15f, PF_ROOM | PF_BLOCK},
    {"telescope", 0.5f, 1.6f, PF_ROOM | PF_BLOCK},
    {"galvanic", 0.9f, 2.3f, PF_ROOM | PF_BLOCK},
    {"slab", 1.0f, 0.9f, PF_ROOM | PF_BLOCK},
    {"crystal_ball", 0.4f, 1.0f, PF_ROOM | PF_BLOCK},
    {"spinning_wheel", 0.5f, 1.0f, PF_ROOM | PF_BLOCK},
    {"rocking_chair", 0.4f, 1.1f, PF_ROOM | PF_SEAT},
    {"cradle", 0.5f, 1.0f, PF_ROOM | PF_BLOCK | PF_OPEN},
    {"birdcage", 0.3f, 1.75f, PF_ROOM | PF_BLOCK},
    {"harp", 0.5f, 1.8f, PF_ROOM | PF_BLOCK},
    {"dresser", 0.75f, 2.1f, PF_ROOM | PF_BLOCK | PF_OPEN},
    {"washstand", 0.45f, 1.0f, PF_ROOM | PF_BLOCK | PF_OPEN},
    {"bath", 0.9f, 0.75f, PF_ROOM | PF_BLOCK},
    {"barrel_rack", 0.8f, 1.3f, PF_ROOM | PF_BLOCK | PF_OPEN},
    {"cheval", 0.45f, 1.75f, PF_ROOM | PF_BLOCK},
};
typedef char prop_table_matches_enum[RV_COUNT(INFO) == P_COUNT ? 1 : -1];

/* ------------------------------------------------------------ helpers */

Col hx(u32 h) { return hexcol(h, 1.0f); }

/* a colour, made a little lighter or darker for this instance */
void tone(MB &b, Rng &r, u32 h, float amt) { b.color(colscale(hx(h), 1.0f + r.f(-amt, amt))); }

/* a cylinder or cone between two points, without caps unless asked */
void limb(MB &b, V3 p, V3 q, float r0, float r1, int sg, int caps = 0, bool smooth = true)
{
    V3 d = q - p;
    float l = len(d);
    if (l < 1e-5f) return;
    V3 y = d / l;
    V3 x = rv_fabs(y.y) < 0.9f ? norm(cross(v3(0, 1, 0), y)) : norm(cross(v3(1, 0, 0), y));
    V3 z = cross(x, y);
    M4 t = M4::identity();
    t.m[0] = x.x; t.m[1] = x.y; t.m[2] = x.z;
    t.m[4] = y.x; t.m[5] = y.y; t.m[6] = y.z;
    t.m[8] = z.x; t.m[9] = z.y; t.m[10] = z.z;
    t.m[12] = p.x; t.m[13] = p.y; t.m[14] = p.z;
    b.push();
    b.mul(t);
    b.cyl(r0, r1, l, sg, caps, smooth);
    b.pop();
}

/* a box from its centre on x and z and its foot on y */
void blk(MB &b, float x, float y, float z, float w, float h, float d, int faces = F_ALL)
{
    b.box(x - w * 0.5f, y, z - d * 0.5f, x + w * 0.5f, y + h, z + d * 0.5f, faces);
}

/* a polygon in the x-y plane, counter-clockwise seen from +z, made solid
 * from z0 to z1. caps: 1 the front (z1), 2 the back (z0). Convex only. */
void slab(MB &b, const float *xy, int n, float z0, float z1, int caps = 3)
{
    b.push();
    b.rotate_x(-HPI);
    b.prism(xy, n, -z1, -z0, caps);
    b.pop();
}

/* a flat polygon facing +z at depth z (a fan from its first corner) */
void facez(MB &b, const float *xy, int n, float z)
{
    for (int i = 1; i < n - 1; ++i)
        b.ftri(v3(xy[0], xy[1], z), v3(xy[i * 2], xy[i * 2 + 1], z), v3(xy[i * 2 + 2], xy[i * 2 + 3], z));
}

/* a flat rectangle facing +z at depth z */
void rectz(MB &b, float x0, float y0, float x1, float y1, float z)
{
    b.fquad(v3(x0, y0, z), v3(x1, y0, z), v3(x1, y1, z), v3(x0, y1, z));
}

/* a thin blade seen from both sides */
void blade(MB &b, V3 p0, V3 p1, V3 tip)
{
    b.ftri(p0, p1, tip);
    b.ftri(p1, p0, tip);
}

/* a regular polygon's corners, counter-clockwise, for slab() and prism() */
void ngon(float *xy, int n, float rx, float ry, float a0, float cx = 0, float cy = 0)
{
    for (int i = 0; i < n; ++i) {
        float a = a0 + RV_TAU * (float)i / (float)n;
        xy[i * 2] = cx + rv_cos(a) * rx;
        xy[i * 2 + 1] = cy + rv_sin(a) * ry;
    }
}

/* small lights and ornaments: a double cone (a flame, a gem, a fruit) */
void diamond(MB &b, V3 c, float r, float up, float down, int sg)
{
    b.push();
    b.translate(c);
    b.cyl(r, 0, up, sg, 0, false);
    b.rotate_x(PI);
    b.cyl(r, 0, down, sg, 0, false);
    b.pop();
}

/* How the faces of a rough shape are coloured: the current colour, with
 * some faces in c2 and some of those that look upward in top. */
struct Rough {
    Col c2;
    float p2;
    Col top;
    float ptop;
};

Rough rough(u32 c2, float p2, u32 top = 0, float ptop = 0)
{
    Rough s;
    s.c2 = hx(c2); s.p2 = p2; s.top = hx(top); s.ptop = ptop;
    return s;
}

void rough_tri(MB &b, Rng &r, const Rough *st, V3 p0, V3 p1, V3 p2)
{
    if (!st) { b.ftri(p0, p1, p2); return; }
    Col k = b.c;
    V3 n = norm(cross(p1 - p0, p2 - p0));
    if (st->ptop > 0 && n.y > 0.55f && r.chance(st->ptop)) b.color(st->top);
    else if (st->p2 > 0 && r.chance(st->p2)) b.color(st->c2);
    b.ftri(p0, p1, p2);
    b.color(k);
}

/* A rough turned shape: prof holds np (radius, y) pairs from the bottom to
 * the top of its surface; a radius of 0 is a single point. Each ring is
 * stretched by sx, sz, its corners pushed in and out by noise (a fraction
 * of the radius) and up and down by ynoise (metres). Flat faces. */
void rlathe(MB &b, Rng &r, const float *prof, int np, int sg, float sx, float sz, float noise, float ynoise,
            const Rough *st = 0, bool stagger = true, V3 *out = 0, int *nout = 0, int maxout = 0)
{
    enum { MR = 10, MS = 16 };
    V3 g[MR][MS + 1];
    if (np > MR) np = MR;
    if (sg > MS) sg = MS;
    if (sg < 3) sg = 3;
    float tw = stagger ? r.f(0, RV_TAU) : 0.0f;
    for (int j = 0; j < np; ++j) {
        float rad = prof[j * 2], y = prof[j * 2 + 1];
        if (rad <= 0.0001f) {
            float o = noise * 0.3f;
            V3 p = v3(r.f(-o, o) * sx, y + r.f(-ynoise, ynoise), r.f(-o, o) * sz);
            for (int i = 0; i <= sg; ++i) g[j][i] = p;
            continue;
        }
        for (int i = 0; i < sg; ++i) {
            /* each ring half a step round from the last, so the faces are triangles, not bricks */
            float aj = rv_min(noise, 0.15f);
            float a = tw + RV_TAU * ((float)i + (stagger ? 0.5f * (float)j : 0.0f) + r.f(-aj, aj)) / (float)sg;
            float k = rad * (1.0f + r.f(-noise, noise));
            g[j][i] = v3(rv_cos(a) * k * sx, y + r.f(-ynoise, ynoise), rv_sin(a) * k * sz);
        }
        g[j][sg] = g[j][0];
        /* the corners of the rings, for whatever must sit on the surface */
        for (int i = 0; out && i < sg && *nout < maxout; ++i) out[(*nout)++] = g[j][i];
    }
    for (int j = 0; j < np - 1; ++j) {
        bool a0 = prof[j * 2] <= 0.0001f, a1 = prof[j * 2 + 2] <= 0.0001f;
        if (a0 && a1) continue;
        for (int i = 0; i < sg; ++i) {
            if (a0) rough_tri(b, r, st, g[j][0], g[j + 1][i], g[j + 1][i + 1]);
            else if (a1) rough_tri(b, r, st, g[j][i], g[j + 1][0], g[j][i + 1]);
            else if (stagger) {
                rough_tri(b, r, st, g[j][i], g[j + 1][i], g[j][i + 1]);
                rough_tri(b, r, st, g[j + 1][i], g[j + 1][i + 1], g[j][i + 1]);
            } else {
                rough_tri(b, r, st, g[j][i], g[j + 1][i], g[j + 1][i + 1]);
                rough_tri(b, r, st, g[j][i], g[j + 1][i + 1], g[j][i + 1]);
            }
        }
    }
}

/* a rough ellipsoid about c; its bottom is cut flat at c.y - cut * ry */
void lump(MB &b, Rng &r, V3 c, float rx, float ry, float rz, int sg, int rings, float noise, const Rough *st = 0,
          float cut = 2.0f, V3 *out = 0, int *nout = 0, int maxout = 0)
{
    float prof[20];
    if (rings > 9) rings = 9;
    if (rings < 2) rings = 2;
    for (int j = 0; j <= rings; ++j) {
        float v = PI - PI * (float)j / (float)rings;
        float y = rv_cos(v);
        if (y < -cut) y = -cut;
        prof[j * 2] = j == 0 || j == rings ? 0.0f : rv_sin(v);
        prof[j * 2 + 1] = y * ry;
    }
    b.push();
    b.translate(c);
    int n0 = nout ? *nout : 0;
    rlathe(b, r, prof, rings + 1, sg, rx, rz, noise, ry * noise * 0.4f, st, true, out, nout, maxout);
    for (int i = n0; nout && i < *nout; ++i) out[i] += c;
    b.pop();
}

/* a rough box: its corners pushed about by up to n metres */
void rbox(MB &b, Rng &r, float x0, float y0, float z0, float x1, float y1, float z1, float n, const Rough *st = 0,
          bool bottom = false)
{
    V3 p[8];
    for (int i = 0; i < 8; ++i) {
        p[i] = v3(i & 1 ? x1 : x0, i & 2 ? y1 : y0, i & 4 ? z1 : z0);
        p[i] += v3(r.f(-n, n), (i & 2) ? r.f(-n, n) : 0.0f, r.f(-n, n));
    }
    /* corners: bit 0 x, bit 1 y, bit 2 z */
    static const u8 q[6][4] = {
        {0, 4, 6, 2}, {5, 1, 3, 7}, {0, 1, 5, 4}, {2, 6, 7, 3}, {1, 0, 2, 3}, {4, 5, 7, 6}
    };
    for (int f = 0; f < 6; ++f) {
        if (f == 2 && !bottom) continue;   /* the bottom of what stands on the ground is never seen */
        rough_tri(b, r, st, p[q[f][0]], p[q[f][1]], p[q[f][2]]);
        rough_tri(b, r, st, p[q[f][0]], p[q[f][2]], p[q[f][3]]);
    }
}

/* one tier of a conifer: a rough cone with a hollow underside */
void tier(MB &b, Rng &r, float y, float rad, float h, int sg, float noise, const Rough *st)
{
    float prof[6] = {0, y + h * 0.18f, rad, y, 0, y + h};
    rlathe(b, r, prof, 3, sg, 1, 1, noise, h * 0.06f, st);
}

/* lean a tree or stone a little and turn it about */
void lean(MB &b, Rng &r, float amt)
{
    b.rotate_y(r.f(0, RV_TAU));
    b.rotate_z(r.f(-amt, amt));
    b.rotate_x(r.f(-amt, amt));
}

/* --------------------------------------------------------------- seasons
 * The leaves, flowers and fruit follow g_season. What varies from one plant
 * to the next in its season (which autumn colour, whether a bush is holly)
 * comes from a hash of the prop's seed, never from its Rng, so the shapes
 * are drawn the same in every season. */

u32 PSEED;      /* the seed of the prop being built */

float phash(u32 salt) { return rv_hashf(rv_hash2(PSEED, salt)); }

bool winter() { return g_season == SEASON_WINTER; }

/* a crown of leaves: its colour, the colour of some of its faces, and of
 * some of those that look up */
struct Leaf {
    u32 base, c2, top;
    float p2, ptop;
};

Leaf leaf(u32 base, u32 c2, float p2, u32 top, float ptop)
{
    Leaf l;
    l.base = base; l.c2 = c2; l.p2 = p2; l.top = top; l.ptop = ptop;
    return l;
}

/* the turning leaves of autumn, one tree to the next: russet, gold, orange,
 * brown, and green going over to gold; warm picks the redder ones */
Leaf autumn_leaf(float warm)
{
    static const u32 K[6][3] = {
        {0x8a4422, 0x6a3018, 0xa85a2a},   /* russet */
        {0xa8822a, 0x84641e, 0xc49c36},   /* gold */
        {0xa85a26, 0x84421e, 0xc4762e},   /* orange */
        {0x6a4c2a, 0x52381e, 0x86603a},   /* brown */
        {0x76762e, 0x5a6024, 0x9c8c36},   /* turning */
        {0x94301e, 0x702418, 0xb0482a}    /* scarlet */
    };
    float u = phash(0xa07u);
    int k = u < warm * 0.5f ? (phash(0xa08u) < 0.5f ? 0 : 5) : (int)(phash(0xa09u) * 5.0f);
    if (k > 5) k = 5;
    /* a second colour from a neighbour, so the crown is never one flat shade */
    int k2 = (k + 1 + (int)(phash(0xa0au) * 3.0f)) % 6;
    return leaf(K[k][0], K[k2][1], 0.35f, K[k][2], 0.3f);
}

/* the leaves of a broadleaved tree in the season, from its summer colours */
Leaf season_leaf(u32 base, u32 c2, u32 top, float warm)
{
    switch (g_season) {
    case SEASON_SPRING: return leaf(0x6e9a38, 0x5a8430, 0.3f, 0x9ac052, 0.3f);
    case SEASON_AUTUMN: return autumn_leaf(warm);
    case SEASON_WINTER: return leaf(0x4a3c32, 0x3a3029, 0.3f, 0x5a4a3c, 0.3f);   /* only for what keeps a twiggy mass */
    default: return leaf(base, c2, 0.3f, top, 0.35f);
    }
}

void crown_colour(MB &b, Rng &r, const Leaf &l, Rough *st)
{
    *st = rough(l.c2, l.p2, l.top, l.ptop);
    tone(b, r, l.base, 0.1f);
}

/* winter: limbs bare to the twig, forking out from p along dir */
void bare_limbs(MB &b, Rng &r, V3 p, V3 dir, float l, float rad, int depth)
{
    V3 q = p + dir * l;
    limb(b, p, q, rad, rad * 0.5f, depth >= 2 ? b.segs(4) : 3);
    if (depth <= 0) return;
    int n = depth >= 2 ? 3 : 2;
    for (int i = 0; i < n; ++i) {
        V3 d = norm(dir * 1.2f + v3(r.f(-0.8f, 0.8f), r.f(0.1f, 0.6f), r.f(-0.8f, 0.8f)));
        V3 from = lerp(p, q, depth >= 2 ? r.f(0.55f, 0.9f) : r.f(0.7f, 0.95f));
        bare_limbs(b, r, from, d, l * r.f(0.5f, 0.7f), rad * 0.5f, depth - 1);
    }
}

/* ---------------------------------------------------------------- trees */

void oak(MB &b, Rng &r)
{
    float th = r.f(3.0f, 4.0f), cs = r.f(0.85f, 1.15f);
    lean(b, r, 0.05f);
    tone(b, r, 0x4b4036, 0.12f);
    b.cyl(0.62f, 0.34f, th + 0.6f, b.segs(5), 0, true);
    float tw = r.f(0, RV_TAU);
    V3 at[2];
    for (int i = 0; i < 2; ++i) {
        float a = tw + PI * (float)i + r.f(-0.5f, 0.5f);
        float d = r.f(2.4f, 3.0f) * cs;
        at[i] = v3(rv_cos(a) * d, th + r.f(1.5f, 2.4f) * cs, rv_sin(a) * d);
        limb(b, v3(0, th - 0.3f, 0), at[i], 0.28f, 0.1f, b.segs(4) - 1);
    }
    if (winter()) {
        /* bare: a leader up the middle and the two limbs spreading into twigs */
        bare_limbs(b, r, v3(0, th + 0.3f, 0), norm(v3(r.f(-0.2f, 0.2f), 1, r.f(-0.2f, 0.2f))), 3.4f * cs, 0.3f, 2);
        for (int i = 0; i < 2; ++i) {
            V3 d = norm(at[i] - v3(0, th - 0.3f, 0) + v3(0, 1.5f, 0));
            bare_limbs(b, r, at[i], d, 2.4f * cs, 0.1f, 1);
        }
        return;
    }
    Rough st;
    b.jitter = 0.12f;
    crown_colour(b, r, season_leaf(0x405a24, 0x30481c, 0x5c7230, 0.3f), &st);
    lump(b, r, v3(r.f(-0.5f, 0.5f), th + 4.0f * cs, r.f(-0.5f, 0.5f)), 3.3f * cs, 2.7f * cs, 3.1f * cs, b.segs(6), 3,
         0.2f, &st);
    for (int i = 0; i < 2; ++i)
        lump(b, r, at[i] + v3(0, 0.5f * cs, 0), 2.4f * cs, 2.0f * cs, 2.4f * cs, b.segs(5), 3, 0.22f, &st);
    b.jitter = 0;
}

void yew(MB &b, Rng &r)
{
    float s = r.f(0.85f, 1.15f);
    lean(b, r, 0.03f);
    tone(b, r, 0x6b3f2e, 0.1f);
    /* a squat fluted bole of several stems */
    for (int i = 0; i < 3; ++i) {
        float a = RV_TAU * (float)i / 3.0f + r.f(-0.3f, 0.3f);
        limb(b, v3(rv_cos(a) * 0.35f, 0, rv_sin(a) * 0.35f), v3(rv_cos(a) * 0.9f * s, 2.2f * s, rv_sin(a) * 0.9f * s),
             0.4f, 0.22f, b.segs(4) - 1);
    }
    Rough st = rough(0x16261a, 0.35f, 0x2c4430, 0.3f);
    b.jitter = 0.1f;
    tone(b, r, 0x1f3323, 0.12f);
    /* a broad dark dome that comes down almost to the ground, and a lesser one */
    lump(b, r, v3(0, 3.9f * s, 0), 4.3f * s, 3.0f * s, 4.0f * s, b.segs(7), 4, 0.15f, &st, 0.8f);
    float a = r.f(0, RV_TAU);
    lump(b, r, v3(rv_cos(a) * 1.6f * s, 6.0f * s, rv_sin(a) * 1.6f * s), 2.4f * s, 1.8f * s, 2.4f * s, b.segs(5), 3,
         0.2f, &st);
    b.jitter = 0;
}

void pine(MB &b, Rng &r)
{
    /* a Scots pine: a tall bare red trunk and a few flat, ragged tiers */
    float h = r.f(11.0f, 14.0f);
    lean(b, r, 0.05f);
    tone(b, r, 0x7a4a32, 0.1f);
    b.cyl(0.32f, 0.1f, h * 0.92f, b.segs(5), 0, true);
    Rough st = rough(0x203a24, 0.3f, 0x3e5a34, 0.3f);
    b.jitter = 0.12f;
    tone(b, r, 0x2c4a2e, 0.1f);
    int n = 3;
    float y = h * r.f(0.5f, 0.58f), rad = r.f(2.4f, 3.0f);
    for (int i = 0; i < n; ++i) {
        float th = i == n - 1 ? h - y : r.f(1.6f, 2.2f);
        float a = r.f(0, RV_TAU), o = i == n - 1 ? 0.2f : r.f(0.3f, 0.8f);
        b.push();
        b.translate(rv_cos(a) * o, 0, rv_sin(a) * o);
        tier(b, r, y, rad, th, b.segs(7), 0.25f, &st);
        b.pop();
        y += th * 0.75f;
        rad *= 0.75f;
    }
    b.jitter = 0;
}

void fir(MB &b, Rng &r)
{
    float h = r.f(9.5f, 12.5f);
    lean(b, r, 0.02f);
    tone(b, r, 0x4a3626, 0.1f);
    b.cyl(0.32f, 0.12f, 2.0f, b.segs(5), 0, true);
    Rough st = rough(0x1b322c, 0.3f, 0x34524a, 0.25f);
    b.jitter = 0.08f;
    tone(b, r, 0x25443a, 0.1f);
    int n = 4;
    float y = 0.8f, rad = h * r.f(0.26f, 0.32f);
    for (int i = 0; i < n; ++i) {
        float th = (h - y) * (i == n - 1 ? 1.0f : 0.5f);
        tier(b, r, y, rad, th, b.segs(7), 0.12f, &st);
        y += th * 0.55f;
        rad *= 0.74f;
    }
    b.jitter = 0;
}

void birch(MB &b, Rng &r)
{
    float h = r.f(8.0f, 10.5f);
    lean(b, r, 0.07f);
    /* white bark with black marks, on a flat-sided trunk */
    int sg = b.segs(5);
    float r0 = 0.22f, r1 = 0.08f, th = h * 0.82f;
    b.jitter = 0.06f;
    tone(b, r, 0xd6d2c6, 0.05f);
    b.cyl(r0, r1, th, sg, 0, false);
    b.jitter = 0;
    b.hex(0x2a2622);
    int nm = b.detail >= 2 ? 7 : 4;
    for (int k = 0; k < nm; ++k) {
        int i = r.below(sg);
        float y0 = r.f(0.3f, th * 0.8f), y1 = y0 + r.f(0.06f, 0.16f);
        float t0 = r.f(0.0f, 0.4f), t1 = t0 + r.f(0.3f, 0.6f);
        float a0 = RV_TAU * (float)i / (float)sg, a1 = RV_TAU * (float)(i + 1) / (float)sg, am = (a0 + a1) * 0.5f;
        V3 out = v3(rv_cos(am), 0, rv_sin(am)) * 0.008f;
        float ra = rv_lerp(r0, r1, y0 / th), rb = rv_lerp(r0, r1, y1 / th);
        V3 c0a = v3(rv_cos(a0) * ra, y0, rv_sin(a0) * ra), c1a = v3(rv_cos(a1) * ra, y0, rv_sin(a1) * ra);
        V3 c0b = v3(rv_cos(a0) * rb, y1, rv_sin(a0) * rb), c1b = v3(rv_cos(a1) * rb, y1, rv_sin(a1) * rb);
        b.fquad(lerp(c0a, c1a, t0) + out, lerp(c0b, c1b, t0) + out, lerp(c0b, c1b, t1) + out, lerp(c0a, c1a, t1) + out);
    }
    tone(b, r, 0xb8b2a4, 0.05f);
    float tw = r.f(0, RV_TAU);
    for (int i = 0; i < 2; ++i) {
        float a = tw + PI * (float)i;
        limb(b, v3(0, th * 0.55f, 0), v3(rv_cos(a) * 1.3f, th * 0.8f, rv_sin(a) * 1.3f), 0.07f, 0.03f, 3);
    }
    if (winter()) {
        /* the fine purple-brown twigs of a birch in winter */
        tone(b, r, 0x4a3a38, 0.08f);
        bare_limbs(b, r, v3(0, th * 0.6f, 0), norm(v3(r.f(-0.2f, 0.2f), 1, r.f(-0.2f, 0.2f))), h * 0.4f, 0.07f, 2);
        for (int i = 0; i < 2; ++i) {
            float a = tw + PI * (float)i;
            bare_limbs(b, r, v3(rv_cos(a) * 1.3f, th * 0.8f, rv_sin(a) * 1.3f), norm(v3(rv_cos(a), 1.4f, rv_sin(a))), 1.6f, 0.03f, 1);
        }
        return;
    }
    Rough st;
    b.jitter = 0.12f;
    /* birches go to gold, not red */
    Leaf lf = g_season == SEASON_AUTUMN ? (phash(0xb1u) < 0.7f ? leaf(0xc0a032, 0xa08428, 0.35f, 0xd8bc44, 0.3f)
                                                               : leaf(0x98902e, 0xb89a30, 0.35f, 0xc8b040, 0.3f))
                                        : season_leaf(0x7a9038, 0x5e7228, 0x9aa64c, 0.0f);
    crown_colour(b, r, lf, &st);
    lump(b, r, v3(0, h * 0.7f, 0), 1.5f, h * 0.28f, 1.5f, b.segs(6), 3, 0.22f, &st);
    lump(b, r, v3(rv_cos(tw) * 1.2f, h * 0.55f, rv_sin(tw) * 1.2f), 1.2f, 1.4f, 1.2f, b.segs(4), 3, 0.25f, &st);
    b.jitter = 0;
}

void willow(MB &b, Rng &r)
{
    float s = r.f(0.85f, 1.15f);
    lean(b, r, 0.08f);
    tone(b, r, 0x4e4636, 0.1f);
    b.cyl(0.55f, 0.35f, 3.2f * s, b.segs(6), 0, true);
    /* in winter the hanging curtain is bare withies, ochre and gold */
    Leaf lf = g_season == SEASON_SPRING ? leaf(0x98b04c, 0x80983e, 0.3f, 0xb8c868, 0.3f)
            : g_season == SEASON_AUTUMN ? leaf(0xa09a3a, 0x86802e, 0.35f, 0xc0b04a, 0.3f)
            : g_season == SEASON_WINTER ? leaf(0x8a7a42, 0x6a5c34, 0.35f, 0xa08c4c, 0.25f)
                                        : leaf(0x728448, 0x566a34, 0.3f, 0x92a262, 0.3f);
    Rough st;
    b.jitter = 0.1f;
    crown_colour(b, r, lf, &st);
    float cy = 5.6f * s, cr = 3.4f * s;
    float bare = winter() ? 0.75f : 1.0f;      /* a smaller, twiggy head in winter */
    lump(b, r, v3(0, cy, 0), cr * bare, 2.0f * s * bare, cr * bare, b.segs(6), 3, 0.15f, &st);
    /* the hanging curtain: cones point down from under the dome */
    int n = b.segs(7);
    float tw = r.f(0, RV_TAU);
    for (int i = 0; i < n; ++i) {
        float a = tw + RV_TAU * (float)i / (float)n;
        float d = cr * r.f(0.65f, 0.8f), l = r.f(3.2f, 4.4f) * s;
        b.push();
        b.translate(rv_cos(a) * d, cy - 0.2f * s, rv_sin(a) * d);
        b.rotate_y(-a);
        b.rotate_z(-0.12f);
        b.rotate_x(PI);
        float prof[4] = {r.f(1.0f, 1.4f) * s * (winter() ? 0.45f : 1.0f), 0, 0, l};
        rlathe(b, r, prof, 2, 4, 1, 1, 0.15f, 0.1f, &st);
        b.pop();
    }
    b.jitter = 0;
}

void hawthorn(MB &b, Rng &r)
{
    float s = r.f(0.8f, 1.15f);
    lean(b, r, 0.12f);
    tone(b, r, 0x4a4038, 0.1f);
    V3 fork = v3(r.f(-0.3f, 0.3f), 1.3f * s, r.f(-0.3f, 0.3f));
    limb(b, v3(0, 0, 0), fork, 0.2f, 0.15f, b.segs(5));
    float tw = r.f(0, RV_TAU);
    V3 at[2];
    for (int i = 0; i < 2; ++i) {
        float a = tw + PI * (float)i + r.f(-0.5f, 0.5f);
        at[i] = v3(rv_cos(a) * 1.3f * s, r.f(2.6f, 3.2f) * s, rv_sin(a) * 1.3f * s);
        limb(b, fork, at[i], 0.13f, 0.06f, b.segs(4) - 1);
    }
    u32 fleck = r.chance(0.5f) ? 0x949a78 : 0x6a3426;
    (void)fleck;
    if (winter()) {
        /* black and thorny, a few red haws left on it */
        tone(b, r, 0x3a3430, 0.08f);
        for (int i = 0; i < 2; ++i) bare_limbs(b, r, at[i], norm(at[i] - fork + v3(0, 0.8f, 0)), 1.5f * s, 0.06f, 1);
        bare_limbs(b, r, fork, norm(v3(r.f(-0.3f, 0.3f), 1, r.f(-0.3f, 0.3f))), 2.0f * s, 0.1f, 1);
        b.hex(0x8a1c16);
        for (int i = 0; i < 2; ++i) diamond(b, at[i] + v3(r.f(-0.3f, 0.3f), 0.2f, r.f(-0.3f, 0.3f)), 0.07f, 0.06f, 0.06f, 3);
        return;
    }
    /* in May the blossom, in summer green haws, in autumn the red of haws */
    Leaf lf = g_season == SEASON_SPRING ? leaf(0x6a8c3a, 0xe8e4d6, 0.45f, 0xf2f0e6, 0.55f)
            : g_season == SEASON_AUTUMN ? leaf(phash(0xb2u) < 0.5f ? 0x6a4a28 : 0x5a5a28, 0x8a1e16, 0.3f, 0x8a4a24, 0.3f)
                                        : leaf(0x3c5226, 0x52703a, 0.2f, 0x56703a, 0.25f);
    Rough st;
    b.jitter = 0.12f;
    crown_colour(b, r, lf, &st);
    lump(b, r, v3(0, 3.4f * s, 0), 2.0f * s, 1.4f * s, 2.0f * s, b.segs(5), 3, 0.25f, &st);
    for (int i = 0; i < 2; ++i)
        lump(b, r, at[i] + v3(0, 0.2f, 0), 1.5f * s, 1.1f * s, 1.5f * s, b.segs(5), 3, 0.25f, &st);
    b.jitter = 0;
}

void apple(MB &b, Rng &r)
{
    float s = r.f(0.85f, 1.1f);
    lean(b, r, 0.1f);
    tone(b, r, 0x544538, 0.1f);
    b.cyl(0.22f, 0.16f, 1.4f * s, b.segs(5), 0, true);
    float tw = r.f(0, RV_TAU);
    V3 at[3];
    for (int i = 0; i < 3; ++i) {
        float a = tw + RV_TAU * (float)i / 3.0f + r.f(-0.3f, 0.3f);
        at[i] = v3(rv_cos(a) * 1.6f * s, r.f(2.5f, 3.0f) * s, rv_sin(a) * 1.6f * s);
        limb(b, v3(0, 1.3f * s, 0), at[i], 0.13f, 0.06f, b.segs(4) - 1);
    }
    if (winter()) {
        /* pruned and bare; no fruit */
        tone(b, r, 0x4e4236, 0.08f);
        for (int i = 0; i < 3; ++i) bare_limbs(b, r, at[i], norm(at[i] - v3(0, 1.3f * s, 0) + v3(0, 1.2f, 0)), 1.3f * s, 0.06f, 1);
        return;
    }
    /* blossom in spring; small green apples in summer, ripe ones in autumn */
    Leaf lf = g_season == SEASON_SPRING ? leaf(0x7a9a46, 0xeccace, 0.45f, 0xf6e6e8, 0.5f)
            : g_season == SEASON_AUTUMN ? (phash(0xb3u) < 0.6f ? leaf(0x6a7a2e, 0x9a8a2e, 0.35f, 0xa89a3a, 0.3f)
                                                                : leaf(0x8a7a2a, 0x6a6a28, 0.35f, 0xb08a34, 0.3f))
                                        : leaf(0x50682c, 0x425824, 0.3f, 0x708440, 0.3f);
    Rough st;
    b.jitter = 0.12f;
    crown_colour(b, r, lf, &st);
    /* the corners of the crown's middle rings: the apples hang there, half
     * in the leaves (the faces between the corners lie further in, so an
     * apple anywhere else would float clear of them) */
    V3 crn[40];
    int nc = 0;
    V3 ctr = v3(0, 3.5f * s, 0);
    lump(b, r, ctr, 2.4f * s, 1.5f * s, 2.4f * s, b.segs(6), 3, 0.18f, &st, 2.0f, crn, &nc, 40);
    lump(b, r, at[0] + v3(0, 0.3f * s, 0), 1.6f * s, 1.1f * s, 1.6f * s, b.segs(5), 3, 0.22f, &st);
    b.jitter = 0;
    bool red = r.chance(0.6f);
    if (g_season == SEASON_SPRING) return;
    bool ripe = g_season == SEASON_AUTUMN;
    b.hex(!ripe ? 0x7a9a3a : red ? 0x9a2a1e : 0x9a7a2a);
    int na = ripe ? (b.detail >= 2 ? 7 : 4) : (b.detail >= 2 ? 3 : 2);
    float ar = ripe ? 0.14f : 0.1f;
    bool used[40] = {false};
    for (int i = 0; i < na; ++i) {
        int k = -1;
        for (int t = 0; t < 8 && k < 0; ++t) {
            int c = (int)r.below((u32)nc);
            if (!used[c] && crn[c].y > ctr.y - 1.0f * s && rv_fabs(crn[c].x) + rv_fabs(crn[c].z) > 0.5f * s) k = c;
        }
        if (k < 0) continue;
        used[k] = true;
        V3 p = ctr + (crn[k] - ctr) * 0.97f;
        diamond(b, p, ar, ar * 0.86f, ar * 0.86f, 3);
    }
    /* and windfalls in the grass */
    for (int i = 0; ripe && i < 3; ++i) {
        float a = r.f(0, RV_TAU), d = r.f(0.6f, 1.9f) * s;
        diamond(b, v3(rv_cos(a) * d, 0.07f, rv_sin(a) * d), 0.12f, 0.1f, 0.07f, 3);
    }
}

void cypress(MB &b, Rng &r)
{
    float h = r.f(10.0f, 13.5f), w = r.f(0.9f, 1.2f);
    lean(b, r, 0.02f);
    tone(b, r, 0x4a3a2e, 0.1f);
    b.cyl(0.25f, 0.2f, 1.0f, b.segs(4), 0, true);
    Rough st = rough(0x1a2c1c, 0.35f, 0x34503a, 0.2f);
    b.jitter = 0.1f;
    tone(b, r, 0x263c28, 0.1f);
    float prof[12] = {0, 0.6f, 0.75f * w, 1.4f, 1.05f * w, h * 0.3f, 0.85f * w, h * 0.58f, 0.45f * w, h * 0.83f, 0, h};
    rlathe(b, r, prof, 6, b.segs(6), 1, 1, 0.12f, 0.15f, &st);
    b.jitter = 0;
}

/* a bare branch that forks */
void dead_branch(MB &b, Rng &r, V3 p, V3 dir, float l, float rad, int depth)
{
    V3 q = p + dir * l;
    limb(b, p, q, rad, rad * 0.55f, depth >= 2 ? b.segs(5) : 3);
    if (depth <= 0) return;
    int n = depth >= 2 ? 3 : 2;
    for (int i = 0; i < n; ++i) {
        V3 d = norm(dir + v3(r.f(-0.9f, 0.9f), r.f(-0.1f, 0.5f), r.f(-0.9f, 0.9f)));
        V3 from = lerp(p, q, depth >= 2 ? r.f(0.6f, 0.95f) : 0.9f);
        dead_branch(b, r, from, d, l * r.f(0.45f, 0.65f), rad * 0.5f, depth - 1);
    }
}

void dead_tree(MB &b, Rng &r)
{
    lean(b, r, 0.12f);
    tone(b, r, 0x6a625a, 0.1f);
    dead_branch(b, r, v3(0, 0, 0), v3(0, 1, 0), r.f(4.0f, 5.5f), 0.4f, 2);
}

/* --------------------------------------------------------- small plants */

void gorse(MB &b, Rng &r)
{
    float s = r.f(0.8f, 1.2f);
    /* "when gorse is out of blossom, kissing's out of fashion": always a
     * little, and most in spring */
    static const float BLOOM[SEASON_COUNT] = {0.5f, 0.3f, 0.15f, 0.1f};
    float p = BLOOM[g_season];
    Rough st = rough(g_season == SEASON_SPRING ? 0xd0b030 : 0xb8962c, p, 0xc8a83a, p * 0.7f);
    b.jitter = 0.15f;
    tone(b, r, 0x3a4824, 0.1f);
    lump(b, r, v3(0, 0.45f * s, 0), 0.8f * s, 0.6f * s, 0.7f * s, b.segs(6), 3, 0.3f, &st, 0.7f);
    b.jitter = 0;
}

void heather(MB &b, Rng &r)
{
    float s = r.f(0.8f, 1.2f);
    /* purple in flower from high summer into autumn; brown and wiry else */
    static const u32 BASE[SEASON_COUNT] = {0x4e4a36, 0x6e4a6a, 0x6a4058, 0x584034};
    static const u32 TOP[SEASON_COUNT] = {0x5e6a3a, 0x8a5a8a, 0x7a4a6a, 0x6a4a3a};
    Rough st = rough(0x564634, 0.35f, TOP[g_season], 0.4f);
    b.jitter = 0.15f;
    tone(b, r, BASE[g_season], 0.12f);
    lump(b, r, v3(0, 0.15f * s, 0), 0.7f * s, 0.32f * s, 0.6f * s, b.segs(5), 3, 0.3f, &st, 0.45f);
    b.jitter = 0;
}

void bramble(MB &b, Rng &r)
{
    float s = r.f(0.8f, 1.2f);
    /* flowers in summer, blackberries and reddening leaves in autumn */
    Rough st = g_season == SEASON_SPRING   ? rough(0x3e2632, 0.1f, 0x5e7a3a, 0.35f)
               : g_season == SEASON_SUMMER ? rough(0xdcccd0, 0.14f, 0x4a5a30, 0.3f)
               : g_season == SEASON_AUTUMN ? rough(0x22142a, 0.28f, 0x7a3a26, 0.35f)
                                           : rough(0x2e3a24, 0.2f, 0x4a3430, 0.3f);
    static const u32 BASE[SEASON_COUNT] = {0x3a5230, 0x30402a, 0x3a4228, 0x3e2a2c};
    b.jitter = 0.15f;
    tone(b, r, BASE[g_season], 0.1f);
    lump(b, r, v3(0, 0.3f * s, 0), 0.9f * s, 0.55f * s * (winter() ? 0.8f : 1.0f), 0.75f * s, b.segs(5), 3, 0.32f, &st, 0.5f);
    /* an arching cane */
    b.hex(0x4a2e30);
    float a = r.f(0, RV_TAU);
    V3 d = v3(rv_cos(a), 0, rv_sin(a));
    V3 p0 = d * 0.6f * s, p1 = d * 1.1f * s + v3(0, 0.55f * s, 0), p2 = d * 1.5f * s;
    V3 w = v3(-d.z, 0, d.x) * 0.03f;
    b.fquad2(p0 - w, p1 - w, p1 + w, p0 + w);
    b.fquad2(p1 - w, p2 - w, p2 + w, p1 + w);
}

void fern(MB &b, Rng &r)
{
    float s = r.f(0.75f, 1.2f);
    /* bracken: young and pale in spring, bronze in autumn, dead brown and
     * beaten down in winter */
    bool bronze = r.chance(0.25f);
    u32 k = bronze ? 0x8a5a2a : 0x4f7432;
    float lift = 1.0f;
    switch (g_season) {
    case SEASON_SPRING: k = bronze ? 0x7a6a3a : 0x6a9a3c; s *= 0.8f; break;
    case SEASON_AUTUMN: k = phash(0xf1u) < 0.7f ? (phash(0xf2u) < 0.5f ? 0x9a5a2a : 0x8a6a2e) : 0x6a7a34; break;
    case SEASON_WINTER: k = phash(0xf3u) < 0.5f ? 0x6a4a30 : 0x5a4434; lift = 0.45f; break;
    default: break;
    }
    tone(b, r, k, 0.1f);
    int n = b.detail >= 2 ? 6 : 4;
    float tw = r.f(0, RV_TAU);
    for (int i = 0; i < n; ++i) {
        float a = tw + RV_TAU * ((float)i + r.f(-0.2f, 0.2f)) / (float)n;
        V3 d = v3(rv_cos(a), 0, rv_sin(a)), w = v3(-d.z, 0, d.x);
        float l = r.f(0.6f, 0.85f) * s;
        V3 base = d * 0.05f + v3(0, 0.02f, 0);
        V3 mid = d * (l * 0.45f) + v3(0, l * 0.62f * lift, 0);
        V3 tip = d * l + v3(0, l * r.f(0.1f, 0.3f) * lift, 0);
        float hw = l * 0.14f;
        blade(b, base, mid - w * hw, mid + w * hw);
        blade(b, mid - w * hw, mid + w * hw, tip);
    }
}

void reed(MB &b, Rng &r)
{
    float s = r.f(0.8f, 1.15f);
    static const u32 K[SEASON_COUNT] = {0x7a9048, 0x7a8048, 0x9a8a50, 0xa89a6a};   /* green to tawny to straw */
    tone(b, r, K[g_season], 0.1f);
    int n = b.detail >= 2 ? 7 : 5;
    for (int i = 0; i < n; ++i) {
        float a = r.f(0, RV_TAU), d = r.f(0, 0.25f);
        V3 base = v3(rv_cos(a) * d, 0, rv_sin(a) * d);
        float h = r.f(0.9f, 1.7f) * s, w = 0.03f;
        float a2 = r.f(0, RV_TAU);
        V3 side = v3(rv_cos(a2), 0, rv_sin(a2)) * w;
        V3 tip = base + v3(rv_cos(a) * r.f(0.1f, 0.4f), h, rv_sin(a) * r.f(0.1f, 0.4f));
        blade(b, base - side, base + side, tip);
    }
    /* bulrush heads */
    int nh = b.detail >= 1 ? 1 : 0;
    for (int i = 0; i < nh; ++i) {
        float a = r.f(0, RV_TAU), d = r.f(0, 0.15f);
        V3 base = v3(rv_cos(a) * d, 0, rv_sin(a) * d);
        float h = r.f(1.2f, 1.6f) * s;
        b.hex(0x6a7040);
        limb(b, base, base + v3(0, h, 0), 0.012f, 0.012f, 3, 0, false);
        b.hex(0x4a3020);
        limb(b, base + v3(0, h - 0.25f, 0), base + v3(0, h - 0.02f, 0), 0.035f, 0.03f, 3, 2, false);
    }
}

void bush(MB &b, Rng &r)
{
    float s = r.f(0.75f, 1.25f);
    /* one bush in three is holly: dark and glossy the year round, with red
     * berries from autumn through the winter; the rest go with the season */
    bool holly = phash(0x401u) < 0.35f;
    Rough st;
    if (holly) {
        bool berries = g_season == SEASON_AUTUMN || g_season == SEASON_WINTER;
        st = rough(berries ? 0xa01a16 : 0x2a4a2c, berries ? 0.16f : 0.3f, 0x3a5a3a, 0.3f);
        b.jitter = 0.12f;
        tone(b, r, 0x1e3a22, 0.1f);
    } else {
        Leaf lf = season_leaf(0x45592f, 0x34482a, 0x6a7c44, 0.6f);
        if (g_season == SEASON_AUTUMN && phash(0x402u) < 0.4f) lf.c2 = 0x9a1e18;   /* hips and haws */
        b.jitter = winter() ? 0.2f : 0.12f;
        crown_colour(b, r, lf, &st);
    }
    float sy = !holly && winter() ? 0.8f : 1.0f;
    lump(b, r, v3(0, 0.6f * s * sy, 0), 0.9f * s, 0.75f * s * sy, 0.85f * s, b.segs(6), 3, winter() && !holly ? 0.35f : 0.25f,
         &st, 0.75f);
    b.jitter = 0;
}

void hedge(MB &b, Rng &r)
{
    /* sections across the hedge, (z, y), front to back over the top */
    static const float sec[5][2] = {{0.45f, 0}, {0.52f, 0.8f}, {0.05f, 1.6f}, {-0.52f, 0.8f}, {-0.45f, 0}};
    enum { NX = 4 };
    V3 g[NX][5];
    for (int i = 0; i < NX; ++i) {
        float x = -1.0f + 2.0f * (float)i / (float)(NX - 1);
        bool end = i == 0 || i == NX - 1;
        for (int k = 0; k < 5; ++k) {
            float n = end || sec[k][1] == 0 ? 0.0f : 0.1f;
            g[i][k] = v3(x, sec[k][1] + r.f(-n, n), sec[k][0] * (1.0f + r.f(-n, n)));
        }
    }
    /* a hawthorn hedge: may blossom in spring, red haws in autumn, bare
     * brown twigs in winter */
    Rough st = rough(0x24381f, 0.3f, 0x4e6634, 0.35f);
    u32 k = 0x33492a;
    switch (g_season) {
    case SEASON_SPRING: st = rough(0xe4e0d2, 0.18f, 0x6a9040, 0.35f); k = 0x4a6a30; break;
    case SEASON_AUTUMN: st = rough(0x8a2418, 0.18f, 0x7a6a30, 0.35f); k = 0x4a4a26; break;
    case SEASON_WINTER: st = rough(0x3a2e28, 0.35f, 0x5a4a3e, 0.3f); k = 0x4a3c32; break;
    default: break;
    }
    b.jitter = 0.14f;
    tone(b, r, k, 0.08f);
    for (int i = 0; i < NX - 1; ++i)
        for (int k = 0; k < 4; ++k) {
            rough_tri(b, r, &st, g[i][k], g[i + 1][k], g[i + 1][k + 1]);
            rough_tri(b, r, &st, g[i][k], g[i + 1][k + 1], g[i][k + 1]);
        }
    /* the ends */
    for (int k = 1; k < 4; ++k) {
        b.ftri(g[0][0], g[0][k + 1], g[0][k]);
        b.ftri(g[NX - 1][0], g[NX - 1][k], g[NX - 1][k + 1]);
    }
    b.jitter = 0;
}

void rose(MB &b, Rng &r)
{
    float s = r.f(0.8f, 1.15f);
    Rough st = winter() ? rough(0x3a2a24, 0.35f, 0x4a3a2e, 0.2f) : rough(0x2c3c22, 0.3f, 0x4e6236, 0.2f);
    b.jitter = 0.12f;
    tone(b, r, winter() ? 0x3a3428 : g_season == SEASON_SPRING ? 0x4a6232 : 0x3a4c2a, 0.1f);
    lump(b, r, v3(0, 0.45f * s, 0), 0.5f * s, 0.45f * s * (winter() ? 0.8f : 1.0f), 0.5f * s, b.segs(5), 3, 0.28f, &st, 0.8f);
    b.jitter = 0;
    static const u32 bloom[4] = {0x9a1e2c, 0x6a1020, 0xd8cfc0, 0xc89a9a};
    u32 k = bloom[r.below(4)];
    /* in bloom all summer; a few buds in spring; hips in autumn and winter,
     * with a last rose or two in autumn */
    int n = b.detail >= 2 ? 4 : 2;
    if (g_season == SEASON_SUMMER) n += 2;
    if (g_season == SEASON_SPRING) n = 1;
    for (int i = 0; i < n; ++i) {
        float a = r.f(0, RV_TAU), e = r.f(0.2f, 1.0f);
        V3 p = v3(rv_cos(a) * rv_cos(e) * 0.5f * s, 0.42f * s + rv_sin(e) * 0.45f * s, rv_sin(a) * rv_cos(e) * 0.5f * s);
        bool hip = (g_season == SEASON_AUTUMN && i > 0) || winter();
        b.hex(hip ? (winter() ? 0x8a2218 : 0xc04a1a) : k);
        b.push();
        b.translate(p);
        if (hip) diamond(b, v3(0, 0.03f, 0), 0.04f, 0.04f, 0.04f, 3);
        else b.cyl(g_season == SEASON_SPRING ? 0.05f : 0.09f, 0, 0.07f, 3, 0, false);
        b.pop();
    }
}

void toadstool(MB &b, Rng &r)
{
    int n = r.range(1, 2);
    bool agaric = r.chance(0.5f);
    for (int i = 0; i < n; ++i) {
        float s = i == 0 ? r.f(0.9f, 1.2f) : r.f(0.45f, 0.75f);
        float a = r.f(0, RV_TAU), d = i == 0 ? 0.0f : r.f(0.08f, 0.16f);
        b.push();
        b.translate(rv_cos(a) * d, 0, rv_sin(a) * d);
        b.rotate_z(r.f(-0.2f, 0.2f));
        b.hex(0xd8d0bc);
        b.cyl(0.018f * s, 0.014f * s, 0.13f * s, 3, 0, true);
        b.hex(agaric ? 0xa82a1e : 0x8a6440);
        float cr = 0.07f * s;
        float prof[6] = {0, 0.11f * s, cr, 0.105f * s, 0, 0.17f * s};
        b.lathe(prof, 3, i == 0 ? 5 : 4, false);
        b.pop();
    }
}

void grass(MB &b, Rng &r)
{
    float s = r.f(0.7f, 1.2f);
    /* fresh in spring, seeding and yellowing in summer, tawny in autumn,
     * dead and pale in winter */
    static const u32 K[SEASON_COUNT][2] = {{0x7a9a44, 0x6a9a3a}, {0x9a9450, 0x7a8a40}, {0x8a7a44, 0x7a7a3e}, {0x8a8468, 0x7a7454}};
    bool dry = r.chance(0.3f);
    tone(b, r, K[g_season][dry ? 0 : 1], 0.1f);
    int n = b.detail >= 2 ? 7 : 4;
    for (int i = 0; i < n; ++i) {
        float a = r.f(0, RV_TAU), d = r.f(0, 0.08f);
        V3 base = v3(rv_cos(a) * d, 0, rv_sin(a) * d);
        V3 side = v3(-rv_sin(a), 0, rv_cos(a)) * 0.025f;
        V3 tip = base + v3(rv_cos(a) * r.f(0.05f, 0.2f), r.f(0.2f, 0.42f) * s, rv_sin(a) * r.f(0.05f, 0.2f));
        blade(b, base - side, base + side, tip);
    }
}

/* a few leaves at the foot of a flowering plant */
void leaves_at(MB &b, Rng &r, V3 c, float l, int n, u32 k)
{
    tone(b, r, k, 0.1f);
    float tw = r.f(0, RV_TAU);
    for (int i = 0; i < n; ++i) {
        float a = tw + RV_TAU * (float)i / (float)n;
        V3 d = v3(rv_cos(a), 0, rv_sin(a)), w = v3(-d.z, 0, d.x) * (l * 0.25f);
        blade(b, c + v3(0, 0.02f, 0) - w, c + v3(0, 0.02f, 0) + w, c + d * l + v3(0, l * 0.35f, 0));
    }
}

/* a stalk with a flower at its top (a small cone, or a nodding bell) */
void bloom_on(MB &b, V3 foot, V3 top, u32 stalk, u32 k, float r0, bool nod)
{
    b.hex(stalk);
    V3 w = v3(0.012f, 0, 0.012f);
    blade(b, foot - w, foot + w, top);
    b.hex(k);
    if (nod) diamond(b, top - v3(0, r0, 0), r0, r0 * 0.6f, r0 * 1.2f, 3);
    else diamond(b, top, r0, r0 * 0.5f, r0 * 0.5f, 4);
}

/* a spike of bells up a stem: a foxglove, a bluebell */
void spike(MB &b, V3 foot, float h, float lean_x, int n, u32 k, float r0)
{
    b.hex(0x4a6a32);
    V3 top = foot + v3(lean_x, h, 0);
    V3 w = v3(0.014f, 0, 0.014f);
    blade(b, foot - w, foot + w, top);
    b.hex(k);
    for (int i = 0; i < n; ++i) {
        float t = 0.45f + 0.55f * (float)i / (float)n;
        V3 p = lerp(foot, top, t) + v3(i & 1 ? 0.03f : -0.03f, 0, 0);
        diamond(b, p, r0 * (1.1f - 0.4f * t), r0 * 0.4f, r0 * 0.8f, 3);
    }
}

/* Wild flowers in the open, as the season has them: primroses, cowslips
 * and buttercups in spring; ox-eye daisies, poppies and foxgloves in
 * summer; knapweed and Michaelmas daisies in autumn; a few snowdrops in
 * winter. */
void flowers(MB &b, Rng &r)
{
    float s = r.f(0.8f, 1.2f);
    int kind = (int)(phash(0xf10u) * 3.0f);
    int n = b.detail >= 2 ? 5 : 3;
    u32 leaf_k = g_season == SEASON_WINTER ? 0x3e5a3a : g_season == SEASON_AUTUMN ? 0x5a6a34 : 0x4e7a34;
    leaves_at(b, r, v3(0, 0, 0), 0.16f * s, 4, leaf_k);
    static const u32 SPRING[3] = {0xe8dc82, 0xd8b030, 0xe0c834};    /* primrose, cowslip, buttercup */
    static const u32 SUMMER[3] = {0xe8e6dc, 0xb82418, 0xa04a8a};    /* ox-eye, poppy, foxglove */
    static const u32 AUTUMN[3] = {0x9a88c8, 0x7a3a7a, 0xb8a0d0};    /* Michaelmas daisy, knapweed */
    if (g_season == SEASON_SUMMER && kind == 2) {
        for (int i = 0; i < 2; ++i) spike(b, v3(r.f(-0.15f, 0.15f), 0, r.f(-0.15f, 0.15f)), r.f(0.8f, 1.1f) * s, r.f(-0.08f, 0.08f), 6, SUMMER[2], 0.06f);
        return;
    }
    if (g_season == SEASON_WINTER) n = 3;
    for (int i = 0; i < n; ++i) {
        float a = r.f(0, RV_TAU), d = r.f(0.03f, 0.22f) * s;
        V3 foot = v3(rv_cos(a) * d, 0, rv_sin(a) * d);
        float h;
        u32 k;
        bool nod = false;
        switch (g_season) {
        case SEASON_SPRING: h = kind == 0 ? 0.1f : 0.25f; k = SPRING[kind]; nod = kind == 1; break;
        case SEASON_SUMMER: h = r.f(0.3f, 0.5f); k = SUMMER[kind]; break;
        case SEASON_AUTUMN: h = r.f(0.35f, 0.55f); k = AUTUMN[kind]; break;
        default: h = 0.14f; k = 0xeeeeea; nod = true; break;      /* snowdrops */
        }
        V3 top = foot * 1.3f + v3(0, h * s, 0);
        bloom_on(b, foot, top, 0x4a6a32, k, (g_season == SEASON_SUMMER && kind == 1 ? 0.06f : 0.04f) * s, nod);
        if (g_season == SEASON_SUMMER && kind == 0) {   /* the daisy's eye */
            b.hex(0xd8b030);
            diamond(b, top + v3(0, 0.02f, 0), 0.015f, 0.01f, 0.01f, 3);
        }
    }
}

/* Under the trees: bluebells and wood anemones in spring, foxgloves at
 * the wood's edge in summer, the red berries of lords-and-ladies in
 * autumn, snowdrops in winter. */
void woodflowers(MB &b, Rng &r)
{
    float s = r.f(0.8f, 1.2f);
    bool second = phash(0xf20u) < 0.3f;
    switch (g_season) {
    case SEASON_SPRING: {
        leaves_at(b, r, v3(0, 0, 0), 0.22f * s, 5, 0x3e6a30);
        int n = b.detail >= 2 ? 5 : 3;
        for (int i = 0; i < n; ++i) {
            float a = r.f(0, RV_TAU), d = r.f(0.03f, 0.25f) * s;
            V3 foot = v3(rv_cos(a) * d, 0, rv_sin(a) * d);
            if (second) bloom_on(b, foot, foot + v3(0, 0.14f * s, 0), 0x4a6a32, 0xecece4, 0.035f * s, false);
            else spike(b, foot, r.f(0.22f, 0.32f) * s, r.f(0.03f, 0.07f), 4, 0x4c4cb0, 0.035f * s);
        }
        break;
    }
    case SEASON_SUMMER:
        leaves_at(b, r, v3(0, 0, 0), 0.25f * s, 5, 0x4a6a34);
        spike(b, v3(0, 0, 0), r.f(0.9f, 1.25f) * s, r.f(-0.08f, 0.08f), 7, second ? 0xd8c8d8 : 0xa04a8a, 0.065f * s);
        if (b.detail >= 2) spike(b, v3(0.12f, 0, 0.08f), r.f(0.6f, 0.9f) * s, 0.05f, 5, 0xa04a8a, 0.06f * s);
        break;
    case SEASON_AUTUMN:
        leaves_at(b, r, v3(0, 0, 0), 0.2f * s, 3, 0x6a6a30);
        b.hex(0x5a6a32);
        blade(b, v3(-0.01f, 0, 0), v3(0.01f, 0, 0), v3(0, 0.3f * s, 0));
        b.hex(0xc0281a);
        for (int i = 0; i < 5; ++i) diamond(b, v3(0, (0.16f + 0.03f * (float)i) * s, 0) + v3(i & 1 ? 0.02f : -0.02f, 0, 0), 0.025f, 0.02f, 0.02f, 3);
        break;
    default: {
        int n = 3;
        leaves_at(b, r, v3(0, 0, 0), 0.1f * s, 3, 0x3e5a3a);
        for (int i = 0; i < n; ++i) {
            float a = r.f(0, RV_TAU), d = r.f(0.02f, 0.12f) * s;
            V3 foot = v3(rv_cos(a) * d, 0, rv_sin(a) * d);
            bloom_on(b, foot, foot + v3(0, 0.13f * s, 0), 0x4a6a42, 0xeeeeea, 0.03f * s, true);
        }
        break;
    }
    }
}

/* ---------------------------------------------------------------- stone */

void stone_colour(MB &b, Rng &r)
{
    static const u32 k[4] = {0x76766e, 0x6e6a62, 0x7c766a, 0x646a66};
    tone(b, r, k[r.below(4)], 0.1f);
}

void rock(MB &b, Rng &r)
{
    float s = r.f(0.7f, 1.3f);
    lean(b, r, 0.2f);
    Rough st = rough(0x5a5e50, 0.25f, 0x5e6e3a, 0.4f);
    b.jitter = 0.12f;
    stone_colour(b, r);
    lump(b, r, v3(0, 0.12f * s, 0), r.f(0.45f, 0.65f) * s, r.f(0.35f, 0.5f) * s, r.f(0.35f, 0.5f) * s, b.segs(5), 3,
         0.25f, &st, 0.6f);
    b.jitter = 0;
}

void boulder(MB &b, Rng &r)
{
    float s = r.f(0.8f, 1.2f);
    lean(b, r, 0.15f);
    Rough st = rough(0x5c5a52, 0.25f, 0x56683a, 0.55f);
    b.jitter = 0.12f;
    stone_colour(b, r);
    lump(b, r, v3(0, 0.6f * s, 0), r.f(1.2f, 1.6f) * s, r.f(1.0f, 1.4f) * s, r.f(1.0f, 1.4f) * s, b.segs(6), 4,
         0.18f, &st, 0.55f);
    b.jitter = 0;
}

void sea_stack(MB &b, Rng &r)
{
    float h = r.f(11.0f, 16.0f), w = r.f(2.6f, 3.6f);
    lean(b, r, 0.04f);
    Rough st = rough(0x4a4844, 0.3f, 0xb8b4a6, 0.5f);
    b.jitter = 0.14f;
    tone(b, r, 0x5c5850, 0.08f);
    float prof[12] = {w * 1.15f, -0.5f, w, h * 0.3f, w * 0.8f, h * 0.6f, w * 0.75f, h * 0.85f,
                      w * 0.45f, h, 0, h * 1.03f};
    rlathe(b, r, prof, 6, b.segs(6), 1.0f, r.f(0.7f, 0.9f), 0.2f, 0.4f, &st);
    b.jitter = 0;
}

void pebbles(MB &b, Rng &r)
{
    int n = b.detail >= 2 ? 3 : 2;
    Rough st = rough(0x8a867c, 0.3f);
    b.jitter = 0.1f;
    for (int i = 0; i < n; ++i) {
        float a = r.f(0, RV_TAU), d = r.f(0, 0.25f), s = r.f(0.05f, 0.12f);
        stone_colour(b, r);
        lump(b, r, v3(rv_cos(a) * d, s * 0.1f, rv_sin(a) * d), s, s * 0.45f, s * 0.75f, 4, 3, 0.15f, &st, 0.3f);
    }
    b.jitter = 0;
}

/* ------------------------------------------------------------- the dead */

void grave_stone_colour(MB &b, Rng &r)
{
    static const u32 k[5] = {0x5c6168, 0x7a7872, 0x8a7c66, 0x969286, 0x6c6a5e};
    tone(b, r, k[r.below(5)], 0.08f);
}

void headstone(MB &b, Rng &r)
{
    float w = r.f(0.48f, 0.7f), h = r.f(0.7f, 0.98f), t = r.f(0.08f, 0.13f), y0 = -0.2f;
    /* most stand a little off true; some lean hard, forward or back */
    b.rotate_y(r.f(-0.12f, 0.12f));
    float tilt = r.chance(0.25f) ? r.f(0.14f, 0.3f) : r.f(0.0f, 0.05f);
    b.rotate_x(r.chance(0.5f) ? tilt : -tilt);
    b.rotate_z(r.f(-0.06f, 0.06f));
    grave_stone_colour(b, r);
    Col k = b.c;
    b.jitter = 0.07f;
    float xy[32];
    int n = 0;
    int shape = r.below(4);
    xy[n++] = -w * 0.5f; xy[n++] = y0;
    xy[n++] = w * 0.5f; xy[n++] = y0;
    if (shape == 0) {          /* round top */
        int sg = b.segs(6);
        for (int i = 0; i <= sg; ++i) {
            float a = PI * (float)i / (float)sg;
            xy[n++] = rv_cos(a) * w * 0.5f;
            xy[n++] = h - w * 0.5f + rv_sin(a) * w * 0.5f;
        }
    } else if (shape == 1) {   /* a pointed gothic arch: each side an arc about the other's springing */
        float ys = h - w * 0.866f;
        for (int i = 0; i < 7; ++i) {
            float a = (i < 3 ? (float)i : (float)(6 - i)) * (PI / 9.0f);
            float x = -w * 0.5f + w * rv_cos(a);
            xy[n++] = i < 3 ? x : (i == 3 ? 0.0f : -x);
            xy[n++] = ys + w * rv_sin(a);
        }
    } else if (shape == 2) {   /* shouldered */
        xy[n++] = w * 0.5f; xy[n++] = h - 0.14f;
        xy[n++] = w * 0.34f; xy[n++] = h - 0.05f;
        xy[n++] = w * 0.16f; xy[n++] = h;
        xy[n++] = -w * 0.16f; xy[n++] = h;
        xy[n++] = -w * 0.34f; xy[n++] = h - 0.05f;
        xy[n++] = -w * 0.5f; xy[n++] = h - 0.14f;
    } else {                   /* a plain slab, its corners worn */
        xy[n++] = w * 0.5f; xy[n++] = h - 0.04f;
        xy[n++] = w * 0.5f - 0.04f; xy[n++] = h;
        xy[n++] = -w * 0.5f + 0.04f; xy[n++] = h;
        xy[n++] = -w * 0.5f; xy[n++] = h - 0.04f;
    }
    slab(b, xy, n / 2, -t * 0.5f, t * 0.5f);
    b.jitter = 0;
    /* the lettering, worn to a few dark lines, and sometimes a carved cross */
    b.color(colscale(k, 0.62f));
    float z = t * 0.5f + 0.003f, top = h - w * 0.55f;
    int lines = r.range(2, 4);
    for (int i = 0; i < lines; ++i) {
        float y = top - 0.06f - 0.07f * (float)i, hw = w * r.f(0.18f, 0.34f);
        b.fquad(v3(-hw, y - 0.018f, z), v3(hw, y - 0.018f, z), v3(hw, y, z), v3(-hw, y, z));
    }
    if (r.chance(0.4f)) {
        float y = top + 0.02f;
        b.fquad(v3(-0.012f, y, z), v3(0.012f, y, z), v3(0.012f, y + 0.13f, z), v3(-0.012f, y + 0.13f, z));
        b.fquad(v3(-0.045f, y + 0.08f, z), v3(0.045f, y + 0.08f, z), v3(0.045f, y + 0.1f, z), v3(-0.045f, y + 0.1f, z));
    }
}

/* a ring in the x-y plane about (0, cy), from angle a0 to a1, between radii ri and ro, t thick */
void ring_xy(MB &b, float cy, float ri, float ro, float t, float a0, float a1, int sg)
{
    float h = t * 0.5f;
    for (int i = 0; i < sg; ++i) {
        float u0 = rv_lerp(a0, a1, (float)i / (float)sg), u1 = rv_lerp(a0, a1, (float)(i + 1) / (float)sg);
        float c0 = rv_cos(u0), s0 = rv_sin(u0), c1 = rv_cos(u1), s1 = rv_sin(u1);
        V3 i0 = v3(c0 * ri, cy + s0 * ri, 0), o0 = v3(c0 * ro, cy + s0 * ro, 0);
        V3 i1 = v3(c1 * ri, cy + s1 * ri, 0), o1 = v3(c1 * ro, cy + s1 * ro, 0);
        V3 f = v3(0, 0, h), k = v3(0, 0, -h);
        b.fquad(i0 + f, o0 + f, o1 + f, i1 + f);
        b.fquad(i1 + k, o1 + k, o0 + k, i0 + k);
        b.fquad(o0 + f, o0 + k, o1 + k, o1 + f);
        b.fquad(i0 + k, i0 + f, i1 + f, i1 + k);
    }
}

void celtic_cross(MB &b, Rng &r)
{
    b.rotate_y(r.f(-0.1f, 0.1f));
    b.rotate_z(r.f(-0.04f, 0.04f));
    grave_stone_colour(b, r);
    b.jitter = 0.07f;
    blk(b, 0, -0.1f, 0, 0.62f, 0.4f, 0.42f, F_NOBOT);
    blk(b, 0, 0.3f, 0, 0.22f, 1.5f, 0.13f, F_NOBOT);
    float cy = 1.43f;
    b.box(-0.34f, cy - 0.09f, -0.065f, 0.34f, cy + 0.09f, 0.065f);
    int sg = b.detail >= 2 ? 2 : 1;
    for (int q = 0; q < 4; ++q) {
        float a = HPI * (float)q;
        ring_xy(b, cy, 0.2f, 0.27f, 0.1f, a + 0.2f, a + HPI - 0.2f, sg);
    }
    b.jitter = 0;
}

void grave_angel(MB &b, Rng &r)
{
    b.rotate_y(r.f(-0.1f, 0.1f));
    grave_stone_colour(b, r);
    Col k = colscale(b.c, 1.12f);
    b.jitter = 0.06f;
    blk(b, 0, -0.1f, 0, 0.72f, 0.75f, 0.6f, F_NOBOT);
    blk(b, 0, 0.65f, 0, 0.8f, 0.12f, 0.68f, F_NOBOT);
    b.color(k);
    /* the robed figure, head bowed into her hands */
    float prof[8] = {0.3f, 0.77f, 0.2f, 1.3f, 0.2f, 1.78f, 0.08f, 1.9f};
    b.lathe(prof, 4, b.segs(5), false);
    b.push();
    b.translate(0, 1.97f, 0.06f);
    b.rotate_x(0.5f);
    b.ellipsoid(0.1f, 0.12f, 0.11f, b.segs(5), 3, false);
    b.pop();
    for (int sd = -1; sd <= 1; sd += 2) {
        float x = (float)sd;
        limb(b, v3(x * 0.17f, 1.62f, 0.14f), v3(x * 0.06f, 1.92f, 0.16f), 0.045f, 0.04f, 3, 0, false);
        /* a folded wing, swept back from the shoulder nearly to her feet */
        float wx[12] = {0.3f, -0.82f, 0.5f, -0.25f, 0.44f, 0.4f, 0.18f, 0.55f, 0.0f, 0.08f, 0.08f, -0.45f};
        if (sd < 0) {
            /* mirrored, its corners run the other way round */
            float t[12];
            for (int i = 0; i < 6; ++i) { t[i * 2] = -wx[(5 - i) * 2]; t[i * 2 + 1] = wx[(5 - i) * 2 + 1]; }
            for (int i = 0; i < 12; ++i) wx[i] = t[i];
        }
        b.push();
        b.translate(x * 0.08f, 1.72f, -0.08f);
        b.rotate_y(x * 1.2f);
        slab(b, wx, 6, -0.03f, 0.03f);
        b.pop();
    }
    b.jitter = 0;
}

void tomb_chest(MB &b, Rng &r)
{
    b.rotate_y(r.f(-0.05f, 0.05f));
    grave_stone_colour(b, r);
    Col k = b.c;
    b.jitter = 0.08f;
    float l = r.f(1.9f, 2.2f), w = r.f(0.9f, 1.1f);
    blk(b, 0, -0.1f, 0, w + 0.16f, 0.25f, l + 0.16f, F_NOBOT);
    blk(b, 0, 0.15f, 0, w, 0.62f, l, F_SIDES);
    /* the lid, sometimes shifted a little off the dark inside */
    bool shifted = r.chance(0.25f);
    b.push();
    if (shifted) {
        b.translate(r.f(0.12f, 0.25f), 0, r.f(0.1f, 0.3f));
        b.rotate_y(r.f(-0.25f, 0.25f));
    }
    b.box(-w * 0.5f - 0.07f, 0.77f, -l * 0.5f - 0.07f, w * 0.5f + 0.07f, 0.92f, l * 0.5f + 0.07f);
    b.pop();
    b.jitter = 0;
    if (shifted) {
        b.hex(0x0e0c0a);
        b.fquad(v3(-w * 0.5f, 0.76f, l * 0.5f), v3(w * 0.5f, 0.76f, l * 0.5f), v3(w * 0.5f, 0.76f, -l * 0.5f),
                v3(-w * 0.5f, 0.76f, -l * 0.5f));
    }
    /* sunk panels along the sides */
    b.color(colscale(k, 0.78f));
    for (int i = 0; i < 3; ++i) {
        float z0 = -l * 0.5f + 0.12f + (l - 0.24f) * (float)i / 3.0f, z1 = z0 + (l - 0.24f) / 3.0f - 0.1f;
        float x = w * 0.5f + 0.003f;
        b.fquad(v3(x, 0.3f, z1), v3(x, 0.3f, z0), v3(x, 0.65f, z0), v3(x, 0.65f, z1));
        b.fquad(v3(-x, 0.3f, z0), v3(-x, 0.3f, z1), v3(-x, 0.65f, z1), v3(-x, 0.65f, z0));
    }
}

void obelisk(MB &b, Rng &r)
{
    float h = r.f(2.4f, 3.2f);
    b.rotate_y(r.f(-0.1f, 0.1f));
    grave_stone_colour(b, r);
    b.jitter = 0.06f;
    blk(b, 0, -0.1f, 0, 0.9f, 0.3f, 0.9f, F_NOBOT);
    blk(b, 0, 0.2f, 0, 0.7f, 0.45f, 0.7f, F_NOBOT);
    b.push();
    b.translate(0, 0.65f, 0);
    b.rotate_y(PI * 0.25f);
    b.cyl(0.32f, 0.2f, h - 0.95f, 4, 0, false);
    b.translate(0, h - 0.95f, 0);
    b.cyl(0.2f, 0, 0.3f, 4, 0, false);
    b.pop();
    b.jitter = 0;
}

void grave_mound(MB &b, Rng &r)
{
    float l = r.f(0.95f, 1.15f);
    b.rotate_y(r.f(-0.08f, 0.08f));
    Rough st = rough(0x3e3226, 0.3f, 0x4e5a2c, r.f(0.0f, 0.7f));
    b.jitter = 0.12f;
    tone(b, r, 0x544232, 0.1f);
    float prof[8] = {1.0f, -0.05f, 0.85f, 0.18f, 0.45f, 0.32f, 0, 0.36f};
    rlathe(b, r, prof, 4, b.segs(6), 0.5f, l, 0.08f, 0.03f, &st);
    b.jitter = 0;
}

void grave_open(MB &b, Rng &r)
{
    float hw = 0.42f, hl = 1.05f, rim = 0.25f, top = 0.12f;
    b.rotate_y(r.f(-0.05f, 0.05f));
    /* the pit: a dark floor inside a low lip of trodden earth */
    b.hex(0x0e0b09);
    b.fquad(v3(-hw, 0.01f, hl), v3(hw, 0.01f, hl), v3(hw, 0.01f, -hl), v3(-hw, 0.01f, -hl));
    V3 in[4] = {v3(-hw, 0, hl), v3(hw, 0, hl), v3(hw, 0, -hl), v3(-hw, 0, -hl)};
    V3 out[4] = {v3(-hw - rim, 0, hl + rim), v3(hw + rim, 0, hl + rim), v3(hw + rim, 0, -hl - rim), v3(-hw - rim, 0, -hl - rim)};
    b.jitter = 0.1f;
    for (int i = 0; i < 4; ++i) {
        int j = (i + 1) % 4;
        V3 it = in[i] + v3(0, top, 0), jt = in[j] + v3(0, top, 0);
        b.hex(0x2a2018);
        b.fquad(it, jt, in[j] + v3(0, 0.01f, 0), in[i] + v3(0, 0.01f, 0));
        b.hex(0x4a3a2a);
        b.fquad(out[i], out[j], jt, it);
    }
    /* the spoil heap, and the spade left in it */
    Rough st = rough(0x3a2e22, 0.3f, 0x5a4632, 0.3f);
    tone(b, r, 0x4e3e2e, 0.08f);
    float prof[8] = {1.0f, -0.05f, 0.8f, 0.3f, 0.4f, 0.48f, 0, 0.52f};
    b.push();
    b.translate(hw + rim + 0.45f, 0, 0);
    rlathe(b, r, prof, 4, b.segs(5), 0.5f, 1.0f, 0.12f, 0.03f, &st);
    b.jitter = 0;
    b.translate(0, 0.3f, r.f(-0.4f, 0.4f));
    b.rotate_z(r.f(-0.3f, 0.3f));
    b.rotate_x(r.f(-0.2f, 0.2f));
    b.hex(0x5a4632);
    limb(b, v3(0, 0, 0), v3(0, 1.0f, 0), 0.018f, 0.018f, 3, 0, false);
    b.box(-0.08f, 1.0f, -0.015f, 0.08f, 1.03f, 0.015f);
    b.hex(0x4a4a4c);
    b.box(-0.1f, -0.22f, -0.008f, 0.1f, 0.06f, 0.008f, F_ALL & ~F_NY);
    b.pop();
}

void iron_rail(MB &b, Rng &r)
{
    b.hex(0x1e1f22);
    float sag = r.f(-0.03f, 0.03f);
    for (int i = 0; i < 4; ++i) {
        float x = -0.75f + 0.5f * (float)i;
        limb(b, v3(x, -0.05f, 0), v3(x, 1.0f, 0), 0.014f, 0.014f, 3, 0, false);
        b.push();
        b.translate(x, 1.0f, 0);
        b.cyl(0.035f, 0, 0.13f, 3, 1, false);
        b.pop();
    }
    limb(b, v3(-1, 0.15f, 0), v3(1, 0.15f, 0), 0.016f, 0.016f, 3, 0, false);
    limb(b, v3(-1, 0.9f, 0), v3(1, 0.9f + sag, 0), 0.016f, 0.016f, 3, 0, false);
}

void skull(MB &b, Rng &r)
{
    b.rotate_y(r.f(-0.6f, 0.6f));
    b.rotate_z(r.f(-0.25f, 0.25f));
    b.hex(0xd2c8ae);
    b.push();
    b.translate(0, 0.09f, -0.01f);
    b.ellipsoid(0.075f, 0.075f, 0.095f, b.segs(5), 3, false);
    b.pop();
    b.box(-0.05f, 0.0f, 0.02f, 0.05f, 0.06f, 0.095f, F_ALL & ~F_NY);
    /* the sockets and the nose, dark */
    b.hex(0x1c1814);
    float z = 0.0955f;
    for (int sd = -1; sd <= 1; sd += 2) {
        float x = 0.03f * (float)sd;
        b.fquad(v3(x - 0.018f, 0.075f, z + 0.002f), v3(x + 0.018f, 0.075f, z + 0.002f),
                v3(x + 0.016f, 0.1f, z - 0.004f), v3(x - 0.016f, 0.1f, z - 0.004f));
    }
    b.ftri(v3(-0.01f, 0.045f, z), v3(0.01f, 0.045f, z), v3(0, 0.068f, z));
}

void bones(MB &b, Rng &r)
{
    b.hex(0xcdc2a6);
    int n = b.detail >= 2 ? 3 : 2;
    for (int i = 0; i < n; ++i) {
        float a = r.f(0, RV_TAU), l = r.f(0.25f, 0.45f);
        V3 c = v3(r.f(-0.2f, 0.2f), 0.025f, r.f(-0.2f, 0.2f));
        V3 d = v3(rv_cos(a), 0, rv_sin(a)) * (l * 0.5f);
        limb(b, c - d, c + d, 0.014f, 0.014f, 3, 0, false);
        diamond(b, c - d * 1.04f, 0.03f, 0.02f, 0.02f, 3);
        diamond(b, c + d * 1.04f, 0.03f, 0.02f, 0.02f, 3);
    }
}

/* ------------------------------------------------------------ old stones */

void old_stone_colour(MB &b, Rng &r)
{
    static const u32 k[4] = {0x6e6c64, 0x7a766a, 0x5e605a, 0x827a6a};
    tone(b, r, k[r.below(4)], 0.08f);
}

void standing_stone(MB &b, Rng &r)
{
    float h = r.f(2.6f, 3.6f), w = r.f(0.55f, 0.75f);
    lean(b, r, 0.07f);
    Rough st = rough(0x8a8a5a, 0.25f, 0x5a6838, 0.5f);
    b.jitter = 0.1f;
    old_stone_colour(b, r);
    float prof[10] = {w, -0.4f, w * 1.08f, h * 0.35f, w * 0.9f, h * 0.7f, w * 0.55f, h * 0.93f, 0, h};
    rlathe(b, r, prof, 5, b.segs(5), 1.0f, r.f(0.45f, 0.6f), 0.15f, 0.08f, &st);
    b.jitter = 0;
}

void trilithon(MB &b, Rng &r)
{
    Rough st = rough(0x8a8a5a, 0.2f, 0x5a6838, 0.4f);
    b.rotate_y(r.f(-0.1f, 0.1f));
    b.jitter = 0.1f;
    old_stone_colour(b, r);
    rbox(b, r, -1.35f, -0.3f, -0.35f, -0.55f, 3.4f, 0.35f, 0.08f, &st);
    rbox(b, r, 0.55f, -0.3f, -0.35f, 1.35f, 3.4f, 0.35f, 0.08f, &st);
    float tilt = r.chance(0.3f) ? 0.12f : 0.0f;
    b.push();
    b.rotate_z(r.chance(0.5f) ? tilt : -tilt);
    rbox(b, r, -1.7f, 3.38f, -0.33f, 1.7f, 4.15f, 0.33f, 0.08f, &st, true);
    b.pop();
    b.jitter = 0;
}

void small_stone(MB &b, Rng &r)
{
    float h = r.f(0.7f, 1.2f), w = r.f(0.32f, 0.45f);
    lean(b, r, 0.12f);
    Rough st = rough(0x8a8a5a, 0.25f, 0x5a6838, 0.5f);
    b.jitter = 0.1f;
    old_stone_colour(b, r);
    float prof[8] = {w, -0.2f, w * 1.05f, h * 0.5f, w * 0.7f, h * 0.88f, 0, h};
    rlathe(b, r, prof, 4, b.segs(5), 1.0f, r.f(0.55f, 0.8f), 0.15f, 0.04f, &st);
    b.jitter = 0;
}

void altar_stone(MB &b, Rng &r)
{
    Rough st = rough(0x8a8a5a, 0.2f, 0x5a6838, 0.3f);
    b.rotate_y(r.f(-0.15f, 0.15f));
    b.jitter = 0.1f;
    old_stone_colour(b, r);
    rbox(b, r, -0.95f, -0.2f, -0.45f, -0.55f, 0.72f, 0.45f, 0.05f, &st);
    rbox(b, r, 0.55f, -0.2f, -0.45f, 0.95f, 0.72f, 0.45f, 0.05f, &st);
    rbox(b, r, -1.25f, 0.7f, -0.7f, 1.25f, 0.98f, 0.7f, 0.06f, &st, true);
    b.jitter = 0;
    /* an old dark stain where something was poured out */
    b.hex(0x3a2422);
    float y = 1.06f;
    b.ftri(v3(-0.3f, y, 0.2f), v3(0.35f, y, 0.25f), v3(0.1f, y, -0.3f));
}

/* -------------------------------------------------------------- outdoors */

/* a quad as two flat triangles, leaving out one that has no area */
void quad(MB &b, V3 p0, V3 p1, V3 p2, V3 p3)
{
    if (len(cross(p1 - p0, p2 - p0)) > 1e-7f) b.ftri(p0, p1, p2);
    if (len(cross(p2 - p0, p3 - p0)) > 1e-7f) b.ftri(p0, p2, p3);
}

void wood_colour(MB &b, Rng &r)
{
    static const u32 k[4] = {0x6a5a48, 0x5e5044, 0x74685a, 0x52443a};
    tone(b, r, k[r.below(4)], 0.06f);
}

void fence(MB &b, Rng &r)
{
    /* a post at each end (shared with the next length, so they are not varied) */
    b.hex(0x56483c);
    blk(b, -1.0f, 0, 0, 0.14f, 1.15f, 0.14f, F_NOBOT);
    blk(b, 1.0f, 0, 0, 0.14f, 1.15f, 0.14f, F_NOBOT);
    wood_colour(b, r);
    for (int i = 0; i < 2; ++i) {
        float y = i == 0 ? 0.42f : 0.88f, d0 = r.f(-0.04f, 0.04f), d1 = r.f(-0.04f, 0.04f);
        b.push();
        b.translate(0, y + (d0 + d1) * 0.5f, 0.07f);
        b.rotate_z((d1 - d0) * 0.5f);
        b.rotate_x(r.f(-0.05f, 0.05f));
        b.box(-1.0f, -0.06f, -0.02f, 1.0f, 0.06f, 0.03f, F_NY | F_PY | F_NZ | F_PZ);
        b.pop();
    }
}

void stone_wall(MB &b, Rng &r)
{
    /* a dry-stone wall, battered, with a ridge of coping stones */
    enum { NX = 4, NY = 3 };
    V3 f[NX][NY], k[NX][NY], ridge[NX];
    for (int i = 0; i < NX; ++i) {
        float x = -1.0f + 2.0f * (float)i / (float)(NX - 1);
        bool end = i == 0 || i == NX - 1;
        for (int j = 0; j < NY; ++j) {
            float t = (float)j / (float)(NY - 1), y = t * 1.0f;
            float z = rv_lerp(0.32f, 0.22f, t);
            float n = end || j == 0 ? 0.0f : 0.07f;
            float nx = end ? 0.0f : r.f(-0.15f, 0.15f);
            f[i][j] = v3(x + nx, y + r.f(-n, n), z + r.f(-0.02f, 0.02f) * (end ? 0.0f : 1.0f));
            k[i][j] = v3(x + nx, y + r.f(-n, n), -z - r.f(-0.02f, 0.02f) * (end ? 0.0f : 1.0f));
        }
        ridge[i] = v3(x, end ? 1.22f : r.f(1.15f, 1.3f), 0);
    }
    Rough st = rough(0x5a5850, 0.3f, 0x5e6a3e, 0.4f);
    b.jitter = 0.16f;
    stone_colour(b, r);
    for (int i = 0; i < NX - 1; ++i) {
        for (int j = 0; j < NY - 1; ++j) {
            rough_tri(b, r, &st, f[i][j], f[i + 1][j], f[i + 1][j + 1]);
            rough_tri(b, r, &st, f[i][j], f[i + 1][j + 1], f[i][j + 1]);
            rough_tri(b, r, &st, k[i + 1][j], k[i][j], k[i][j + 1]);
            rough_tri(b, r, &st, k[i + 1][j], k[i][j + 1], k[i + 1][j + 1]);
        }
        rough_tri(b, r, &st, f[i][NY - 1], f[i + 1][NY - 1], ridge[i + 1]);
        rough_tri(b, r, &st, f[i][NY - 1], ridge[i + 1], ridge[i]);
        rough_tri(b, r, &st, k[i + 1][NY - 1], k[i][NY - 1], ridge[i]);
        rough_tri(b, r, &st, k[i + 1][NY - 1], ridge[i], ridge[i + 1]);
    }
    /* the ends */
    for (int e = 0; e < 2; ++e) {
        int i = e == 0 ? 0 : NX - 1;
        V3 poly[2 * NY + 1];
        int n = 0;
        for (int j = 0; j < NY; ++j) poly[n++] = f[i][j];
        poly[n++] = ridge[i];
        for (int j = NY - 1; j >= 0; --j) poly[n++] = k[i][j];
        for (int t = 1; t < n - 1; ++t) {
            if (e == 0) b.ftri(poly[0], poly[t], poly[t + 1]);
            else b.ftri(poly[0], poly[t + 1], poly[t]);
        }
    }
    b.jitter = 0;
}

void gate(MB &b, Rng &r)
{
    /* a five-barred gate between two posts, 2 m across like a fence length */
    b.hex(0x4e4036);
    blk(b, -1.0f, 0, 0, 0.18f, 1.4f, 0.18f, F_NOBOT);
    blk(b, 1.0f, 0, 0, 0.18f, 1.4f, 0.18f, F_NOBOT);
    wood_colour(b, r);
    Col k = colscale(b.c, 1.15f);
    b.color(k);
    b.push();
    /* sometimes left a little open, swung on its hinges */
    b.translate(-0.9f, 0, 0);
    b.rotate_y(r.chance(0.4f) ? -r.f(0.2f, 0.9f) : 0.0f);
    b.translate(0.9f, 0, 0);
    blk(b, -0.86f, 0.1f, 0, 0.09f, 1.15f, 0.07f, F_NOBOT);
    blk(b, 0.86f, 0.1f, 0, 0.09f, 1.1f, 0.07f, F_NOBOT);
    for (int i = 0; i < 5; ++i) {
        float y = 0.2f + 0.235f * (float)i;
        b.box(-0.82f, y, -0.025f, 0.82f, y + 0.08f, 0.025f, F_NY | F_PY | F_NZ | F_PZ);
    }
    b.push();
    b.translate(0, 0.62f, 0.04f);
    b.rotate_z(0.5f);
    b.box(-0.95f, -0.04f, -0.015f, 0.95f, 0.04f, 0.015f, F_NY | F_PY | F_NZ | F_PZ);
    b.pop();
    b.pop();
}

void lamp_post(MB &b, Rng &r)
{
    b.hex(r.chance(0.7f) ? 0x1e2024 : 0x2a3a30);
    int sg = b.segs(6);
    float base[8] = {0.17f, 0, 0.16f, 0.32f, 0.08f, 0.42f, 0.05f, 0.55f};
    b.lathe(base, 4, sg, false);
    b.cyl(0.05f, 0.04f, 2.95f, sg, 0, true);
    b.box(-0.3f, 2.62f, -0.022f, 0.3f, 2.66f, 0.022f);
    /* the lantern: a tapering box of glass under a black hat */
    b.push();
    b.translate(0, 2.92f, 0);
    b.rotate_y(PI * 0.25f);
    b.cyl(0.07f, 0.12f, 0.1f, 4, 1, false);
    b.translate(0, 0.1f, 0);
    b.hex(0xe8d48a);
    b.cyl(0.13f, 0.19f, 0.36f, 4, 0, false);
    b.hex(0x1e2024);
    b.translate(0, 0.36f, 0);
    b.cyl(0.25f, 0, 0.2f, 4, 1, false);
    b.cyl(0.03f, 0, 0.3f, 3, 0, false);
    b.pop();
}

void bench(MB &b, Rng &r)
{
    float l = 1.6f;
    Col iron = hx(0x222326);
    /* iron ends */
    b.color(iron);
    for (int sd = -1; sd <= 1; sd += 2) {
        float x = (float)sd * (l * 0.5f - 0.1f);
        b.box(x - 0.03f, 0, 0.12f, x + 0.03f, 0.44f, 0.2f);
        b.box(x - 0.03f, 0.38f, -0.22f, x + 0.03f, 0.44f, 0.2f, F_ALL & ~F_NY);
        b.push();
        b.translate(x, 0, -0.22f);
        b.rotate_x(-0.22f);
        b.box(-0.03f, 0, -0.04f, 0.03f, 0.92f, 0.04f);
        b.pop();
    }
    /* wooden slats */
    wood_colour(b, r);
    for (int i = 0; i < 3; ++i) {
        float z = -0.18f + 0.14f * (float)i;
        b.box(-l * 0.5f, 0.44f, z, l * 0.5f, 0.47f, z + 0.1f);
    }
    b.push();
    b.translate(0, 0, -0.22f);
    b.rotate_x(-0.22f);
    for (int i = 0; i < 2; ++i) {
        float y = 0.58f + 0.17f * (float)i;
        b.box(-l * 0.5f, y, 0.04f, l * 0.5f, y + 0.11f, 0.07f, F_ALL & ~F_NY);
    }
    b.pop();
}

void well(MB &b, Rng &r)
{
    int sg = b.segs(8);
    b.jitter = 0.14f;
    stone_colour(b, r);
    float prof[8] = {0.92f, 0, 0.9f, 0.8f, 0.68f, 0.8f, 0.68f, 0.15f};
    b.push();
    b.rotate_y(r.f(0, 1));
    b.lathe(prof, 4, sg, false);
    b.pop();
    b.jitter = 0;
    b.hex(0x101416);
    b.push();
    b.translate(0, 0.2f, 0);
    b.disk(0.7f, sg);
    b.pop();
    /* posts, a little roof, the windlass, rope and bucket */
    wood_colour(b, r);
    blk(b, -0.8f, 0.75f, 0, 0.12f, 1.55f, 0.12f, F_NOBOT);
    blk(b, 0.8f, 0.75f, 0, 0.12f, 1.55f, 0.12f, F_NOBOT);
    limb(b, v3(-0.74f, 1.55f, 0), v3(0.74f, 1.55f, 0), 0.07f, 0.07f, 6);
    b.box(0.86f, 1.52f, -0.02f, 0.9f, 1.58f, 0.25f);
    b.push();
    b.translate(0, 2.25f, 0);
    b.hex(0x4a3e34);
    b.gable(1.9f, 1.3f, 0.5f, 0.08f);
    b.pop();
    b.hex(0x8a7a5a);
    limb(b, v3(0.1f, 1.5f, 0.07f), v3(0.1f, 1.1f, 0.07f), 0.012f, 0.012f, 3, 0, false);
    b.hex(0x4a3e34);
    b.push();
    b.translate(0.1f, 0.85f, 0.07f);
    b.cyl(0.11f, 0.13f, 0.25f, 5, 1, false);
    b.pop();
}

void wayside_cross(MB &b, Rng &r)
{
    /* a granite wheel-headed cross on a rough socket stone */
    b.rotate_y(r.f(-0.15f, 0.15f));
    b.rotate_z(r.f(-0.05f, 0.05f));
    Rough st = rough(0x8a8a5a, 0.2f, 0x5a6838, 0.5f);
    b.jitter = 0.08f;
    old_stone_colour(b, r);
    Col k = b.c;
    rbox(b, r, -0.45f, -0.2f, -0.4f, 0.45f, 0.35f, 0.4f, 0.05f, &st);
    b.box(-0.13f, 0.3f, -0.09f, 0.13f, 2.3f, 0.09f, F_SIDES);
    float xy[24];
    int n = b.segs(10);
    if (n > 12) n = 12;
    ngon(xy, n, 0.36f, 0.36f, -HPI, 0, 2.45f);
    slab(b, xy, n, -0.1f, 0.1f);
    b.jitter = 0;
    /* the cross cut in relief on both faces */
    b.color(colscale(k, 0.7f));
    for (int sd = -1; sd <= 1; sd += 2) {
        float z = 0.103f * (float)sd;
        V3 a0 = v3(-0.06f, 2.15f, z), a1 = v3(0.06f, 2.15f, z), a2 = v3(0.06f, 2.75f, z), a3 = v3(-0.06f, 2.75f, z);
        V3 c0 = v3(-0.3f, 2.4f, z), c1 = v3(0.3f, 2.4f, z), c2 = v3(0.3f, 2.52f, z), c3 = v3(-0.3f, 2.52f, z);
        if (sd > 0) { b.fquad(a0, a1, a2, a3); b.fquad(c0, c1, c2, c3); }
        else { b.fquad(a3, a2, a1, a0); b.fquad(c3, c2, c1, c0); }
    }
}

void gibbet(MB &b, Rng &r)
{
    b.hex(0x3e3630);
    blk(b, 0, 0, 0, 0.24f, 4.6f, 0.24f, F_NOBOT);
    b.box(-0.12f, 4.3f, -0.1f, 1.5f, 4.5f, 0.1f);
    limb(b, v3(0, 3.4f, 0), v3(0.9f, 4.32f, 0), 0.06f, 0.06f, 4, 0, false);
    /* the iron cage on its chain, turned a little by the wind */
    b.hex(0x26221e);
    V3 top = v3(1.3f, 4.3f, 0);
    limb(b, top, top - v3(0, 0.7f, 0), 0.015f, 0.015f, 3, 0, false);
    b.push();
    b.translate(1.3f, 1.6f, 0);
    b.rotate_y(r.f(0, RV_TAU));
    b.rotate_z(r.f(-0.06f, 0.06f));
    int n = b.detail >= 2 ? 5 : 4;
    static const float prof[4][2] = {{0.05f, 0}, {0.28f, 0.4f}, {0.27f, 1.7f}, {0.05f, 2.1f}};
    for (int i = 0; i < n; ++i) {
        float a = RV_TAU * (float)i / (float)n, c = rv_cos(a), s = rv_sin(a);
        for (int j = 0; j < 3; ++j)
            limb(b, v3(c * prof[j][0], prof[j][1], s * prof[j][0]), v3(c * prof[j + 1][0], prof[j + 1][1], s * prof[j + 1][0]),
                 0.014f, 0.014f, 3, 0, false);
    }
    b.translate(0, 1.2f, 0);
    b.rotate_y(PI / (float)n);
    b.cyl(0.29f, 0.29f, 0.04f, n, 0, false);
    /* what is left inside */
    b.hex(0x3a342c);
    lump(b, r, v3(0, -0.4f, 0), 0.16f, 0.5f, 0.14f, 4, 3, 0.3f);
    b.pop();
}

void cart(MB &b, Rng &r)
{
    wood_colour(b, r);
    Col k = b.c;
    bool rest = r.chance(0.5f);
    b.push();
    /* resting on its shafts or level on a prop */
    b.translate(0, 0.62f, 0);
    b.rotate_x(rest ? 0.18f : 0.0f);
    b.box(-0.75f, 0.0f, -1.1f, 0.75f, 0.08f, 1.0f, F_ALL & ~F_NX & ~F_PX);
    for (int sd = -1; sd <= 1; sd += 2) {
        float x = 0.72f * (float)sd;
        b.box(x - 0.03f, 0.08f, -1.1f, x + 0.03f, 0.48f, 1.0f, F_ALL & ~F_NY);
        b.color(colscale(k, 0.8f));
        limb(b, v3(0.45f * (float)sd, -0.02f, 0.9f), v3(0.38f * (float)sd, -0.02f, 2.9f), 0.04f, 0.035f, 4, 0, false);
        b.color(k);
    }
    b.box(-0.69f, 0.08f, -1.1f, 0.69f, 0.42f, -1.04f, F_ALL & ~F_NY);
    b.box(-0.69f, 0.08f, 0.94f, 0.69f, 0.36f, 1.0f, F_ALL & ~F_NY);
    b.pop();
    /* the wheels and axle */
    b.hex(0x3a3028);
    b.box(-0.9f, 0.58f, -0.06f, 0.9f, 0.66f, 0.06f, F_SIDES | F_NY | F_PY);
    int sg = b.segs(7);
    for (int sd = -1; sd <= 1; sd += 2) {
        b.push();
        b.translate(0.9f * (float)sd, 0.62f, 0);
        b.rotate_z(-HPI * (float)sd);
        b.translate(0, -0.04f, 0);
        b.rotate_y(PI / (float)sg);
        b.hex(0x4e4236);
        b.cyl(0.62f, 0.62f, 0.08f, sg, 3, false);
        b.hex(0x2a2420);
        b.translate(0, 0.08f, 0);
        b.cyl(0.14f, 0, 0.06f, 4, 0, false);
        b.pop();
    }
}

void barrel_shape(MB &b, int sg)
{
    Col wood = b.c, hoop = hx(0x2e2a26);
    float p0[4] = {0.27f, 0, 0.295f, 0.09f};
    float p1[6] = {0.295f, 0.09f, 0.33f, 0.45f, 0.295f, 0.81f};
    float p2[4] = {0.295f, 0.81f, 0.27f, 0.9f};
    b.color(hoop);
    b.lathe(p0, 2, sg, false);
    b.color(wood);
    b.lathe(p1, 3, sg, false);
    b.color(hoop);
    b.lathe(p2, 2, sg, false);
    b.color(colscale(wood, 0.8f));
    b.push();
    b.translate(0, 0.88f, 0);
    b.disk(0.27f, sg);
    b.pop();
    b.color(wood);
}

void barrel(MB &b, Rng &r)
{
    b.rotate_y(r.f(0, RV_TAU));
    tone(b, r, 0x6a5038, 0.1f);
    b.jitter = 0.05f;
    barrel_shape(b, b.segs(8));
    b.jitter = 0;
}

void crate(MB &b, Rng &r)
{
    float w = r.f(0.6f, 0.8f), h = r.f(0.5f, 0.7f), d = r.f(0.5f, 0.65f);
    b.rotate_y(r.f(-0.3f, 0.3f));
    tone(b, r, 0x8a7652, 0.1f);
    Col k = b.c;
    b.jitter = 0.05f;
    blk(b, 0, 0, 0, w - 0.04f, h, d - 0.04f, F_SIDES);
    b.jitter = 0;
    b.color(colscale(k, 0.78f));
    blk(b, 0, 0, 0, w, 0.08f, d, F_SIDES);
    blk(b, 0, h - 0.08f, 0, w, 0.08f, d, F_SIDES | F_PY);
    /* a brace across the front */
    float z = (d - 0.04f) * 0.5f + 0.004f;
    b.fquad(v3(-w * 0.5f + 0.02f, 0.08f, z), v3(-w * 0.5f + 0.1f, 0.08f, z), v3(w * 0.5f - 0.02f, h - 0.08f, z),
            v3(w * 0.5f - 0.1f, h - 0.08f, z));
}

void rowboat(MB &b, Rng &r)
{
    /* stations from the stern to the bow: z, half beam, gunwale height, keel height */
    static const float st[5][4] = {
        {-1.55f, 0.5f, 0.72f, 0.28f}, {-0.6f, 0.7f, 0.66f, 0.06f}, {0.45f, 0.68f, 0.68f, 0.03f},
        {1.25f, 0.42f, 0.74f, 0.12f}, {1.8f, 0.0f, 0.9f, 0.5f}
    };
    V3 g[5][5];
    for (int s = 0; s < 5; ++s) {
        float z = st[s][0], hw = st[s][1], yg = st[s][2], yk = st[s][3];
        float ym = yk + (yg - yk) * 0.35f;
        if (hw <= 0) {
            for (int k = 0; k < 5; ++k) {
                float t = (float)(k < 2 ? k : 4 - k) / 2.0f;
                g[s][k] = v3(0, rv_lerp(yg, yk, t), z);
            }
            continue;
        }
        g[s][0] = v3(-hw, yg, z);
        g[s][1] = v3(-hw * 0.82f, ym, z);
        g[s][2] = v3(0, yk, z);
        g[s][3] = v3(hw * 0.82f, ym, z);
        g[s][4] = v3(hw, yg, z);
    }
    static const u32 paint[5] = {0x2a2622, 0x3a5068, 0x3e5a46, 0x8e8a7e, 0x6a3424};
    Col out = hx(paint[r.below(5)]), in = hx(0x7a6a56);
    bool over = r.chance(0.3f);
    b.push();
    b.rotate_y(r.f(-0.3f, 0.3f));
    if (over) {
        b.translate(0, 0.74f, 0);
        b.rotate_z(PI);
    } else {
        b.rotate_z(r.f(-0.12f, 0.12f));
    }
    b.jitter = 0.05f;
    for (int s = 0; s < 4; ++s)
        for (int k = 0; k < 4; ++k) {
            b.color(out);
            quad(b, g[s][k], g[s][k + 1], g[s + 1][k + 1], g[s + 1][k]);
            b.color(in);
            quad(b, g[s][k], g[s + 1][k], g[s + 1][k + 1], g[s][k + 1]);
        }
    /* the transom */
    for (int k = 1; k < 4; ++k) {
        b.color(out);
        b.ftri(g[0][0], g[0][k + 1], g[0][k]);
        b.color(in);
        b.ftri(g[0][0], g[0][k], g[0][k + 1]);
    }
    b.jitter = 0;
    /* thwarts and oars */
    b.color(colscale(in, 0.85f));
    b.box(-0.6f, 0.5f, -0.8f, 0.6f, 0.54f, -0.6f);
    b.box(-0.6f, 0.5f, 0.35f, 0.6f, 0.54f, 0.55f);
    if (!over) {
        for (int sd = -1; sd <= 1; sd += 2) {
            V3 a = v3(0.4f * (float)sd, 0.58f, -1.0f), c = v3(0.15f * (float)sd, 0.6f, 1.2f);
            limb(b, a, c, 0.025f, 0.025f, 3, 0, false);
            b.push();
            b.translate(c);
            b.box(-0.06f, -0.01f, 0, 0.06f, 0.01f, 0.45f);
            b.pop();
        }
    }
    b.pop();
}

void anchor(MB &b, Rng &r)
{
    b.rotate_y(r.f(0, RV_TAU));
    b.rotate_z(r.f(-0.1f, 0.1f));
    b.hex(r.chance(0.5f) ? 0x4a3a30 : 0x2a2a2c);
    limb(b, v3(0, 0.1f, 0), v3(0, 1.75f, 0), 0.05f, 0.04f, 4, 0, false);
    limb(b, v3(0, 1.55f, -0.6f), v3(0, 1.55f, 0.6f), 0.035f, 0.035f, 4, 3, false);
    b.push();
    b.translate(0, 1.88f, 0);
    b.rotate_x(HPI);
    b.torus(0.12f, 0.022f, b.segs(6), 3);
    b.pop();
    for (int sd = -1; sd <= 1; sd += 2) {
        float x = (float)sd;
        V3 p0 = v3(0, 0.08f, 0), p1 = v3(x * 0.35f, 0.16f, 0), p2 = v3(x * 0.62f, 0.52f, 0);
        limb(b, p0, p1, 0.05f, 0.045f, 3, 0, false);
        limb(b, p1, p2, 0.045f, 0.03f, 3, 0, false);
        /* the fluke: a broad blade on the arm's end */
        float fx[8] = {0, -0.12f, 0.1f, 0.05f, 0, 0.25f, -0.1f, 0.05f};
        b.push();
        b.translate(p1 + (p2 - p1) * 0.75f);
        b.rotate_z(-x * 0.85f);
        slab(b, fx, 4, -0.02f, 0.02f);
        b.pop();
    }
}

void net_rack(MB &b, Rng &r)
{
    wood_colour(b, r);
    blk(b, -1.1f, 0, 0, 0.1f, 2.1f, 0.1f, F_NOBOT);
    blk(b, 1.1f, 0, 0, 0.1f, 2.1f, 0.1f, F_NOBOT);
    b.box(-1.2f, 1.9f, -0.04f, 1.2f, 1.98f, 0.04f);
    /* the net, hung over the bar and sagging */
    enum { NX = 5, NY = 3 };
    V3 g[NX][NY];
    for (int i = 0; i < NX; ++i)
        for (int j = 0; j < NY; ++j) {
            float x = -1.0f + 2.0f * (float)i / (float)(NX - 1);
            float t = (float)j / (float)(NY - 1);
            float sag = 0.25f * (1.0f - (x * x));
            g[i][j] = v3(x * (1.0f - 0.08f * t), 1.92f - t * (1.1f + sag) + r.f(-0.05f, 0.05f) * t,
                         0.06f + 0.05f * t + r.f(-0.04f, 0.04f) * t);
        }
    b.jitter = 0.18f;
    tone(b, r, 0x3a3e30, 0.1f);
    for (int i = 0; i < NX - 1; ++i)
        for (int j = 0; j < NY - 1; ++j) {
            b.fquad(g[i][j + 1], g[i + 1][j + 1], g[i + 1][j], g[i][j]);
            b.fquad(g[i][j], g[i + 1][j], g[i + 1][j + 1], g[i][j + 1]);
        }
    b.jitter = 0;
    /* cork floats along its head */
    b.hex(0x8a5a30);
    for (int i = 0; i < 3; ++i) diamond(b, v3(-0.6f + 0.6f * (float)i, 1.86f, 0.1f), 0.06f, 0.05f, 0.05f, 3);
}

void lobster_pot(MB &b, Rng &r)
{
    /* a domed withy pot with its mouth in the top */
    b.rotate_y(r.f(0, RV_TAU));
    b.jitter = 0.16f;
    tone(b, r, 0x8a7048, 0.1f);
    int sg = b.segs(7);
    float prof[8] = {0.3f, 0, 0.34f, 0.2f, 0.27f, 0.4f, 0.12f, 0.48f};
    b.lathe(prof, 4, sg, false);
    b.jitter = 0;
    b.hex(0x1a1612);
    b.push();
    b.translate(0, 0.42f, 0);
    float mouth[4] = {0.12f, 0.06f, 0.07f, -0.02f};
    b.lathe(mouth, 2, sg, false);
    b.disk(0.07f, sg);
    b.pop();
}

void buoy(MB &b, Rng &r)
{
    static const u32 paint[3] = {0x8a2e26, 0x2a2c2e, 0x7a6a2a};
    Col k = hx(paint[r.below(3)]);
    int sg = b.segs(8);
    b.rotate_z(r.f(-0.15f, 0.15f));
    b.color(k);
    float p0[6] = {0.4f, 0, 0.5f, 0.3f, 0.48f, 0.6f};
    b.lathe(p0, 3, sg, false);
    b.hex(0xb8b2a2);
    float p1[4] = {0.48f, 0.6f, 0.4f, 0.85f};
    b.lathe(p1, 2, sg, false);
    b.color(k);
    float p2[6] = {0.4f, 0.85f, 0.18f, 1.35f, 0, 1.4f};
    b.lathe(p2, 3, sg, false);
    b.hex(0x2a2a2c);
    limb(b, v3(0, 1.35f, 0), v3(0, 1.75f, 0), 0.025f, 0.025f, 4, 0, false);
    diamond(b, v3(0, 1.8f, 0), 0.1f, 0.1f, 0.1f, 4);
}

void bollard(MB &b, Rng &r)
{
    b.hex(r.chance(0.6f) ? 0x1e2022 : 0x4a3a30);
    b.jitter = 0.04f;
    float prof[10] = {0.18f, 0, 0.13f, 0.5f, 0.2f, 0.58f, 0.18f, 0.68f, 0, 0.7f};
    b.lathe(prof, 5, b.segs(7), false);
    b.jitter = 0;
}

void signpost(MB &b, Rng &r)
{
    b.rotate_y(r.f(0, RV_TAU));
    b.rotate_z(r.f(-0.05f, 0.05f));
    b.hex(0x5a4c40);
    b.box(-0.05f, 0, -0.05f, 0.05f, 2.5f, 0.05f, F_SIDES);
    b.push();
    b.translate(0, 2.5f, 0);
    b.rotate_y(PI * 0.25f);
    b.cyl(0.09f, 0, 0.14f, 4, 1, false);
    b.pop();
    int n = r.range(2, 3);
    for (int i = 0; i < n; ++i) {
        float y = 2.25f - 0.28f * (float)i, l = r.f(0.7f, 0.95f);
        b.push();
        b.translate(0, y, 0);
        b.rotate_y(r.f(0, RV_TAU));
        b.rotate_z(r.f(-0.05f, 0.05f));
        tone(b, r, 0x9a968a, 0.08f);
        float xy[10] = {0.05f, -0.09f, l, -0.09f, l + 0.12f, 0, l, 0.09f, 0.05f, 0.09f};
        slab(b, xy, 5, -0.07f, -0.05f);
        b.hex(0x2a2826);
        float lw = l * r.f(0.5f, 0.8f);
        b.fquad(v3(0.12f, -0.02f, -0.047f), v3(0.12f + lw, -0.02f, -0.047f), v3(0.12f + lw, 0.02f, -0.047f), v3(0.12f, 0.02f, -0.047f));
        b.fquad(v3(0.12f + lw, -0.02f, -0.073f), v3(0.12f, -0.02f, -0.073f), v3(0.12f, 0.02f, -0.073f), v3(0.12f + lw, 0.02f, -0.073f));
        b.pop();
    }
}

void haystack(MB &b, Rng &r)
{
    float s = r.f(0.85f, 1.1f);
    Rough st = rough(0x8a7840, 0.3f, 0x6a5e38, 0.6f);
    b.jitter = 0.14f;
    tone(b, r, 0xa08c50, 0.08f);
    float prof[12] = {1.5f * s, -0.1f, 1.65f * s, 1.2f * s, 1.55f * s, 2.0f * s, 0.95f * s, 2.9f * s, 0.25f * s, 3.45f * s, 0, 3.55f * s};
    rlathe(b, r, prof, 6, b.segs(8), 1, 1, 0.05f, 0.05f, &st);
    b.jitter = 0;
}

void beehive(MB &b, Rng &r)
{
    b.rotate_y(r.f(-0.3f, 0.3f));
    if (r.chance(0.35f)) {
        /* a straw skep on a little stand */
        wood_colour(b, r);
        blk(b, 0, 0, 0, 0.6f, 0.45f, 0.6f, F_NOBOT);
        b.jitter = 0.12f;
        tone(b, r, 0x9a8448, 0.08f);
        float prof[10] = {0.26f, 0.45f, 0.28f, 0.6f, 0.25f, 0.76f, 0.15f, 0.88f, 0, 0.92f};
        b.lathe(prof, 5, b.segs(7), false);
        b.jitter = 0;
        b.hex(0x1a1612);
        b.fquad(v3(-0.05f, 0.45f, 0.282f), v3(0.05f, 0.45f, 0.282f), v3(0.05f, 0.5f, 0.284f), v3(-0.05f, 0.5f, 0.284f));
        return;
    }
    /* a white painted hive of stacked lifts with a pitched roof */
    b.hex(0x4a3e34);
    blk(b, 0, 0, 0, 0.42f, 0.3f, 0.42f, F_NOBOT);
    tone(b, r, 0xc4c0b2, 0.05f);
    Col k = b.c;
    blk(b, 0, 0.3f, 0, 0.56f, 0.06f, 0.6f, F_ALL);
    for (int i = 0; i < 3; ++i) {
        float y = 0.36f + 0.2f * (float)i;
        b.color(colscale(k, i & 1 ? 0.94f : 1.0f));
        b.box(-0.27f, y, -0.27f, 0.27f, y + 0.2f, 0.27f, F_SIDES);
        b.color(k);
        b.box(-0.3f, y + 0.14f, -0.3f, 0.3f, y + 0.2f, 0.3f, F_SIDES | F_NY);
    }
    b.color(k);
    b.box(-0.3f, 0.96f, -0.3f, 0.3f, 1.0f, 0.3f, F_SIDES | F_NY);
    b.push();
    b.translate(0, 1.0f, 0);
    b.rotate_y(HPI);
    b.color(colscale(k, 0.9f));
    b.gable(0.64f, 0.64f, 0.18f, 0.03f);
    b.ftri(v3(-0.32f, 0, -0.32f), v3(-0.32f, 0, 0.32f), v3(-0.32f, 0.18f, 0));
    b.ftri(v3(0.32f, 0, 0.32f), v3(0.32f, 0, -0.32f), v3(0.32f, 0.18f, 0));
    b.pop();
    b.hex(0x1a1612);
    b.fquad(v3(-0.12f, 0.36f, 0.272f), v3(0.12f, 0.36f, 0.272f), v3(0.12f, 0.385f, 0.272f), v3(-0.12f, 0.385f, 0.272f));
}

/* a robed figure of height h standing at y0, facing +z.
 * pose 0: hands together in prayer; 1: the right arm raised; 2: holding a book */
void figure(MB &b, float y0, float h, int pose, const Col *face = 0)
{
    float s = h / 1.75f;
    float prof[10] = {0.27f * s, y0, 0.2f * s, y0 + 0.8f * s, 0.21f * s, y0 + 1.36f * s, 0.15f * s, y0 + 1.47f * s,
                      0.05f * s, y0 + 1.52f * s};
    b.lathe(prof, 5, b.segs(5), false);
    Col robe = b.c;
    if (face) b.color(*face);
    b.push();
    b.translate(0, y0 + 1.63f * s, 0.02f * s);
    b.rotate_x(pose == 2 ? 0.35f : 0.1f);
    b.ellipsoid(0.095f * s, 0.12f * s, 0.105f * s, b.segs(5), 3, false);
    b.pop();
    b.color(robe);
    V3 sl = v3(-0.19f * s, y0 + 1.36f * s, 0), sr = v3(0.19f * s, y0 + 1.36f * s, 0);
    if (pose == 0) {
        V3 el = v3(-0.17f * s, y0 + 1.05f * s, 0.1f * s), er = v3(0.17f * s, y0 + 1.05f * s, 0.1f * s);
        V3 hd = v3(0, y0 + 1.25f * s, 0.24f * s);
        limb(b, sl, el, 0.05f * s, 0.045f * s, 3, 0, false);
        limb(b, sr, er, 0.05f * s, 0.045f * s, 3, 0, false);
        limb(b, el, hd, 0.045f * s, 0.03f * s, 3, 0, false);
        limb(b, er, hd, 0.045f * s, 0.03f * s, 3, 0, false);
    } else if (pose == 1) {
        V3 el = v3(-0.2f * s, y0 + 1.0f * s, 0.06f * s), hl = v3(-0.05f * s, y0 + 0.95f * s, 0.2f * s);
        V3 er = v3(0.33f * s, y0 + 1.62f * s, 0.05f * s), hr = v3(0.38f * s, y0 + 1.95f * s, 0.1f * s);
        limb(b, sl, el, 0.05f * s, 0.045f * s, 3, 0, false);
        limb(b, el, hl, 0.045f * s, 0.03f * s, 3, 0, false);
        limb(b, sr, er, 0.05f * s, 0.045f * s, 3, 0, false);
        limb(b, er, hr, 0.045f * s, 0.03f * s, 3, 0, false);
    } else {
        V3 el = v3(-0.2f * s, y0 + 1.02f * s, 0.05f * s), er = v3(0.2f * s, y0 + 1.02f * s, 0.05f * s);
        V3 hl = v3(-0.1f * s, y0 + 1.1f * s, 0.26f * s), hr = v3(0.1f * s, y0 + 1.1f * s, 0.26f * s);
        limb(b, sl, el, 0.05f * s, 0.045f * s, 3, 0, false);
        limb(b, sr, er, 0.05f * s, 0.045f * s, 3, 0, false);
        limb(b, el, hl, 0.045f * s, 0.03f * s, 3, 0, false);
        limb(b, er, hr, 0.045f * s, 0.03f * s, 3, 0, false);
        Col k = b.c;
        b.color(colscale(k, 0.8f));
        b.push();
        b.translate(0, y0 + 1.1f * s, 0.27f * s);
        b.rotate_x(-0.6f);
        b.box(-0.12f * s, -0.02f * s, -0.08f * s, 0.12f * s, 0.02f * s, 0.08f * s);
        b.pop();
        b.color(k);
    }
}

void scarecrow(MB &b, Rng &r)
{
    b.rotate_y(r.f(-0.4f, 0.4f));
    b.rotate_z(r.f(-0.08f, 0.08f));
    b.hex(0x5a4c40);
    b.box(-0.04f, 0, -0.04f, 0.04f, 1.75f, 0.04f, F_SIDES);
    limb(b, v3(-0.8f, 1.45f, 0), v3(0.8f, 1.48f, 0), 0.03f, 0.03f, 3, 0, false);
    /* an old coat, sleeves out along the cross piece */
    static const u32 coat[4] = {0x3a3a44, 0x4a3a2e, 0x3e4434, 0x5a4a3c};
    tone(b, r, coat[r.below(4)], 0.08f);
    b.push();
    b.translate(0, 0.75f, 0);
    b.rotate_y(r.f(0, 1));
    b.cyl(0.3f, 0.22f, 0.78f, b.segs(5), 2, false);
    b.pop();
    limb(b, v3(-0.2f, 1.45f, 0), v3(-0.66f, 1.4f, 0), 0.08f, 0.065f, 4, 0, false);
    limb(b, v3(0.2f, 1.45f, 0), v3(0.66f, 1.42f, 0), 0.08f, 0.065f, 4, 0, false);
    b.hex(0xa08c50);
    limb(b, v3(-0.64f, 1.4f, 0), v3(-0.8f, 1.34f, 0), 0.06f, 0.0f, 3, 0, false);
    limb(b, v3(0.64f, 1.42f, 0), v3(0.8f, 1.36f, 0), 0.06f, 0.0f, 3, 0, false);
    limb(b, v3(0, 0.78f, 0), v3(0.05f, 0.6f, 0), 0.12f, 0.0f, 4, 0, false);
    /* a sacking head under a battered hat */
    b.hex(0x8a7a5a);
    b.push();
    b.translate(0, 1.72f, 0);
    b.rotate_z(r.f(-0.3f, 0.3f));
    b.ellipsoid(0.13f, 0.16f, 0.13f, b.segs(5), 3, false);
    b.hex(0x1e1c1a);
    b.fquad(v3(-0.07f, 0.02f, 0.122f), v3(-0.03f, 0.02f, 0.125f), v3(-0.03f, 0.05f, 0.12f), v3(-0.07f, 0.05f, 0.117f));
    b.fquad(v3(0.03f, 0.02f, 0.125f), v3(0.07f, 0.02f, 0.122f), v3(0.07f, 0.05f, 0.117f), v3(0.03f, 0.05f, 0.12f));
    b.hex(0x2a2622);
    b.translate(0, 0.1f, 0);
    b.rotate_x(r.f(-0.2f, 0.2f));
    b.cyl(0.26f, 0.26f, 0.015f, b.segs(6), 3, false);
    b.cyl(0.13f, 0.11f, 0.2f, b.segs(6), 2, false);
    b.pop();
}

void statue(MB &b, Rng &r)
{
    static const u32 stone[4] = {0x4e6a5c, 0xb8b4a8, 0x8a8478, 0x5e5a52};
    b.rotate_y(r.f(-0.1f, 0.1f));
    old_stone_colour(b, r);
    b.jitter = 0.06f;
    blk(b, 0, -0.1f, 0, 1.0f, 0.4f, 1.0f, F_NOBOT);
    blk(b, 0, 0.3f, 0, 0.75f, 0.7f, 0.75f, F_SIDES);
    blk(b, 0, 0.95f, 0, 0.85f, 0.1f, 0.85f, F_ALL & ~F_NY);
    tone(b, r, stone[r.below(4)], 0.05f);
    figure(b, 1.05f, 1.7f, r.range(0, 2));
    b.jitter = 0;
}

void sundial(MB &b, Rng &r)
{
    b.rotate_y(r.f(0, RV_TAU));
    b.jitter = 0.08f;
    old_stone_colour(b, r);
    int sg = b.segs(6);
    float prof[12] = {0.22f, 0, 0.2f, 0.14f, 0.1f, 0.24f, 0.13f, 0.62f, 0.21f, 0.86f, 0.22f, 0.94f};
    b.push();
    b.rotate_y(PI / (float)sg);
    b.lathe(prof, 6, sg, false);
    b.disk(0.22f, sg);
    b.pop();
    b.push();
    b.translate(0, 0.94f, 0);
    b.disk(0.22f, sg);
    b.jitter = 0;
    b.hex(0x5a6a50);
    b.translate(0, 0.005f, 0);
    b.disk(0.18f, b.segs(8));
    blade(b, v3(0, 0, -0.14f), v3(0, 0, 0.12f), v3(0, 0.13f, -0.12f));
    b.pop();
}

void urn(MB &b, Rng &r)
{
    b.jitter = 0.07f;
    old_stone_colour(b, r);
    blk(b, 0, 0, 0, 0.5f, 0.12f, 0.5f, F_NOBOT);
    blk(b, 0, 0.12f, 0, 0.38f, 0.42f, 0.38f, F_SIDES);
    blk(b, 0, 0.54f, 0, 0.46f, 0.08f, 0.46f, F_ALL & ~F_NY);
    int sg = b.segs(7);
    b.push();
    b.translate(0, 0.62f, 0);
    float prof[16] = {0.13f, 0, 0.07f, 0.12f, 0.27f, 0.36f, 0.31f, 0.52f, 0.25f, 0.58f, 0.32f, 0.66f, 0.27f, 0.66f, 0.25f, 0.5f};
    b.lathe(prof, 8, sg, false);
    b.jitter = 0;
    b.hex(0x2a221c);
    b.translate(0, 0.56f, 0);
    b.disk(0.26f, sg);
    b.pop();
}

void fountain(MB &b, Rng &r)
{
    int sg = b.segs(8);
    b.jitter = 0.08f;
    old_stone_colour(b, r);
    Col k = b.c;
    b.push();
    b.rotate_y(PI / (float)sg);
    float basin[10] = {1.65f, 0, 1.7f, 0.42f, 1.72f, 0.5f, 1.5f, 0.5f, 1.5f, 0.2f};
    b.lathe(basin, 5, sg, false);
    b.pop();
    float col_[14] = {0.32f, 0.3f, 0.14f, 0.5f, 0.14f, 1.25f, 0.62f, 1.45f, 0.68f, 1.58f, 0.56f, 1.58f, 0.5f, 1.5f};
    b.lathe(col_, 7, sg, false);
    float top[8] = {0.1f, 1.5f, 0.07f, 1.95f, 0.14f, 2.05f, 0, 2.4f};
    b.lathe(top, 4, sg, false);
    b.jitter = 0;
    /* water in both bowls, and four thin falls between them */
    b.hex(0x3e505a);
    b.push();
    b.translate(0, 0.38f, 0);
    b.disk(1.5f, sg);
    b.translate(0, 1.15f, 0);
    b.disk(0.55f, sg);
    b.pop();
    b.hex(0x8a9aa2);
    for (int i = 0; i < 4; ++i) {
        float a = HPI * (float)i + PI * 0.25f, c = rv_cos(a), s = rv_sin(a);
        V3 t0 = v3(c * 0.66f, 1.52f, s * 0.66f), t1 = v3(c * 0.8f, 0.38f, s * 0.8f);
        V3 w = v3(-s, 0, c) * 0.05f;
        b.fquad2(t1 - w, t1 + w, t0 + w, t0 - w);
    }
    b.color(k);
}

void woodpile(MB &b, Rng &r)
{
    b.rotate_y(r.f(-0.2f, 0.2f));
    int sg = b.detail >= 2 ? 5 : 4;
    static const int row[3] = {3, 2, 1};
    Col bark = colscale(hx(0x4a3c30), 1.0f + r.f(-0.1f, 0.1f)), cut = hx(0xa88a62);
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < row[j]; ++i) {
            float rad = r.f(0.11f, 0.15f);
            float x = (-0.5f * (float)(row[j] - 1) + (float)i) * 0.3f + r.f(-0.02f, 0.02f);
            float y = 0.14f + 0.25f * (float)j;
            float l = r.f(0.85f, 1.0f), z0 = -l * 0.5f + r.f(-0.05f, 0.05f);
            float xz[12];
            ngon(xz, sg, rad, rad, r.f(0, 1));
            b.push();
            b.translate(x, y, z0);
            b.rotate_x(HPI);
            b.color(bark);
            b.prism(xz, sg, 0, l, 0);
            b.color(cut);
            for (int k = 1; k < sg - 1; ++k) {
                b.ftri(v3(xz[0], l, xz[1]), v3(xz[k * 2 + 2], l, xz[k * 2 + 3]), v3(xz[k * 2], l, xz[k * 2 + 1]));
                b.ftri(v3(xz[0], 0, xz[1]), v3(xz[k * 2], 0, xz[k * 2 + 1]), v3(xz[k * 2 + 2], 0, xz[k * 2 + 3]));
            }
            b.pop();
        }
}

void mast(MB &b, Rng &r)
{
    b.rotate_y(r.f(0, RV_TAU));
    b.rotate_z(r.f(-0.04f, 0.04f));
    tone(b, r, 0x5a4a3a, 0.08f);
    int sg = b.segs(6);
    b.cyl(0.22f, 0.15f, 7.6f, sg, 0, true);
    b.push();
    b.translate(0, 7.4f, 0);
    b.box(-0.45f, 0, -0.45f, 0.45f, 0.12f, 0.45f);
    b.pop();
    limb(b, v3(0, 7.0f, 0), v3(0, 10.2f, 0), 0.1f, 0.06f, 4);
    /* the yard, slung across */
    float yaw = r.f(-0.4f, 0.4f);
    V3 d = v3(rv_cos(yaw), 0, rv_sin(yaw));
    V3 c = v3(0, 6.6f, 0.22f);
    limb(b, c, c + d * 3.0f, 0.09f, 0.04f, 4);
    limb(b, c, c - d * 3.0f, 0.09f, 0.04f, 4);
    b.hex(0x2a2622);
    limb(b, v3(0, 7.5f, 0), v3(2.6f, 0, 0.5f), 0.015f, 0.015f, 3, 0, false);
    limb(b, v3(0, 7.5f, 0), v3(-2.6f, 0, 0.5f), 0.015f, 0.015f, 3, 0, false);
}

void hull_rib(MB &b, Rng &r)
{
    /* one frame of a boat that was never finished, or has been picked clean */
    b.rotate_y(r.f(-0.2f, 0.2f));
    tone(b, r, 0x7a7062, 0.08f);
    static const float pts[5][2] = {{0, 0.05f}, {0.55f, 0.18f}, {1.15f, 0.7f}, {1.45f, 1.8f}, {1.38f, 3.0f}};
    float broke = r.chance(0.5f) ? r.f(0.4f, 0.9f) : 1.0f;
    for (int sd = -1; sd <= 1; sd += 2) {
        int last = sd > 0 && broke < 1.0f ? 3 : 4;
        for (int i = 0; i < last; ++i) {
            V3 p = v3(pts[i][0] * (float)sd, pts[i][1], 0), q = v3(pts[i + 1][0] * (float)sd, pts[i + 1][1], 0);
            if (i == last - 1 && last == 3) q = lerp(p, q, broke);
            limb(b, p, q, 0.09f - 0.01f * (float)i, 0.08f - 0.01f * (float)i, 4, i == last - 1 ? 2 : 0, false);
        }
    }
    b.color(colscale(b.c, 0.85f));
    b.box(-0.1f, 0, -0.6f, 0.1f, 0.12f, 0.6f, F_ALL & ~F_NY);
}

void lantern(MB &b, Rng &r)
{
    b.rotate_y(r.f(0, RV_TAU));
    Col iron = hx(r.chance(0.5f) ? 0x2a2a2c : 0x6a5432);
    b.color(iron);
    b.push();
    b.rotate_y(PI * 0.25f);
    b.cyl(0.1f, 0.1f, 0.05f, 4, 2, false);
    b.hex(0xe8cf80);
    b.translate(0, 0.05f, 0);
    b.cyl(0.08f, 0.08f, 0.22f, 4, 0, false);
    b.color(iron);
    for (int i = 0; i < 4; ++i) {
        float a = HPI * (float)i;
        V3 p = v3(rv_cos(a) * 0.083f, 0, rv_sin(a) * 0.083f);
        limb(b, p, p + v3(0, 0.22f, 0), 0.01f, 0.01f, 3, 0, false);
    }
    b.translate(0, 0.22f, 0);
    b.cyl(0.11f, 0.04f, 0.08f, 4, 1, false);
    b.translate(0, 0.08f, 0);
    b.cyl(0.035f, 0.035f, 0.04f, 4, 2, false);
    b.pop();
    limb(b, v3(-0.07f, 0.3f, 0), v3(0, 0.42f, 0), 0.006f, 0.006f, 3, 0, false);
    limb(b, v3(0.07f, 0.3f, 0), v3(0, 0.42f, 0), 0.006f, 0.006f, 3, 0, false);
}

/* ----------------------------------------------------------------- rooms */

void dark_wood(MB &b, Rng &r)
{
    static const u32 k[4] = {0x4a3426, 0x5a2e22, 0x5e4632, 0x3e2e24};
    tone(b, r, k[r.below(4)], 0.06f);
}

Col cloth(Rng &r)
{
    static const u32 k[6] = {0x6e2a2a, 0x2e4a3a, 0x4a2a3e, 0x2e3a5a, 0x7a6a4a, 0x5a3a2a};
    return colscale(hx(k[r.below(6)]), 1.0f + r.f(-0.08f, 0.08f));
}

const u32 BRASS = 0x9a7a3a, IRON = 0x2a2a2c, GILT = 0xa08440, LINEN = 0xd0c8b4, WAX = 0xe0d8c0;

/* a candle standing at p with its flame */
void candle(MB &b, V3 p, float h, float rad)
{
    Col k = b.c;
    b.hex(WAX);
    b.push();
    b.translate(p);
    b.cyl(rad, rad, h, 4, 2, false);
    b.pop();
    b.hex(0xffd860);
    diamond(b, p + v3(0, h + 0.02f, 0), rad * 0.8f, 0.05f, 0.015f, 3);
    b.color(k);
}

/* four legs under a top: w by d, h high, each l square */
void legs(MB &b, float w, float d, float h, float l)
{
    for (int i = 0; i < 4; ++i) {
        float x = (i & 1 ? 1.0f : -1.0f) * (w * 0.5f - l * 0.5f), z = (i & 2 ? 1.0f : -1.0f) * (d * 0.5f - l * 0.5f);
        b.box(x - l * 0.5f, 0, z - l * 0.5f, x + l * 0.5f, h, z + l * 0.5f, F_SIDES);
    }
}

void table(MB &b, Rng &r)
{
    dark_wood(b, r);
    Col k = b.c;
    if (r.chance(0.3f)) {
        /* a round table on a pedestal and three feet */
        int sg = b.segs(10);
        b.push();
        b.translate(0, 0.71f, 0);
        b.cyl(0.6f, 0.6f, 0.05f, sg, 3, false);
        b.pop();
        b.cyl(0.07f, 0.05f, 0.71f, b.segs(6), 0, true);
        for (int i = 0; i < 3; ++i) {
            float a = RV_TAU * (float)i / 3.0f;
            limb(b, v3(0, 0.2f, 0), v3(rv_cos(a) * 0.4f, 0.02f, rv_sin(a) * 0.4f), 0.04f, 0.03f, 3, 0, false);
        }
        return;
    }
    float w = r.f(1.3f, 1.8f), d = r.f(0.8f, 0.95f);
    legs(b, w - 0.06f, d - 0.06f, 0.71f, 0.07f);
    b.box(-w * 0.5f + 0.05f, 0.6f, -d * 0.5f + 0.05f, w * 0.5f - 0.05f, 0.71f, d * 0.5f - 0.05f, F_SIDES);
    b.color(colscale(k, 1.08f));
    b.box(-w * 0.5f, 0.71f, -d * 0.5f, w * 0.5f, 0.76f, d * 0.5f);
    if (r.chance(0.35f)) {
        /* a cloth thrown over it */
        b.hex(r.chance(0.5f) ? LINEN : 0x6e2a2a);
        b.box(-w * 0.5f - 0.02f, 0.55f, -d * 0.5f - 0.02f, w * 0.5f + 0.02f, 0.765f, d * 0.5f + 0.02f, F_ALL & ~F_NY);
    }
}

void chair(MB &b, Rng &r)
{
    dark_wood(b, r);
    Col k = b.c;
    float w = 0.46f, d = 0.44f;
    legs(b, w, d, 0.44f, 0.045f);
    /* back posts carry on up from the back legs */
    for (int sd = -1; sd <= 1; sd += 2) {
        float x = (float)sd * (w * 0.5f - 0.0225f);
        b.box(x - 0.0225f, 0.44f, -d * 0.5f, x + 0.0225f, 1.02f, -d * 0.5f + 0.045f, F_SIDES | F_PY);
    }
    b.box(-w * 0.5f, 0.88f, -d * 0.5f + 0.005f, w * 0.5f, 0.98f, -d * 0.5f + 0.04f);
    b.box(-0.06f, 0.48f, -d * 0.5f + 0.01f, 0.06f, 0.88f, -d * 0.5f + 0.035f, F_SIDES);
    b.box(-w * 0.5f, 0.4f, -d * 0.5f, w * 0.5f, 0.44f, d * 0.5f, F_SIDES | F_NY);
    /* the seat, wood or a faded cushion */
    b.color(r.chance(0.5f) ? cloth(r) : colscale(k, 1.1f));
    b.box(-w * 0.5f + 0.01f, 0.44f, -d * 0.5f + 0.04f, w * 0.5f - 0.01f, 0.48f, d * 0.5f, F_ALL & ~F_NY);
}

void bed(MB &b, Rng &r)
{
    float w = 1.45f, l = 2.05f;
    bool posts = r.chance(0.6f);
    Col frame;
    if (posts) { dark_wood(b, r); frame = b.c; } else { frame = hx(IRON); b.color(frame); }
    /* the frame and the boards at head and foot */
    b.box(-w * 0.5f, 0.22f, -l * 0.5f, w * 0.5f, 0.42f, l * 0.5f, F_ALL & ~F_NY);
    if (posts) {
        b.box(-w * 0.5f, 0, -l * 0.5f - 0.06f, w * 0.5f, 1.3f, -l * 0.5f, F_ALL & ~F_NY);
        b.box(-w * 0.5f, 0, l * 0.5f, w * 0.5f, 0.75f, l * 0.5f + 0.05f, F_ALL & ~F_NY);
        for (int i = 0; i < 4; ++i) {
            float x = (i & 1 ? 1.0f : -1.0f) * (w * 0.5f + 0.02f), z = (i & 2 ? 1.0f : -1.0f) * (l * 0.5f + 0.0f);
            b.box(x - 0.045f, 0, z - 0.045f, x + 0.045f, 2.1f, z + 0.045f, F_SIDES);
        }
        /* the tester, and curtains gathered at the head */
        b.box(-w * 0.5f - 0.08f, 2.1f, -l * 0.5f - 0.08f, w * 0.5f + 0.08f, 2.25f, l * 0.5f + 0.08f);
        Col cur = cloth(r);
        b.color(cur);
        b.jitter = 0.1f;
        for (int sd = -1; sd <= 1; sd += 2) {
            float x = (float)sd * (w * 0.5f - 0.05f);
            b.box(x - 0.09f, 0.3f, -l * 0.5f + 0.02f, x + 0.09f, 2.1f, -l * 0.5f + 0.3f, F_SIDES);
            b.box(x - 0.07f, 0.5f, l * 0.5f - 0.24f, x + 0.07f, 2.1f, l * 0.5f - 0.06f, F_SIDES);
        }
        b.jitter = 0;
    } else {
        for (int e = 0; e < 2; ++e) {
            float z = e == 0 ? -l * 0.5f : l * 0.5f, h = e == 0 ? 1.15f : 0.85f;
            for (int sd = -1; sd <= 1; sd += 2)
                limb(b, v3((float)sd * w * 0.5f, 0, z), v3((float)sd * w * 0.5f, h, z), 0.025f, 0.025f, 4, 2, false);
            limb(b, v3(-w * 0.5f, h - 0.05f, z), v3(w * 0.5f, h - 0.05f, z), 0.018f, 0.018f, 3, 0, false);
            for (int i = 1; i < 6; ++i) {
                float x = -w * 0.5f + w * (float)i / 6.0f;
                limb(b, v3(x, 0.4f, z), v3(x, h - 0.05f, z), 0.01f, 0.01f, 3, 0, false);
            }
        }
    }
    /* mattress, pillow and coverlet */
    b.hex(LINEN);
    b.box(-w * 0.5f + 0.04f, 0.42f, -l * 0.5f + 0.02f, w * 0.5f - 0.04f, 0.58f, l * 0.5f - 0.02f, F_ALL & ~F_NY);
    b.box(-w * 0.5f + 0.12f, 0.58f, -l * 0.5f + 0.06f, w * 0.5f - 0.12f, 0.7f, -l * 0.5f + 0.45f, F_ALL & ~F_NY);
    b.color(cloth(r));
    b.box(-w * 0.5f + 0.01f, 0.3f, -l * 0.5f + 0.55f, w * 0.5f - 0.01f, 0.62f, l * 0.5f - 0.01f, F_ALL & ~F_NY);
}

void pew(MB &b, Rng &r)
{
    float l = 3.0f;
    dark_wood(b, r);
    Col k = b.c;
    b.box(-l * 0.5f, 0.42f, -0.2f, l * 0.5f, 0.46f, 0.22f, F_ALL & ~F_NX & ~F_PX);
    b.box(-l * 0.5f, 0.3f, 0.12f, l * 0.5f, 0.42f, 0.14f, F_PZ | F_NY);
    b.push();
    b.translate(0, 0.46f, -0.22f);
    b.rotate_x(-0.12f);
    b.box(-l * 0.5f, 0, 0, l * 0.5f, 0.5f, 0.04f, F_ALL & ~F_NX & ~F_PX & ~F_NY);
    b.pop();
    /* a shelf behind for the books of the pew behind */
    b.box(-l * 0.5f, 0.72f, -0.36f, l * 0.5f, 0.74f, -0.24f, F_ALL & ~F_NX & ~F_PX);
    /* the ends, with a carved shoulder */
    b.color(colscale(k, 0.92f));
    for (int sd = -1; sd <= 1; sd += 2) {
        float yz[12] = {-0.38f, 0, 0.24f, 0, 0.24f, 0.62f, 0.12f, 0.78f, -0.2f, 1.02f, -0.38f, 1.02f};
        b.push();
        b.translate((float)sd * l * 0.5f, 0, 0);
        b.rotate_y(-HPI);
        slab(b, yz, 6, -0.03f, 0.03f);
        b.pop();
    }
}

void altar(MB &b, Rng &r)
{
    old_stone_colour(b, r);
    b.jitter = 0.05f;
    blk(b, 0, 0, 0, 1.8f, 0.92f, 0.75f, F_NOBOT);
    b.box(-0.98f, 0.92f, -0.44f, 0.98f, 1.0f, 0.44f);
    b.jitter = 0;
    /* the frontal in the colour of the season, and the fair linen */
    static const u32 season[5] = {0x6e2226, 0x2e5034, 0x4a2a4e, 0xc8c0a8, 0x1e1c1e};
    /* white or purple in spring (Lent, Easter), red or green in summer
     * (Whitsun and after), green or white in autumn (All Saints), purple or
     * white in winter (Advent, Christmas); black for a requiem */
    static const u8 BY[SEASON_COUNT][4] = {{3, 2, 3, 2}, {0, 1, 1, 1}, {1, 1, 3, 1}, {2, 3, 2, 2}};
    int fk = r.below(5);
    b.hex(season[fk == 4 ? 4 : BY[g_season][fk]]);
    b.box(-0.84f, 0.12f, 0.375f, 0.84f, 0.92f, 0.385f, F_PZ | F_NY | F_NX | F_PX);
    b.hex(LINEN);
    b.box(-0.95f, 0.78f, -0.42f, 0.95f, 1.01f, 0.46f, F_ALL & ~F_NY);
    /* a cross and two candlesticks */
    b.hex(BRASS);
    blk(b, 0, 1.01f, -0.25f, 0.18f, 0.06f, 0.12f);
    blk(b, 0, 1.07f, -0.25f, 0.04f, 0.55f, 0.03f);
    blk(b, 0, 1.4f, -0.25f, 0.28f, 0.04f, 0.03f);
    for (int sd = -1; sd <= 1; sd += 2) {
        float x = 0.55f * (float)sd;
        b.push();
        b.translate(x, 1.01f, -0.22f);
        b.cyl(0.07f, 0.02f, 0.06f, 5, 0, false);
        b.cyl(0.018f, 0.018f, 0.32f, 4, 0, false);
        b.pop();
        candle(b, v3(x, 1.33f, -0.22f), 0.22f, 0.02f);
    }
}

void bookshelf(MB &b, Rng &r)
{
    float w = r.f(1.0f, 1.3f), h = 2.15f, d = 0.38f;
    dark_wood(b, r);
    Col k = b.c;
    b.box(-w * 0.5f, 0, -d * 0.5f, -w * 0.5f + 0.04f, h, d * 0.5f, F_ALL & ~F_NY);
    b.box(w * 0.5f - 0.04f, 0, -d * 0.5f, w * 0.5f, h, d * 0.5f, F_ALL & ~F_NY);
    b.box(-w * 0.5f - 0.04f, h, -d * 0.5f - 0.03f, w * 0.5f + 0.04f, h + 0.08f, d * 0.5f + 0.03f, F_ALL);
    b.box(-w * 0.5f + 0.04f, 0, -d * 0.5f + 0.02f, w * 0.5f - 0.04f, 0.12f, d * 0.5f, F_PY | F_PZ);
    b.color(colscale(k, 0.6f));
    b.fquad(v3(-w * 0.5f, 0, -d * 0.5f + 0.02f), v3(w * 0.5f, 0, -d * 0.5f + 0.02f), v3(w * 0.5f, h, -d * 0.5f + 0.02f),
            v3(-w * 0.5f, h, -d * 0.5f + 0.02f));
    b.color(k);
    b.box(-w * 0.5f, 0, -d * 0.5f, w * 0.5f, h, -d * 0.5f + 0.02f, F_NZ);
    static const u32 spine[8] = {0x5a2424, 0x2a3a2e, 0x3a2e24, 0x6a5a3a, 0x2a2e40, 0x4a2a32, 0x7a6e5a, 0x3e3226};
    float in = w * 0.5f - 0.04f;
    for (int s = 0; s < 4; ++s) {
        float y = 0.12f + 0.5f * (float)s;
        b.color(k);
        if (s > 0) b.box(-in, y - 0.03f, -d * 0.5f + 0.02f, in, y, d * 0.5f, F_PY | F_PZ | F_NY);
        /* books stood on the shelf, some gone */
        float x = -in + r.f(0.0f, 0.1f);
        int n = 0;
        while (x < in - 0.05f && n < 8) {
            float bw = r.f(0.09f, 0.17f), bh = r.f(0.26f, 0.42f), bd = r.f(0.2f, 0.28f);
            if (x + bw > in) bw = in - x;
            if (r.chance(0.15f)) { x += bw; continue; }
            b.color(colscale(hx(spine[r.below(8)]), 1.0f + r.f(-0.1f, 0.1f)));
            b.box(x, y, -d * 0.5f + 0.02f, x + bw, y + bh, -d * 0.5f + 0.02f + bd, F_PY | F_PZ);
            x += bw;
            ++n;
        }
    }
}

void fireplace(MB &b, Rng &r)
{
    static const u32 stone[4] = {0xc8c4b8, 0x2a2a2e, 0x8a7c66, 0x4a3426};
    u32 sk = stone[r.below(4)];
    tone(b, r, sk, 0.04f);
    Col k = b.c;
    float w = 1.7f, d = 0.5f, z0 = -d * 0.5f;
    b.jitter = 0.04f;
    /* jambs, the frieze over the opening and the shelf */
    b.box(-w * 0.5f, 0, z0, -w * 0.5f + 0.3f, 1.08f, d * 0.5f, F_ALL & ~F_NY);
    b.box(w * 0.5f - 0.3f, 0, z0, w * 0.5f, 1.08f, d * 0.5f, F_ALL & ~F_NY);
    b.box(-w * 0.5f + 0.3f, 0.86f, z0, w * 0.5f - 0.3f, 1.08f, d * 0.5f - 0.03f, F_PZ | F_NY | F_PY);
    b.box(-w * 0.5f - 0.06f, 1.08f, z0, w * 0.5f + 0.06f, 1.16f, d * 0.5f + 0.06f);
    b.jitter = 0;
    /* the black of the fireback, and the hearth stone */
    b.hex(0x14110f);
    float ix = w * 0.5f - 0.3f;
    b.fquad(v3(-ix, 0, z0 + 0.02f), v3(ix, 0, z0 + 0.02f), v3(ix, 0.86f, z0 + 0.02f), v3(-ix, 0.86f, z0 + 0.02f));
    b.fquad(v3(-ix, 0.86f, z0), v3(ix, 0.86f, z0), v3(ix, 0.86f, d * 0.5f - 0.03f), v3(-ix, 0.86f, d * 0.5f - 0.03f));
    b.color(colscale(k, 0.85f));
    b.box(-w * 0.5f - 0.05f, 0, z0, w * 0.5f + 0.05f, 0.04f, d * 0.5f + 0.35f, F_ALL & ~F_NY);
    /* an iron grate of glowing coals with a flame or two */
    b.hex(IRON);
    b.box(-0.3f, 0.04f, -0.15f, 0.3f, 0.24f, 0.08f, F_ALL & ~F_NY & ~F_PY);
    b.hex(0xc04a1c);
    b.jitter = 0.2f;
    Rough st = rough(0xe08a2a, 0.4f, 0x5a1a10, 0.2f);
    lump(b, r, v3(0, 0.2f, -0.04f), 0.28f, 0.07f, 0.11f, 5, 2, 0.2f, &st);
    b.jitter = 0;
    b.hex(0xffc050);
    int nf = r.range(1, 3);
    for (int i = 0; i < nf; ++i) diamond(b, v3(r.f(-0.18f, 0.18f), 0.26f, r.f(-0.08f, 0.02f)), 0.05f, r.f(0.12f, 0.22f), 0.02f, 3);
    /* a clock on the mantel */
    if (r.chance(0.6f)) {
        dark_wood(b, r);
        b.box(-0.14f, 1.16f, -0.12f, 0.14f, 1.42f, 0.0f, F_ALL & ~F_NY);
        b.hex(0xd8d0bc);
        float xy[12];
        ngon(xy, 6, 0.08f, 0.08f, 0, 0, 1.3f);
        facez(b, xy, 6, 0.003f);
    }
    b.color(k);
}

void clock(MB &b, Rng &r)
{
    dark_wood(b, r);
    Col k = b.c;
    blk(b, 0, 0, 0, 0.5f, 0.32f, 0.3f, F_NOBOT);
    blk(b, 0, 0.32f, 0, 0.38f, 1.16f, 0.22f, F_SIDES);
    b.box(-0.24f, 1.48f, -0.15f, 0.24f, 1.95f, 0.15f);
    blk(b, 0, 0.3f, 0, 0.44f, 0.04f, 0.26f, F_PY | F_SIDES);
    /* the pediment */
    float xy[8] = {-0.27f, 1.95f, 0.27f, 1.95f, 0.0f, 2.12f, 0, 0};
    slab(b, xy, 3, -0.16f, 0.16f);
    b.hex(GILT);
    diamond(b, v3(0, 2.17f, 0), 0.025f, 0.05f, 0.03f, 3);
    /* the long door in its waist, left not quite shut */
    b.color(colscale(k, 0.8f));
    b.push();
    b.translate(-0.13f, 0.45f, 0.112f);
    b.rotate_y(-0.12f);
    b.box(0, 0, 0, 0.26f, 0.88f, 0.012f, F_ALL & ~F_NZ);
    b.pop();
    /* the face, stopped at a quarter past three */
    b.hex(0xd8d0bc);
    float face[16];
    int n = b.segs(8);
    if (n > 8) n = 8;
    ngon(face, n, 0.17f, 0.17f, 0, 0, 1.71f);
    facez(b, face, n, 0.153f);
    b.hex(0x1a1816);
    float z = 0.156f;
    b.fquad(v3(0, 1.7f, z), v3(0.14f, 1.7f, z), v3(0.14f, 1.72f, z), v3(0, 1.72f, z));
    b.fquad(v3(0, 1.704f, z), v3(0.09f, 1.68f, z), v3(0.095f, 1.7f, z), v3(0, 1.724f, z));
}

void piano(MB &b, Rng &r)
{
    dark_wood(b, r);
    Col k = b.c;
    float w = 1.45f;
    b.box(-w * 0.5f, 0.05f, -0.32f, w * 0.5f, 1.32f, 0.0f, F_ALL & ~F_NY);
    b.box(-w * 0.5f - 0.02f, 1.32f, -0.34f, w * 0.5f + 0.02f, 1.36f, 0.02f, F_ALL & ~F_NY);
    b.box(-w * 0.5f, 0.05f, 0.0f, w * 0.5f, 0.62f, 0.06f, F_ALL & ~F_NY & ~F_NZ);
    /* cheeks either side of the keys, and the legs below them */
    for (int sd = -1; sd <= 1; sd += 2) {
        float x = (float)sd * (w * 0.5f - 0.04f);
        b.box(x - 0.04f, 0.62f, 0.0f, x + 0.04f, 0.86f, 0.3f, F_ALL & ~F_NY & ~F_NZ);
        b.box(x - 0.035f, 0, 0.22f, x + 0.035f, 0.66f, 0.29f, F_SIDES);
    }
    b.box(-w * 0.5f, 0.66f, 0.0f, w * 0.5f, 0.72f, 0.3f, F_PZ | F_NY);
    b.box(-w * 0.5f + 0.08f, 0.82f, 0.0f, w * 0.5f - 0.08f, 1.1f, 0.02f, F_PZ | F_PY);
    b.box(-w * 0.5f, 0, -0.34f, w * 0.5f, 0.05f, 0.08f, F_ALL & ~F_NY);
    /* the keys */
    float kw = w - 0.16f;
    b.hex(0xd8d0b8);
    b.box(-kw * 0.5f, 0.72f, 0.05f, kw * 0.5f, 0.74f, 0.29f, F_PY | F_PZ);
    b.hex(0x161414);
    int nk = b.detail >= 2 ? 18 : 8;
    for (int i = 0; i < nk; ++i) {
        int o = i % 5;
        float x = -kw * 0.5f + kw * ((float)(i / 5) * 7.0f + (float)(o < 2 ? 1 + o : 2 + o)) / (7.0f * (float)((nk + 4) / 5));
        b.box(x - 0.008f, 0.74f, 0.05f, x + 0.008f, 0.755f, 0.17f, F_PY | F_PZ);
    }
    /* candle sconces and a sheet of music */
    b.hex(BRASS);
    for (int sd = -1; sd <= 1; sd += 2) {
        V3 p = v3((float)sd * 0.55f, 1.0f, 0.02f), q = v3((float)sd * 0.62f, 1.05f, 0.16f);
        limb(b, p, q, 0.01f, 0.01f, 3, 0, false);
        candle(b, q, 0.12f, 0.012f);
    }
    b.hex(0xd8d0bc);
    b.push();
    b.translate(0, 0.86f, 0.06f);
    b.rotate_x(-0.25f);
    b.fquad(v3(-0.2f, 0, 0), v3(0.2f, 0, 0), v3(0.2f, 0.26f, 0), v3(-0.2f, 0.26f, 0));
    b.pop();
    b.color(k);
}

void organ(MB &b, Rng &r)
{
    dark_wood(b, r);
    Col k = b.c;
    float w = 2.8f;
    /* the case: a lower part, side towers and a cornice */
    b.box(-w * 0.5f, 0, -0.6f, w * 0.5f, 1.2f, 0.2f, F_ALL & ~F_NY);
    b.box(-w * 0.5f, 1.2f, -0.6f, -w * 0.5f + 0.25f, 3.5f, 0.0f, F_ALL & ~F_NY);
    b.box(w * 0.5f - 0.25f, 1.2f, -0.6f, w * 0.5f, 3.5f, 0.0f, F_ALL & ~F_NY);
    b.box(-w * 0.5f + 0.25f, 1.2f, -0.6f, w * 0.5f - 0.25f, 3.4f, -0.5f, F_PZ);
    b.box(-w * 0.5f - 0.08f, 3.4f, -0.68f, w * 0.5f + 0.08f, 3.6f, 0.06f, F_ALL);
    /* a flat of pipes, tallest in the middle */
    Col tin = colscale(hx(0x9a9a92), 1.0f + r.f(-0.08f, 0.08f));
    int np = b.detail >= 2 ? 9 : 5, sg = b.detail >= 2 ? 5 : 4;
    float span = w - 0.7f;
    for (int i = 0; i < np; ++i) {
        float t = (float)i / (float)(np - 1), c = 1.0f - rv_fabs(t - 0.5f) * 2.0f;
        float x = -span * 0.5f + span * t, rad = 0.07f + 0.04f * c, top = 2.4f + 0.95f * c * c;
        b.color(tin);
        b.push();
        b.translate(x, 1.2f, -0.3f);
        b.rotate_y(HPI);
        b.cyl(rad, rad, top - 1.2f, sg, 0, false);
        b.pop();
        b.hex(0x161412);
        b.fquad(v3(x - rad * 0.5f, 1.6f, -0.3f + rad + 0.002f), v3(x + rad * 0.5f, 1.6f, -0.3f + rad + 0.002f),
                v3(x + rad * 0.5f, 1.7f, -0.3f + rad + 0.002f), v3(x - rad * 0.5f, 1.7f, -0.3f + rad + 0.002f));
    }
    /* the console: two manuals, stops either side, and a bench */
    b.color(k);
    b.box(-0.75f, 0.75f, 0.2f, 0.75f, 1.0f, 0.5f, F_ALL & ~F_NZ);
    for (int m = 0; m < 2; ++m) {
        float y = 0.8f + 0.09f * (float)m, z = 0.5f - 0.1f * (float)m;
        b.hex(0xd8d0b8);
        b.box(-0.6f, y, z - 0.12f, 0.6f, y + 0.025f, z, F_PY | F_PZ);
        b.hex(0x161414);
        b.box(-0.6f, y + 0.025f, z - 0.12f, 0.6f, y + 0.03f, z - 0.06f, F_PY | F_PZ);
    }
    b.hex(0xd8d0bc);
    for (int sd = -1; sd <= 1; sd += 2)
        for (int i = 0; i < 3; ++i) {
            float x = (float)sd * 0.68f, y = 0.85f + 0.05f * (float)i;
            rectz(b, x - 0.015f, y - 0.015f, x + 0.015f, y + 0.015f, 0.502f);
        }
    b.color(k);
    b.box(-0.6f, 0.45f, 0.75f, 0.6f, 0.5f, 1.05f, F_ALL);
    b.box(-0.55f, 0, 0.78f, -0.5f, 0.45f, 1.02f, F_SIDES);
    b.box(0.5f, 0, 0.78f, 0.55f, 0.45f, 1.02f, F_SIDES);
    /* the pedals */
    b.box(-0.7f, 0, 0.2f, 0.7f, 0.08f, 0.55f, F_PY | F_PZ | F_NX | F_PX);
}

void coffin(MB &b, Rng &r)
{
    /* the old six-sided shape, head to -z, wider at the shoulders */
    static const float p[12] = {0.2f, 1.0f, -0.2f, 1.0f, -0.32f, -0.45f, -0.26f, -1.0f, 0.26f, -1.0f, 0.32f, -0.45f};
    dark_wood(b, r);
    Col k = b.c;
    b.prism(p, 6, 0, 0.42f, 0);
    bool open = r.chance(0.3f);
    b.hex(0x161210);
    if (open) {
        for (int i = 1; i < 5; ++i)
            b.ftri(v3(p[0], 0.4f, p[1]), v3(p[(i + 1) * 2], 0.4f, p[(i + 1) * 2 + 1]), v3(p[i * 2], 0.4f, p[i * 2 + 1]));
    }
    /* handles along the sides */
    b.hex(0x8a7a4a);
    for (int sd = -1; sd <= 1; sd += 2)
        for (int i = 0; i < 2; ++i) {
            float z0 = -0.25f + 0.55f * (float)i, x = (float)sd * (0.315f - 0.03f * (float)i) + (float)sd * 0.012f;
            V3 a = v3(x, 0.2f, z0), c = v3(x, 0.2f, z0 + 0.2f);
            limb(b, a, c, 0.012f, 0.012f, 3, 0, false);
        }
    /* the lid, shut or pushed aside */
    b.color(colscale(k, 1.08f));
    b.push();
    if (open) {
        b.translate(r.f(0.25f, 0.4f), 0.0f, r.f(-0.2f, 0.2f));
        b.rotate_y(r.f(-0.3f, 0.3f));
        b.rotate_z(-0.06f);
    }
    float lp[12];
    for (int i = 0; i < 12; ++i) lp[i] = p[i] * 1.06f;
    b.prism(lp, 6, 0.42f, 0.47f, 3);
    b.hex(0x8a7a4a);
    b.fquad(v3(-0.015f, 0.472f, -0.15f), v3(0.015f, 0.472f, -0.15f), v3(0.015f, 0.472f, -0.75f), v3(-0.015f, 0.472f, -0.75f));
    b.fquad(v3(-0.09f, 0.472f, -0.58f), v3(0.09f, 0.472f, -0.58f), v3(0.09f, 0.472f, -0.62f), v3(-0.09f, 0.472f, -0.62f));
    b.pop();
}

void chest(MB &b, Rng &r)
{
    float w = r.f(0.8f, 1.0f), d = 0.5f, h = 0.42f;
    b.rotate_y(r.f(-0.2f, 0.2f));
    dark_wood(b, r);
    Col k = b.c;
    b.box(-w * 0.5f, 0, -d * 0.5f, w * 0.5f, h, d * 0.5f, F_ALL & ~F_NY);
    /* a round lid or a flat one */
    b.color(colscale(k, 1.06f));
    if (r.chance(0.6f)) {
        float yz[12];
        int n = 0;
        for (int i = 0; i <= 4; ++i) {
            float a = PI * (float)i / 4.0f;
            yz[n++] = rv_cos(a) * d * 0.5f;
            yz[n++] = h + rv_sin(a) * 0.16f;
        }
        b.push();
        b.rotate_y(-HPI);
        slab(b, yz, 5, -w * 0.5f, w * 0.5f);
        b.pop();
    } else {
        b.box(-w * 0.5f - 0.02f, h, -d * 0.5f - 0.02f, w * 0.5f + 0.02f, h + 0.06f, d * 0.5f + 0.02f);
    }
    /* iron straps and the lock */
    b.hex(IRON);
    for (int sd = -1; sd <= 1; sd += 2) {
        float x = (float)sd * w * 0.3f;
        b.box(x - 0.025f, 0, -d * 0.5f - 0.005f, x + 0.025f, h, d * 0.5f + 0.005f, F_NZ | F_PZ | F_NX | F_PX);
    }
    b.box(-0.05f, h - 0.12f, d * 0.5f, 0.05f, h, d * 0.5f + 0.01f, F_ALL & ~F_NZ);
}

void candlestick(MB &b, Rng &r)
{
    b.hex(r.chance(0.6f) ? BRASS : IRON);
    int sg = b.segs(6);
    float prof[10] = {0.075f, 0, 0.06f, 0.03f, 0.013f, 0.07f, 0.012f, 0.26f, 0.04f, 0.29f};
    b.lathe(prof, 5, sg, false);
    float h = r.f(0.08f, 0.16f);
    candle(b, v3(0, 0.29f, 0), h, 0.014f);
}

void candelabra(MB &b, Rng &r)
{
    b.hex(r.chance(0.5f) ? BRASS : IRON);
    for (int i = 0; i < 3; ++i) {
        float a = RV_TAU * (float)i / 3.0f;
        limb(b, v3(0, 0.25f, 0), v3(rv_cos(a) * 0.3f, 0.0f, rv_sin(a) * 0.3f), 0.025f, 0.02f, 3, 0, false);
    }
    b.cyl(0.03f, 0.022f, 1.42f, b.segs(5), 0, true);
    diamond(b, v3(0, 0.7f, 0), 0.05f, 0.06f, 0.06f, 4);
    int n = b.detail >= 2 ? 4 : 2;
    float y = 1.42f;
    for (int i = 0; i < n; ++i) {
        float a = RV_TAU * (float)i / (float)n + PI * 0.25f;
        V3 tip = v3(rv_cos(a) * 0.28f, y + 0.1f, rv_sin(a) * 0.28f);
        limb(b, v3(0, y - 0.08f, 0), tip, 0.014f, 0.014f, 3, 0, false);
        candle(b, tip, r.f(0.1f, 0.2f), 0.016f);
    }
    candle(b, v3(0, y, 0), 0.2f, 0.018f);
}

void cauldron(MB &b, Rng &r)
{
    b.hex(0x222220);
    int sg = b.segs(7);
    b.push();
    b.translate(0, 0.12f, 0);
    float prof[14] = {0.0f, 0, 0.3f, 0.08f, 0.4f, 0.3f, 0.36f, 0.52f, 0.33f, 0.56f, 0.36f, 0.6f, 0.32f, 0.6f};
    b.lathe(prof, 7, sg, false);
    float in[4] = {0.32f, 0.6f, 0.34f, 0.4f};
    b.lathe(in, 2, sg, false);
    for (int i = 0; i < 3; ++i) {
        float a = RV_TAU * (float)i / 3.0f;
        limb(b, v3(rv_cos(a) * 0.22f, 0.06f, rv_sin(a) * 0.22f), v3(rv_cos(a) * 0.27f, -0.12f, rv_sin(a) * 0.27f), 0.03f, 0.02f, 3, 0, false);
    }
    limb(b, v3(-0.36f, 0.56f, 0), v3(0, 0.82f, 0), 0.01f, 0.01f, 3, 0, false);
    limb(b, v3(0.36f, 0.56f, 0), v3(0, 0.82f, 0), 0.01f, 0.01f, 3, 0, false);
    /* something simmering */
    static const u32 brew[3] = {0x3e5a24, 0x4a1e1e, 0x2e2e3a};
    u32 c = brew[r.below(3)];
    b.hex(c);
    b.translate(0, 0.5f, 0);
    b.disk(0.345f, sg);
    b.color(colscale(hx(c), 1.5f));
    for (int i = 0; i < 2; ++i) diamond(b, v3(r.f(-0.15f, 0.15f), 0, r.f(-0.15f, 0.15f)), 0.04f, 0.03f, 0.005f, 3);
    b.pop();
}

void painting_dims(Rng &r, int *kind, float *w, float *h)
{
    *kind = r.below(4);
    *w = *kind == 0 ? r.f(0.55f, 0.7f) : r.f(0.8f, 1.1f);
    *h = *kind == 0 ? r.f(0.7f, 0.9f) : r.f(0.55f, 0.75f);
}

void painting(MB &b, Rng &r)
{
    /* hung by its back at z = 0, its lower edge at y = 0 */
    int kind;
    float w, h;
    painting_dims(r, &kind, &w, &h);
    float fw = r.f(0.06f, 0.1f), z = 0.055f;
    b.hex(r.chance(0.6f) ? GILT : 0x2a2220);
    b.box(-w * 0.5f, 0, 0, w * 0.5f, h, 0.05f, F_ALL & ~F_NZ);
    b.color(colscale(b.c, 0.8f));
    b.box(-w * 0.5f + fw * 0.6f, fw * 0.6f, 0.05f, w * 0.5f - fw * 0.6f, h - fw * 0.6f, 0.054f, F_PZ | F_NX | F_PX | F_NY | F_PY);
    float x0 = -w * 0.5f + fw, x1 = w * 0.5f - fw, y0 = fw, y1 = h - fw;
    static const u32 dark[4] = {0x1e1a16, 0x24201a, 0x1a1e22, 0x2a1e18};
    if (kind == 0) {
        /* a portrait: a pale face over dark clothes in the gloom */
        b.hex(dark[r.below(4)]);
        rectz(b, x0, y0, x1, y1, z);
        float cx = (x0 + x1) * 0.5f, cy = y0 + (y1 - y0) * 0.62f, hr = (x1 - x0) * 0.17f;
        b.color(cloth(r));
        b.fquad(v3(cx - hr * 2.4f, y0, z + 0.001f), v3(cx + hr * 2.4f, y0, z + 0.001f), v3(cx + hr * 1.5f, cy - hr * 1.6f, z + 0.001f),
                v3(cx - hr * 1.5f, cy - hr * 1.6f, z + 0.001f));
        b.hex(r.chance(0.5f) ? 0xc8a890 : 0xb89880);
        float xy[16];
        ngon(xy, 8, hr, hr * 1.3f, 0, cx, cy);
        facez(b, xy, 8, z + 0.002f);
        b.hex(r.chance(0.5f) ? 0x2a1e14 : 0x5a4a3a);
        b.fquad(v3(cx - hr * 1.05f, cy + hr * 0.4f, z + 0.003f), v3(cx + hr * 1.05f, cy + hr * 0.4f, z + 0.003f),
                v3(cx + hr * 0.7f, cy + hr * 1.35f, z + 0.003f), v3(cx - hr * 0.7f, cy + hr * 1.35f, z + 0.003f));
    } else if (kind == 1 || kind == 2) {
        /* a landscape or a sea piece under a heavy sky */
        float hz = y0 + (y1 - y0) * r.f(0.3f, 0.45f);
        b.hex(r.chance(0.5f) ? 0x6a6a5e : 0x4a5058);
        rectz(b, x0, hz, x1, y1, z);
        b.hex(kind == 1 ? 0x3a4228 : 0x2a3a42);
        rectz(b, x0, y0, x1, hz, z);
        if (kind == 1) {
            /* a hill with a church on it */
            b.hex(0x2a3020);
            float hx0 = x0 + (x1 - x0) * r.f(0.2f, 0.5f);
            b.ftri(v3(x0, hz, z + 0.001f), v3(x1, hz, z + 0.001f), v3(hx0, hz + (y1 - hz) * 0.35f, z + 0.001f));
            b.hex(0x1a1a18);
            float cy = hz + (y1 - hz) * 0.3f;
            rectz(b, hx0 - 0.04f, cy - 0.02f, hx0 + 0.02f, cy + 0.06f, z + 0.002f);
            b.ftri(v3(hx0 + 0.02f, cy - 0.02f, z + 0.002f), v3(hx0 + 0.05f, cy - 0.02f, z + 0.002f), v3(hx0 + 0.035f, cy + 0.12f, z + 0.002f));
        } else {
            /* a ship under sail */
            b.hex(0x1a1816);
            float sx = x0 + (x1 - x0) * r.f(0.3f, 0.7f), sy = hz;
            b.fquad(v3(sx - 0.1f, sy - 0.01f, z + 0.001f), v3(sx + 0.1f, sy - 0.01f, z + 0.001f), v3(sx + 0.13f, sy + 0.03f, z + 0.001f),
                    v3(sx - 0.13f, sy + 0.03f, z + 0.001f));
            b.hex(0xb0a890);
            b.ftri(v3(sx - 0.08f, sy + 0.04f, z + 0.002f), v3(sx + 0.01f, sy + 0.04f, z + 0.002f), v3(sx, sy + 0.2f, z + 0.002f));
            b.ftri(v3(sx + 0.02f, sy + 0.04f, z + 0.002f), v3(sx + 0.09f, sy + 0.04f, z + 0.002f), v3(sx + 0.02f, sy + 0.16f, z + 0.002f));
        }
    } else {
        /* a still life: fruit, a skull, a guttered candle */
        b.hex(dark[r.below(4)]);
        rectz(b, x0, y0, x1, y1, z);
        b.hex(0x4a3a2a);
        rectz(b, x0, y0, x1, y0 + (y1 - y0) * 0.3f, z + 0.001f);
        float by = y0 + (y1 - y0) * 0.3f;
        b.hex(0xc8bca0);
        float xy[12];
        ngon(xy, 6, 0.06f, 0.055f, 0, x0 + (x1 - x0) * 0.35f, by + 0.05f);
        facez(b, xy, 6, z + 0.002f);
        b.hex(0x8a2a1e);
        ngon(xy, 5, 0.035f, 0.035f, 0, x0 + (x1 - x0) * 0.6f, by + 0.03f);
        facez(b, xy, 5, z + 0.002f);
        b.hex(WAX);
        rectz(b, x0 + (x1 - x0) * 0.75f, by, x0 + (x1 - x0) * 0.75f + 0.03f, by + 0.14f, z + 0.002f);
    }
}

/* a wall glass: an arch-topped panel; its outline and its glass */
int mirror_outline(Rng &r, int sg, float *xy, float *gl)
{
    float w = r.f(0.55f, 0.75f), h = r.f(0.95f, 1.25f);
    int n = 0;
    xy[n++] = -w * 0.5f; xy[n++] = 0;
    xy[n++] = w * 0.5f; xy[n++] = 0;
    for (int i = 0; i <= sg && n < 24; ++i) {
        float a = PI * (float)i / (float)sg;
        xy[n++] = rv_cos(a) * w * 0.5f;
        xy[n++] = h - w * 0.5f + rv_sin(a) * w * 0.5f;
    }
    int np = n / 2;
    float cy = (h - w * 0.5f) * 0.6f, fw = 0.07f;
    for (int i = 0; i < np; ++i) {
        gl[i * 2] = xy[i * 2] * (1.0f - fw * 2.0f / w);
        gl[i * 2 + 1] = cy + (xy[i * 2 + 1] - cy) * (1.0f - fw * 2.0f / h);
    }
    return np;
}

/* a cheval glass's glass: a tall panel with its corners cut */
int cheval_outline(Rng &r, float *gl, float *gw, float *gh)
{
    float w = r.f(0.56f, 0.68f), h = r.f(1.22f, 1.42f), c = 0.08f, y0 = 0.34f;
    *gw = w; *gh = h;
    float P[16] = {-w * 0.5f + c, y0, w * 0.5f - c, y0, w * 0.5f, y0 + c, w * 0.5f, y0 + h - c,
                   w * 0.5f - c, y0 + h, -w * 0.5f + c, y0 + h, -w * 0.5f, y0 + h - c, -w * 0.5f, y0 + c};
    for (int i = 0; i < 16; ++i) gl[i] = P[i];
    return 8;
}

void cheval(MB &b, Rng &r)
{
    float gl[16], w, h;
    cheval_outline(r, gl, &w, &h);
    Col wood = r.chance(0.5f) ? hexcol(0x4a2c1a) : hexcol(0x6a4428);
    float y0 = 0.34f, fw = 0.055f;
    /* the frame about the glass, a little proud of it at the back */
    b.color(wood);
    float fr[16];
    for (int i = 0; i < 8; ++i) {
        float x = gl[i * 2], y = gl[i * 2 + 1];
        float cx = 0, cy = y0 + h * 0.5f;
        float dx = x - cx, dy = y - cy;
        float k = 1.0f + fw / rv_max(0.2f, rv_sqrt(dx * dx + dy * dy));
        fr[i * 2] = cx + dx * k;
        fr[i * 2 + 1] = cy + dy * k;
    }
    slab(b, fr, 8, -0.02f, 0.012f, 3);
    /* uprights on splayed feet, and the pivots */
    float ux = w * 0.5f + fw + 0.05f, top = y0 + h * 0.62f;
    for (int s = -1; s <= 1; s += 2) {
        b.push();
        b.translate(ux * s, 0, 0);
        b.cyl(0.026f, 0.022f, top + 0.12f, 6, 2);
        b.pop();
        blk(b, ux * s, 0, 0, 0.07f, 0.05f, 0.62f);
        blk(b, ux * s, top - 0.03f, 0, (ux - w * 0.5f - fw) + 0.03f, 0.05f, 0.05f);
        b.hex(GILT);
        blk(b, ux * s, top + 0.1f, 0, 0.06f, 0.05f, 0.06f);
        b.color(wood);
    }
    /* the glass */
    b.hex(0x9aa6aa);
    facez(b, gl, 8, 0.014f);
    b.hex(0xc4ccce);
    float sx = -w * 0.18f;
    b.fquad(v3(sx, y0 + h * 0.3f, 0.016f), v3(sx + 0.05f, y0 + h * 0.3f, 0.016f), v3(sx + 0.22f, y0 + h * 0.62f, 0.016f),
            v3(sx + 0.17f, y0 + h * 0.62f, 0.016f));
}

void mirror(MB &b, Rng &r)
{
    int sg = b.segs(6);
    float xy[2 * 12], gl[2 * 12];
    int np = mirror_outline(r, sg, xy, gl);
    float w = xy[2] - xy[0], h = 0;
    for (int i = 0; i < np; ++i) h = rv_max(h, xy[i * 2 + 1]);
    b.hex(r.chance(0.6f) ? GILT : 0x3a2a20);
    slab(b, xy, np, 0, 0.04f, 1);
    /* the glass: pale, cold, a little silvered */
    b.hex(0x9aa6aa);
    facez(b, gl, np, 0.042f);
    b.hex(0xc4ccce);
    float sx = -w * 0.15f;
    b.fquad(v3(sx, h * 0.25f, 0.044f), v3(sx + 0.05f, h * 0.25f, 0.044f), v3(sx + 0.2f, h * 0.55f, 0.044f), v3(sx + 0.15f, h * 0.55f, 0.044f));
}

void lectern(MB &b, Rng &r)
{
    dark_wood(b, r);
    Col k = b.c;
    b.box(-0.3f, 0, -0.06f, 0.3f, 0.08f, 0.06f, F_ALL & ~F_NY);
    b.box(-0.06f, 0, -0.3f, 0.06f, 0.08f, 0.3f, F_ALL & ~F_NY);
    b.cyl(0.06f, 0.05f, 1.0f, b.segs(6), 0, true);
    /* the sloping desk and an open book upon it */
    b.push();
    b.translate(0, 1.08f, 0);
    b.rotate_x(0.45f);
    b.box(-0.3f, -0.03f, -0.22f, 0.3f, 0.0f, 0.22f);
    b.box(-0.3f, 0.0f, 0.2f, 0.3f, 0.03f, 0.23f, F_ALL & ~F_NY);
    b.hex(0x4a2422);
    b.box(-0.24f, 0.0f, -0.17f, 0.24f, 0.012f, 0.17f, F_ALL & ~F_NY);
    b.hex(0xd8ceb4);
    b.fquad(v3(-0.225f, 0.02f, 0.155f), v3(0, 0.028f, 0.155f), v3(0, 0.028f, -0.155f), v3(-0.225f, 0.02f, -0.155f));
    b.fquad(v3(0, 0.028f, 0.155f), v3(0.225f, 0.02f, 0.155f), v3(0.225f, 0.02f, -0.155f), v3(0, 0.028f, -0.155f));
    b.pop();
    b.color(k);
}

void font(MB &b, Rng &r)
{
    b.jitter = 0.06f;
    old_stone_colour(b, r);
    int sg = 8;
    b.push();
    b.rotate_y(PI / 8.0f);
    float prof[18] = {0.5f, 0, 0.5f, 0.15f, 0.24f, 0.17f, 0.2f, 0.62f, 0.42f, 0.78f, 0.46f, 0.98f, 0.38f, 0.98f, 0.36f, 0.84f, 0, 0.84f};
    b.lathe(prof, 9, sg, false);
    b.jitter = 0;
    b.hex(0x3a4a50);
    b.translate(0, 0.9f, 0);
    b.disk(0.37f, sg);
    b.pop();
}

void saint(MB &b, Rng &r)
{
    /* a painted figure on a bracket stone, with a gilt halo */
    old_stone_colour(b, r);
    blk(b, 0, 0, 0, 0.5f, 0.2f, 0.45f, F_NOBOT);
    static const u32 robe[4] = {0x3a4a6a, 0x6a4a3a, 0x7a3a32, 0xb8b0a0};
    tone(b, r, robe[r.below(4)], 0.06f);
    Col face = hx(0xc0a890);
    figure(b, 0.2f, 1.6f, r.chance(0.6f) ? 0 : 2, &face);
    b.hex(GILT);
    float xy[16];
    int n = b.segs(8);
    if (n > 8) n = 8;
    ngon(xy, n, 0.17f, 0.17f, 0, 0, 1.72f);
    b.push();
    b.translate(0, 0, -0.08f);
    facez(b, xy, n, 0);
    b.rotate_y(PI);
    for (int i = 0; i < n; ++i) xy[i * 2] = -xy[i * 2];
    for (int i = 0; i < n / 2; ++i) {
        float t0 = xy[i * 2], t1 = xy[i * 2 + 1];
        xy[i * 2] = xy[(n - 1 - i) * 2]; xy[i * 2 + 1] = xy[(n - 1 - i) * 2 + 1];
        xy[(n - 1 - i) * 2] = t0; xy[(n - 1 - i) * 2 + 1] = t1;
    }
    facez(b, xy, n, 0);
    b.pop();
}

void sarcophagus(MB &b, Rng &r)
{
    old_stone_colour(b, r);
    Col k = b.c;
    b.jitter = 0.06f;
    float w = 1.0f, l = 2.2f;
    blk(b, 0, 0, 0, w + 0.15f, 0.15f, l + 0.15f, F_NOBOT);
    blk(b, 0, 0.15f, 0, w, 0.65f, l, F_SIDES);
    b.box(-w * 0.5f - 0.06f, 0.8f, -l * 0.5f - 0.06f, w * 0.5f + 0.06f, 0.92f, l * 0.5f + 0.06f);
    b.jitter = 0;
    b.color(colscale(k, 0.75f));
    for (int sd = -1; sd <= 1; sd += 2)
        for (int i = 0; i < 2; ++i) {
            float z0 = -l * 0.5f + 0.15f + (float)i * (l * 0.5f), z1 = z0 + l * 0.5f - 0.3f, x = (float)sd * (w * 0.5f + 0.003f);
            if (sd > 0) b.fquad(v3(x, 0.28f, z1), v3(x, 0.28f, z0), v3(x, 0.68f, z0), v3(x, 0.68f, z1));
            else b.fquad(v3(x, 0.28f, z0), v3(x, 0.28f, z1), v3(x, 0.68f, z1), v3(x, 0.68f, z0));
        }
    /* the effigy of whoever lies within, hands together */
    b.color(colscale(k, 1.1f));
    b.jitter = 0.05f;
    lump(b, r, v3(0, 0.95f, 0.1f), 0.28f, 0.1f, 0.85f, 5, 3, 0.05f);
    b.push();
    b.translate(0, 1.0f, -0.82f);
    b.ellipsoid(0.11f, 0.1f, 0.12f, 5, 3, false);
    b.pop();
    b.box(-0.2f, 0.92f, -1.02f, 0.2f, 0.98f, -0.9f, F_ALL & ~F_NY);
    diamond(b, v3(0, 1.08f, -0.25f), 0.05f, 0.08f, 0.02f, 3);
    b.jitter = 0;
}

void drawer_fronts(MB &b, float x0, float x1, float y0, float y1, int n, float z, Col k)
{
    for (int i = 0; i < n; ++i) {
        float a = rv_lerp(y0, y1, (float)i / (float)n) + 0.015f, c = rv_lerp(y0, y1, (float)(i + 1) / (float)n) - 0.015f;
        b.color(colscale(k, 1.12f));
        rectz(b, x0, a, x1, c, z);
        b.hex(BRASS);
        float m = (x0 + x1) * 0.5f, y = (a + c) * 0.5f;
        rectz(b, m - 0.04f, y - 0.008f, m + 0.04f, y + 0.008f, z + 0.002f);
    }
    b.color(k);
}

void desk(MB &b, Rng &r)
{
    dark_wood(b, r);
    Col k = b.c;
    float w = 1.35f, d = 0.7f;
    for (int sd = -1; sd <= 1; sd += 2) {
        float x = (float)sd * (w * 0.5f - 0.22f);
        b.box(x - 0.2f, 0, -d * 0.5f + 0.02f, x + 0.2f, 0.72f, d * 0.5f - 0.02f, F_ALL & ~F_NY);
        drawer_fronts(b, x - 0.17f, x + 0.17f, 0.05f, 0.7f, 3, d * 0.5f - 0.018f, k);
    }
    b.box(-w * 0.5f + 0.42f, 0.3f, -d * 0.5f + 0.04f, w * 0.5f - 0.42f, 0.72f, -d * 0.5f + 0.07f, F_PZ | F_NZ);
    b.color(colscale(k, 1.08f));
    b.box(-w * 0.5f, 0.72f, -d * 0.5f, w * 0.5f, 0.76f, d * 0.5f);
    /* green leather, papers, ink and a candle */
    b.hex(0x2e4a34);
    b.fquad(v3(-0.4f, 0.762f, 0.25f), v3(0.4f, 0.762f, 0.25f), v3(0.4f, 0.762f, -0.2f), v3(-0.4f, 0.762f, -0.2f));
    b.hex(0xd8d0b8);
    for (int i = 0; i < 2; ++i) {
        b.push();
        b.translate(r.f(-0.25f, 0.15f), 0.765f + 0.002f * (float)i, r.f(-0.05f, 0.1f));
        b.rotate_y(r.f(-0.5f, 0.5f));
        b.fquad(v3(-0.1f, 0, 0.14f), v3(0.1f, 0, 0.14f), v3(0.1f, 0, -0.14f), v3(-0.1f, 0, -0.14f));
        b.pop();
    }
    b.hex(0x1a1a22);
    blk(b, 0.3f, 0.76f, -0.15f, 0.06f, 0.06f, 0.06f, F_ALL & ~F_NY);
    b.hex(0xd8d0c0);
    blade(b, v3(0.3f, 0.82f, -0.15f), v3(0.31f, 0.82f, -0.15f), v3(0.4f, 0.98f, -0.22f));
    b.hex(BRASS);
    b.push();
    b.translate(-0.5f, 0.76f, -0.2f);
    b.cyl(0.06f, 0.015f, 0.04f, 5, 0, false);
    b.pop();
    candle(b, v3(-0.5f, 0.8f, -0.2f), 0.12f, 0.015f);
}

void wardrobe(MB &b, Rng &r)
{
    dark_wood(b, r);
    Col k = b.c;
    float w = r.f(1.1f, 1.3f), h = 1.95f, d = 0.6f;
    b.box(-w * 0.5f, 0.1f, -d * 0.5f, w * 0.5f, h, d * 0.5f, F_SIDES);
    b.box(-w * 0.5f - 0.03f, 0, -d * 0.5f - 0.02f, w * 0.5f + 0.03f, 0.12f, d * 0.5f + 0.03f, F_SIDES | F_PY);
    b.box(-w * 0.5f - 0.06f, h, -d * 0.5f - 0.04f, w * 0.5f + 0.06f, h + 0.14f, d * 0.5f + 0.06f, F_ALL);
    /* two panelled doors, one sometimes ajar on the dark inside */
    bool ajar = r.chance(0.3f);
    float z = d * 0.5f;
    if (ajar) {
        b.hex(0x0e0c0a);
        rectz(b, 0.02f, 0.14f, w * 0.5f - 0.03f, h - 0.04f, z + 0.002f);
    }
    for (int sd = -1; sd <= 1; sd += 2) {
        b.push();
        float hx0 = (float)sd * (w * 0.5f - 0.03f);
        b.translate(hx0, 0, z);
        if (ajar && sd > 0) b.rotate_y(r.f(0.5f, 1.1f));
        float x0 = sd < 0 ? 0.0f : -(w * 0.5f - 0.05f), x1 = sd < 0 ? w * 0.5f - 0.05f : 0.0f;
        b.color(colscale(k, 1.08f));
        b.box(x0, 0.14f, 0, x1, h - 0.04f, 0.02f, F_ALL & ~F_NZ);
        b.color(colscale(k, 0.85f));
        rectz(b, x0 + 0.08f, 0.3f, x1 - 0.08f, 0.95f, 0.022f);
        rectz(b, x0 + 0.08f, 1.1f, x1 - 0.08f, h - 0.2f, 0.022f);
        b.hex(BRASS);
        float kx = sd < 0 ? x1 - 0.06f : x0 + 0.06f;
        rectz(b, kx - 0.01f, 1.0f, kx + 0.01f, 1.06f, 0.024f);
        b.pop();
    }
}

void stove(MB &b, Rng &r)
{
    b.hex(0x232322);
    if (r.chance(0.5f)) {
        /* a pot-bellied stove with its pipe going up */
        int sg = b.segs(8);
        for (int i = 0; i < 4; ++i) {
            float a = RV_TAU * (float)i / 4.0f + PI * 0.25f;
            limb(b, v3(rv_cos(a) * 0.2f, 0.16f, rv_sin(a) * 0.2f), v3(rv_cos(a) * 0.27f, 0, rv_sin(a) * 0.27f), 0.025f, 0.02f, 3, 0, false);
        }
        float prof[14] = {0, 0.15f, 0.26f, 0.16f, 0.33f, 0.4f, 0.3f, 0.72f, 0.22f, 0.84f, 0.25f, 0.88f, 0.08f, 0.95f};
        b.lathe(prof, 7, sg, false);
        b.push();
        b.translate(0, 0.95f, 0);
        b.cyl(0.07f, 0.07f, 1.55f, b.segs(6), 0, true);
        b.pop();
        b.hex(0xd05a1e);
        rectz(b, -0.08f, 0.3f, 0.08f, 0.42f, 0.335f);
        b.hex(0xffa040);
        rectz(b, -0.05f, 0.32f, 0.05f, 0.38f, 0.337f);
        return;
    }
    /* a kitchen range: oven, firebox and hob */
    float w = 1.1f;
    b.box(-w * 0.5f, 0, -0.3f, w * 0.5f, 0.82f, 0.3f, F_ALL & ~F_NY);
    b.box(-w * 0.5f - 0.03f, 0.82f, -0.33f, w * 0.5f + 0.03f, 0.86f, 0.33f);
    b.box(-0.25f, 0.86f, -0.3f, 0.25f, 1.25f, -0.15f, F_ALL & ~F_NY);
    b.push();
    b.translate(0, 1.25f, -0.22f);
    b.cyl(0.07f, 0.07f, 1.25f, b.segs(6), 0, true);
    b.pop();
    b.hex(0x3a3a3c);
    rectz(b, -0.5f, 0.12f, -0.1f, 0.68f, 0.302f);
    rectz(b, 0.18f, 0.12f, 0.5f, 0.68f, 0.302f);
    b.hex(0xd05a1e);
    rectz(b, -0.06f, 0.35f, 0.12f, 0.55f, 0.302f);
    b.hex(0x8a7a5a);
    rectz(b, -0.3f, 0.6f, -0.3f + 0.08f, 0.62f, 0.304f);
    rectz(b, 0.3f, 0.6f, 0.3f + 0.08f, 0.62f, 0.304f);
    b.hex(0x3a3a3c);
    b.push();
    b.translate(0.25f, 0.86f, 0.1f);
    b.cyl(0.13f, 0.12f, 0.16f, 6, 2, false);
    b.pop();
}

void bell(MB &b, Rng &r)
{
    /* a bell hung in a frame of black oak */
    b.hex(0x2e2620);
    b.box(-0.75f, 0, -0.35f, -0.62f, 0.12f, 0.35f, F_ALL & ~F_NY);
    b.box(0.62f, 0, -0.35f, 0.75f, 0.12f, 0.35f, F_ALL & ~F_NY);
    b.box(-0.74f, 0.12f, -0.06f, -0.62f, 1.85f, 0.06f, F_SIDES);
    b.box(0.62f, 0.12f, -0.06f, 0.74f, 1.85f, 0.06f, F_SIDES);
    b.box(-0.82f, 1.85f, -0.09f, 0.82f, 2.0f, 0.09f);
    limb(b, v3(-0.68f, 0.12f, 0.3f), v3(-0.68f, 1.0f, 0.06f), 0.03f, 0.03f, 4, 0, false);
    limb(b, v3(0.68f, 0.12f, 0.3f), v3(0.68f, 1.0f, 0.06f), 0.03f, 0.03f, 4, 0, false);
    b.color(colscale(hx(r.chance(0.5f) ? 0x7a6a3a : 0x5a6a52), 1.0f + r.f(-0.08f, 0.08f)));
    int sg = b.segs(8);
    b.push();
    b.translate(0, 0.85f, 0);
    b.rotate_x(r.f(-0.15f, 0.15f));
    float prof[10] = {0.36f, 0.0f, 0.42f, 0.05f, 0.3f, 0.35f, 0.21f, 0.82f, 0, 0.87f};
    b.lathe(prof, 5, sg, false);
    b.hex(0x161412);
    b.translate(0, 0.01f, 0);
    b.rotate_x(PI);
    b.disk(0.37f, sg);
    b.pop();
    b.hex(0x3a3630);
    limb(b, v3(0, 1.6f, 0), v3(0, 0.88f, 0), 0.015f, 0.015f, 3, 0, false);
    diamond(b, v3(0, 0.9f, 0), 0.05f, 0.04f, 0.06f, 4);
}

void shelf_jars(MB &b, Rng &r)
{
    /* a wall shelf: its back at z = 0, the board at y = 0 */
    float w = r.f(0.8f, 1.1f), d = 0.2f;
    dark_wood(b, r);
    b.box(-w * 0.5f, 0, 0, w * 0.5f, 0.03f, d, F_ALL & ~F_NZ);
    for (int sd = -1; sd <= 1; sd += 2) {
        float x = (float)sd * (w * 0.5f - 0.1f);
        float yz[6] = {0, 0, 0.16f, 0, 0, -0.18f};
        b.push();
        b.translate(x, 0, 0);
        b.rotate_y(-HPI);
        slab(b, yz, 3, -0.015f, 0.015f);
        b.pop();
    }
    static const u32 glass[6] = {0x3e5a3a, 0x6a4a22, 0x2a3e4a, 0x8a7a5a, 0x5a2e22, 0xa8a48a};
    float x = -w * 0.5f + 0.05f;
    int sg = 5, n = 0;
    while (x < w * 0.5f - 0.12f && n < 5) {
        float rad = r.f(0.04f, 0.07f), h = r.f(0.12f, 0.26f);
        float cx = x + rad, cz = d * 0.5f + r.f(-0.02f, 0.02f);
        if (cx + rad > w * 0.5f - 0.03f) break;
        b.color(colscale(hx(glass[r.below(6)]), 1.0f + r.f(-0.1f, 0.1f)));
        b.push();
        b.translate(cx, 0.03f, cz);
        b.rotate_y(r.f(0, 1));
        if (r.chance(0.3f)) {
            /* a bottle */
            float prof[8] = {rad * 0.8f, 0, rad * 0.8f, h * 0.6f, rad * 0.3f, h * 0.85f, rad * 0.3f, h};
            b.lathe(prof, 4, sg, false);
        } else {
            b.cyl(rad, rad, h, sg, 0, true);
            b.hex(r.chance(0.5f) ? 0x8a7a5a : 0x3a3a3a);
            b.translate(0, h, 0);
            b.disk(rad, sg);
        }
        b.pop();
        x = cx + rad + r.f(0.02f, 0.06f);
        ++n;
    }
}

void rug(MB &b, Rng &r)
{
    float w = r.f(1.4f, 2.2f), l = r.f(2.0f, 3.0f), y = 0.006f, bw = 0.15f;
    Col field = cloth(r), border = cloth(r), motif = colscale(cloth(r), 1.3f);
    float x0 = -w * 0.5f, x1 = w * 0.5f, z0 = -l * 0.5f, z1 = l * 0.5f;
    b.jitter = 0.05f;
    b.color(border);
    b.fquad(v3(x0, y, z1), v3(x1, y, z1), v3(x1, y, z1 - bw), v3(x0, y, z1 - bw));
    b.fquad(v3(x0, y, z0 + bw), v3(x1, y, z0 + bw), v3(x1, y, z0), v3(x0, y, z0));
    b.fquad(v3(x0, y, z1 - bw), v3(x0 + bw, y, z1 - bw), v3(x0 + bw, y, z0 + bw), v3(x0, y, z0 + bw));
    b.fquad(v3(x1 - bw, y, z1 - bw), v3(x1, y, z1 - bw), v3(x1, y, z0 + bw), v3(x1 - bw, y, z0 + bw));
    b.color(field);
    b.fquad(v3(x0 + bw, y, z1 - bw), v3(x1 - bw, y, z1 - bw), v3(x1 - bw, y, z0 + bw), v3(x0 + bw, y, z0 + bw));
    b.jitter = 0;
    b.color(motif);
    float mw = w * 0.25f, ml = l * 0.22f, y2 = y + 0.002f;
    b.fquad(v3(0, y2, ml), v3(mw, y2, 0), v3(0, y2, -ml), v3(-mw, y2, 0));
    b.hex(0xb8ae94);
    b.fquad(v3(x0, y, z1 + 0.08f), v3(x1, y, z1 + 0.08f), v3(x1, y, z1), v3(x0, y, z1));
    b.fquad(v3(x0, y, z0), v3(x1, y, z0), v3(x1, y, z0 - 0.08f), v3(x0, y, z0 - 0.08f));
}

void cupboard(MB &b, Rng &r)
{
    dark_wood(b, r);
    Col k = b.c;
    float w = r.f(0.9f, 1.1f), h = 1.8f, d = 0.5f;
    b.box(-w * 0.5f, 0, -d * 0.5f, w * 0.5f, h, d * 0.5f, F_ALL & ~F_NY);
    b.box(-w * 0.5f - 0.04f, h, -d * 0.5f - 0.03f, w * 0.5f + 0.04f, h + 0.08f, d * 0.5f + 0.04f, F_ALL);
    b.box(-w * 0.5f - 0.02f, 0.9f, -d * 0.5f, w * 0.5f + 0.02f, 0.94f, d * 0.5f + 0.03f, F_ALL);
    float z = d * 0.5f + 0.002f;
    /* two doors below and two above, glazed on darkness */
    for (int sd = -1; sd <= 1; sd += 2) {
        float x0 = sd < 0 ? -w * 0.5f + 0.05f : 0.02f, x1 = sd < 0 ? -0.02f : w * 0.5f - 0.05f;
        b.color(colscale(k, 0.85f));
        rectz(b, x0, 0.08f, x1, 0.84f, z);
        b.color(colscale(k, 1.1f));
        rectz(b, x0 + 0.06f, 0.16f, x1 - 0.06f, 0.76f, z + 0.002f);
        b.hex(0x2a3034);
        rectz(b, x0, 1.0f, x1, h - 0.06f, z);
        b.hex(BRASS);
        float kx = sd < 0 ? x1 - 0.04f : x0 + 0.04f;
        rectz(b, kx - 0.01f, 0.5f, kx + 0.01f, 0.56f, z + 0.004f);
    }
    b.color(k);
    rectz(b, -0.02f, 1.0f, 0.02f, h - 0.06f, z + 0.002f);
    rectz(b, -w * 0.5f + 0.05f, 1.38f, w * 0.5f - 0.05f, 1.41f, z + 0.002f);
}

void globe(MB &b, Rng &r)
{
    dark_wood(b, r);
    for (int i = 0; i < 3; ++i) {
        float a = RV_TAU * (float)i / 3.0f;
        limb(b, v3(0, 0.45f, 0), v3(rv_cos(a) * 0.35f, 0, rv_sin(a) * 0.35f), 0.03f, 0.025f, 3, 0, false);
    }
    b.cyl(0.04f, 0.03f, 0.6f, 5, 0, true);
    b.hex(BRASS);
    /* the meridian, a half ring */
    float tilt = 0.41f;
    V3 c = v3(0, 0.88f, 0);
    int ns = 5;
    for (int i = 0; i < ns; ++i) {
        float a0 = -HPI + PI * (float)i / (float)ns + tilt, a1 = -HPI + PI * (float)(i + 1) / (float)ns + tilt;
        V3 p = c + v3(rv_sin(a0) * 0.3f, -rv_cos(a0) * 0.3f, 0), q = c + v3(rv_sin(a1) * 0.3f, -rv_cos(a1) * 0.3f, 0);
        limb(b, p, q, 0.012f, 0.012f, 3, 0, false);
    }
    /* the world: sea with land on it, its axis tilted */
    b.push();
    b.translate(c);
    b.rotate_z(-tilt);
    b.rotate_y(r.f(0, RV_TAU));
    Rough st = rough(0x9a8a5a, 0.35f, 0x7a8a5a, 0.2f);
    b.hex(0x5a7a7a);
    lump(b, r, v3(0, 0, 0), 0.27f, 0.27f, 0.27f, b.segs(8), 5, 0.0f, &st);
    b.pop();
}

void telescope(MB &b, Rng &r)
{
    dark_wood(b, r);
    for (int i = 0; i < 3; ++i) {
        float a = RV_TAU * (float)i / 3.0f;
        limb(b, v3(0, 1.1f, 0), v3(rv_cos(a) * 0.45f, 0, rv_sin(a) * 0.45f), 0.025f, 0.02f, 4, 0, false);
    }
    b.box(-0.06f, 1.08f, -0.06f, 0.06f, 1.18f, 0.06f, F_ALL);
    /* the brass tube, raised toward the sky */
    b.hex(BRASS);
    b.push();
    b.translate(0, 1.22f, 0);
    b.rotate_y(r.f(0, RV_TAU));
    b.rotate_x(-r.f(0.3f, 0.7f));
    b.rotate_x(HPI);
    b.translate(0, -0.5f, 0);
    int sg = b.segs(6);
    b.cyl(0.035f, 0.035f, 0.35f, sg, 1, true);
    b.translate(0, 0.35f, 0);
    b.cyl(0.05f, 0.05f, 0.5f, sg, 0, true);
    b.translate(0, 0.5f, 0);
    b.cyl(0.065f, 0.065f, 0.35f, sg, 2, true);
    b.hex(0x2a2a2c);
    b.translate(0, 0.35f, 0);
    b.disk(0.06f, sg);
    b.pop();
    b.hex(0x2a2a2c);
    b.box(-0.04f, 1.18f, -0.03f, 0.04f, 1.24f, 0.03f, F_ALL);
}

void galvanic(MB &b, Rng &r)
{
    /* the galvanic apparatus: a cabinet of dials and switches, two tall
     * electrodes on glass columns, a coil and a row of Leyden jars */
    dark_wood(b, r);
    Col k = b.c;
    float w = 1.5f, d = 0.6f;
    b.box(-w * 0.5f, 0, -d * 0.5f, w * 0.5f, 0.95f, d * 0.5f, F_ALL & ~F_NY);
    b.box(-w * 0.5f, 0.95f, -d * 0.5f, w * 0.5f, 1.6f, -d * 0.5f + 0.12f, F_ALL & ~F_NY);
    b.hex(0x1a1a1c);
    rectz(b, -w * 0.5f + 0.06f, 1.0f, w * 0.5f - 0.06f, 1.55f, -d * 0.5f + 0.122f);
    for (int i = 0; i < 3; ++i) {
        float x = -0.45f + 0.45f * (float)i;
        b.hex(0xd8d0b8);
        float xy[16];
        int n = b.segs(6);
        if (n > 8) n = 8;
        ngon(xy, n, 0.1f, 0.1f, 0, x, 1.32f);
        facez(b, xy, n, -d * 0.5f + 0.124f);
        b.hex(0x8a1a12);
        float a = r.f(0.3f, 2.8f);
        b.fquad(v3(x, 1.32f, -d * 0.5f + 0.126f), v3(x + rv_cos(a) * 0.08f, 1.32f + rv_sin(a) * 0.08f, -d * 0.5f + 0.126f),
                v3(x + rv_cos(a) * 0.08f, 1.335f + rv_sin(a) * 0.08f, -d * 0.5f + 0.126f), v3(x, 1.335f, -d * 0.5f + 0.126f));
    }
    /* knife switches on the bench top */
    for (int i = 0; i < 2; ++i) {
        float x = -0.2f + 0.4f * (float)i;
        b.hex(0x1a1a1c);
        b.fquad(v3(x - 0.08f, 0.952f, 0.12f), v3(x + 0.08f, 0.952f, 0.12f), v3(x + 0.08f, 0.952f, 0.0f), v3(x - 0.08f, 0.952f, 0.0f));
        b.hex(0xb87a3a);
        b.push();
        b.translate(x, 0.97f, 0.03f);
        b.rotate_x(r.chance(0.5f) ? 0.3f : 1.2f);
        b.box(-0.05f, 0, -0.01f, 0.05f, 0.12f, 0.01f, F_ALL & ~F_NY);
        b.pop();
    }
    /* the electrodes */
    for (int sd = -1; sd <= 1; sd += 2) {
        float x = (float)sd * (w * 0.5f + 0.25f);
        b.color(k);
        blk(b, x, 0, 0, 0.3f, 0.15f, 0.3f, F_NOBOT);
        b.hex(0x8aa6a2);
        b.push();
        b.translate(x, 0.15f, 0);
        b.cyl(0.07f, 0.05f, 1.2f, 5, 0, true);
        b.pop();
        b.hex(0xb87a3a);
        limb(b, v3(x, 1.35f, 0), v3(x, 1.95f, 0), 0.02f, 0.02f, 3, 0, false);
        limb(b, v3(x, 1.95f, 0), v3(x * 0.55f, 2.0f, 0.15f), 0.015f, 0.015f, 3, 0, false);
        b.push();
        b.translate(x, 2.05f, 0);
        b.ellipsoid(0.1f, 0.1f, 0.1f, 4, 3, false);
        b.pop();
        /* a wire from the cabinet */
        b.hex(0x3a2a1a);
        limb(b, v3((float)sd * 0.6f, 0.95f, 0.0f), v3(x, 1.2f, 0.0f), 0.01f, 0.01f, 3, 0, false);
    }
    /* the coil, in copper bands */
    for (int i = 0; i < 2; ++i) {
        b.hex(i & 1 ? 0x6a3a1a : 0xb87a3a);
        b.push();
        b.translate(0.5f, 0.95f + 0.2f * (float)i, 0.12f);
        b.cyl(0.09f, 0.09f, 0.2f, 6, i == 1 ? 2 : 0, false);
        b.pop();
    }
    /* Leyden jars */
    for (int i = 0; i < 2; ++i) {
        float x = -0.6f + 0.15f * (float)i;
        b.hex(0x7a8a86);
        b.push();
        b.translate(x, 0.95f, 0.15f);
        b.cyl(0.055f, 0.05f, 0.22f, 5, 2, false);
        b.hex(0xb87a3a);
        limb(b, v3(0, 0.22f, 0), v3(0, 0.34f, 0), 0.008f, 0.008f, 3, 0, false);
        b.pop();
    }
}

void slab_table(MB &b, Rng &r)
{
    old_stone_colour(b, r);
    Col k = b.c;
    b.jitter = 0.05f;
    blk(b, 0, 0, -0.65f, 0.5f, 0.78f, 0.45f, F_NOBOT);
    blk(b, 0, 0, 0.65f, 0.5f, 0.78f, 0.45f, F_NOBOT);
    b.box(-0.45f, 0.78f, -1.05f, 0.45f, 0.9f, 1.05f);
    b.jitter = 0;
    /* a gutter round the top and a drain at the foot */
    b.color(colscale(k, 0.6f));
    float y = 0.902f;
    b.fquad(v3(-0.4f, y, 1.0f), v3(0.4f, y, 1.0f), v3(0.4f, y, 0.96f), v3(-0.4f, y, 0.96f));
    b.fquad(v3(-0.4f, y, -0.96f), v3(0.4f, y, -0.96f), v3(0.4f, y, -1.0f), v3(-0.4f, y, -1.0f));
    b.fquad(v3(-0.4f, y, 0.96f), v3(-0.36f, y, 0.96f), v3(-0.36f, y, -0.96f), v3(-0.4f, y, -0.96f));
    b.fquad(v3(0.36f, y, 0.96f), v3(0.4f, y, 0.96f), v3(0.4f, y, -0.96f), v3(0.36f, y, -0.96f));
    /* leather straps */
    b.hex(0x3a2418);
    for (int i = 0; i < 3; ++i) {
        float z = -0.6f + 0.6f * (float)i;
        b.box(-0.46f, 0.6f, z - 0.04f, 0.46f, 0.91f, z + 0.04f, F_PY | F_NX | F_PX);
    }
    if (r.chance(0.4f)) {
        b.hex(0x3a1e1a);
        b.ftri(v3(-0.1f, y + 0.001f, 0.2f), v3(0.2f, y + 0.001f, 0.35f), v3(0.15f, y + 0.001f, -0.1f));
    }
}

void crystal_ball(MB &b, Rng &r)
{
    /* the ball on a little draped table */
    b.color(cloth(r));
    b.jitter = 0.06f;
    int sg = b.segs(8);
    float prof[8] = {0.45f, 0, 0.4f, 0.7f, 0.38f, 0.74f, 0, 0.75f};
    b.lathe(prof, 4, sg, false);
    b.jitter = 0;
    b.hex(BRASS);
    b.push();
    b.translate(0, 0.75f, 0);
    b.cyl(0.08f, 0.06f, 0.05f, 6, 0, false);
    b.pop();
    b.hex(0xb4b6cc);
    b.push();
    b.translate(0, 0.9f, 0);
    b.ellipsoid(0.11f, 0.11f, 0.11f, b.segs(7), 4, false);
    b.pop();
}

void spinning_wheel(MB &b, Rng &r)
{
    b.rotate_y(r.f(-0.3f, 0.3f));
    dark_wood(b, r);
    Col k = b.c;
    /* a slanting bench on three legs */
    b.push();
    b.translate(0, 0.35f, 0);
    b.rotate_z(0.12f);
    b.box(-0.45f, 0, -0.1f, 0.45f, 0.05f, 0.1f);
    b.pop();
    limb(b, v3(-0.38f, 0.32f, 0), v3(-0.45f, 0, 0), 0.025f, 0.025f, 3, 0, false);
    limb(b, v3(0.38f, 0.42f, 0.05f), v3(0.42f, 0, 0.2f), 0.025f, 0.025f, 3, 0, false);
    limb(b, v3(0.38f, 0.42f, -0.05f), v3(0.42f, 0, -0.2f), 0.025f, 0.025f, 3, 0, false);
    /* the wheel between two uprights */
    float cx = -0.15f, cy = 0.72f, R = 0.3f;
    b.box(cx - 0.02f, 0.37f, 0.06f, cx + 0.02f, cy + 0.05f, 0.09f, F_SIDES | F_PY);
    b.box(cx - 0.02f, 0.37f, -0.09f, cx + 0.02f, cy + 0.05f, -0.06f, F_SIDES | F_PY);
    b.color(colscale(k, 1.1f));
    b.push();
    b.translate(cx, cy, 0);
    b.rotate_x(HPI);
    b.rotate_z(HPI);
    b.torus(R, 0.02f, b.segs(7), 3);
    b.pop();
    for (int i = 0; i < 3; ++i) {
        float a = PI * (float)i / 3.0f + 0.3f;
        V3 d = v3(rv_cos(a) * R, rv_sin(a) * R, 0);
        limb(b, v3(cx, cy, 0) - v3(0, d.y, d.x), v3(cx, cy, 0) + v3(0, d.y, d.x), 0.008f, 0.008f, 3, 0, false);
    }
    /* the maidens and flyer, and a distaff of wool */
    b.color(k);
    b.box(0.25f, 0.45f, -0.03f, 0.3f, 0.75f, 0.03f, F_SIDES | F_PY);
    b.box(0.2f, 0.7f, -0.04f, 0.45f, 0.74f, 0.04f, F_ALL);
    limb(b, v3(0.35f, 0.42f, 0), v3(0.32f, 1.0f, 0), 0.012f, 0.012f, 3, 0, false);
    b.hex(0xd8d0bc);
    lump(b, r, v3(0.32f, 0.95f, 0), 0.06f, 0.1f, 0.06f, 4, 3, 0.2f);
}

void rocking_chair(MB &b, Rng &r)
{
    dark_wood(b, r);
    Col k = b.c;
    float w = 0.5f, d = 0.48f;
    /* rockers: shallow arcs under each side */
    for (int sd = -1; sd <= 1; sd += 2) {
        float x = (float)sd * (w * 0.5f - 0.02f);
        V3 prev = v3(0, 0, 0);
        for (int i = 0; i <= 3; ++i) {
            float t = (float)i / 3.0f, z = rv_lerp(-0.45f, 0.42f, t), y = 0.03f + 0.09f * (2.0f * t - 1.0f) * (2.0f * t - 1.0f);
            V3 p = v3(x, y, z);
            if (i) limb(b, prev, p, 0.022f, 0.022f, 3, 0, false);
            prev = p;
        }
        limb(b, v3(x, 0.03f, 0.18f), v3(x, 0.42f, d * 0.5f - 0.04f), 0.02f, 0.02f, 3, 0, false);
        limb(b, v3(x, 0.03f, -0.2f), v3(x, 1.12f, -d * 0.5f - 0.08f), 0.022f, 0.02f, 3, 0, false);
        /* the arm */
        limb(b, v3(x, 0.62f, d * 0.5f - 0.02f), v3(x, 0.66f, -d * 0.5f - 0.04f), 0.018f, 0.018f, 3, 0, false);
        limb(b, v3(x, 0.42f, d * 0.5f - 0.04f), v3(x, 0.62f, d * 0.5f - 0.02f), 0.016f, 0.016f, 3, 0, false);
    }
    b.color(colscale(k, 1.08f));
    b.box(-w * 0.5f, 0.4f, -d * 0.5f, w * 0.5f, 0.44f, d * 0.5f);
    /* spindles in the back and a top rail */
    for (int i = 0; i < 4; ++i) {
        float x = -0.15f + 0.1f * (float)i;
        limb(b, v3(x, 0.44f, -d * 0.5f), v3(x, 1.03f, -d * 0.5f - 0.07f), 0.01f, 0.01f, 3, 0, false);
    }
    b.box(-w * 0.5f, 1.0f, -d * 0.5f - 0.1f, w * 0.5f, 1.08f, -d * 0.5f - 0.05f);
    if (r.chance(0.4f)) {
        b.color(cloth(r));
        b.box(-w * 0.5f + 0.03f, 0.44f, -d * 0.5f + 0.02f, w * 0.5f - 0.03f, 0.48f, d * 0.5f - 0.02f, F_ALL & ~F_NY);
    }
}

void cradle(MB &b, Rng &r)
{
    dark_wood(b, r);
    Col k = b.c;
    float w = 0.5f, l = 0.95f, h = 0.45f, y0 = 0.15f;
    /* the box: sides with a little thickness, then the hood at the head */
    b.box(-w * 0.5f, y0, -l * 0.5f, -w * 0.5f + 0.025f, y0 + h, l * 0.5f, F_ALL);
    b.box(w * 0.5f - 0.025f, y0, -l * 0.5f, w * 0.5f, y0 + h, l * 0.5f, F_ALL);
    b.box(-w * 0.5f + 0.025f, y0, l * 0.5f - 0.025f, w * 0.5f - 0.025f, y0 + h * 0.85f, l * 0.5f, F_ALL & ~F_NX & ~F_PX);
    b.box(-w * 0.5f + 0.025f, y0, -l * 0.5f, w * 0.5f - 0.025f, y0 + h + 0.25f, -l * 0.5f + 0.025f, F_ALL & ~F_NX & ~F_PX);
    b.box(-w * 0.5f, y0 - 0.03f, -l * 0.5f, w * 0.5f, y0, l * 0.5f, F_ALL);
    /* the hood, three boards over the head */
    for (int i = 0; i < 3; ++i) {
        float a0 = PI * (float)i / 3.0f, a1 = PI * (float)(i + 1) / 3.0f;
        V3 p0 = v3(rv_cos(a0) * w * 0.5f, y0 + h + rv_sin(a0) * 0.22f, 0), p1 = v3(rv_cos(a1) * w * 0.5f, y0 + h + rv_sin(a1) * 0.22f, 0);
        V3 zz = v3(0, 0, 1);
        V3 a = p0 - zz * (l * 0.5f), c = p1 - zz * (l * 0.5f), e = p0 - zz * (l * 0.5f - 0.35f), f = p1 - zz * (l * 0.5f - 0.35f);
        b.fquad(a, e, f, c);
        b.fquad(c, f, e, a);
    }
    /* the rockers */
    for (int e = -1; e <= 1; e += 2) {
        float z = (float)e * (l * 0.5f - 0.1f);
        V3 prev = v3(0, 0, 0);
        for (int i = 0; i <= 2; ++i) {
            float t = (float)i / 2.0f, x = rv_lerp(-0.38f, 0.38f, t), y = 0.03f + 0.1f * (2.0f * t - 1.0f) * (2.0f * t - 1.0f);
            V3 p = v3(x, y, z);
            if (i) limb(b, prev, p, 0.025f, 0.025f, 3, 0, false);
            prev = p;
        }
        b.box(-0.04f, 0.03f, z - 0.02f, 0.04f, y0 - 0.03f, z + 0.02f, F_SIDES);
    }
    /* bedding */
    b.hex(LINEN);
    b.box(-w * 0.5f + 0.03f, y0, -l * 0.5f + 0.03f, w * 0.5f - 0.03f, y0 + h * 0.6f, l * 0.5f - 0.03f, F_PY);
    b.color(k);
}

void birdcage(MB &b, Rng &r)
{
    b.hex(BRASS);
    Col k = b.c;
    /* a stand with a hook, and the cage hung from it */
    for (int i = 0; i < 3; ++i) {
        float a = RV_TAU * (float)i / 3.0f;
        limb(b, v3(0, 0.25f, 0), v3(rv_cos(a) * 0.3f, 0, rv_sin(a) * 0.3f), 0.015f, 0.015f, 3, 0, false);
    }
    limb(b, v3(0, 0, 0), v3(0, 1.72f, 0), 0.015f, 0.015f, 4, 0, false);
    limb(b, v3(0, 1.72f, 0), v3(0.3f, 1.65f, 0), 0.012f, 0.012f, 3, 0, false);
    b.push();
    b.translate(0.3f, 0.95f, 0);
    int n = b.detail >= 2 ? 6 : 4;
    b.cyl(0.2f, 0.2f, 0.06f, n, 3, false);
    for (int i = 0; i < n; ++i) {
        float a = RV_TAU * (float)i / (float)n;
        V3 p = v3(rv_cos(a) * 0.19f, 0.06f, rv_sin(a) * 0.19f);
        limb(b, p, p + v3(0, 0.42f, 0), 0.006f, 0.006f, 3, 0, false);
    }
    b.translate(0, 0.48f, 0);
    b.cyl(0.2f, 0.03f, 0.2f, n, 1, false);
    limb(b, v3(0, 0.2f, 0), v3(0, 0.7f, 0), 0.008f, 0.008f, 3, 0, false);
    /* the bird, dead or asleep */
    b.translate(0, -0.42f, 0);
    b.hex(r.chance(0.5f) ? 0x3a3430 : 0x8a7a4a);
    lump(b, r, v3(0.02f, 0.03f, 0), 0.06f, 0.03f, 0.04f, 4, 3, 0.1f);
    b.pop();
    b.color(k);
}

void harp(MB &b, Rng &r)
{
    b.rotate_y(r.f(-0.3f, 0.3f));
    b.hex(GILT);
    Col k = b.c;
    b.box(-0.2f, 0, -0.18f, 0.2f, 0.12f, 0.18f, F_ALL & ~F_NY);
    /* the pillar at the front, and the neck curving back */
    limb(b, v3(0, 0.12f, 0.12f), v3(0, 1.62f, 0.12f), 0.035f, 0.03f, b.segs(5));
    diamond(b, v3(0, 1.66f, 0.12f), 0.06f, 0.08f, 0.04f, 4);
    V3 n0 = v3(0, 1.62f, 0.12f), n1 = v3(0, 1.62f, -0.15f), n2 = v3(0, 1.45f, -0.4f), n3 = v3(0, 1.4f, -0.58f);
    limb(b, n0, n1, 0.03f, 0.03f, 4, 0, false);
    limb(b, n1, n2, 0.03f, 0.03f, 4, 0, false);
    limb(b, n2, n3, 0.03f, 0.03f, 4, 0, false);
    /* the sound box, slanting from the base up to the neck */
    dark_wood(b, r);
    limb(b, v3(0, 0.12f, -0.1f), n3, 0.1f, 0.04f, 4, 3, false);
    /* strings */
    b.hex(0xc8c0a8);
    int ns = b.detail >= 2 ? 7 : 4;
    for (int i = 0; i < ns; ++i) {
        float t = ((float)i + 0.5f) / (float)ns;
        V3 lo = lerp(v3(0, 0.15f, -0.1f), n3, t), hi;
        if (t < 0.4f) hi = lerp(n1, n0, 1.0f - t / 0.4f * 0.9f);
        else hi = lerp(n1, n3, (t - 0.4f) / 0.6f);
        hi.y -= 0.03f;
        V3 w = v3(0.003f, 0, 0);
        b.fquad2(lo - w, lo + w, hi + w, hi - w);
    }
    b.color(k);
}

void dresser(MB &b, Rng &r)
{
    dark_wood(b, r);
    Col k = b.c;
    float w = 1.4f, d = 0.5f;
    b.box(-w * 0.5f, 0, -d * 0.5f, w * 0.5f, 0.85f, d * 0.5f, F_ALL & ~F_NY);
    b.color(colscale(k, 1.08f));
    b.box(-w * 0.5f - 0.03f, 0.85f, -d * 0.5f - 0.02f, w * 0.5f + 0.03f, 0.89f, d * 0.5f + 0.03f);
    drawer_fronts(b, -w * 0.5f + 0.05f, -w * 0.5f + 0.45f, 0.62f, 0.82f, 1, d * 0.5f + 0.002f, k);
    drawer_fronts(b, -0.2f, 0.2f, 0.62f, 0.82f, 1, d * 0.5f + 0.002f, k);
    drawer_fronts(b, w * 0.5f - 0.45f, w * 0.5f - 0.05f, 0.62f, 0.82f, 1, d * 0.5f + 0.002f, k);
    b.color(colscale(k, 0.85f));
    rectz(b, -w * 0.5f + 0.06f, 0.08f, -0.03f, 0.56f, d * 0.5f + 0.002f);
    rectz(b, 0.03f, 0.08f, w * 0.5f - 0.06f, 0.56f, d * 0.5f + 0.002f);
    /* the rack above: sides, back, cornice and two shelves of plates */
    b.color(k);
    float z0 = -d * 0.5f, z1 = -d * 0.5f + 0.22f;
    b.box(-w * 0.5f, 0.89f, z0, -w * 0.5f + 0.03f, 2.0f, z1, F_ALL & ~F_NY);
    b.box(w * 0.5f - 0.03f, 0.89f, z0, w * 0.5f, 2.0f, z1, F_ALL & ~F_NY);
    b.box(-w * 0.5f, 0.89f, z0, w * 0.5f, 2.0f, z0 + 0.02f, F_PZ | F_NZ);
    b.box(-w * 0.5f - 0.04f, 2.0f, z0 - 0.01f, w * 0.5f + 0.04f, 2.08f, z1 + 0.04f);
    static const u32 ware[3] = {0xc8c4b8, 0x6a7a9a, 0xb8a890};
    for (int s = 0; s < 2; ++s) {
        float y = 1.28f + 0.38f * (float)s;
        b.color(k);
        b.box(-w * 0.5f + 0.03f, y - 0.025f, z0 + 0.02f, w * 0.5f - 0.03f, y, z1, F_PY | F_PZ | F_NY);
        int np = 4;
        for (int i = 0; i < np; ++i) {
            float x = -w * 0.5f + 0.2f + (w - 0.4f) * (float)i / (float)(np - 1);
            b.hex(ware[r.below(3)]);
            float xy[12];
            ngon(xy, 6, 0.13f, 0.13f, 0);
            b.push();
            b.translate(x, y + 0.14f, z0 + 0.06f);
            b.rotate_x(-0.15f);
            facez(b, xy, 6, 0);
            b.pop();
        }
    }
    b.color(k);
}

void washstand(MB &b, Rng &r)
{
    dark_wood(b, r);
    Col k = b.c;
    float w = 0.9f, d = 0.48f;
    legs(b, w, d, 0.76f, 0.045f);
    b.box(-w * 0.5f + 0.02f, 0.12f, -d * 0.5f + 0.02f, w * 0.5f - 0.02f, 0.15f, d * 0.5f - 0.02f, F_PY | F_PZ | F_NZ | F_NY);
    b.box(-w * 0.5f, 0.64f, -d * 0.5f, w * 0.5f, 0.76f, d * 0.5f, F_SIDES);
    limb(b, v3(-w * 0.5f - 0.06f, 0.7f, -0.15f), v3(-w * 0.5f - 0.06f, 0.7f, 0.15f), 0.012f, 0.012f, 3, 0, false);
    b.hex(0xc8c4b8);
    b.box(-w * 0.5f - 0.01f, 0.76f, -d * 0.5f - 0.01f, w * 0.5f + 0.01f, 0.8f, d * 0.5f + 0.01f);
    b.box(-w * 0.5f, 0.8f, -d * 0.5f, w * 0.5f, 1.0f, -d * 0.5f + 0.03f);
    /* the basin and the jug in it */
    int sg = b.segs(6);
    b.hex(0xd8d4c8);
    b.push();
    b.translate(-0.08f, 0.8f, 0.02f);
    float bowl[8] = {0.1f, 0, 0.24f, 0.12f, 0.21f, 0.12f, 0.1f, 0.03f};
    b.lathe(bowl, 4, sg, false);
    b.translate(0.0f, 0.03f, 0.0f);
    float jug[8] = {0.07f, 0, 0.1f, 0.12f, 0.05f, 0.26f, 0.075f, 0.32f};
    b.lathe(jug, 4, sg, false);
    b.pop();
    /* a towel over the rail */
    b.hex(LINEN);
    b.box(-w * 0.5f - 0.075f, 0.4f, -0.12f, -w * 0.5f - 0.045f, 0.72f, 0.12f, F_ALL & ~F_NY);
    b.color(k);
}

void bath(MB &b, Rng &r)
{
    /* a cast-iron roll-top bath on claw feet */
    Col out = hx(r.chance(0.5f) ? 0x2a2a2c : 0x6a7a6a), in = hx(0xd0ccc0);
    int sg = b.segs(9);
    float L = 0.85f;
    b.color(out);
    float ps[8] = {0.32f, 0.12f, 0.38f, 0.5f, 0.42f, 0.62f, 0.4f, 0.66f};
    rlathe(b, r, ps, 4, sg, L / 0.38f, 1.0f, 0.0f, 0.0f, 0, false);
    b.color(in);
    float pi[8] = {0.4f, 0.66f, 0.36f, 0.64f, 0.31f, 0.2f, 0.0f, 0.17f};
    rlathe(b, r, pi, 4, sg, L / 0.38f, 1.0f, 0.0f, 0.0f, 0, false);
    b.color(out);
    for (int i = 0; i < 4; ++i) {
        float x = (i & 1 ? 1.0f : -1.0f) * 0.62f, z = (i & 2 ? 1.0f : -1.0f) * 0.22f;
        b.push();
        b.translate(x, 0, z);
        b.cyl(0.05f, 0.03f, 0.16f, 4, 0, false);
        b.pop();
    }
    b.hex(BRASS);
    limb(b, v3(-0.82f, 0.62f, -0.06f), v3(-0.82f, 0.8f, -0.06f), 0.012f, 0.012f, 3, 0, false);
    limb(b, v3(-0.82f, 0.62f, 0.06f), v3(-0.82f, 0.8f, 0.06f), 0.012f, 0.012f, 3, 0, false);
    limb(b, v3(-0.82f, 0.8f, -0.06f), v3(-0.74f, 0.78f, -0.06f), 0.012f, 0.012f, 3, 0, false);
    limb(b, v3(-0.82f, 0.8f, 0.06f), v3(-0.74f, 0.78f, 0.06f), 0.012f, 0.012f, 3, 0, false);
}

void barrel_rack(MB &b, Rng &r)
{
    dark_wood(b, r);
    Col k = b.c;
    /* two barrels on their sides on a cradle, their heads toward us */
    b.box(-0.76f, 0, -0.35f, 0.76f, 0.2f, -0.25f, F_ALL & ~F_NY);
    b.box(-0.76f, 0, 0.25f, 0.76f, 0.2f, 0.35f, F_ALL & ~F_NY);
    for (int i = 0; i < 2; ++i) {
        float x = -0.38f + 0.76f * (float)i;
        b.push();
        b.translate(x, 0.52f, -0.45f);
        b.rotate_x(HPI);
        tone(b, r, 0x6a5038, 0.1f);
        barrel_shape(b, b.segs(6));
        b.pop();
        b.hex(BRASS);
        limb(b, v3(x, 0.32f, 0.42f), v3(x, 0.32f, 0.52f), 0.015f, 0.015f, 3, 2, false);
    }
    b.color(k);
}

}  // namespace

/* ------------------------------------------------------------------ API */

const PropInfo &prop_info(int kind)
{
    static const PropInfo none = {"none", 0.0f, 0.0f, 0};
    if (kind < 0 || kind >= P_COUNT) return none;
    return INFO[kind];
}

bool prop_deciduous(int kind)
{
    return kind == P_OAK || kind == P_BIRCH || kind == P_WILLOW || kind == P_HAWTHORN || kind == P_APPLE;
}

int prop_by_name(const char *name)
{
    if (!name) return -1;
    for (int i = 0; i < P_COUNT; ++i)
        if (rv_stricmp(INFO[i].name, name) == 0) return i;
    return -1;
}

bool mirror_glass(int kind, u32 seed, float *xy, int *n, int cap, float *z)
{
    Rng r;
    r.seed(seed, "prop");
    float out[24], gl[24];
    int np;
    if (kind == P_MIRROR) {
        /* as the prop has it: the detail of its arch is fixed at six here
         * and in the builder's default, so the outline matches the glass */
        np = mirror_outline(r, 6, out, gl);
        *z = 0.042f;
    } else if (kind == P_CHEVAL) {
        float w, h;
        np = cheval_outline(r, gl, &w, &h);
        *z = 0.014f;
    } else {
        return false;
    }
    if (np > cap) np = cap;
    for (int i = 0; i < np * 2; ++i) xy[i] = gl[i];
    *n = np;
    return true;
}

void painting_shape(u32 seed, int *kind, float *w, float *h)
{
    Rng r;
    r.seed(seed, "prop");
    painting_dims(r, kind, w, h);
}

void prop_build(MB &b, int kind, u32 seed, float scale)
{
    if (kind < 0 || kind >= P_COUNT) return;
    Rng r;
    r.seed(seed, "prop");
    PSEED = seed;
    Col c0 = b.c;
    float j0 = b.jitter;
    u32 js0 = b.jseed;
    b.jseed = seed;
    b.jitter = 0;
    b.c = col(0.7f, 0.7f, 0.7f, 1.0f);
    b.push();
    b.scale(scale);
    switch (kind) {
    case P_OAK: oak(b, r); break;
    case P_YEW: yew(b, r); break;
    case P_PINE: pine(b, r); break;
    case P_FIR: fir(b, r); break;
    case P_BIRCH: birch(b, r); break;
    case P_WILLOW: willow(b, r); break;
    case P_HAWTHORN: hawthorn(b, r); break;
    case P_APPLE: apple(b, r); break;
    case P_CYPRESS: cypress(b, r); break;
    case P_DEAD_TREE: dead_tree(b, r); break;
    case P_GORSE: gorse(b, r); break;
    case P_HEATHER: heather(b, r); break;
    case P_BRAMBLE: bramble(b, r); break;
    case P_FERN: fern(b, r); break;
    case P_REED: reed(b, r); break;
    case P_BUSH: bush(b, r); break;
    case P_HEDGE: hedge(b, r); break;
    case P_ROSE: rose(b, r); break;
    case P_TOADSTOOL: toadstool(b, r); break;
    case P_GRASS: grass(b, r); break;
    case P_FLOWERS: flowers(b, r); break;
    case P_WOODFLOWERS: woodflowers(b, r); break;
    case P_ROCK: rock(b, r); break;
    case P_BOULDER: boulder(b, r); break;
    case P_SEA_STACK: sea_stack(b, r); break;
    case P_PEBBLES: pebbles(b, r); break;
    case P_HEADSTONE: headstone(b, r); break;
    case P_CELTIC_CROSS: celtic_cross(b, r); break;
    case P_GRAVE_ANGEL: grave_angel(b, r); break;
    case P_TOMB_CHEST: tomb_chest(b, r); break;
    case P_OBELISK: obelisk(b, r); break;
    case P_GRAVE_MOUND: grave_mound(b, r); break;
    case P_GRAVE_OPEN: grave_open(b, r); break;
    case P_IRON_RAIL: iron_rail(b, r); break;
    case P_SKULL: skull(b, r); break;
    case P_BONES: bones(b, r); break;
    case P_STANDING_STONE: standing_stone(b, r); break;
    case P_TRILITHON: trilithon(b, r); break;
    case P_SMALL_STONE: small_stone(b, r); break;
    case P_ALTAR_STONE: altar_stone(b, r); break;
    case P_FENCE: fence(b, r); break;
    case P_STONE_WALL: stone_wall(b, r); break;
    case P_GATE: gate(b, r); break;
    case P_LAMP_POST: lamp_post(b, r); break;
    case P_BENCH: bench(b, r); break;
    case P_WELL: well(b, r); break;
    case P_WAYSIDE_CROSS: wayside_cross(b, r); break;
    case P_GIBBET: gibbet(b, r); break;
    case P_CART: cart(b, r); break;
    case P_BARREL: barrel(b, r); break;
    case P_CRATE: crate(b, r); break;
    case P_ROWBOAT: rowboat(b, r); break;
    case P_ANCHOR: anchor(b, r); break;
    case P_NET_RACK: net_rack(b, r); break;
    case P_LOBSTER_POT: lobster_pot(b, r); break;
    case P_BUOY: buoy(b, r); break;
    case P_BOLLARD: bollard(b, r); break;
    case P_SIGNPOST: signpost(b, r); break;
    case P_HAYSTACK: haystack(b, r); break;
    case P_BEEHIVE: beehive(b, r); break;
    case P_SCARECROW: scarecrow(b, r); break;
    case P_STATUE: statue(b, r); break;
    case P_SUNDIAL: sundial(b, r); break;
    case P_URN: urn(b, r); break;
    case P_FOUNTAIN: fountain(b, r); break;
    case P_WOODPILE: woodpile(b, r); break;
    case P_MAST: mast(b, r); break;
    case P_HULL_RIB: hull_rib(b, r); break;
    case P_LANTERN: lantern(b, r); break;
    case P_TABLE: table(b, r); break;
    case P_CHAIR: chair(b, r); break;
    case P_BED: bed(b, r); break;
    case P_PEW: pew(b, r); break;
    case P_ALTAR: altar(b, r); break;
    case P_BOOKSHELF: bookshelf(b, r); break;
    case P_FIREPLACE: fireplace(b, r); break;
    case P_CLOCK: clock(b, r); break;
    case P_PIANO: piano(b, r); break;
    case P_ORGAN: organ(b, r); break;
    case P_COFFIN: coffin(b, r); break;
    case P_CHEST: chest(b, r); break;
    case P_CANDLESTICK: candlestick(b, r); break;
    case P_CANDELABRA: candelabra(b, r); break;
    case P_CAULDRON: cauldron(b, r); break;
    case P_PAINTING: painting(b, r); break;
    case P_MIRROR: mirror(b, r); break;
    case P_LECTERN: lectern(b, r); break;
    case P_FONT: font(b, r); break;
    case P_SAINT: saint(b, r); break;
    case P_SARCOPHAGUS: sarcophagus(b, r); break;
    case P_DESK: desk(b, r); break;
    case P_WARDROBE: wardrobe(b, r); break;
    case P_STOVE: stove(b, r); break;
    case P_BELL: bell(b, r); break;
    case P_SHELF_JARS: shelf_jars(b, r); break;
    case P_RUG: rug(b, r); break;
    case P_CUPBOARD: cupboard(b, r); break;
    case P_GLOBE: globe(b, r); break;
    case P_TELESCOPE: telescope(b, r); break;
    case P_GALVANIC: galvanic(b, r); break;
    case P_SLAB: slab_table(b, r); break;
    case P_CRYSTAL_BALL: crystal_ball(b, r); break;
    case P_SPINNING_WHEEL: spinning_wheel(b, r); break;
    case P_ROCKING_CHAIR: rocking_chair(b, r); break;
    case P_CRADLE: cradle(b, r); break;
    case P_BIRDCAGE: birdcage(b, r); break;
    case P_HARP: harp(b, r); break;
    case P_DRESSER: dresser(b, r); break;
    case P_WASHSTAND: washstand(b, r); break;
    case P_BATH: bath(b, r); break;
    case P_BARREL_RACK: barrel_rack(b, r); break;
    case P_CHEVAL: cheval(b, r); break;
    default: b.boxc(0.5f, 0.5f, 0.5f); break;
    }
    b.pop();
    b.c = c0;
    b.jitter = j0;
    b.jseed = js0;
}
