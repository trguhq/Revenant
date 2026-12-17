/* Revenant Risen: putting the island together, and the world's queries:
 * where the ground is, what blocks the way, the way from here to there,
 * what the pointer is over, and drawing it all.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_world.h"

World g_world_data;

/* ---- adding things ---- */

int World::add_hotspot(int kind, V3 pos, float r, float h, const char *name, int pl, int ar)
{
    if (nhs >= MAX_HOTSPOTS) return -1;
    Hotspot &e = hs[nhs];
    rv_memset(&e, 0, sizeof e);
    e.kind = (u8)kind;
    e.area = (u8)ar;
    e.place = (short)pl;
    e.pos = pos;
    e.r = r;
    e.h = h;
    e.name = name;
    e.prop = -1;
    e.building = -1;
    e.step = -1;
    e.door = -1;
    e.target = -1;
    e.npc = -1;
    e.key = -1;
    for (int i = 0; i < 4; ++i) e.contents[i] = -1;
    return nhs++;
}

int World::add_box(V3 c, float hx, float hz, float yaw, float y0, float y1, int ar)
{
    if (ncol >= MAX_COLLIDERS) return -1;
    Collider &k = col[ncol];
    k.x = c.x; k.z = c.z;
    k.hx = hx; k.hz = hz;
    k.c = rv_cos(yaw); k.s = rv_sin(yaw);
    k.y0 = y0; k.y1 = y1;
    k.kind = COL_BOX;
    k.area = (u8)ar;
    k.door = -1;
    k.off = false;
    k.wall = false;
    return ncol++;
}

int World::add_circle(V3 c, float r, float y0, float y1, int ar)
{
    if (ncol >= MAX_COLLIDERS) return -1;
    Collider &k = col[ncol];
    k.x = c.x; k.z = c.z;
    k.hx = r; k.hz = r;
    k.c = 1; k.s = 0;
    k.y0 = y0; k.y1 = y1;
    k.kind = COL_CIRCLE;
    k.area = (u8)ar;
    k.door = -1;
    k.off = false;
    k.wall = false;
    return ncol++;
}

int World::add_floor(V3 c, float hx, float hz, float yaw, int ar, int bld, int sec)
{
    if (nfloor >= MAX_FLOORS) return -1;
    Floor &f = floor[nfloor];
    f.x = c.x; f.z = c.z; f.hx = hx; f.hz = hz;
    f.c = rv_cos(yaw); f.s = rv_sin(yaw);
    f.y = c.y;
    f.area = (u8)ar;
    f.building = (short)bld;
    f.section = (short)sec;
    return nfloor++;
}

int World::add_light(V3 p, u32 rgb, float range, int ar, bool flicker)
{
    if (nlight >= MAX_LIGHTS) return -1;
    Light &l = light[nlight];
    l.pos = p;
    l.col[0] = ((rgb >> 16) & 255) / 255.0f;
    l.col[1] = ((rgb >> 8) & 255) / 255.0f;
    l.col[2] = (rgb & 255) / 255.0f;
    l.range = range;
    l.area = (u8)ar;
    l.hs = -1;
    l.on = true;
    l.flicker = flicker;
    return nlight++;
}

int World::add_prop(int kind, V3 p, float yaw, float scale, int ar, u32 sd)
{
    PropInst pi;
    pi.kind = (u16)kind;
    pi.area = (u8)ar;
    pi.flags = 0;
    pi.pos = p;
    pi.yaw = yaw;
    pi.scale = scale;
    pi.seed = sd;
    props.add(pi);
    return props.n - 1;
}

int World::find_place(const char *type) const
{
    for (int i = 0; i < nplace; ++i)
        if (rv_streq(place[i].type, type)) return i;
    return -1;
}

/* ---- the grid search, shared by roads and walkers ---- */

namespace {

struct Search {
    int n;              /* cells a side */
    float *g;
    u8 *from;
    u16 *stamp;
    u16 cur;
    int *heap;
    float *hf;
    int nheap, cap;
};
Search S;

void search_init(int n)
{
    if (S.n >= n) return;
    S.n = n;
    S.g = g_world.make<float>(n * n);
    S.from = g_world.make<u8>(n * n);
    S.stamp = g_world.make<u16>(n * n);
    S.cap = 200000;
    S.heap = g_world.make<int>(S.cap);
    S.hf = g_world.make<float>(S.cap);
    S.cur = 0;
}

void hpush(int idx, float f)
{
    if (S.nheap >= S.cap) return;
    int i = S.nheap++;
    S.heap[i] = idx;
    S.hf[i] = f;
    while (i > 0) {
        int p = (i - 1) / 2;
        if (S.hf[p] <= S.hf[i]) break;
        rv_swap(S.heap[p], S.heap[i]);
        rv_swap(S.hf[p], S.hf[i]);
        i = p;
    }
}

int hpop()
{
    int top = S.heap[0];
    --S.nheap;
    S.heap[0] = S.heap[S.nheap];
    S.hf[0] = S.hf[S.nheap];
    int i = 0;
    for (;;) {
        int l = i * 2 + 1, r = l + 1, m = i;
        if (l < S.nheap && S.hf[l] < S.hf[m]) m = l;
        if (r < S.nheap && S.hf[r] < S.hf[m]) m = r;
        if (m == i) break;
        rv_swap(S.heap[m], S.heap[i]);
        rv_swap(S.hf[m], S.hf[i]);
        i = m;
    }
    return top;
}

const int DX[8] = {1, -1, 0, 0, 1, 1, -1, -1};
const int DZ[8] = {0, 0, 1, -1, 1, -1, 1, -1};

typedef float (*CostFn)(const void *ctx, int i, int j);   /* < 0: blocked */

/* A* on an n by n grid; writes the cells of the way (start to goal) as
 * indices; if the goal cannot be reached, the way to the nearest cell */
int astar(int n, CostFn fn, const void *ctx, int si, int sj, int gi, int gj, int *out, int cap, int max_expand)
{
    if (++S.cur == 0) { rv_memset(S.stamp, 0, sizeof(u16) * S.n * S.n); S.cur = 1; }
    S.nheap = 0;
    int start = sj * n + si, goal = gj * n + gi;
    S.stamp[start] = S.cur;
    S.g[start] = 0;
    S.from[start] = 255;
    hpush(start, 0);
    int best = start;
    float bestd = 1e30f;
    int expanded = 0;
    while (S.nheap > 0 && expanded < max_expand) {
        int c = hpop();
        if (c == goal) { best = c; break; }
        ++expanded;
        int ci = c % n, cj = c / n;
        float hd = (float)(rv_iabs(ci - gi) + rv_iabs(cj - gj));
        if (hd < bestd) { bestd = hd; best = c; }
        for (int d = 0; d < 8; ++d) {
            int ni = ci + DX[d], nj = cj + DZ[d];
            if (ni < 0 || nj < 0 || ni >= n || nj >= n) continue;
            float k = fn(ctx, ni, nj);
            if (k < 0) continue;
            if (d >= 4 && (fn(ctx, ci + DX[d], cj) < 0 || fn(ctx, ci, cj + DZ[d]) < 0)) continue;
            int ni2 = nj * n + ni;
            float ng = S.g[c] + k * (d >= 4 ? 1.4142f : 1.0f);
            if (S.stamp[ni2] == S.cur && S.g[ni2] <= ng) continue;
            S.stamp[ni2] = S.cur;
            S.g[ni2] = ng;
            S.from[ni2] = (u8)d;
            float dx = (float)rv_iabs(ni - gi), dz = (float)rv_iabs(nj - gj);
            float h = (dx + dz) + (1.4142f - 2.0f) * rv_min(dx, dz);
            hpush(ni2, ng + h);
        }
    }
    /* walk back */
    int tmp[4096];
    int nt = 0;
    int c = best;
    while (nt < 4096) {
        tmp[nt++] = c;
        if (c == start) break;
        int d = S.from[c];
        if (d == 255) break;
        c = (c / n - DZ[d]) * n + (c % n - DX[d]);
    }
    int m = 0;
    for (int i = nt - 1; i >= 0 && m < cap; --i) out[m++] = tmp[i];
    return m;
}

/* ---- layout ---- */

struct Want {
    const char *type;
    float dmin, dmax;    /* from the anchor */
    float hpref;         /* -1 low .. 1 high */
    int anchor;          /* 0 parent, else docks */
};

float road_cost(const void *ctx, int i, int j)
{
    const World *w = (const World *)ctx;
    const float cs = 4.0f;
    float x = -w->T.half + (i + 0.5f) * cs, z = -w->T.half + (j + 0.5f) * cs;
    float h = w->T.height(x, z);
    if (h < 0.4f) return -1;
    float sl = w->T.slope(x, z);
    if (sl > 0.5f) return -1;
    float c = 1.0f + sl * 25.0f;
    int f = w->T.flags(x, z);
    if (f & TF_POND) return -1;
    if (f & TF_SITE) c += 6.0f;
    if (f & TF_PATH) c *= 0.5f;
    return c;
}

float nav_cost(const void *ctx, int i, int j)
{
    const World *w = (const World *)ctx;
    return w->nav[j * w->nav_n + i] ? -1.0f : 1.0f;
}

}  // namespace

/* within r of any building's solid parts on the island */
bool World::near_building(float x, float z, float r) const
{
    for (int b = 0; b < nbld; ++b) {
        const Building &B = bld[b];
        if (B.area != AREA_ISLAND) continue;
        if (dist2d(v3(x, 0, z), B.pos) > B.radius + r + 4.0f) continue;
        for (int k = B.col0; k < B.col1 && k < ncol; ++k) {
            const Collider &c = col[k];
            if (c.area != AREA_ISLAND) continue;
            float dx = x - c.x, dz = z - c.z;
            float d;
            if (c.kind == COL_CIRCLE) d = rv_sqrt(dx * dx + dz * dz) - c.hx;
            else {
                float lx = dx * c.c - dz * c.s, lz = dx * c.s + dz * c.c;
                float ex = rv_max(rv_fabs(lx) - c.hx, 0.0f), ez = rv_max(rv_fabs(lz) - c.hz, 0.0f);
                d = rv_sqrt(ex * ex + ez * ez);
            }
            if (d < r) return true;
        }
    }
    return false;
}

const int SHADE_FLAGS = RV_UNLIT | RV_BLEND | RV_TWOSIDED;

float ground_of_terrain(float x, float z, void *u) { return ((const Terrain *)u)->height(x, z); }

/* the season's plants among the year-round ones, chosen by the plant's own
 * seed so the scatter is otherwise the same in every season: bluebells,
 * foxgloves, lords-and-ladies or snowdrops among the woodland ferns,
 * toadstools under the trees in autumn, flowers in the grass */
static int season_plant(int k, int bio, u32 ps)
{
    float u = rv_hashf(rv_hash2(ps, 0x5ea5f1u));
    static const float WOOD[SEASON_COUNT] = { 0.45f, 0.2f, 0.12f, 0.12f };
    static const float SHROOM[SEASON_COUNT] = { 0.0f, 0.02f, 0.28f, 0.0f };
    static const float MEAD[SEASON_COUNT] = { 0.35f, 0.4f, 0.12f, 0.05f };
    int s = rv_clamp(g_season, 0, SEASON_COUNT - 1);
    if (k == P_FERN && bio == BIO_FOREST) {
        if (u < WOOD[s]) return P_WOODFLOWERS;
        if (u < WOOD[s] + SHROOM[s]) return P_TOADSTOOL;
    } else if (k == P_GRASS && (bio == BIO_GRASS || bio == BIO_MEADOW || bio == BIO_ROCK)) {
        float m = MEAD[s] * (bio == BIO_MEADOW ? 1.3f : bio == BIO_ROCK ? 0.6f : 1.0f);
        if (u < m) return P_FLOWERS;
        if (g_season == SEASON_AUTUMN && u < m + 0.04f) return P_TOADSTOOL;
    }
    return k;
}

/* soft shadows on the ground: under the trees, bushes, stones and other
 * outdoor props a chunk at a time; about each building's walls, and under
 * whatever solid parts of it stand outside its rooms (piers, yard walls, a
 * stone circle's stones, a wreck's timbers) */
void World::bake_shadows(const int *cnt)
{
    int nch = T.nch;
    float csz = T.CHUNK * T.cell;
    float lift = 0.05f + 0.04f * (float)(q.terrain_step - 1);
    chunk_shade = g_world.make<Group>(nch * nch);
    static MB sb;
    static bool sb_ok;
    if (!sb_ok) { sb.init(&g_perm, 30000, 90000); sb_ok = true; }
    int segs = q.detail >= 2 ? 10 : 6;
    if (q.detail >= 1) {
        for (int c = 0; c < nch * nch; ++c) {
            if (!cnt[c]) continue;
            int cx = c % nch, cz = c / nch;
            sb.reset();
            sb.m = M4::identity();
            for (int i = 0; i < props.n; ++i) {
                const PropInst &pi = props[i];
                if (pi.area != AREA_ISLAND) continue;
                int px = rv_clamp((int)((pi.pos.x + T.half) / csz), 0, nch - 1);
                int pz = rv_clamp((int)((pi.pos.z + T.half) / csz), 0, nch - 1);
                if (px != cx || pz != cz) continue;
                const PropInfo &in = prop_info(pi.kind);
                float h = in.height * pi.scale, r = in.radius * pi.scale;
                if (in.flags & PF_WALL) continue;
                if (T.height(pi.pos.x, pi.pos.z) < 0.05f) continue;      /* in the sea */
                if (in.flags & PF_TREE) {
                    float cr = rv_clampf(h * 0.3f, 1.0f, 3.2f);
                    /* bare boughs in winter cast a thin shade */
                    bool bare = g_season == SEASON_WINTER && prop_deciduous(pi.kind);
                    sb.blob(pi.pos, cr * (bare ? 0.7f : 1.0f), cr * (bare ? 0.63f : 0.9f), pi.yaw, bare ? 0.1f : 0.22f, segs + 2, ground_of_terrain, &T, lift);
                } else if (in.flags & PF_SEGMENT) {
                    sb.blob_rect(pi.pos, 1.0f * pi.scale, rv_max(r, 0.12f), pi.yaw, 0.45f, 0.24f, true, ground_of_terrain, &T, lift);
                } else if (in.flags & PF_PLANT) {
                    if (h < 0.5f) continue;
                    float br = rv_min(2.0f, rv_max(r, h * 0.45f) * 1.1f);
                    sb.blob(pi.pos, br, br, pi.yaw, 0.17f, segs, ground_of_terrain, &T, lift);
                } else {
                    if (h < 0.2f) continue;
                    float br = rv_max(r, 0.2f) * 1.3f;
                    sb.blob(pi.pos, br, br * 0.92f, pi.yaw, 0.28f, segs, ground_of_terrain, &T, lift);
                }
            }
            sb.finish(&chunk_shade[c]);
        }
    }
    /* the buildings' */
    for (int b = 0; b < nbld; ++b) {
        Building &B = bld[b];
        if (B.area != AREA_ISLAND || B.kind == BK_DOCK) continue;
        sb.reset();
        sb.m = M4::identity();
        M4 bm = M4::translate(B.pos.x, B.pos.y, B.pos.z) * M4::rot_y(B.yaw);
        for (int s = 0; s < B.nsec; ++s) {
            const Section &sc = B.sec[s];
            sb.blob_rect(bm.point(sc.c), sc.w * 0.5f, sc.d * 0.5f, B.yaw + sc.yaw, 1.1f, 0.34f, false, ground_of_terrain, &T, lift);
        }
        for (int k = B.col0; k < B.col1 && k < ncol; ++k) {
            const Collider &cl = col[k];
            if (cl.area != AREA_ISLAND || cl.off || cl.door >= 0 || cl.wall) continue;
            if (cl.hx > 12.0f || cl.hz > 12.0f) continue;
            float gy = T.height(cl.x, cl.z);
            if (gy < 0.05f || cl.y0 > gy + 1.0f || cl.y1 < gy + 0.15f) continue;
            /* inside a room: the walls' shadow already lies there */
            bool in_room = false;
            for (int s = 0; s < B.nsec && !in_room; ++s) {
                const Section &sc = B.sec[s];
                V3 sp = bm.point(sc.c);
                float an = B.yaw + sc.yaw, co = rv_cos(an), si = rv_sin(an);
                float dx = cl.x - sp.x, dz = cl.z - sp.z;
                float lx = dx * co - dz * si, lz = dx * si + dz * co;
                in_room = rv_fabs(lx) < sc.w * 0.5f + 0.4f && rv_fabs(lz) < sc.d * 0.5f + 0.4f;
            }
            if (in_room) continue;
            V3 cp = v3(cl.x, gy, cl.z);
            if (cl.kind == COL_CIRCLE)
                sb.blob(cp, cl.hx * 1.35f + 0.15f, cl.hx * 1.3f + 0.15f, 0, 0.3f, segs, ground_of_terrain, &T, lift);
            else
                sb.blob_rect(cp, cl.hx, cl.hz, rv_atan2(cl.s, cl.c), rv_clampf(rv_min(cl.hx, cl.hz) + 0.25f, 0.3f, 0.8f), 0.3f,
                             true, ground_of_terrain, &T, lift);
        }
        sb.finish(&B.shade_out);
    }
}

void World::generate(u32 sd, float radius, float hmax, const char *const *types, int ntypes,
                     const char *flora_list, const Quality &qq, Rng &names)
{
    (void)names;
    seed = sd;
    q = qq;
    flora = flora_list;
    sea_y = 0;
    nplace = nbld = ndoor = nhs = nfloor = nlight = nway = nmirror = 0;
    ncol = 0;
    col = g_world.make<Collider>(MAX_COLLIDERS);
    props.init(&g_world, 4096);
    surfs.init(&g_world, 256);
    path_pts.init(&g_world, 64);
    S.n = 0;
    Rng r;
    r.seed(sd, "layout");
    T.generate(sd, radius, hmax);
    narea = 1;
    rv_memset(&area[0], 0, sizeof(Area));
    area[0].kind = AK_ISLAND;
    area[0].place = -1;
    area[0].exit_hs = -1;

    for (int i = 0; i < ntypes && nplace < MAX_PLACES; ++i) {
        Place &p = place[nplace++];
        rv_memset(&p, 0, sizeof p);
        p.type = types[i];
        p.rec = db_rec("place", types[i]);
        if (style.american) {
            /* what the New World has in a castle's or an abbey's place */
            char alt[48];
            alt[0] = 0;
            rv_strcat(alt, types[i], sizeof alt);
            rv_strcat(alt, ".america", sizeof alt);
            const Rec *am = db_rec("place", alt);
            if (am) p.rec = am;
        }
        p.building = -1;
        p.area = -1;
        p.parent = -1;
    }
    /* who belongs near whom */
    for (int i = 0; i < nplace; ++i) {
        Place &p = place[i];
        const char *par[8] = {0};
        if (rv_streq(p.type, "crypt")) {
            par[0] = "church"; par[1] = "mausoleum"; par[2] = "chapel"; par[3] = "ruined_church";
            par[4] = "abbey"; par[5] = "castle"; par[6] = "cemetery";
        } else if (rv_streq(p.type, "mausoleum")) par[0] = "cemetery";
        else if (rv_streq(p.type, "cemetery")) { par[0] = "church"; par[1] = "chapel"; par[2] = "ruined_church"; par[3] = "abbey"; }
        else if (rv_streq(p.type, "boathouse")) par[0] = "docks";
        else if (rv_streq(p.type, "inn") || rv_streq(p.type, "cottage") || rv_streq(p.type, "well")) par[0] = "village";
        else if (rv_streq(p.type, "garden") || rv_streq(p.type, "orangery") || rv_streq(p.type, "folly")) par[0] = "mansion";
        else if (rv_streq(p.type, "fisher_hut")) par[0] = "pond";
        else if (rv_streq(p.type, "village")) par[0] = "docks";
        for (int k = 0; k < 8 && par[k]; ++k) {
            int j = find_place(par[k]);
            if (j >= 0 && j != i) { p.parent = (short)j; break; }
        }
    }
    /* place the most constrained first */
    static const char *const order[] = {
        "docks", "pond", "village", "church", "chapel", "cemetery", "mausoleum", "mansion", "garden", "orangery",
        "folly", "lighthouse", "castle", "boathouse", "inn", "cottage", "well", "abbey", "ruined_church",
        "stone_circle", "witch_hut", "cave", "shipwreck", "fisher_hut", "hermitage", "windmill", "crypt"
    };
    int done[MAX_PLACES];
    rv_memset(done, 0, sizeof done);
    int seq[MAX_PLACES], nseq = 0;
    for (int o = 0; o < RV_COUNT(order); ++o)
        for (int i = 0; i < nplace; ++i)
            if (!done[i] && rv_streq(place[i].type, order[o])) { seq[nseq++] = i; done[i] = 1; }
    for (int i = 0; i < nplace; ++i)
        if (!done[i]) seq[nseq++] = i;

    int docks = find_place("docks");
    for (int si = 0; si < nseq; ++si) {
        int pi = seq[si];
        Place &p = place[pi];
        int bk = build_kind_for(p.type);
        float fw = 6, fd = 6;
        float fr = bk >= 0 ? build_footprint(bk, &fw, &fd) : 8.0f;
        /* a crypt beneath a building has no ground of its own */
        if (rv_streq(p.type, "crypt") && p.parent >= 0) {
            int pk = build_kind_for(place[p.parent].type);
            if (pk != BK_CEMETERY && place[p.parent].placed) {
                p.pos = place[p.parent].pos;
                p.yaw = place[p.parent].yaw;
                p.r = 0;
                p.placed = true;
                continue;
            }
        }
        const char *t = p.type;
        int anchor = p.parent >= 0 && place[p.parent].placed ? p.parent : docks >= 0 && place[docks].placed ? docks : -1;
        float dmin = 0, dmax = 1e9f, hpref = 0;
        bool shore = false, beach = false;
        float min_sd = fr + 6;
        if (rv_streq(t, "village")) { dmin = 45; dmax = 100; hpref = -0.3f; }
        else if (p.parent >= 0 && (rv_streq(t, "inn") || rv_streq(t, "cottage") || rv_streq(t, "well"))) { dmin = 14; dmax = 42; }
        else if (rv_streq(t, "church") || rv_streq(t, "chapel")) { dmin = 40; dmax = 110; hpref = 0.2f; }
        else if (rv_streq(t, "cemetery")) { dmin = 24; dmax = 36; }
        else if (rv_streq(t, "mausoleum")) { dmin = 18; dmax = 28; }
        else if (rv_streq(t, "crypt")) { dmin = 14; dmax = 26; }
        else if (rv_streq(t, "mansion")) { dmin = 120; dmax = 400; hpref = 1.0f; }
        else if (rv_streq(t, "garden")) { dmin = 24; dmax = 34; }
        else if (rv_streq(t, "orangery")) { dmin = 22; dmax = 32; }
        else if (rv_streq(t, "folly")) { dmin = 45; dmax = 90; hpref = 0.6f; }
        else if (rv_streq(t, "lighthouse")) { dmin = 80; dmax = 1e9f; hpref = 0.4f; min_sd = 6; }
        else if (rv_streq(t, "castle")) { dmin = 100; dmax = 1e9f; hpref = 1.5f; }
        else if (rv_streq(t, "boathouse")) { dmin = 10; dmax = 26; shore = true; }
        else if (rv_streq(t, "shipwreck")) { dmin = 60; dmax = 1e9f; beach = true; }
        else if (rv_streq(t, "fisher_hut") && p.parent >= 0) { dmin = 8; dmax = 22; }
        else if (rv_streq(t, "pond")) { dmin = 60; dmax = 220; hpref = -0.2f; min_sd = 30; }
        else if (rv_streq(t, "witch_hut") || rv_streq(t, "hermitage")) { dmin = 140; dmax = 1e9f; }
        else if (rv_streq(t, "abbey") || rv_streq(t, "ruined_church") || rv_streq(t, "stone_circle")) { dmin = 110; dmax = 1e9f; hpref = 0.5f; }
        else if (rv_streq(t, "windmill")) { dmin = 60; dmax = 170; hpref = 0.8f; }
        else if (rv_streq(t, "beach")) { dmin = 40; dmax = 1e9f; beach = true; }
        else if (rv_streq(t, "cliffs")) { dmin = 60; dmax = 1e9f; min_sd = 2; }
        else if (rv_streq(t, "hill")) { dmin = 50; dmax = 1e9f; hpref = 2.0f; }
        else if (rv_streq(t, "orchard")) { dmin = 30; dmax = 100; hpref = -0.2f; }
        else { dmin = 40; dmax = 260; }
        bool docks_t = rv_streq(t, "docks");
        bool cave_t = rv_streq(t, "cave");
        float best = -1e30f;
        V3 bp = v3(0, 0, 0);
        float byaw = 0;
        for (int c = 0; c < 700; ++c) {
            float a = r.f(0, RV_TAU), rr = rv_sqrt(r.f()) * T.radius * (T.form == TERRAIN_LONG ? 1.5f : 1.2f);
            float x = rv_cos(a) * rr, z = rv_sin(a) * rr;
            float h = T.height(x, z);
            if (h < 0.15f) continue;
            float sc = r.f() * 2.0f;   /* a little chance in the choice */
            float yaw = 0;
            V3 nn = T.normal(x, z);
            V3 down = norm(v3(nn.x, 0, nn.z) + v3(1e-4f, 0, 0));
            if (docks_t || shore) {
                if (h > 1.6f) continue;
                V3 sea1 = v3(x, 0, z) + down * 12.0f, sea2 = v3(x, 0, z) + down * 24.0f, land = v3(x, 0, z) - down * 8.0f;
                if (T.height(sea1.x, sea1.z) > -1.0f || T.height(sea2.x, sea2.z) > -2.0f || T.height(land.x, land.z) < 0.8f) continue;
                float da = rv_fabs(rv_wrap_angle(rv_atan2(z, x) - T.cliff_ang)) / T.cliff_w;
                if (da < 1.2f) continue;
                yaw = rv_atan2(down.x, down.z);
                sc += 10.0f - T.slope(x, z) * 20;
            } else if (beach) {
                if (h > 1.2f) continue;
                int bio = T.biome(x, z);
                if (bio != BIO_SAND && bio != BIO_SHINGLE) continue;
                yaw = rv_atan2(down.z, -down.x);
                sc += 5.0f;
            } else if (cave_t) {
                float sl = T.slope(x, z);
                if (sl < 0.18f || sl > 0.6f) continue;
                if (T.shore_dist(x, z) < 6) continue;
                yaw = rv_atan2(down.x, down.z);
                sc += sl * 20 + h / hmax * 6;
            } else {
                float sdist = T.shore_dist(x, z);
                if (sdist < min_sd) continue;
                if (rv_streq(t, "cliffs")) {
                    float da = rv_fabs(rv_wrap_angle(rv_atan2(z, x) - T.cliff_ang)) / T.cliff_w;
                    if (da > 0.8f || sdist > 14) continue;
                    sc += 10;
                    yaw = rv_atan2(-down.x, -down.z);
                }
                if (rv_streq(t, "lighthouse")) {
                    if (sdist > 30) continue;
                    float da = rv_fabs(rv_wrap_angle(rv_atan2(z, x) - T.cliff_ang)) / T.cliff_w;
                    sc += da < 1.0f ? 12 : 0;
                }
                /* flat enough for its footprint */
                float lo = 1e9f, hi = -1e9f;
                for (int k = 0; k < 9; ++k) {
                    float sx = x + ((k % 3) - 1) * fr * 0.7f, sz = z + ((k / 3) - 1) * fr * 0.7f;
                    float hh = T.height(sx, sz);
                    if (hh < 0.3f) { lo = -1e9f; break; }
                    lo = rv_min(lo, hh); hi = rv_max(hi, hh);
                }
                if (lo < -1e8f) continue;
                if (bk >= 0) sc -= (hi - lo) * 2.5f;
                if (hi - lo > fr * 0.9f + 3) continue;
                int bio = T.biome(x, z);
                if (rv_streq(t, "woods") || rv_streq(t, "fairy_circle")) sc += bio == BIO_FOREST ? 12 : bio == BIO_MEADOW ? 4 : 0;
                if (rv_streq(t, "marsh") || rv_streq(t, "witch_hut")) sc += bio == BIO_MARSH ? 12 : bio == BIO_FOREST ? 5 : 0;
                if (rv_streq(t, "stone_circle")) sc += bio == BIO_HEATH ? 10 : 0;
                if (T.flags(x, z) & (TF_SITE | TF_POND)) continue;
            }
            sc += hpref * (h / hmax) * 25.0f;
            /* keep apart from the others */
            bool clash = false;
            for (int o = 0; o < nplace; ++o) {
                const Place &q2 = place[o];
                if (!q2.placed || o == pi || q2.r <= 0) continue;
                float d2 = dist2d(v3(x, 0, z), q2.pos);
                float margin = (q2.parent == pi || p.parent == o) ? 3.0f : 8.0f;
                if (d2 < fr + q2.r + margin) { clash = true; break; }
                if (d2 < fr + q2.r + 30) sc -= 2;
            }
            if (clash) continue;
            {
                /* fill the gaps: a place with no fixed neighbour leans
                 * toward open ground, and a beach toward company (it may be
                 * where the player lands) */
                float nd = 1e9f;
                int near = 0;
                for (int o = 0; o < nplace; ++o) {
                    if (!place[o].placed || o == pi) continue;
                    float d2 = dist2d(v3(x, 0, z), place[o].pos);
                    nd = rv_min(nd, d2);
                    if (d2 < 80.0f) ++near;
                }
                if (beach && rv_streq(t, "beach")) sc += rv_min(near, 4) * 2.0f;
                else if (p.parent < 0 && !docks_t && nd < 1e8f) sc += rv_clampf(nd - 35.0f, 0, 45.0f) * 0.1f;
            }
            if (anchor >= 0 && !docks_t) {
                float d2 = dist2d(v3(x, 0, z), place[anchor].pos);
                if (d2 < dmin) sc -= (dmin - d2) * 1.5f;
                if (d2 > dmax) sc -= (d2 - dmax) * 1.0f;
            }
            if (sc > best) { best = sc; bp = v3(x, h, z); byaw = yaw; }
        }
        if (best < -1e29f) {
            rv_log("layout: no room for %s", t);
            continue;
        }
        p.pos = bp;
        p.placed = true;
        p.r = fr;
        /* face the anchor, or keep what the coast decided */
        if (!docks_t && !shore && !beach && !cave_t && !rv_streq(t, "cliffs")) {
            int face = anchor >= 0 ? anchor : -1;
            if (rv_streq(t, "cottage") || rv_streq(t, "inn") || rv_streq(t, "well")) face = p.parent;
            if (face >= 0) {
                V3 d = place[face].pos - bp;
                byaw = rv_atan2(d.x, d.z);
            } else {
                byaw = rv_atan2(-bp.x, -bp.z);
            }
            /* square to the world a little more often than not */
            byaw = rv_floor(byaw / (RV_PI * 0.125f) + 0.5f) * RV_PI * 0.125f;
        }
        p.yaw = byaw;
        if (rv_streq(t, "pond")) {
            T.carve_pond(bp.x, bp.z, r.f(9.0f, 14.0f));
            p.pos.y = T.pond_y;
            p.r = T.pond_r * 1.5f;
            T.set_flag(bp.x, bp.z, T.pond_r * 1.3f, TF_NOTREE);
            continue;
        }
        if (bk >= 0 && bk != BK_DOCK && bk != BK_SHIPWRECK && bk != BK_CAVE_MOUTH) {
            float ys = 0;
            int ns = 0;
            for (int k = 0; k < 9; ++k) {
                float sx = bp.x + ((k % 3) - 1) * fw * 0.4f, sz = bp.z + ((k / 3) - 1) * fd * 0.4f;
                ys += T.height(sx, sz);
                ++ns;
            }
            ys /= ns;
            int bio = (bk == BK_CEMETERY || bk == BK_GARDEN || bk == BK_CASTLE || bk == BK_STONE_CIRCLE ||
                       bk == BK_FAIRY_CIRCLE || bk == BK_ABBEY || bk == BK_RUINED_CHURCH) ? BIO_GRASS : BIO_YARD;
            if (bk == BK_STONE_CIRCLE) bio = BIO_HEATH;
            T.flatten_rect(v3(bp.x, 0, bp.z), fw + 2, fd + 2, byaw, 9.0f, ys, bio);
            p.pos.y = ys;
        } else if (bk == BK_DOCK) {
            T.set_flag(bp.x, bp.z, 6, TF_NOTREE);
        } else if (bk == BK_CAVE_MOUTH) {
            T.set_flag(bp.x, bp.z, 7, TF_NOTREE);
            p.pos.y = T.height(bp.x, bp.z) - 0.3f;
        } else {
            T.set_flag(bp.x, bp.z, fr, TF_NOTREE);
        }
    }

    /* roads between the places: a tree spanning them, and a couple more */
    search_init((int)(T.half * 2.0f) + 2);
    {
        int ids[MAX_PLACES], n = 0;
        for (int i = 0; i < nplace; ++i)
            if (place[i].placed && place[i].r > 0) ids[n++] = i;
        bool in[MAX_PLACES];
        rv_memset(in, 0, sizeof in);
        int edges[MAX_PLACES * 2][2], ne = 0;
        if (n > 0) in[0] = true;
        for (int k = 1; k < n; ++k) {
            float bd = 1e30f;
            int ba = -1, bb = -1;
            for (int a = 0; a < n; ++a) {
                if (!in[a]) continue;
                for (int b = 0; b < n; ++b) {
                    if (in[b]) continue;
                    float d = dist2d(place[ids[a]].pos, place[ids[b]].pos);
                    if (d < bd) { bd = d; ba = a; bb = b; }
                }
            }
            if (bb < 0) break;
            in[bb] = true;
            edges[ne][0] = ids[ba];
            edges[ne][1] = ids[bb];
            ++ne;
        }
        for (int k = 0; k < 2 && n > 3; ++k) {
            int a = ids[r.below(n)], b = ids[r.below(n)];
            if (a != b) { edges[ne][0] = a; edges[ne][1] = b; ++ne; }
        }
        const float cs = 4.0f;
        int gn2 = (int)(T.half * 2.0f / cs);
        int *way = g_frame.make<int>(2048);
        for (int e = 0; e < ne; ++e) {
            V3 a = place[edges[e][0]].entry, b = place[edges[e][1]].entry;
            if (len(a) < 0.001f) a = place[edges[e][0]].pos;
            if (len(b) < 0.001f) b = place[edges[e][1]].pos;
            /* the entries are set when the buildings are built; until then, the fronts */
            a = place[edges[e][0]].pos + v3(rv_sin(place[edges[e][0]].yaw), 0, rv_cos(place[edges[e][0]].yaw)) * (place[edges[e][0]].r * 0.6f + 2.0f);
            b = place[edges[e][1]].pos + v3(rv_sin(place[edges[e][1]].yaw), 0, rv_cos(place[edges[e][1]].yaw)) * (place[edges[e][1]].r * 0.6f + 2.0f);
            int ai = rv_clamp((int)((a.x + T.half) / cs), 0, gn2 - 1), aj = rv_clamp((int)((a.z + T.half) / cs), 0, gn2 - 1);
            int bi2 = rv_clamp((int)((b.x + T.half) / cs), 0, gn2 - 1), bj = rv_clamp((int)((b.z + T.half) / cs), 0, gn2 - 1);
            int nw = astar(gn2, road_cost, this, ai, aj, bi2, bj, way, 2048, 60000);
            V3 prev = a;
            for (int k = 0; k <= nw; ++k) {
                V3 pt;
                if (k < nw) pt = v3(-T.half + (way[k] % gn2 + 0.5f) * cs, 0, -T.half + (way[k] / gn2 + 0.5f) * cs);
                else pt = b;
                float d = dist2d(prev, pt);
                int steps = (int)(d / 1.0f) + 1;
                for (int s2 = 0; s2 <= steps; ++s2) {
                    V3 m = lerp(prev, pt, (float)s2 / steps);
                    if (T.height(m.x, m.z) > 0.3f) T.paint(m.x, m.z, 1.35f, BIO_PATH, TF_PATH | TF_NOTREE);
                }
                prev = pt;
            }
        }
    }

    /* the buildings, then what is underground */
    Rng br;
    br.seed(sd, "buildings");
    for (int i = 0; i < nplace; ++i)
        if (place[i].placed) build_place(*this, i, br);
    build_areas(*this, br);

    /* the pond and the sea's edge stop walkers */
    if (T.has_pond) add_circle(v3(T.pond_x, T.pond_y, T.pond_z), T.pond_r * 0.9f, T.pond_y - 5, T.pond_y + 5, AREA_ISLAND);

    /* colliders by cell, for laying the story out; the trees and plants
     * grow after it, in finish() */
    build_grid();
}

/* The last of making an island, once the story has laid out its things and
 * its people. The trees and plants grow now, as thickly as the quality asks
 * (how thickly is a setting, changed in the middle of a game), so nothing
 * the story did stepped round them and it is the same story at every
 * quality; they keep off where it put things and people instead. Then the
 * island is baked to be drawn and walked. */
void World::finish(const V3 *keep, int nkeep)
{
    /* where no tree or stone may stand: on a hotspot out of doors (a thing
     * lying in the open, a grave, a well) or a spot kept for someone (where
     * the player wakes, where each person lives) */
    int nk = 0;
    float *kx = g_frame.make<float>(nhs + nkeep + 1), *kz = g_frame.make<float>(nhs + nkeep + 1), *kr = g_frame.make<float>(nhs + nkeep + 1);
    for (int i = 0; i < nhs; ++i)
        if (hs[i].area == AREA_ISLAND && hs[i].building < 0) { kx[nk] = hs[i].pos.x; kz[nk] = hs[i].pos.z; kr[nk] = hs[i].r; ++nk; }
    for (int i = 0; i < nkeep; ++i) { kx[nk] = keep[i].x; kz[nk] = keep[i].z; kr[nk] = 0.45f; ++nk; }

    /* trees and plants */
    {
        Rng fr2;
        fr2.seed(seed, "flora");
        int trees[16], nt = 0, shrubs[16], ns = 0;
        const char *fl = flora ? flora : "oak birch hawthorn gorse heather fern";
        char word[32];
        for (int k = 0; rv_word(fl, k, word, sizeof word); ++k) {
            int pk = prop_by_name(word);
            if (pk < 0) continue;
            if (prop_info(pk).flags & PF_TREE) { if (nt < 16) trees[nt++] = pk; }
            else if (ns < 16) shrubs[ns++] = pk;
        }
        if (!nt) { trees[nt++] = P_OAK; trees[nt++] = P_BIRCH; }
        if (!ns) { shrubs[ns++] = P_FERN; shrubs[ns++] = P_BUSH; }
        float sp = 4.6f / rv_sqrt(rv_clampf(q.flora, 0.15f, 2.0f));
        for (float z = -T.half; z < T.half; z += sp)
            for (float x = -T.half; x < T.half; x += sp) {
                float px = x + fr2.f(-0.45f, 0.45f) * sp, pz = z + fr2.f(-0.45f, 0.45f) * sp;
                float roll = fr2.f();
                float sc = fr2.f(0.8f, 1.25f);
                float yaw = fr2.f(0, RV_TAU);
                u32 ps = fr2.next();
                if (!T.inside(px, pz)) continue;
                float h = T.height(px, pz);
                if (h < 1.0f) continue;
                int f = T.flags(px, pz);
                if (f & (TF_NOTREE | TF_SITE | TF_PATH | TF_POND)) continue;
                int bio = T.biome(px, pz);
                int k = -1;
                switch (bio) {
                case BIO_FOREST:
                    if (roll < 0.50f) k = trees[ps % nt];
                    else if (roll < 0.66f) k = P_FERN;
                    else if (roll < 0.72f) k = P_BRAMBLE;
                    else if (roll < 0.735f) k = P_DEAD_TREE;
                    break;
                case BIO_GRASS:
                    if (roll < 0.05f) k = trees[ps % nt];
                    else if (roll < 0.10f) k = shrubs[ps % ns];
                    else if (roll < 0.22f) k = P_GRASS;
                    else if (roll < 0.235f) k = P_ROCK;
                    break;
                case BIO_MEADOW:
                    if (roll < 0.22f) k = P_GRASS;
                    else if (roll < 0.25f) k = P_HAWTHORN;
                    else if (roll < 0.27f) k = P_BUSH;
                    break;
                case BIO_HEATH:
                    if (roll < 0.28f) k = P_HEATHER;
                    else if (roll < 0.44f) k = P_GORSE;
                    else if (roll < 0.47f) k = trees[ps % nt];
                    else if (roll < 0.49f) k = P_HAWTHORN;
                    else if (roll < 0.505f) k = P_ROCK;
                    break;
                case BIO_MARSH:
                    if (roll < 0.42f) k = P_REED;
                    else if (roll < 0.46f) k = P_WILLOW;
                    else if (roll < 0.48f) k = P_DEAD_TREE;
                    break;
                case BIO_ROCK:
                    /* rough pasture with stone showing through: now and
                     * then a rock, very seldom a boulder */
                    if (roll < 0.025f) k = P_ROCK;
                    else if (roll < 0.03f) k = P_BOULDER;
                    else if (roll < 0.22f) k = P_GRASS;
                    else if (roll < 0.27f) k = P_GORSE;
                    else if (roll < 0.31f) k = P_HEATHER;
                    else if (roll < 0.325f) k = P_HAWTHORN;
                    break;
                case BIO_SHINGLE:
                    if (roll < 0.04f) k = P_PEBBLES;
                    break;
                default: break;
                }
                if (k < 0) continue;
                k = season_plant(k, bio, ps);
                const PropInfo &pi = prop_info(k);
                /* a tree's crown clear of every wall, a bush clear of the door */
                if (near_building(px, pz, (pi.flags & PF_TREE) ? 2.6f * sc : 0.9f * sc)) continue;
                /* and nothing in the way where a thing lies or someone stands */
                if (pi.flags & PF_BLOCK) {
                    bool on = false;
                    for (int c = 0; c < nk && !on; ++c) {
                        float dx = px - kx[c], dz = pz - kz[c], rr = kr[c] + pi.radius * sc + 0.35f;
                        on = dx * dx + dz * dz < rr * rr;
                    }
                    if (on) continue;
                }
                add_prop(k, v3(px, h - 0.05f, pz), yaw, sc, AREA_ISLAND, ps);
                if (pi.flags & PF_BLOCK) add_circle(v3(px, h, pz), pi.radius * sc, h - 1, h + pi.height * sc, AREA_ISLAND);
            }
    }

    /* leaves fallen under the broad-leaved trees, in autumn and winter */
    if (g_season == SEASON_AUTUMN || g_season == SEASON_WINTER)
        for (int i = 0; i < props.n; ++i) {
            const PropInst &pi = props[i];
            if (pi.area != AREA_ISLAND || !prop_deciduous(pi.kind)) continue;
            float cr = rv_clampf(prop_info(pi.kind).height * pi.scale * 0.3f, 1.0f, 3.2f);
            float a = g_season == SEASON_AUTUMN ? 0.45f + 0.4f * rv_hashf(rv_hash2(pi.seed, 0x1ea5u)) : 0.3f;
            T.drop_leaves(pi.pos.x, pi.pos.z, cr * 1.7f, a);
        }

    T.build_meshes(q.terrain_step, q.terrain_step * 2);

    /* bake the flora and outdoor props a chunk at a time */
    {
        int nch = T.nch;
        chunk_props = g_world.make<Group>(nch * nch);
        float csz = T.CHUNK * T.cell;
        int *cnt = g_frame.make<int>(nch * nch + 1);
        for (int i = 0; i < props.n; ++i) {
            if (props[i].area != AREA_ISLAND) continue;
            int cx = rv_clamp((int)((props[i].pos.x + T.half) / csz), 0, nch - 1);
            int cz = rv_clamp((int)((props[i].pos.z + T.half) / csz), 0, nch - 1);
            cnt[cz * nch + cx]++;
        }
        static MB pb;
        static bool pb_ok;
        if (!pb_ok) { pb.init(&g_perm, 60000, 180000); pb_ok = true; }
        for (int c = 0; c < nch * nch; ++c) {
            if (!cnt[c]) continue;
            int cx = c % nch, cz = c / nch;
            pb.reset();
            pb.detail = q.detail;
            pb.snow = g_snow;
            for (int i = 0; i < props.n; ++i) {
                const PropInst &pi = props[i];
                if (pi.area != AREA_ISLAND) continue;
                int px = rv_clamp((int)((pi.pos.x + T.half) / csz), 0, nch - 1);
                int pz = rv_clamp((int)((pi.pos.z + T.half) / csz), 0, nch - 1);
                if (px != cx || pz != cz) continue;
                pb.push();
                pb.translate(pi.pos);
                pb.rotate_y(pi.yaw);
                pb.c = ::col(1, 1, 1, 1);
                pb.expo = 255;
                pb.jitter = 0;
                prop_build(pb, pi.kind, pi.seed, pi.scale);
                pb.pop();
            }
            pb.finish(&chunk_props[c]);
        }
        bake_shadows(cnt);
    }

    /* the colliders again, with the plants', and the walking grid */
    build_grid();
    build_nav();
    rv_log("world: %d places, %d buildings, %d hotspots, %d colliders, %d props, %d lights, %d mirrors",
           nplace, nbld, nhs, ncol, props.n, nlight, nmirror);
}

/* look things up by cell */
void World::build_grid()
{
    gcell = 8.0f;
    gn = (int)(T.half * 2.0f / gcell) + 1;
    gstart = g_world.make<int>(gn * gn + 1);
    int *cnt = g_frame.make<int>(gn * gn);
    int total = 0;
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i < ncol; ++i) {
            const Collider &k = col[i];
            if (k.area != AREA_ISLAND) continue;
            float ext = (k.kind == COL_CIRCLE ? k.hx : rv_sqrt(k.hx * k.hx + k.hz * k.hz)) + 0.7f;   /* a walker's width, so its own cell sees it */
            int i0 = rv_clamp((int)((k.x - ext + T.half) / gcell), 0, gn - 1), i1 = rv_clamp((int)((k.x + ext + T.half) / gcell), 0, gn - 1);
            int j0 = rv_clamp((int)((k.z - ext + T.half) / gcell), 0, gn - 1), j1 = rv_clamp((int)((k.z + ext + T.half) / gcell), 0, gn - 1);
            for (int j = j0; j <= j1; ++j)
                for (int ii = i0; ii <= i1; ++ii) {
                    int c = j * gn + ii;
                    if (pass == 0) ++total;
                    else glist[gstart[c] + cnt[c]++] = i;
                }
        }
        if (pass == 0) {
            glist = g_world.make<int>(total + 1);
            /* counts again, as starts */
            rv_memset(cnt, 0, sizeof(int) * gn * gn);
            for (int i = 0; i < ncol; ++i) {
                const Collider &k = col[i];
                if (k.area != AREA_ISLAND) continue;
                float ext = (k.kind == COL_CIRCLE ? k.hx : rv_sqrt(k.hx * k.hx + k.hz * k.hz)) + 0.7f;   /* a walker's width, so its own cell sees it */
                int i0 = rv_clamp((int)((k.x - ext + T.half) / gcell), 0, gn - 1), i1 = rv_clamp((int)((k.x + ext + T.half) / gcell), 0, gn - 1);
                int j0 = rv_clamp((int)((k.z - ext + T.half) / gcell), 0, gn - 1), j1 = rv_clamp((int)((k.z + ext + T.half) / gcell), 0, gn - 1);
                for (int j = j0; j <= j1; ++j)
                    for (int ii = i0; ii <= i1; ++ii) cnt[j * gn + ii]++;
            }
            gstart[0] = 0;
            for (int c = 0; c < gn * gn; ++c) gstart[c + 1] = gstart[c] + cnt[c];
            rv_memset(cnt, 0, sizeof(int) * gn * gn);
        }
    }
}

/* the walking grid: a byte a metre, set where a walker cannot stand */
void World::build_nav()
{
    nav_half = T.half;
    nav_n = (int)(T.half * 2.0f);
    nav = g_world.make<u8>(nav_n * nav_n);
    for (int j = 0; j < nav_n; ++j)
        for (int i = 0; i < nav_n; ++i) {
            float x = -nav_half + i + 0.5f, z = -nav_half + j + 0.5f;
            float h = T.height(x, z);
            u8 b = 0;
            if (h < -0.7f) b = 1;
            else if (T.slope(x, z) > 0.42f) b = 1;
            nav[j * nav_n + i] = b;
        }
    for (int f = 0; f < nfloor; ++f) {
        const Floor &fl = floor[f];
        if (fl.area != AREA_ISLAND) continue;
        float ext = rv_sqrt(fl.hx * fl.hx + fl.hz * fl.hz);
        for (float z = fl.z - ext; z <= fl.z + ext; z += 0.5f)
            for (float x = fl.x - ext; x <= fl.x + ext; x += 0.5f) {
                float dx = x - fl.x, dz = z - fl.z;
                float lx = dx * fl.c - dz * fl.s, lz = dx * fl.s + dz * fl.c;
                if (rv_fabs(lx) > fl.hx || rv_fabs(lz) > fl.hz) continue;
                int i = (int)(x + nav_half), j = (int)(z + nav_half);
                if (i >= 0 && j >= 0 && i < nav_n && j < nav_n) nav[j * nav_n + i] = 0;
            }
    }
    const float wr = 0.32f;
    for (int c = 0; c < ncol; ++c) {
        const Collider &k = col[c];
        if (k.area != AREA_ISLAND || k.door >= 0) continue;
        if (k.y1 - k.y0 < 0.3f) continue;
        /* an upper storey's walls and rails stand over the ground's way */
        if (k.y0 > T.height(k.x, k.z) + 1.0f) continue;
        float ext = (k.kind == COL_CIRCLE ? k.hx : rv_sqrt(k.hx * k.hx + k.hz * k.hz)) + wr + 1;
        int i0 = rv_max(0, (int)(k.x - ext + nav_half)), i1 = rv_min(nav_n - 1, (int)(k.x + ext + nav_half));
        int j0 = rv_max(0, (int)(k.z - ext + nav_half)), j1 = rv_min(nav_n - 1, (int)(k.z + ext + nav_half));
        for (int j = j0; j <= j1; ++j)
            for (int i = i0; i <= i1; ++i) {
                float x = -nav_half + i + 0.5f, z = -nav_half + j + 0.5f;
                float dx = x - k.x, dz = z - k.z;
                bool hit;
                if (k.kind == COL_CIRCLE) hit = dx * dx + dz * dz < (k.hx + wr) * (k.hx + wr);
                else {
                    /* a thin wall (an inner wall, a rail) still blocks a
                     * whole row of cells: the cells are a metre apart */
                    float lx = dx * k.c - dz * k.s, lz = dx * k.s + dz * k.c;
                    hit = rv_fabs(lx) < rv_max(k.hx + wr, 0.6f) && rv_fabs(lz) < rv_max(k.hz + wr, 0.6f);
                }
                if (hit) nav[j * nav_n + i] = 1;
            }
    }
    /* doorways stay open along their middles, whatever the walls round
     * them did to the grid; diagonal steps get a side cell so the way is
     * walkable edge to edge */
    for (int w2 = 0; w2 < nway; ++w2) {
        const Doorway &dw = way[w2];
        if (dw.area != AREA_ISLAND) continue;
        if (dw.c.y > T.height(dw.c.x, dw.c.z) + 1.5f) continue;
        int pi = -1, pj = -1;
        for (float t = -2.2f; t <= 2.2f; t += 0.1f) {
            float x = dw.c.x + dw.n.x * t, z = dw.c.z + dw.n.z * t;
            int i = (int)(x + nav_half), j = (int)(z + nav_half);
            if (i < 0 || j < 0 || i >= nav_n || j >= nav_n) continue;
            nav[j * nav_n + i] = 0;
            if (pi >= 0 && i != pi && j != pj) { nav[pj * nav_n + i] = 0; nav[j * nav_n + pi] = 0; }
            pi = i; pj = j;
        }
    }
    search_init(nav_n);
}

/* ---- queries ---- */

float World::ground(V3 p, int ar, bool *on_floor) const
{
    float g = ar == AREA_ISLAND ? T.height(p.x, p.z) : area[ar].floor_y;
    bool fl = false;
    for (int i = 0; i < nfloor; ++i) {
        const Floor &f = floor[i];
        if (f.area != ar) continue;
        float dx = p.x - f.x, dz = p.z - f.z;
        float lx = dx * f.c - dz * f.s, lz = dx * f.s + dz * f.c;
        if (rv_fabs(lx) > f.hx + 0.05f || rv_fabs(lz) > f.hz + 0.05f) continue;
        if (f.y > p.y + 0.55f) continue;
        if (f.y > g - 0.01f) { g = f.y; fl = true; }
    }
    if (on_floor) *on_floor = fl;
    return g;
}

bool World::deep_water(V3 p, int ar) const
{
    if (ar != AREA_ISLAND) return false;
    bool fl;
    float g = ground(p, ar, &fl);
    if (fl) return false;
    return g < -0.9f && !(T.flags(p.x, p.z) & TF_POND);
}

namespace {

bool push_out(const Collider &k, V3 *p, float r)
{
    float dx = p->x - k.x, dz = p->z - k.z;
    if (k.kind == COL_CIRCLE) {
        float R = k.hx + r;
        float d2 = dx * dx + dz * dz;
        if (d2 >= R * R) return false;
        float d = rv_sqrt(d2);
        if (d < 1e-4f) { p->x += R; return true; }
        float m = (R - d) / d;
        p->x += dx * m;
        p->z += dz * m;
        return true;
    }
    float lx = dx * k.c - dz * k.s, lz = dx * k.s + dz * k.c;
    float qx = rv_clampf(lx, -k.hx, k.hx), qz = rv_clampf(lz, -k.hz, k.hz);
    float ex = lx - qx, ez = lz - qz;
    float d2 = ex * ex + ez * ez;
    if (d2 >= r * r) return false;
    float px, pz;
    if (d2 > 1e-8f) {
        float d = rv_sqrt(d2), m = (r - d) / d;
        px = ex * m;
        pz = ez * m;
    } else {
        float ox = k.hx - rv_fabs(lx) + r, oz = k.hz - rv_fabs(lz) + r;
        if (ox < oz) { px = lx < 0 ? -ox : ox; pz = 0; }
        else { px = 0; pz = lz < 0 ? -oz : oz; }
    }
    /* back to the world: local x is (c, -s), local z is (s, c) */
    p->x += px * k.c + pz * k.s;
    p->z += -px * k.s + pz * k.c;
    return true;
}

}  // namespace

bool World::collide(V3 *p, float radius, int ar) const
{
    bool any = false;
    for (int it = 0; it < 3; ++it) {
        bool moved = false;
        if (ar == AREA_ISLAND) {
            int ci = (int)((p->x + T.half) / gcell), cj = (int)((p->z + T.half) / gcell);
            if (ci < 0 || cj < 0 || ci >= gn || cj >= gn) return any;
            int c = cj * gn + ci;
            for (int k = gstart[c]; k < gstart[c + 1]; ++k) {
                const Collider &cl = col[glist[k]];
                if (cl.off || p->y + 1.6f < cl.y0 || p->y + 0.3f > cl.y1) continue;
                if (push_out(cl, p, radius)) moved = true;
            }
        } else {
            for (int k = area[ar].col0; k < area[ar].col1; ++k) {
                const Collider &cl = col[k];
                if (cl.off || cl.area != ar) continue;
                if (push_out(cl, p, radius)) moved = true;
            }
        }
        if (!moved) break;
        any = true;
    }
    return any;
}

bool World::blocked(V3 p, float radius, int ar) const
{
    V3 q2 = p;
    return collide(&q2, radius, ar) && dist2d(q2, p) > 0.05f;
}

/* A way into or out of a building goes by one of its outer doorways; the
 * walking grid finds the way between them out of doors. (Rooms are small
 * and furnished, so the grid is no use within them: a walker crosses a room
 * straight.) */
int World::ray_floor(V3 o, V3 d, int ar, float maxt, float *tout, int skip_bld) const
{
    int best = -1;
    float bt = maxt;
    if (d.y > -1e-4f) return -1;
    for (int i = 0; i < nfloor; ++i) {
        const Floor &f = floor[i];
        if (f.area != ar || f.y > o.y || (skip_bld >= 0 && f.building == skip_bld)) continue;
        float t = (f.y - o.y) / d.y;
        if (t <= 0 || t >= bt) continue;
        V3 p = o + d * t;
        float dx = p.x - f.x, dz = p.z - f.z;
        float lx = dx * f.c - dz * f.s, lz = dx * f.s + dz * f.c;
        if (rv_fabs(lx) > f.hx || rv_fabs(lz) > f.hz) continue;
        bt = t;
        best = i;
    }
    if (best >= 0 && tout) *tout = bt;
    return best;
}

namespace {
bool seg_box(V3 a, V3 b, float hx, float y0, float y1, float hz);
}

int World::upper_path(int b, V3 from, V3 to, V3 *out, int cap) const
{
    int m = 0;
    V3 cur = from;
    const Building &B = bld[b];
    bool used[10];
    rv_memset(used, 0, sizeof used);
    for (int it = 0; it < 6; ++it) {
        /* the nearest inner wall of the upper storey the straight way meets */
        int hit = -1;
        float best = 1e9f;
        for (int k = 0; k < B.nscr && k < 10; ++k) {
            const Screen &sc = B.scr[k];
            if (sc.level != 1 || used[k] || sc.gap_w <= 0) continue;
            float cs = rv_cos(sc.yaw), sn = rv_sin(sc.yaw);
            V3 a = cur - sc.c, e = to - sc.c;
            V3 la = v3(a.x * cs - a.z * sn, 0, a.x * sn + a.z * cs);
            V3 lb = v3(e.x * cs - e.z * sn, 0, e.x * sn + e.z * cs);
            if (!seg_box(la, lb, sc.hx, -1, 1, sc.hz + 0.3f)) continue;
            float dd = dist2d(cur, sc.c);
            if (dd < best) { best = dd; hit = k; }
        }
        if (hit < 0) break;
        used[hit] = true;
        const Screen &sc = B.scr[hit];
        V3 ax = v3(rv_cos(sc.yaw), 0, -rv_sin(sc.yaw)), n = v3(rv_sin(sc.yaw), 0, rv_cos(sc.yaw));
        V3 g = sc.c + ax * (sc.gap_t - sc.hx);
        float sd = dot(cur - g, n) >= 0 ? 1.0f : -1.0f;
        if (m < cap) out[m++] = g + n * (0.7f * sd);
        if (m < cap) out[m++] = g - n * (0.7f * sd);
        cur = g - n * (0.7f * sd);
    }
    if (m < cap) out[m++] = to;
    for (int i = 0; i < m; ++i) out[i].y = B.floor_y + B.storey + 0.03f;
    return m;
}

int World::find_path(V3 from, V3 to, int ar, V3 *out, int cap) const
{
    if (ar != AREA_ISLAND || !nav) {
        if (cap > 0) { out[0] = to; return 1; }
        return 0;
    }
    /* an upper storey: by its stairs */
    {
        int fb = inside(from + v3(0, 0.5f, 0), ar, 0), tb = inside(to + v3(0, 0.5f, 0), ar, 0);
        int lf = level(fb, from.y), lt = level(tb, to.y);
        if ((fb >= 0 && lf == 1) || (tb >= 0 && lt == 1)) {
            if (fb == tb && lf == lt) return upper_path(fb, from, to, out, cap);
            int m = 0;
            V3 cur = from;
            if (fb >= 0 && lf == 1) {
                m += upper_path(fb, from, bld[fb].stair_top, out, cap);
                if (m < cap) out[m++] = bld[fb].stair_foot;
                cur = bld[fb].stair_foot;
            }
            if (tb >= 0 && lt == 1) {
                if (!(fb == tb && lf == 0 && dist2d(cur, bld[tb].stair_foot) < 0.5f))
                    m += find_path(cur, bld[tb].stair_foot, ar, out + m, cap - m);
                if (m < cap) out[m++] = bld[tb].stair_top;
                m += upper_path(tb, bld[tb].stair_top, to, out + m, cap - m);
            } else {
                m += find_path(cur, to, ar, out + m, cap - m);
            }
            return m;
        }
    }
    /* both on the same raised floor (a gallery, a deck, a storey): across it */
    {
        int fa = -1, fb = -1;
        for (int i = 0; i < nfloor; ++i) {
            const Floor &f = floor[i];
            if (f.area != ar || f.y < T.height(f.x, f.z) + 1.5f) continue;
            for (int k = 0; k < 2; ++k) {
                V3 p = k ? to : from;
                if (rv_fabs(p.y - f.y) > 0.7f) continue;
                float dx = p.x - f.x, dz = p.z - f.z;
                float lx = dx * f.c - dz * f.s, lz = dx * f.s + dz * f.c;
                if (rv_fabs(lx) > f.hx + 0.1f || rv_fabs(lz) > f.hz + 0.1f) continue;
                if (k) fb = i; else fa = i;
            }
        }
        if (fa >= 0 && fa == fb) {
            if (cap > 0) { out[0] = to; return 1; }
            return 0;
        }
    }
    int sb = inside(from + v3(0, 0.5f, 0), ar, 0), gb = inside(to + v3(0, 0.5f, 0), ar, 0);
    if (sb == gb && sb >= 0 && bld[sb].radius < 8) {
        if (cap > 0) { out[0] = to; return 1; }
        return 0;
    }
    if (sb == gb) return grid_path(from, to, ar, out, cap);
    int m = 0;
    V3 cur = from;
    if (sb >= 0) {
        V3 in, outp;
        if (outer_doorway(sb, cur, gb >= 0 ? to : to, &in, &outp)) {
            if (m < cap) out[m++] = in;
            if (m < cap) out[m++] = outp;
            cur = outp;
        }
    }
    if (gb >= 0) {
        V3 in, outp;
        if (outer_doorway(gb, cur, to, &in, &outp)) {
            m += grid_path(cur, outp, ar, out + m, cap - m);
            if (m < cap) out[m++] = in;
            if (m < cap) out[m++] = to;
        } else {
            m += grid_path(cur, to, ar, out + m, cap - m);
        }
    } else {
        m += grid_path(cur, to, ar, out + m, cap - m);
    }
    for (int i = 0; i < m; ++i) out[i].y = ground(out[i] + v3(0, 0.6f, 0), ar);
    return m;
}

/* the outer doorway of building b best for going from a to c: its points
 * a metre inside and a metre out */
bool World::outer_doorway(int b, V3 a, V3 c, V3 *in, V3 *outp) const
{
    float best = 1e30f;
    bool found = false;
    for (int i = 0; i < nway; ++i) {
        const Doorway &dw = way[i];
        if (dw.area != bld[b].area || dist2d(dw.c, bld[b].pos) > bld[b].radius + 6) continue;
        V3 p0 = dw.c + dw.n * 1.0f, p1 = dw.c - dw.n * 1.0f;
        int i0 = inside(p0 + v3(0, 0.5f, 0), dw.area, 0), i1 = inside(p1 + v3(0, 0.5f, 0), dw.area, 0);
        V3 pi, po;
        if (i0 == b && i1 < 0) { pi = p0; po = p1; }
        else if (i1 == b && i0 < 0) { pi = p1; po = p0; }
        else continue;
        /* a door that is locked still counts: the walker goes to it */
        float d = dist2d(a, pi) + dist2d(po, c);
        if (dist2d(a, po) < dist2d(a, pi)) d = dist2d(a, po) + dist2d(pi, c);
        if (d < best) { best = d; *in = pi; *outp = po; found = true; }
    }
    return found;
}

int World::grid_path(V3 from, V3 to, int ar, V3 *out, int cap) const
{
    if (cap <= 0) return 0;
    int si = rv_clamp((int)(from.x + nav_half), 0, nav_n - 1), sj = rv_clamp((int)(from.z + nav_half), 0, nav_n - 1);
    int gi2 = rv_clamp((int)(to.x + nav_half), 0, nav_n - 1), gj = rv_clamp((int)(to.z + nav_half), 0, nav_n - 1);
    /* a blocked goal (a door, a table): the nearest open cell */
    if (nav[gj * nav_n + gi2]) {
        int best = -1;
        float bd = 1e9f;
        for (int r = 1; r <= 3 && best < 0; ++r)
            for (int dj = -r; dj <= r; ++dj)
                for (int di = -r; di <= r; ++di) {
                    int i = gi2 + di, j = gj + dj;
                    if (i < 0 || j < 0 || i >= nav_n || j >= nav_n || nav[j * nav_n + i]) continue;
                    float d = (float)(di * di + dj * dj);
                    if (d < bd) { bd = d; best = j * nav_n + i; }
                }
        if (best >= 0) { gi2 = best % nav_n; gj = best / nav_n; }
    }
    u8 keep = nav[sj * nav_n + si];
    ((World *)this)->nav[sj * nav_n + si] = 0;
    static int cells[4096];
    int n = astar(nav_n, nav_cost, this, si, sj, gi2, gj, cells, 4096, 120000);
    ((World *)this)->nav[sj * nav_n + si] = keep;
    if (n <= 1) { if (cap > 0) { out[0] = to; return 1; } return 0; }
    /* pull the string: keep only corners the straight line can't skip */
    int m = 0;
    int anchor = 0;
    for (int k = 2; k <= n; ++k) {
        bool clear = true;
        if (k < n) {
            int a = cells[anchor], b = cells[k];
            int ax = a % nav_n, az = a / nav_n, bx = b % nav_n, bz = b / nav_n;
            int steps = rv_max(rv_iabs(bx - ax), rv_iabs(bz - az)) * 2;
            for (int s2 = 1; s2 < steps; ++s2) {
                float t = (float)s2 / steps;
                int x = (int)(ax + (bx - ax) * t + 0.5f), z = (int)(az + (bz - az) * t + 0.5f);
                if (nav[z * nav_n + x]) { clear = false; break; }
            }
        }
        if (!clear || k == n) {
            int c = cells[k - 1];
            if (m < cap) out[m++] = v3(-nav_half + c % nav_n + 0.5f, 0, -nav_half + c / nav_n + 0.5f);
            anchor = k - 1;
        }
    }
    if (m > 0) out[m - 1] = (dist2d(out[m - 1], to) < 2.5f) ? to : out[m - 1];
    m = through_doorways(from, out, m, cap);
    for (int i = 0; i < m; ++i) out[i].y = ground(out[i], ar);
    return m;
}

/* A path through a doorway goes straight through its middle: a point before
 * it and one after, square to the wall. */
int World::through_doorways(V3 from, V3 *pts, int m, int cap) const
{
    V3 tmp[64];
    int n = 0;
    V3 a = from;
    for (int i = 0; i < m; ++i) {
        V3 b = pts[i];
        /* a grid corner in a doorway's frame, where the way goes on through
         * it: the doorway's own points replace it (only doorways on the
         * ground: an upper storey's are upper_path's) */
        bool in_frame = false;
        for (int w2 = 0; w2 < nway && i + 1 < m; ++w2) {
            const Doorway &dw = way[w2];
            if (dw.area != AREA_ISLAND || dw.c.y > T.height(dw.c.x, dw.c.z) + 1.5f) continue;
            float dx = b.x - dw.c.x, dz = b.z - dw.c.z;
            if (rv_fabs(dx * dw.n.x + dz * dw.n.z) >= 0.9f || rv_fabs(dx * dw.ax.x + dz * dw.ax.z) >= dw.hw + 1.0f) continue;
            V3 c = pts[i + 1];
            float da = (a.x - dw.c.x) * dw.n.x + (a.z - dw.c.z) * dw.n.z;
            float dc = (c.x - dw.c.x) * dw.n.x + (c.z - dw.c.z) * dw.n.z;
            if (da * dc >= 0) continue;
            float sa = da > 0 ? 1.0f : -1.0f;
            if (n < 64) tmp[n++] = dw.c + dw.n * (0.9f * sa);
            if (n < 64) tmp[n++] = dw.c - dw.n * (0.9f * sa);
            a = tmp[n - 1];
            in_frame = true;
            break;
        }
        if (in_frame) continue;
        for (int w2 = 0; w2 < nway; ++w2) {
            const Doorway &dw = way[w2];
            if (dw.area != AREA_ISLAND || dw.c.y > T.height(dw.c.x, dw.c.z) + 1.5f) continue;
            float da = (a.x - dw.c.x) * dw.n.x + (a.z - dw.c.z) * dw.n.z;
            float db = (b.x - dw.c.x) * dw.n.x + (b.z - dw.c.z) * dw.n.z;
            if (da * db >= 0) continue;
            float t = da / (da - db);
            float px = a.x + (b.x - a.x) * t - dw.c.x, pz = a.z + (b.z - a.z) * t - dw.c.z;
            if (rv_fabs(px * dw.ax.x + pz * dw.ax.z) > dw.hw + 1.2f) continue;
            float sa = da > 0 ? 1.0f : -1.0f;
            if (rv_fabs(da) > 0.9f && n < 64) tmp[n++] = dw.c + dw.n * (0.9f * sa);
            if (rv_fabs(db) > 0.9f && n < 64) tmp[n++] = dw.c - dw.n * (0.9f * sa);
            break;
        }
        if (n < 64) tmp[n++] = b;
        a = b;
    }
    n = rv_min(n, cap);
    for (int i = 0; i < n; ++i) pts[i] = tmp[i];
    return n;
}

void World::nav_update_door(int d) { (void)d; }

int World::inside(V3 p, int ar, int *section) const
{
    for (int b = 0; b < nbld; ++b) {
        const Building &B = bld[b];
        if (B.area != ar || B.nsec == 0) continue;
        if (dist2d(p, B.pos) > B.radius + 4) continue;
        for (int s = 0; s < B.nsec; ++s) {
            const Section &sc = B.sec[s];
            M4 m = M4::translate(B.pos.x, B.pos.y, B.pos.z) * M4::rot_y(B.yaw) * M4::translate(sc.c.x, sc.c.y, sc.c.z) * M4::rot_y(sc.yaw);
            M4 inv;
            if (!m.invert(inv)) continue;
            V3 l = inv.point(p);
            /* a yard without a roof (a churchyard, a garden) follows the
             * rise and fall of its ground */
            float lo = sc.roofless ? -3.0f : -1.0f, hi = sc.wall_h + (sc.roofless ? 4.0f : 0.5f);
            if (rv_fabs(l.x) < sc.w * 0.5f - 0.1f && rv_fabs(l.z) < sc.d * 0.5f - 0.1f && l.y > lo && l.y < hi) {
                if (section) *section = s;
                return b;
            }
        }
    }
    return -1;
}

int World::pick(V3 o, V3 d, int ar, float maxd, float *tout) const
{
    float tmax = maxd;
    if (ar == AREA_ISLAND) {
        V3 hit;
        if (T.ray(o, d, maxd, &hit)) tmax = len(hit - o) + 1.0f;
    }
    /* the nearest wins, but a small thing in or before a large one is
     * preferred to it: the bucket in the well, the key on the table */
    int best = -1;
    float bt = tmax, bscore = 1e9f;
    for (int i = 0; i < nhs; ++i) {
        const Hotspot &e = hs[i];
        if (e.area != ar || (e.flags & (HF_HIDDEN | HF_TAKEN))) continue;
        if (e.kind == HS_NONE) continue;
        if (e.building >= 0 && e.kind != HS_DOOR) {
            const Building &B = bld[e.building];
            bool roofed = false;
            for (int s = 0; s < B.nsec; ++s) if (!B.sec[s].roofless) roofed = true;
            if (roofed && !B.inside && e.pos.y < B.floor_y + B.storey + 4.0f) continue;
            /* inside, only what is on the player's own storey */
            if (B.inside && B.storey > 0 && level(e.building, e.pos.y - e.h * 0.5f) != B.lvl) continue;
        }
        /* ray against an upright cylinder */
        float ox = o.x - e.pos.x, oz = o.z - e.pos.z;
        float a = d.x * d.x + d.z * d.z;
        float t;
        if (a < 1e-8f) continue;
        float b = 2 * (ox * d.x + oz * d.z), c = ox * ox + oz * oz - e.r * e.r;
        float disc = b * b - 4 * a * c;
        if (disc < 0) continue;
        float sq = rv_sqrt(disc);
        float t0 = (-b - sq) / (2 * a), t1 = (-b + sq) / (2 * a);
        float y0 = e.pos.y - e.h * 0.5f, y1 = e.pos.y + e.h * 0.5f;
        t = -1;
        for (int k = 0; k < 2; ++k) {
            float tt = k == 0 ? t0 : t1;
            if (tt < 0) continue;
            float y = o.y + d.y * tt;
            if (y >= y0 && y <= y1) { t = tt; break; }
        }
        if (t < 0) {
            /* through the top or the bottom */
            if (rv_fabs(d.y) > 1e-5f) {
                for (int k = 0; k < 2; ++k) {
                    float yy = k == 0 ? y1 : y0;
                    float tt = (yy - o.y) / d.y;
                    if (tt < 0) continue;
                    float px = ox + d.x * tt, pz = oz + d.z * tt;
                    if (px * px + pz * pz <= e.r * e.r) { if (t < 0 || tt < t) t = tt; }
                }
            }
        }
        if (t < 0 || t > tmax) continue;
        float score = t + 2.0f * e.r;
        if (score >= bscore) continue;
        bscore = score;
        bt = t;
        best = i;
    }
    if (tout) *tout = bt;
    return best;
}

void World::update(float dt)
{
    for (int i = 0; i < ndoor; ++i) {
        Door &d = door[i];
        if (d.open < d.target) d.open = rv_min(d.target, d.open + dt * 1.4f);
        else if (d.open > d.target) d.open = rv_max(d.target, d.open - dt * 1.4f);
        if (d.col >= 0) col[d.col].off = d.target > 0.5f || d.open > 0.4f;
    }
}

/* ---- drawing ---- */

namespace {

bool visible(V3 eye, V3 look, V3 c, float r, float maxd)
{
    V3 d = c - eye;
    float l = len(d);
    if (l > maxd + r) return false;
    if (l < r + 2) return true;
    float cs = dot(d, look) / l;
    /* within a cone a little wider than the view, widened by the sphere */
    float sn = r / l;
    return cs > 0.35f - sn;
}

struct Blend { int kind, idx, sub; float d; };

/* does the segment a..b pass through the box |x| < hx, y0 < y < y1,
 * |z| < hz (in the box's own space)? */
bool seg_box(V3 a, V3 b, float hx, float y0, float y1, float hz)
{
    float t0 = 0, t1 = 1;
    float lo[3] = {-hx, y0, -hz}, hi[3] = {hx, y1, hz};
    float pa[3] = {a.x, a.y, a.z}, pb[3] = {b.x, b.y, b.z};
    for (int k = 0; k < 3; ++k) {
        float d = pb[k] - pa[k];
        if (rv_fabs(d) < 1e-6f) {
            if (pa[k] < lo[k] || pa[k] > hi[k]) return false;
            continue;
        }
        float u0 = (lo[k] - pa[k]) / d, u1 = (hi[k] - pa[k]) / d;
        if (u0 > u1) rv_swap(u0, u1);
        if (u0 > t0) t0 = u0;
        if (u1 < t1) t1 = u1;
        if (t0 >= t1) return false;
    }
    return true;
}

}  // namespace

void World::draw(V3 eye, V3 look, int ar, const Sky &sky, float time, int player_bld, V3 focus)
{
    (void)sky;
    (void)time;
    Blend bl[256];
    int nbl = 0;
    if (ar == AREA_ISLAND) {
        int nch = T.nch;
        float csz = T.CHUNK * T.cell;
        float fogfar = sky.L.fog_far;
        float tdist = rv_min(fogfar + 50.0f, 1400.0f);
        for (int c = 0; c < nch * nch; ++c) {
            int cx = c % nch, cz = c / nch;
            V3 cc = v3(-T.half + (cx + 0.5f) * csz, (T.ch_minh[c] + T.ch_maxh[c]) * 0.5f, -T.half + (cz + 0.5f) * csz);
            float rr = csz * 0.75f + (T.ch_maxh[c] - T.ch_minh[c]) * 0.5f;
            if (T.ch_maxh[c] < -20.0f) continue;
            if (!visible(eye, look, cc, rr, tdist)) continue;
            float d = dist(eye, cc);
            if (d < 220.0f) T.mesh[c].draw(0, 0);
            else T.mesh_far[c].draw(0, 0);
            if (d < q.view + rr && chunk_props) chunk_props[c].draw(0, 0);
        }
        /* the shadows go on once all the ground is down, since they write no
         * depth: ground drawn after them would cover them */
        if (chunk_shade)
            for (int c = 0; c < nch * nch; ++c) {
                if (!chunk_shade[c].n) continue;
                int cx = c % nch, cz = c / nch;
                V3 cc = v3(-T.half + (cx + 0.5f) * csz, (T.ch_minh[c] + T.ch_maxh[c]) * 0.5f, -T.half + (cz + 0.5f) * csz);
                float rr = csz * 0.75f + (T.ch_maxh[c] - T.ch_minh[c]) * 0.5f;
                if (!visible(eye, look, cc, rr, tdist)) continue;
                if (dist(eye, cc) < q.view * 0.7f + rr) chunk_shade[c].draw(0, SHADE_FLAGS);
            }
    } else {
        area[ar].mesh.draw(0, 0);
        area[ar].shade.draw(0, SHADE_FLAGS);
    }
    /* buildings. Only what stands between the camera and the player goes
     * see-through. The building the player is in loses its roofs, and
     * everything above the storey they are on; walls of their own room the
     * camera looks at from outside fade, and any other wall, inner or outer,
     * that hides them. A building they stand on top of (a gallery, a deck)
     * stays solid: the camera comes in front of it instead. */
    V3 feet = focus - v3(0, 1.2f, 0);
    V3 pts[4];
    {
        V3 fw = flat(focus - eye);
        float fl = len(fw);
        V3 side = fl > 0.01f ? v3(fw.z, 0, -fw.x) * (0.4f / fl) : v3(0.4f, 0, 0);
        pts[0] = focus;
        pts[1] = focus + v3(0, 0.45f, 0);
        pts[2] = focus + side;
        pts[3] = focus - side;
        /* stop short of the player, so what they stand in or lean on is not
         * counted */
        for (int k = 0; k < 4; ++k) {
            float l = dist(eye, pts[k]);
            if (l > 0.5f) pts[k] = eye + (pts[k] - eye) * ((l - 0.3f) / l);
        }
    }
    if (solid) player_bld = -1;
    float trim_range = solid ? 1e9f : build_trim_range(q.detail);
    int psec = -1;
    if (player_bld >= 0) inside(feet + v3(0, 0.5f, 0), ar, &psec);
    float seg_len = dist2d(eye, focus);
    for (int b = 0; b < nbld; ++b) {
        Building &B = bld[b];
        if (B.area != ar) continue;
        if (!visible(eye, look, B.pos, B.radius + 6, q.view + 150)) continue;
        bool in = b == player_bld;
        int lv = in ? level(b, feet.y) : 0;
        if (dist(eye, B.pos) < q.view * 0.7f + B.radius) B.shade_out.draw(0, SHADE_FLAGS);
        if (!solid) { B.inside = in; B.lvl = (u8)lv; }
        bool two = B.storey > 0;
        M4 *none = 0;
        /* near the line from the camera to the player? */
        bool near_line = false;
        {
            V3 ab = flat(focus - eye), ap = flat(B.pos - eye);
            float t = seg_len > 0.01f ? rv_clampf(dot(ap, ab) / (seg_len * seg_len), 0, 1) : 0;
            near_line = !solid && dist2d(eye + ab * t, B.pos) < B.radius + 1.0f;
        }
        /* standing on it, above the ground: a gallery, a deck */
        bool on_it = false;
        if (!in) {
            for (int f = 0; f < nfloor && !on_it; ++f) {
                const Floor &fl = floor[f];
                if (fl.building != b || fl.area != ar || rv_fabs(fl.y - feet.y) > 0.6f) continue;
                float dx = feet.x - fl.x, dz = feet.z - fl.z;
                float lx = dx * fl.c - dz * fl.s, lz = dx * fl.s + dz * fl.c;
                on_it = rv_fabs(lx) < fl.hx + 0.3f && rv_fabs(lz) < fl.hz + 0.3f;
            }
        }
        /* the outer parts (towers, porches, a wreck's hull): only when their
         * solid parts truly hide both the player's chest and head */
        bool outer_fade = false;
        if (near_line && !on_it) {
            bool hid[2] = {false, false};
            for (int k = B.col0; k < B.col1 && k < ncol; ++k) {
                const Collider &c = col[k];
                if (c.off || c.area != ar || c.wall) continue;
                for (int pi2 = 0; pi2 < 2; ++pi2) {
                    if (hid[pi2]) continue;
                    V3 a = eye, e = pts[pi2];
                    float ax = a.x - c.x, az = a.z - c.z, ex = e.x - c.x, ez = e.z - c.z;
                    V3 la = v3(ax * c.c - az * c.s, a.y, ax * c.s + az * c.c);
                    V3 le = v3(ex * c.c - ez * c.s, e.y, ex * c.s + ez * c.c);
                    if (c.kind == COL_CIRCLE) {
                        hid[pi2] = seg_box(la, le, c.hx * 0.75f, c.y0, c.y1 + 0.3f, c.hx * 0.75f);
                    } else {
                        hid[pi2] = seg_box(la, le, c.hx + 0.1f, c.y0, c.y1 + 0.3f, c.hz + 0.1f);
                    }
                }
            }
            outer_fade = hid[0] && hid[1];
        }
        float d = dist(eye, B.pos) - B.radius;
        /* ornament only from near by: far off, the shell alone */
        bool trim = in || d < trim_range;
        if (!solid) B.trim_on = trim;
        if (outer_fade) {
            if (nbl < 256) { bl[nbl].kind = 3; bl[nbl].idx = b; bl[nbl].sub = 0; bl[nbl].d = dist(eye, B.pos); ++nbl; }
        } else {
            B.outer.draw(none, 0);
            if (trim) B.outer_trim.draw(none, 0);
            B.sign.draw(none, 0);
        }
        bool close = in || d < 90;
        if (close) {
            B.inner.draw(none, 0);
            B.shade.draw(none, SHADE_FLAGS);
            /* not while the camera, but not the player, is up in it: its
             * floor would shut out the view of the player below */
            bool cam_up = two && !in && inside(eye, ar, 0) == b;
            if (two && !(in && lv == 0) && !cam_up) { B.inner_up.draw(none, 0); B.shade_up.draw(none, SHADE_FLAGS); }
        }
        M4 bm = M4::translate(B.pos.x, B.pos.y, B.pos.z) * M4::rot_y(B.yaw);
        /* inner walls */
        if (close) {
            for (int k = 0; k < B.nscr; ++k) {
                Screen &sc = B.scr[k];
                if (in && two && sc.level > lv) continue;
                bool fade = false;
                if (in && sc.level == lv) {
                    float cs = rv_cos(sc.yaw), sn = rv_sin(sc.yaw);
                    for (int pi2 = 0; pi2 < 4 && !fade; ++pi2) {
                        V3 a = eye - sc.c, e = pts[pi2] - sc.c;
                        V3 la = v3(a.x * cs - a.z * sn, a.y, a.x * sn + a.z * cs);
                        V3 le = v3(e.x * cs - e.z * sn, e.y, e.x * sn + e.z * cs);
                        fade = seg_box(la, le, sc.hx + 0.05f, -0.3f, sc.h, sc.hz + 0.15f);
                        if (!fade && pi2 == 0) fade = rv_fabs(la.x) < sc.hx + 0.3f && rv_fabs(la.z) < sc.hz + 0.4f && la.y > -0.3f && la.y < sc.h + 0.3f;
                    }
                }
                if (fade) {
                    if (nbl < 256) { bl[nbl].kind = 4; bl[nbl].idx = b; bl[nbl].sub = k; bl[nbl].d = dist(eye, sc.c); ++nbl; }
                } else {
                    sc.g.draw(none, 0);
                }
            }
        }
        for (int s = 0; s < B.nsec; ++s) {
            Section &sc = B.sec[s];
            M4 sm = bm * M4::translate(sc.c.x, sc.c.y, sc.c.z) * M4::rot_y(sc.yaw);
            M4 inv;
            bool have_inv = sm.invert(inv);
            V3 le = have_inv ? inv.point(eye) : v3(0, 0, 0);
            V3 lp[4];
            for (int k = 0; k < 4; ++k) lp[k] = have_inv ? inv.point(pts[k]) : v3(0, 0, 0);
            float hw = sc.w * 0.5f, hd = sc.d * 0.5f, t = sc.t > 0.05f ? sc.t : 0.4f;
            /* does this room stand between the camera and the player? (for
             * a building the player is not in) */
            bool between = false;
            if (!in && near_line && have_inv) {
                V3 lf = inv.point(eye + (focus - eye) * 0.95f);
                between = seg_box(le, lf, hw + 0.4f, -0.5f, sc.wall_h + 4.0f, hd + 0.4f);
            }
            int bands = two && sc.storey > 0 ? 2 : 1;
            for (int band = 0; band < bands; ++band) {
                float y0 = band == 0 ? -0.5f : sc.storey;
                float y1 = bands == 1 ? sc.wall_h + 3.0f : band == 0 ? sc.storey : sc.wall_h + 3.0f;
                for (int w = 0; w < 4; ++w) {
                    Group &g = band == 0 ? sc.wall[w] : sc.wall_up[w];
                    if (!g.n) continue;
                    /* above the player's storey: gone */
                    if (in && band > lv) continue;
                    bool fade = false;
                    V3 ln = w == 0 ? v3(0, 0, 1) : w == 1 ? v3(1, 0, 0) : w == 2 ? v3(0, 0, -1) : v3(-1, 0, 0);
                    V3 lc = w == 0 ? v3(0, 0, hd) : w == 1 ? v3(hw, 0, 0) : w == 2 ? v3(0, 0, -hd) : v3(-hw, 0, 0);
                    if (in && band == lv && have_inv) {
                        /* the player's own room: its walls the camera is
                         * outside of */
                        if (s == psec) fade = dot(le - lc, ln) > 0;
                        /* any wall that hides the player, or that the camera
                         * is in */
                        V3 bc = lc - ln * (t * 0.5f);
                        float bx = (w & 1) ? t * 0.5f + 0.12f : hw + 0.05f, bz = (w & 1) ? hd + 0.05f : t * 0.5f + 0.12f;
                        for (int k = 0; k < 4 && !fade; ++k) fade = seg_box(le - bc, lp[k] - bc, bx, y0, y1, bz);
                        if (!fade) {
                            V3 q2 = le - bc;
                            fade = rv_fabs(q2.x) < bx + 0.35f && rv_fabs(q2.z) < bz + 0.35f && q2.y > y0 - 0.3f && q2.y < y1 + 0.3f;
                        }
                    } else if (between) {
                        /* walls the camera looks at from outside, and the
                         * far ones (the player is beyond them) */
                        V3 wc = sm.point(lc), wn = sm.dir(ln);
                        fade = dot(eye - wc, wn) > 0 || dot(focus - wc, wn) > 0;
                    }
                    if (fade) {
                        if (nbl < 256) { bl[nbl].kind = 1; bl[nbl].idx = b; bl[nbl].sub = (s * 4 + w) * 2 + band; bl[nbl].d = dist(eye, B.pos); ++nbl; }
                    } else {
                        g.draw(none, 0);
                        if (trim) (band == 0 ? sc.trim[w] : sc.trim_up[w]).draw(none, 0);
                    }
                }
            }
            if (in && !sc.roofless) continue;
            if (between) {
                if (nbl < 256) { bl[nbl].kind = 2; bl[nbl].idx = b; bl[nbl].sub = s; bl[nbl].d = dist(eye, B.pos); ++nbl; }
            } else {
                sc.roof.draw(none, 0);
                if (trim) sc.roof_trim.draw(none, 0);
            }
        }
        if (B.glass.n && nbl < 256) { bl[nbl].kind = 0; bl[nbl].idx = b; bl[nbl].sub = 0; bl[nbl].d = dist(eye, B.pos); ++nbl; }
        if (B.glass_up.n && !(in && lv == 0) && nbl < 256) { bl[nbl].kind = 5; bl[nbl].idx = b; bl[nbl].sub = 0; bl[nbl].d = dist(eye, B.pos); ++nbl; }
    }
    /* doors */
    for (int i = 0; i < ndoor; ++i) {
        const Door &dr = door[i];
        if (dr.area != ar) continue;
        if (dist(eye, dr.hinge) > q.view + 40) continue;
        M4 m = M4::translate(dr.hinge.x, dr.hinge.y, dr.hinge.z) * M4::rot_y(dr.yaw + dr.open * 1.75f);
        dr.leaf.draw(&m, 0);
    }
    /* see-through things, far to near */
    for (int i = 1; i < nbl; ++i)
        for (int j = i; j > 0 && bl[j].d > bl[j - 1].d; --j) rv_swap(bl[j], bl[j - 1]);
    if (ar == AREA_ISLAND) {
        T.water.draw(0, RV_BLEND);
        if (T.has_pond) T.pond.draw(0, RV_BLEND);
    }
    float fade_tint[4] = {1, 1, 1, 0.09f};
    float roof_tint[4] = {1, 1, 1, 0.07f};
    for (int i = 0; i < nbl; ++i) {
        Building &B = bld[bl[i].idx];
        if (bl[i].kind == 0) B.glass.draw(0, RV_BLEND | RV_TWOSIDED);
        else if (bl[i].kind == 5) B.glass_up.draw(0, RV_BLEND | RV_TWOSIDED);
        else if (bl[i].kind == 1) {
            int sw = bl[i].sub >> 1, band = bl[i].sub & 1;
            Section &sc = B.sec[sw / 4];
            (band ? sc.wall_up[sw % 4] : sc.wall[sw % 4]).draw(0, RV_BLEND, fade_tint);
            if ((solid || B.trim_on)) (band ? sc.trim_up[sw % 4] : sc.trim[sw % 4]).draw(0, RV_BLEND, fade_tint);
        }
        else if (bl[i].kind == 2) {
            B.sec[bl[i].sub].roof.draw(0, RV_BLEND, roof_tint);
            if ((solid || B.trim_on)) B.sec[bl[i].sub].roof_trim.draw(0, RV_BLEND, roof_tint);
        }
        else if (bl[i].kind == 4) B.scr[bl[i].sub].g.draw(0, RV_BLEND, fade_tint);
        else {
            B.outer.draw(0, RV_BLEND, fade_tint);
            if ((solid || B.trim_on)) B.outer_trim.draw(0, RV_BLEND, fade_tint);
            B.sign.draw(0, RV_BLEND, fade_tint);
        }
    }
}

void World::free_all()
{
    if (!col) return;
    for (int b = 0; b < nbld; ++b) {
        Building &B = bld[b];
        B.outer.free(); B.outer_trim.free(); B.glass.free(); B.inner.free();
        B.glass_up.free(); B.inner_up.free(); B.sign.free();
        B.shade_out.free(); B.shade.free(); B.shade_up.free();
        for (int k = 0; k < B.nscr; ++k) B.scr[k].g.free();
        for (int s = 0; s < B.nsec; ++s) {
            for (int w = 0; w < 4; ++w) {
                B.sec[s].wall[w].free(); B.sec[s].wall_up[w].free();
                B.sec[s].trim[w].free(); B.sec[s].trim_up[w].free();
            }
            B.sec[s].roof.free();
            B.sec[s].roof_trim.free();
        }
    }
    for (int i = 0; i < ndoor; ++i) door[i].leaf.free();
    for (int i = 0; i < narea; ++i) { area[i].mesh.free(); area[i].shade.free(); }
    if (T.mesh) {
        for (int c = 0; c < T.nch * T.nch; ++c) {
            if (T.mesh_far[c].h[0] != T.mesh[c].h[0] || T.mesh_far[c].n != T.mesh[c].n) T.mesh_far[c].free();
            T.mesh[c].free();
            if (chunk_props) chunk_props[c].free();
            if (chunk_shade) chunk_shade[c].free();
        }
        T.water.free();
        if (T.has_pond) T.pond.free();
    }
    nbld = ndoor = narea = nhs = ncol = nplace = nfloor = nlight = nway = 0;
    col = 0;
    chunk_shade = 0;
    chunk_props = 0;
    T.mesh = 0;
    nav = 0;
    S.n = 0;
}
