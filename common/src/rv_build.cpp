/* Revenant Risen: the building generator. Buildings are put together from
 * basic shapes: rectangular rooms ("sections") with walls pierced by doors
 * and windows, roofs (gable, hip, pyramid, spire, flat), towers, porches,
 * columns and steps, then furnished. Interiors are seamless: the roof is a
 * group of its own that goes when the player is inside, and each wall is a
 * group of its own that fades when it stands between the camera and the
 * player. Underground places (crypts, caves, cellars) are areas of their own,
 * reached by stairs.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_world.h"

namespace {

World *W;
Building *B;
int BI, PL;
int CUR_AREA;
M4 BM;
float BYAW;
V3 BPOS;
Rng *R;
MB mo, mg, mi, mw, mu, mgu;   /* outer, glass, inner, walls, the upper storey, its glass */
MB msh, mshu;                 /* soft shadows under the furniture: the ground storey (or a vault), the upper */
MB mwt, mrt, mot;             /* ornament: on the wall in hand, on its roof, on the outer parts */
int TIER = 2;                 /* the detail level in hand, 0 a bare shell .. 4 the finest */
BuildStyle ST;                /* how this island builds */
Rng TR;                       /* the ornament's own draws, so that every level makes the same island */
/* the building's windows so far, so furniture can keep out of them */
struct Win { V3 c, n, ax; float hw, y0, y1; };
Win WIN[48];
int NWIN = 0;
MB *GLASS = &mg;               /* where window panes go */
bool ready;

const float IN_EXPO = 0.30f;
const float MID_EXPO = 0.6f;

/* Doorways kept clear (World::way): every door, arch or gap at floor level.
 * Furniture and outdoor pieces that would stand in one are moved aside. */
void add_clear(V3 c, V3 n, V3 ax, float hw, int area)
{
    if (W->nway >= MAX_WAYS) return;
    Doorway &k = W->way[W->nway++];
    k.c = c; k.n = n; k.ax = ax; k.hw = hw; k.area = (u8)area;
}

/* palettes */
const u32 STONE_GREY[] = {0x8a8780, 0x7d7a72, 0x96918a, 0x6f6e6a, 0x8c8678};
const u32 STONE_WARM[] = {0xa39a86, 0x9a8f7c, 0xb0a48c, 0x8f8470};
const u32 WHITEWASH[] = {0xd8d2c4, 0xcfc8b6, 0xe0dccf, 0xc9c1ae};
const u32 BRICK[] = {0x8e4b3a, 0x7d4436, 0x96553f, 0x6e3f33};
const u32 TIMBER[] = {0x5a4330, 0x4e3a2a, 0x664c36, 0x3f3124};
const u32 SLATE[] = {0x3e4247, 0x474a52, 0x36393e, 0x4a4540};
const u32 THATCH[] = {0x9c8550, 0x8a7444, 0xa8915a, 0x7c6a40};
const u32 TILE_RED[] = {0x8a4a36, 0x7a4232, 0x934f3a};
const u32 STAINED[] = {0x7a1e2a, 0x1e3a7a, 0xa8862a, 0x2a6a3a, 0x5a2a7a, 0xa8402a};

u32 pick(const u32 *a, int n) { return a[R->below(n)]; }
#define PICK(a) pick(a, RV_COUNT(a))

/* a colour made darker or lighter */
u32 shade(u32 c, float k)
{
    int r = rv_clamp((int)(((c >> 16) & 255) * k), 0, 255), g = rv_clamp((int)(((c >> 8) & 255) * k), 0, 255),
        b = rv_clamp((int)((c & 255) * k), 0, 255);
    return ((u32)r << 16) | ((u32)g << 8) | (u32)b;
}

/* What a wall is made of, how its windows are glazed, what its roof is
 * laid with, the shape of an opening's head, and what stands over a door.
 * These decide the dressings and the ornament, never the shell. */
enum { WM_PLAIN, WM_ASHLAR, WM_RUBBLE, WM_PLASTER, WM_BRICK, WM_BOARD, WM_SHINGLE, WM_PLANK, WM_HALF, WM_LOG };
enum { WS_PLAIN, WS_SASH, WS_CASEMENT, WS_LANCET, WS_ROUND, WS_SLIT };
enum { RT_PLAIN, RT_SLATE, RT_TILE, RT_THATCH, RT_SHINGLE, RT_TURF };
enum { HD_FLAT, HD_POINT, HD_ROUND, HD_SEG };
enum { DH_NONE, DH_CASE, DH_PEDIMENT, DH_HOOD, DH_FAN };

struct Dress {
    u8 mat, win, roof;
    u32 trim;              /* stone or painted dressings: surrounds, quoins, cornices (0: none) */
    u32 frame;             /* window frames and glazing bars (0: white) */
    u32 shutter;           /* shutters (0: none) */
    u32 beam;              /* the timbers of a half-timbered wall */
    bool quoins, cornice, string, barge, brackets, crow, cresting;
    u8 hood;               /* over the doors: DH_* */
    float dorm[6];         /* dormers on the front slope, by x from the middle */
    int ndorm;
    bool dorm_back;        /* and the same on the back slope */
    float dorm_w, dorm_h;  /* their size (0: the usual) */
    float gable_x, gable_w;/* a cross gable on the front slope, flush with the wall (gable_w 0: none) */
};

const int FRONT = 1 + 2 + 4 + 8 + 32;    /* a box's faces, all but the one against the wall */

void mbs()
{
    if (ready) return;
    ready = true;
    mo.init(&g_perm, 50000, 150000);
    mg.init(&g_perm, 12000, 36000);
    mi.init(&g_perm, 50000, 150000);
    mw.init(&g_perm, 20000, 60000);
    mu.init(&g_perm, 30000, 90000);
    mgu.init(&g_perm, 6000, 18000);
    msh.init(&g_perm, 8000, 30000);
    mshu.init(&g_perm, 4000, 15000);
    mwt.init(&g_perm, 30000, 90000);
    mrt.init(&g_perm, 20000, 60000);
    mot.init(&g_perm, 40000, 120000);
}

void start(MB &b, const M4 &m)
{
    b.reset();
    b.m = m;
    b.jitter = 0;
    b.c = col(1, 1, 1, 1);
    b.expo = 255;
    b.detail = W->q.detail;
    b.snow = 0;
}

V3 wpt(float x, float y, float z) { return BM.point(v3(x, y, z)); }
V3 wpt(V3 p) { return BM.point(p); }

int begin_building(int kind, V3 pos, float yaw)
{
    if (W->nbld >= MAX_BUILDINGS) return -1;
    BI = W->nbld++;
    B = &W->bld[BI];
    rv_memset(B, 0, sizeof *B);
    B->kind = kind;
    B->place = (short)PL;
    B->area = AREA_ISLAND;
    B->pos = pos;
    B->yaw = yaw;
    B->floor_y = pos.y;
    B->col0 = B->col1 = W->ncol;
    BM = M4::translate(pos.x, pos.y, pos.z) * M4::rot_y(yaw);
    BYAW = yaw;
    BPOS = pos;
    start(mo, BM);
    mo.snow = g_snow;            /* on steps, sills, wall tops and the like */
    start(mg, BM);
    start(mi, BM);
    mi.exposure(IN_EXPO);
    start(mu, BM);
    mu.exposure(IN_EXPO);
    start(mgu, BM);
    start(msh, BM);
    start(mshu, BM);
    start(mot, BM);
    mot.snow = g_snow;
    TR.seed(rv_hash2(W->seed, (u32)(BI * 977 + 13)), "ornament");
    GLASS = &mg;
    NWIN = 0;
    if (PL >= 0 && W->place[PL].building < 0) W->place[PL].building = (short)BI;
    return BI;
}

void end_building(float radius)
{
    mo.finish(&B->outer);
    mot.finish(&B->outer_trim);
    mg.finish(&B->glass);
    mi.finish(&B->inner);
    mu.finish(&B->inner_up);
    mgu.finish(&B->glass_up);
    msh.finish(&B->shade);
    mshu.finish(&B->shade_up);
    B->radius = radius;
    B->col1 = W->ncol;
}

/* ---- walls ---- */

enum { OP_DOOR, OP_WINDOW, OP_ARCH, OP_GAP };

struct Opening {
    float t, w, y0, y1;
    int kind;
    u32 glass;
    u8 head;               /* HD_*: flat, pointed, round or segmental */
    bool bare;             /* no dressings: a plain hole */
};

/* The left half of an opening's head, from its springing up to its apex:
 * n + 1 points in wall space (the right half mirrors it about q.t).
 * Returns n, or 0 for a flat head. Finer levels give the curve more
 * pieces; the coarsest makes it of two straight lines. */
int head_curve(const Opening &q, float *px, float *py)
{
    if (q.head == HD_FLAT) return 0;
    static const int SEG[5] = {1, 2, 3, 4, 6};
    int n = SEG[rv_clamp(TIER, 0, 4)];
    float hw = q.w * 0.5f, a = q.t - hw, top = q.y1 - 0.05f, room = (q.y1 - q.y0) * 0.5f;
    float ah = q.head == HD_POINT ? rv_min(q.w * 0.8f, room) : q.head == HD_ROUND ? rv_min(hw, room) : rv_min(q.w * 0.16f, room);
    float lo = top - ah;
    for (int k = 0; k <= n; ++k) {
        float u = (float)k / (float)n;
        if (q.head == HD_POINT && ah > hw * 1.02f) {
            float r = (hw * hw + ah * ah) / (2 * hw), th = rv_atan2(ah, r - hw) * u;
            px[k] = a + r - r * rv_cos(th);
            py[k] = lo + r * rv_sin(th);
        } else if (q.head == HD_SEG) {
            float r = (hw * hw + ah * ah) / (2 * ah), ph = rv_atan2(hw, r - ah) * (1 - u);
            px[k] = q.t - r * rv_sin(ph);
            py[k] = lo + ah - r + r * rv_cos(ph);
        } else {
            float th = RV_PI * 0.5f * u;
            px[k] = q.t - hw * rv_cos(th);
            py[k] = lo + ah * rv_sin(th);
        }
    }
    px[0] = a; py[0] = lo;
    px[n] = q.t; py[n] = top;
    return n;
}

/* A box in wall space (x along, y up, z outward; outer face at z = 0) with
 * the inner face dimmed as indoors. */
bool WALL_IN = false;   /* building an inner wall: both faces indoors */


void wall_box(MB &b, float x0, float x1, float y0, float y1, float t, bool ends)
{
    if (x1 - x0 < 0.001f || y1 - y0 < 0.001f) return;
    V3 p[8];
    float z0 = -t, z1 = 0;
    p[0] = v3(x0, y0, z0); p[1] = v3(x1, y0, z0); p[2] = v3(x1, y1, z0); p[3] = v3(x0, y1, z0);
    p[4] = v3(x0, y0, z1); p[5] = v3(x1, y0, z1); p[6] = v3(x1, y1, z1); p[7] = v3(x0, y1, z1);
    u8 e = b.expo;
    if (WALL_IN) b.exposure(IN_EXPO);
    else b.expo = 255;
    b.fquad(p[4], p[5], p[6], p[7]);                 /* outer */
    b.fquad(p[3], p[7], p[6], p[2]);                 /* top */
    b.exposure(IN_EXPO);
    b.fquad(p[1], p[0], p[3], p[2]);                 /* inner */
    b.exposure(MID_EXPO);
    if (y0 > 0.01f) b.fquad(p[0], p[1], p[5], p[4]); /* under a lintel */
    if (ends) {
        b.fquad(p[0], p[4], p[7], p[3]);
        b.fquad(p[5], p[1], p[2], p[6]);
    }
    b.expo = e;
}

/* the matrix of side i of a section (see Section in rv_world.h) */
M4 side_matrix(const Section &s, int i, float t, float *len)
{
    M4 sm = BM * M4::translate(s.c.x, s.c.y, s.c.z) * M4::rot_y(s.yaw);
    float hw = s.w * 0.5f, hd = s.d * 0.5f;
    switch (i) {
    case 0: *len = s.w; return sm * M4::translate(-hw, 0, hd);
    case 1: *len = s.d - 2 * t; return sm * M4::translate(hw, 0, hd - t) * M4::rot_y(RV_PI * 0.5f);
    case 2: *len = s.w; return sm * M4::translate(hw, 0, -hd) * M4::rot_y(RV_PI);
    default: *len = s.d - 2 * t; return sm * M4::translate(-hw, 0, -hd + t) * M4::rot_y(-RV_PI * 0.5f);
    }
}

/* A straight wall in the builder's space, x from 0 to len, y from 0 to h,
 * with rectangular openings anywhere on it (doors, windows above doors).
 * It is cut into upright strips at the openings' edges; each strip is solid
 * where no opening covers it. Adds colliders where a strip is solid at foot
 * height. ragged > 0 breaks the top (a ruin). */
/* Breaks along a wall, sorted, inside [lo, hi], those closer than 2 mm
 * to the one before dropped. */
int sort_breaks(float *v, int n, float lo, float hi)
{
    for (int i = 0; i < n; ++i) v[i] = rv_clampf(v[i], lo, hi);
    for (int i = 1; i < n; ++i)
        for (int j = i; j > 0 && v[j] < v[j - 1]; --j) rv_swap(v[j], v[j - 1]);
    int m = 0;
    for (int i = 0; i < n; ++i)
        if (m == 0 || v[i] > v[m - 1] + 0.002f) v[m++] = v[i];
    return m;
}

/* Every break along the whole of the side being built, over both storeys:
 * each band of wall is cut at all of them, so the band below and the band
 * above (and the gable over them) meet vertex to vertex. */
const float *XB = 0;
int NXB = 0;
bool WALL_COVERED = false;   /* more wall stands on this band: no top faces */

bool wall_solid(const Opening *op, int nop, float x, float y)
{
    for (int i = 0; i < nop; ++i) {
        const Opening &q = op[i];
        if (x <= q.t - q.w * 0.5f || x >= q.t + q.w * 0.5f || y <= q.y0) continue;
        if (q.kind == OP_GAP || y < q.y1) return false;
    }
    return true;
}

/* A wall's faces on a grid cut at every opening's edges, so that each piece
 * meets its neighbours corner to corner. Pieces meeting partway along an
 * edge leave hairline cracks there, and those showed as lines up the wall
 * beside the windows. Only the reveals of the openings and the wall's own
 * ends and top get faces across its thickness. */
void wall_grid(MB &b, float h, float t, const Opening *op, int nop, const float *xs, int nx)
{
    enum { MX = 72, MY = 40 };
    float ys[MY];
    int ny = 0;
    ys[ny++] = 0;
    ys[ny++] = h;
    for (int i = 0; i < nop && ny < MY - 2; ++i) {
        if (op[i].y0 > 0.002f && op[i].y0 < h - 0.002f) ys[ny++] = op[i].y0;
        if (op[i].kind != OP_GAP && op[i].y1 > 0.002f && op[i].y1 < h - 0.002f) ys[ny++] = op[i].y1;
    }
    ny = sort_breaks(ys, ny, 0, h);
    if (nx > MX) nx = MX;
    static bool cell[MX][MY];
    for (int i = 0; i + 1 < nx; ++i)
        for (int j = 0; j + 1 < ny; ++j)
            cell[i][j] = wall_solid(op, nop, (xs[i] + xs[i + 1]) * 0.5f, (ys[j] + ys[j + 1]) * 0.5f);
    u8 e = b.expo;
    float z0 = -t, z1 = 0;
    for (int i = 0; i + 1 < nx; ++i) {
        for (int j = 0; j + 1 < ny; ++j) {
            if (!cell[i][j]) continue;
            float x0 = xs[i], x1 = xs[i + 1], y0 = ys[j], y1 = ys[j + 1];
            bool top = j + 2 >= ny ? !WALL_COVERED : !cell[i][j + 1];
            if (WALL_IN) b.exposure(IN_EXPO);
            else b.expo = 255;
            b.fquad(v3(x0, y0, z1), v3(x1, y0, z1), v3(x1, y1, z1), v3(x0, y1, z1));       /* outer */
            if (top) b.fquad(v3(x0, y1, z0), v3(x0, y1, z1), v3(x1, y1, z1), v3(x1, y1, z0));
            b.exposure(IN_EXPO);
            b.fquad(v3(x1, y0, z0), v3(x0, y0, z0), v3(x0, y1, z0), v3(x1, y1, z0));       /* inner */
            b.exposure(MID_EXPO);
            if (j > 0 && !cell[i][j - 1])                                                    /* under a lintel */
                b.fquad(v3(x0, y0, z0), v3(x1, y0, z0), v3(x1, y0, z1), v3(x0, y0, z1));
            if (i == 0 || !cell[i - 1][j])                                                   /* reveals and ends */
                b.fquad(v3(x0, y0, z0), v3(x0, y0, z1), v3(x0, y1, z1), v3(x0, y1, z0));
            if (i + 2 >= nx || !cell[i + 1][j])
                b.fquad(v3(x1, y0, z1), v3(x1, y0, z0), v3(x1, y1, z0), v3(x1, y1, z1));
        }
    }
    b.expo = e;
}

u32 FRAME_COL = 0, SILL_COL = 0;   /* the colours of the wall in hand's window frames and sills (0: the usual) */

void wall_run(MB &b, const M4 &m, float len, float h, float t, const Opening *op, int nop, float ragged, bool collide, int area)
{
    float xs[72];
    int nx = 0;
    xs[nx++] = 0;
    xs[nx++] = len;
    for (int i = 0; i < nop && nx < 38; ++i) {
        xs[nx++] = op[i].t - op[i].w * 0.5f;
        xs[nx++] = op[i].t + op[i].w * 0.5f;
    }
    for (int i = 0; i < NXB && nx < 70; ++i) xs[nx++] = XB[i];
    nx = sort_breaks(xs, nx, 0, len);
    V3 ax = m.dir(v3(1, 0, 0));
    float wyaw = rv_atan2(ax.x, ax.z) - RV_PI * 0.5f;
    float run0 = -1;    /* the start of a run of strips that block */
    for (int si = 0; si + 1 < nx; ++si) {
        float x0 = xs[si], x1 = xs[si + 1];
        bool blocks = false;
        if (x1 - x0 > 0.002f) {
            float xm = (x0 + x1) * 0.5f;
            /* the openings over this strip, by height */
            int ids[8], n = 0;
            for (int i = 0; i < nop && n < 8; ++i)
                if (xm > op[i].t - op[i].w * 0.5f && xm < op[i].t + op[i].w * 0.5f) ids[n++] = i;
            for (int i = 1; i < n; ++i)
                for (int j = i; j > 0 && op[ids[j]].y0 < op[ids[j - 1]].y0; --j) rv_swap(ids[j], ids[j - 1]);
            float top = h;
            if (ragged > 0) top = h * (1.0f - ragged * R->f());
            float y = 0;
            blocks = true;
            for (int k = 0; k < n; ++k) {
                const Opening &q = op[ids[k]];
                if (q.y0 <= 0.01f) blocks = false;
                if (q.y0 > y && y < top && ragged > 0) wall_box(b, x0, x1, y, rv_min(q.y0, top), t, true);
                if (q.kind == OP_GAP) { y = top; break; }
                y = rv_max(y, q.y1);
            }
            if (y < top && ragged > 0) wall_box(b, x0, x1, y, top, t, true);
        }
        if (blocks && run0 < 0) run0 = x0;
        bool end_run = run0 >= 0 && (!blocks || si + 2 >= nx);
        if (end_run && collide) {
            float rx1 = blocks ? x1 : x0;
            if (rx1 - run0 > 0.01f) {
                V3 c = m.point(v3((run0 + rx1) * 0.5f, 0, -t * 0.5f));
                int ci = W->add_box(c, (rx1 - run0) * 0.5f, t * 0.5f + 0.05f, wyaw, c.y - 1, c.y + h, area);
                if (ci >= 0 && !WALL_IN) W->col[ci].wall = true;
            }
            run0 = -1;
        }
        if (!blocks) run0 = -1;
    }
    /* a whole wall's faces (a ruin's ragged top is piece by piece) */
    if (ragged <= 0) wall_grid(b, h, t, op, nop, xs, nx);
    /* heads, panes, bars and sills */
    for (int i = 0; i < nop; ++i) {
        const Opening &q = op[i];
        float a = q.t - q.w * 0.5f, bb = q.t + q.w * 0.5f, top = q.y1;
        float hx[8], hy[8];
        int hn = head_curve(q, hx, hy);
        if (hn > 0) {
            /* the wall between the head's curve and the square of the
             * opening: a fan from each top corner, and a sliver over the
             * apex so no corner of a piece lies along another's edge */
            float mx = q.t;
            u8 e0 = b.expo;
            for (int pass = 0; pass < 2; ++pass) {
                float z = pass ? -t : 0.0f;
                if (pass || WALL_IN) b.exposure(IN_EXPO);
                else b.expo = 255;
                for (int k = 0; k < hn; ++k) {
                    V3 l0 = v3(hx[k], hy[k], z), l1 = v3(hx[k + 1], hy[k + 1], z);
                    V3 r0 = v3(2 * mx - hx[k], hy[k], z), r1 = v3(2 * mx - hx[k + 1], hy[k + 1], z);
                    if (!pass) { b.ftri(l0, l1, v3(a, top, z)); b.ftri(r0, v3(bb, top, z), r1); }
                    else { b.ftri(l1, l0, v3(a, top, z)); b.ftri(r1, v3(bb, top, z), r0); }
                }
                if (!pass) b.ftri(v3(a, top, z), v3(mx, hy[hn], z), v3(bb, top, z));
                else b.ftri(v3(a, top, z), v3(bb, top, z), v3(mx, hy[hn], z));
            }
            b.exposure(MID_EXPO);
            for (int k = 0; k < hn; ++k) {
                float x0 = hx[k], y0 = hy[k], x1 = hx[k + 1], y1 = hy[k + 1];
                b.fquad(v3(x0, y0, 0), v3(x0, y0, -t), v3(x1, y1, -t), v3(x1, y1, 0));
                b.fquad(v3(2 * mx - x0, y0, 0), v3(2 * mx - x1, y1, 0), v3(2 * mx - x1, y1, -t), v3(2 * mx - x0, y0, -t));
            }
            b.expo = e0;
        }
        if (q.kind == OP_WINDOW && ragged <= 0) {
            MB &g = *GLASS;
            M4 keep = g.m;
            g.m = m;
            Col gc = q.glass ? hexcol(q.glass, 0.55f) : col(0.55f, 0.62f, 0.66f, 0.38f);
            g.color(gc);
            g.fquad2(v3(a, q.y0, -t * 0.5f), v3(bb, q.y0, -t * 0.5f), v3(bb, q.y1, -t * 0.5f), v3(a, q.y1, -t * 0.5f));
            g.m = keep;
            Col kc = b.c;
            /* the glazing's cross and the sill; the finer levels glaze the
             * window in its own manner instead (opening_dress) */
            if (TIER >= 1 && (TIER <= 2 || q.bare)) {
                b.hex(q.glass ? 0x3a3530 : FRAME_COL ? FRAME_COL : 0xd8d0c0);
                b.box(q.t - 0.025f, q.y0, -t * 0.5f - 0.02f, q.t + 0.025f, q.y1, -t * 0.5f + 0.02f);
                b.box(a, (q.y0 + q.y1) * 0.5f - 0.025f, -t * 0.5f - 0.02f, bb, (q.y0 + q.y1) * 0.5f + 0.025f, -t * 0.5f + 0.02f);
            }
            if (TIER >= 1) {
                b.hex(SILL_COL ? SILL_COL : 0x9a958a);
                b.box(a - 0.05f, q.y0 - 0.06f, -0.02f, bb + 0.05f, q.y0, 0.1f);
            }
            b.c = kc;
        }
    }
}

enum RoofKind { RF_NONE, RF_GABLE_X, RF_GABLE_Z, RF_HIP, RF_FLAT, RF_PYRAMID, RF_THATCH_X, RF_THATCH_Z, RF_LEAN,
                RF_GAMBREL_X, RF_GAMBREL_Z, RF_MANSARD };

struct SecDesc {
    float cx, cz, yaw, w, d, h, t;
    int roof;
    float roof_h;
    u32 wall_col, roof_col;
    float ragged;          /* > 0: a ruin, roofless */
    Opening op[4][16];
    int nop[4];
    u32 floor_col;
    bool no_floor;
    bool jitter;
    bool no_wall[4];
    float storey;          /* > 0: an upper floor at this height, walls split there */
    Dress dr;              /* its dressings and ornament */
};

void sec_init(SecDesc &s, float cx, float cz, float w, float d, float h, float t)
{
    rv_memset(&s, 0, sizeof s);
    s.cx = cx; s.cz = cz; s.w = w; s.d = d; s.h = h; s.t = t;
    s.roof = RF_GABLE_X;
    s.roof_h = 2.5f;
    s.wall_col = 0x8a8780;
    s.roof_col = 0x3e4247;
    s.floor_col = 0x6a5a48;
    s.jitter = true;
}

Opening *sec_open(SecDesc &s, int side, float t, float w, float y0, float y1, int kind, u32 glass = 0)
{
    static Opening spare;
    if (s.nop[side] >= 16) return &spare;
    Opening &o = s.op[side][s.nop[side]++];
    o.t = t; o.w = w; o.y0 = y0; o.y1 = y1; o.kind = kind; o.glass = glass;
    /* an arch, and stained or leaded glass, come to a point */
    o.head = (kind == OP_ARCH || ((kind == OP_WINDOW || kind == OP_DOOR) && glass)) ? HD_POINT : HD_FLAT;
    o.bare = false;
    return &o;
}

/* side length as wall_run sees it, and the position along it of a point
 * given from the side's middle */
float side_len(const SecDesc &s, int side) { return (side & 1) ? s.d - 2 * s.t : s.w; }
float mid(const SecDesc &s, int side, float off) { return side_len(s, side) * 0.5f + off; }

/* the outline of a gabled roof's end, from the front eave over the ridge to
 * the back: np points (z from the middle, y above the wall top) */
int roof_prof(int roof, float hd, float rh, float *pz, float *py)
{
    if (roof == RF_GAMBREL_X || roof == RF_GAMBREL_Z) {
        pz[0] = hd; py[0] = 0;
        pz[1] = hd * 0.6f; py[1] = rh * 0.62f;
        pz[2] = 0; py[2] = rh;
        pz[3] = -hd * 0.6f; py[3] = rh * 0.62f;
        pz[4] = -hd; py[4] = 0;
        return 5;
    }
    pz[0] = hd; py[0] = 0;
    pz[1] = 0; py[1] = rh;
    pz[2] = -hd; py[2] = 0;
    return 3;
}

/* half the width of a gable end at a height above the wall top */
float prof_half(const float *pz, const float *py, int np, float y)
{
    int mid = np / 2;
    for (int i = 0; i < mid; ++i)
        if (y <= py[i + 1]) {
            float f = py[i + 1] - py[i] > 1e-4f ? (y - py[i]) / (py[i + 1] - py[i]) : 0;
            return rv_lerp(pz[i], pz[i + 1], f);
        }
    return 0;
}

/* The wall under a gable end, in wall space: its foot meets the wall below
 * vertex to vertex (a fan from the apex to the side's breaks, moved by shift
 * into the gable's own space), with the shoulders of a gambrel beside it. */
void gable_end(MB &b, float len, float h, float t, float shift, const float *pz, const float *py, int np)
{
    float bx[80];
    int n = 0;
    bx[n++] = 0;
    bx[n++] = len;
    for (int i = 0; i < NXB && n < 78; ++i) bx[n++] = XB[i] + shift;
    n = sort_breaks(bx, n, 0, len);
    int mid = np / 2;
    float ax = len * 0.5f, ay = h + py[mid];
    for (int pass = 0; pass < 2; ++pass) {
        float z = pass ? -t : 0.0f;
        if (pass) b.exposure(IN_EXPO);
        else b.expo = 255;
        V3 ap = v3(ax, ay, z);
        for (int k = 0; k + 1 < n; ++k) {
            if (!pass) b.ftri(v3(bx[k], h, z), v3(bx[k + 1], h, z), ap);
            else b.ftri(v3(bx[k + 1], h, z), v3(bx[k], h, z), ap);
        }
        for (int i = 1; i < mid; ++i) {
            V3 l0 = v3(ax - pz[i - 1], h + py[i - 1], z), lk = v3(ax - pz[i], h + py[i], z);
            V3 r0 = v3(ax + pz[i - 1], h + py[i - 1], z), rk = v3(ax + pz[i], h + py[i], z);
            if (!pass) { b.ftri(l0, ap, lk); b.ftri(r0, rk, ap); }
            else { b.ftri(l0, lk, ap); b.ftri(r0, ap, rk); }
        }
    }
    b.expo = 255;
}

/* One slope of a roof: e0 to e1 along its eaves, left to right as seen from
 * outside, r0 and r1 over them at its head (the same point, for a triangle). */
struct Slope { V3 e0, e1, r0, r1; };

/* the slopes of a roof with gable ends, its ridge along x: w long, the eaves
 * o beyond the walls and the verges oe beyond the gables */
int profile_slopes(float w, float o, float oe0, float oe1, const float *pz, const float *py, int np, Slope *sl)
{
    int n = 0, mid = np / 2;
    float x0 = -w * 0.5f - oe0, x1 = w * 0.5f + oe1;
    for (int i = 0; i + 1 < np; ++i) {
        bool front = i < mid;
        float zl = front ? pz[i] : pz[i + 1], yl = front ? py[i] : py[i + 1];
        float zh = front ? pz[i + 1] : pz[i], yh = front ? py[i + 1] : py[i];
        if ((front && i == 0) || (!front && i == np - 2)) {
            float run = rv_fabs(zl - zh), pitch = run > 1e-4f ? (yh - yl) / run : 0;
            zl += front ? o : -o;
            yl -= o * pitch;
        }
        Slope &q = sl[n++];
        if (front) { q.e0 = v3(x0, yl, zl); q.e1 = v3(x1, yl, zl); q.r0 = v3(x0, yh, zh); q.r1 = v3(x1, yh, zh); }
        else { q.e0 = v3(x1, yl, zl); q.e1 = v3(x0, yl, zl); q.r0 = v3(x1, yh, zh); q.r1 = v3(x0, yh, zh); }
    }
    return n;
}

/* the four slopes of a hipped roof over w by dd, rising rh from yb; its
 * planes pass through the wall tops when in is the walls' inset (0) */
int hip_slopes(float w, float dd, float rh, float o, float yb, Slope *sl)
{
    float hw = w * 0.5f, hd = dd * 0.5f, inset = rv_min(hw, hd);
    float rx = hw - inset, rz = hd - inset, drop = inset > 1e-4f ? o * rh / inset : 0;
    float ye = yb - drop, yr = yb + rh, X = hw + o, Z = hd + o;
    sl[0].e0 = v3(-X, ye, Z); sl[0].e1 = v3(X, ye, Z); sl[0].r0 = v3(-rx, yr, rz); sl[0].r1 = v3(rx, yr, rz);
    sl[1].e0 = v3(X, ye, Z); sl[1].e1 = v3(X, ye, -Z); sl[1].r0 = v3(rx, yr, rz); sl[1].r1 = v3(rx, yr, -rz);
    sl[2].e0 = v3(X, ye, -Z); sl[2].e1 = v3(-X, ye, -Z); sl[2].r0 = v3(rx, yr, -rz); sl[2].r1 = v3(-rx, yr, -rz);
    sl[3].e0 = v3(-X, ye, -Z); sl[3].e1 = v3(-X, ye, Z); sl[3].r0 = v3(-rx, yr, -rz); sl[3].r1 = v3(-rx, yr, rz);
    return 4;
}

/* a mansard: four steep slopes up to a deck, and a low hipped roof on it */
int mansard_slopes(float w, float dd, float rh, float o, Slope *sl)
{
    float hw = w * 0.5f, hd = dd * 0.5f;
    float rl = rh * 0.8f, m = rv_min(rl * 0.36f, rv_min(hw, hd) * 0.45f), drop = o * rl / m;
    float X = hw + o, Z = hd + o, x = hw - m, z = hd - m;
    sl[0].e0 = v3(-X, -drop, Z); sl[0].e1 = v3(X, -drop, Z); sl[0].r0 = v3(-x, rl, z); sl[0].r1 = v3(x, rl, z);
    sl[1].e0 = v3(X, -drop, Z); sl[1].e1 = v3(X, -drop, -Z); sl[1].r0 = v3(x, rl, z); sl[1].r1 = v3(x, rl, -z);
    sl[2].e0 = v3(X, -drop, -Z); sl[2].e1 = v3(-X, -drop, -Z); sl[2].r0 = v3(x, rl, -z); sl[2].r1 = v3(-x, rl, -z);
    sl[3].e0 = v3(-X, -drop, -Z); sl[3].e1 = v3(-X, -drop, Z); sl[3].r0 = v3(-x, rl, -z); sl[3].r1 = v3(-x, rl, z);
    return 4 + hip_slopes(2 * x, 2 * z, rh - rl, 0, rl, sl + 4);
}

void slope_faces(MB &b, const Slope *sl, int n)
{
    for (int i = 0; i < n; ++i) {
        const Slope &q = sl[i];
        if (dist(q.r0, q.r1) < 1e-3f) { b.ftri(q.e0, q.e1, q.r0); b.ftri(q.e1, q.e0, q.r0); }
        else { b.fquad(q.e0, q.e1, q.r1, q.r0); b.fquad(q.e1, q.e0, q.r0, q.r1); }
    }
}

/* A gabled dormer standing on a slope: x along the eaves from the slope's
 * middle, its face `in` up the slope from the eaves (measured level). */
void dormer(MB &b, const Slope &q, float x, float dw, float dh, float rise, float in, u32 wall, u32 roof, u32 frame)
{
    V3 along = norm(q.e1 - q.e0), us = q.r0 - q.e0;
    us = us - along * dot(us, along);                 /* straight up the slope */
    V3 fl = flat(us);
    float run = len(fl);
    if (run < 1e-3f) return;
    float pitch = us.y / run;
    if (pitch < 0.25f) return;
    /* its sill a little above the wall top (in: that height), however the roof leaves it */
    in = (in - q.e0.y) / pitch;
    V3 hin = fl * (1.0f / run), up = v3(0, 1, 0);
    V3 p0 = (q.e0 + q.e1) * 0.5f + along * x + hin * in + up * (in * pitch);
    V3 fbl = p0 - along * (dw * 0.5f), fbr = p0 + along * (dw * 0.5f);
    V3 ftl = fbl + up * dh, ftr = fbr + up * dh, fa = p0 + up * (dh + rise);
    V3 btl = ftl + hin * (dh / pitch), btr = ftr + hin * (dh / pitch), ba = fa + hin * ((dh + rise) / pitch);
    Col kc = b.c;
    float js = b.jitter, sn = b.snow;
    b.jitter = 0;
    b.hex(wall);
    b.snow = 0;
    b.fquad(fbl, fbr, ftr, ftl);
    b.ftri(ftl, ftr, fa);
    b.ftri(fbr, btr, ftr);
    b.ftri(fbl, ftl, btl);
    b.snow = sn;
    b.hex(roof);
    /* its roof oversails the face and the cheeks a little */
    V3 ov = hin * -0.12f, sd = along * 0.1f, dn = up * (-0.1f * rise / rv_max(dw * 0.5f, 0.1f));
    b.fquad(ftr + ov + sd + dn, btr + sd + dn, ba, fa + ov);
    b.fquad(btl - sd + dn, ftl + ov - sd + dn, fa + ov, ba);
    b.fquad(btr + sd + dn, ftr + ov + sd + dn, fa + ov, ba);
    b.fquad(ftl + ov - sd + dn, btl - sd + dn, ba, fa + ov);
    b.snow = 0;
    /* the window: dark glass, and from the middle level a frame and a bar
     * (a wide gable has it up in the gable itself) */
    V3 out = hin * -0.012f;
    float mx = dw * 0.5f - 0.14f, y0 = 0.16f, y1 = dh - 0.1f;
    if (dh < 0.7f) { mx = rv_min(0.5f, dw * 0.14f); y0 = dh + rise * 0.16f; y1 = dh + rise * 0.56f; }
    V3 g0 = p0 + out;
    b.hex(0x2a3238);
    b.fquad(g0 - along * mx + up * y0, g0 + along * mx + up * y0, g0 + along * mx + up * y1, g0 - along * mx + up * y1);
    if (TIER >= 2) {
        V3 o2 = hin * -0.03f;
        V3 c = p0 + o2;
        b.hex(frame ? frame : 0xd8d0c0);
        float fw = 0.05f;
        b.fquad(c - along * (mx + fw) + up * (y0 - fw), c + along * (mx + fw) + up * (y0 - fw), c + along * (mx + fw) + up * y0, c - along * (mx + fw) + up * y0);
        b.fquad(c - along * (mx + fw) + up * y1, c + along * (mx + fw) + up * y1, c + along * (mx + fw) + up * (y1 + fw), c - along * (mx + fw) + up * (y1 + fw));
        b.fquad(c - along * (mx + fw) + up * y0, c - along * mx + up * y0, c - along * mx + up * y1, c - along * (mx + fw) + up * y1);
        b.fquad(c + along * mx + up * y0, c + along * (mx + fw) + up * y0, c + along * (mx + fw) + up * y1, c + along * mx + up * y1);
        b.fquad(c - along * 0.02f + up * y0, c + along * 0.02f + up * y0, c + along * 0.02f + up * y1, c - along * 0.02f + up * y1);
        if (TIER >= 3) {
            float ym = (y0 + y1) * 0.5f;
            b.fquad(c - along * mx + up * (ym - 0.02f), c + along * mx + up * (ym - 0.02f), c + along * mx + up * (ym + 0.02f), c - along * mx + up * (ym + 0.02f));
        }
    }
    b.snow = sn;
    b.jitter = js;
    b.c = kc;
}

/* ---- dressings and ornament ---- */

/* The stretches of a wall between lo and hi that are solid over the heights
 * y0..y1: pairs written to out, their number returned. */
int solid_spans(const Opening *op, int nop, float lo, float hi, float y0, float y1, float *out, int cap)
{
    float a[20], b[20];
    int n = 0;
    for (int i = 0; i < nop && n < 20; ++i) {
        const Opening &q = op[i];
        if (q.y0 >= y1) continue;
        if (q.kind != OP_GAP && q.y1 <= y0) continue;
        a[n] = q.t - q.w * 0.5f;
        b[n] = q.t + q.w * 0.5f;
        ++n;
    }
    for (int i = 1; i < n; ++i)
        for (int j = i; j > 0 && a[j] < a[j - 1]; --j) { rv_swap(a[j], a[j - 1]); rv_swap(b[j], b[j - 1]); }
    int m = 0;
    float x = lo;
    for (int i = 0; i < n; ++i) {
        if (a[i] > x + 0.02f && m < cap) { out[m * 2] = x; out[m * 2 + 1] = rv_min(a[i], hi); ++m; }
        x = rv_max(x, b[i]);
        if (x >= hi) break;
    }
    if (x < hi - 0.02f && m < cap) { out[m * 2] = x; out[m * 2 + 1] = hi; ++m; }
    return m;
}

/* is the wall solid over the whole of a rectangle? */
bool solid_rect(const Opening *op, int nop, float x0, float x1, float y0, float y1)
{
    for (int i = 0; i < nop; ++i) {
        const Opening &q = op[i];
        if (x1 <= q.t - q.w * 0.5f || x0 >= q.t + q.w * 0.5f || q.y0 >= y1) continue;
        if (q.kind == OP_GAP || q.y1 > y0) return false;
    }
    return true;
}

/* a thin dark line along a wall: the lip of a board, a joint between courses */
void hline(MB &b, float x0, float x1, float y, float th, float z)
{
    b.fquad(v3(x0, y, z), v3(x1, y, z), v3(x1, y + th, z * 0.3f), v3(x0, y + th, z * 0.3f));
}
void vline(MB &b, float x, float y0, float y1, float th, float z)
{
    b.fquad(v3(x, y0, z), v3(x + th, y0, z), v3(x + th, y1, z), v3(x, y1, z));
}

/* a flat bar lying on a wall from (x0, y0) to (x1, y1), wd wide, its face at z */
void bar(MB &b, float x0, float y0, float x1, float y1, float wd, float z)
{
    float dx = x1 - x0, dy = y1 - y0, l = rv_sqrt(dx * dx + dy * dy);
    if (l < 1e-3f) return;
    float nx = -dy / l * wd * 0.5f, ny = dx / l * wd * 0.5f;
    b.fquad(v3(x0 - nx, y0 - ny, z), v3(x1 - nx, y1 - ny, z), v3(x1 + nx, y1 + ny, z), v3(x0 + nx, y0 + ny, z));
}

/* The make of a wall, drawn on it in fine lines: the laps of clapboards and
 * shingles, the joints of ashlar and brick, the stones of rubble, the boards
 * of a boarded wall. In wall space, over one band whose foot is y0b above
 * the wall's own; gable: the outline of the gable end above, or 0. */
void wall_lines(MB &tr, const Dress &dr, u32 wall, float len, float hb, float y0b, const Opening *op, int nop)
{
    if (TIER < 3) return;
    bool fine = TIER >= 4;
    float sp[12];
    switch (dr.mat) {
    case WM_BOARD: case WM_SHINGLE: case WM_LOG: case WM_ASHLAR: case WM_BRICK: {
        float step = dr.mat == WM_BOARD ? (fine ? 0.14f : 0.28f) : dr.mat == WM_SHINGLE ? (fine ? 0.18f : 0.36f)
                   : dr.mat == WM_LOG ? 0.27f : dr.mat == WM_ASHLAR ? (fine ? 0.34f : 0.51f) : (fine ? 0.225f : 0.45f);
        float th = dr.mat == WM_LOG ? 0.045f : dr.mat == WM_BRICK ? 0.014f : 0.022f;
        tr.hex(shade(wall, dr.mat == WM_BRICK ? 1.2f : dr.mat == WM_LOG ? 0.6f : dr.mat == WM_ASHLAR ? 0.8f : 0.76f));
        int k0 = (int)(y0b / step) + 1;
        for (int k = k0;; ++k) {
            float y = k * step - y0b;
            if (y > hb - 0.03f) break;
            if (y < 0.03f) continue;
            int n = solid_spans(op, nop, 0, len, y - 0.01f, y + th + 0.01f, sp, 6);
            for (int i = 0; i < n; ++i) hline(tr, sp[i * 2], sp[i * 2 + 1], y, th, 0.016f);
            if (dr.mat == WM_ASHLAR && fine) {
                /* upright joints, breaking bond from course to course */
                for (float x = (k & 1) ? 0.45f : 0.9f; x < len - 0.2f; x += 0.9f)
                    if (y + step < hb && solid_rect(op, nop, x - 0.02f, x + 0.03f, y, y + step)) vline(tr, x, y + th, y + step, 0.014f, 0.012f);
            }
        }
        break;
    }
    case WM_PLANK: {
        float step = fine ? 0.22f : 0.44f;
        tr.hex(shade(wall, 0.7f));
        for (float x = step * 0.5f; x < len - 0.05f; x += step) {
            /* from the foot up, broken at the openings over it */
            float y = 0;
            while (y < hb - 0.05f) {
                float y1 = hb;
                bool blocked = false;
                for (int i = 0; i < nop; ++i) {
                    const Opening &q = op[i];
                    if (x <= q.t - q.w * 0.5f - 0.02f || x >= q.t + q.w * 0.5f + 0.02f) continue;
                    float top = q.kind == OP_GAP ? hb : q.y1;
                    if (q.y0 <= y + 0.01f && top > y) { y = top; blocked = true; break; }
                    if (q.y0 > y) y1 = rv_min(y1, q.y0);
                }
                if (blocked) continue;
                if (y1 - y > 0.05f) vline(tr, x, y, y1, 0.02f, 0.012f);
                y = y1 + 0.001f;
                if (y1 >= hb) break;
            }
        }
        break;
    }
    case WM_RUBBLE: {
        /* some of its stones, proud of the rest */
        int n = (int)(len * hb * (fine ? 2.4f : 0.9f));
        for (int i = 0; i < n; ++i) {
            float w = TR.f(0.2f, 0.5f), h = TR.f(0.13f, 0.28f);
            float x = TR.f(0.04f, rv_max(0.05f, len - w - 0.04f)), y = TR.f(0.04f, rv_max(0.05f, hb - h - 0.04f));
            float k = TR.f(0.84f, 1.13f);
            if (!solid_rect(op, nop, x - 0.1f, x + w + 0.1f, y - 0.1f, y + h + 0.1f)) continue;
            tr.hex(shade(wall, k));
            tr.fquad(v3(x, y, 0.012f), v3(x + w, y, 0.012f), v3(x + w, y + h, 0.012f), v3(x, y + h, 0.012f));
        }
        break;
    }
    default: break;
    }
}

/* the same lines carried up a gable end: len wide, from its foot at h */
void gable_lines(MB &tr, const Dress &dr, u32 wall, float len, float h, const float *pz, const float *py, int np)
{
    if (TIER < 3) return;
    bool fine = TIER >= 4;
    float top = py[np / 2];
    if (dr.mat == WM_BOARD || dr.mat == WM_SHINGLE || dr.mat == WM_LOG || dr.mat == WM_ASHLAR || dr.mat == WM_BRICK) {
        float step = dr.mat == WM_BOARD ? (fine ? 0.14f : 0.28f) : dr.mat == WM_SHINGLE ? (fine ? 0.18f : 0.36f)
                   : dr.mat == WM_LOG ? 0.27f : dr.mat == WM_ASHLAR ? (fine ? 0.34f : 0.51f) : (fine ? 0.225f : 0.45f);
        float th = dr.mat == WM_LOG ? 0.045f : dr.mat == WM_BRICK ? 0.014f : 0.022f;
        tr.hex(shade(wall, dr.mat == WM_BRICK ? 1.2f : dr.mat == WM_LOG ? 0.6f : dr.mat == WM_ASHLAR ? 0.8f : 0.76f));
        for (int k = (int)(h / step) + 1;; ++k) {
            float y = k * step - h;
            if (y > top - 0.15f) break;
            float hw = prof_half(pz, py, np, y + th) - 0.04f;
            if (hw > 0.1f) hline(tr, len * 0.5f - hw, len * 0.5f + hw, h + y, th, 0.016f);
        }
    } else if (dr.mat == WM_PLANK) {
        float step = fine ? 0.22f : 0.44f;
        tr.hex(shade(wall, 0.7f));
        for (float x = step * 0.5f; x < len - 0.05f; x += step) {
            /* up to the rake over it */
            float off = rv_fabs(x - len * 0.5f), y = 0;
            for (int i = 0; i < np / 2; ++i)
                if (off <= pz[i] && off >= pz[i + 1]) {
                    float f = pz[i] - pz[i + 1] > 1e-4f ? (pz[i] - off) / (pz[i] - pz[i + 1]) : 0;
                    y = rv_lerp(py[i], py[i + 1], f);
                }
            if (y > 0.1f) vline(tr, x, h, h + y - 0.03f, 0.02f, 0.012f);
        }
    }
}

/* The timbers of a half-timbered wall: sill and plate, posts at the ends
 * and beside every opening and between, a rail at the window sills, braces
 * in the end panels. They show from as far as the wall does, so they belong
 * to it and not to its ornament. */
void timber_frame(MB &b, const Dress &dr, float len, float hb, const Opening *op, int nop)
{
    if (TIER < 1) return;
    const float bw = 0.15f, z = 0.022f;
    Col kc = b.c;
    u8 e0 = b.expo;
    b.expo = 255;
    b.hex(dr.beam ? dr.beam : 0x3a2c20);
    float px[48];
    int n = 0;
    px[n++] = 0;
    px[n++] = len - bw;
    float rail = hb * 0.45f;
    for (int i = 0; i < nop && n < 40; ++i) {
        const Opening &q = op[i];
        if (q.kind == OP_GAP) continue;
        px[n++] = q.t - q.w * 0.5f - bw;
        px[n++] = q.t + q.w * 0.5f;
        if (q.kind == OP_WINDOW && q.y0 > 0.3f) rail = rv_min(rail, q.y0 - bw - 0.04f);
    }
    for (int i = 1; i < n; ++i)
        for (int j = i; j > 0 && px[j] < px[j - 1]; --j) rv_swap(px[j], px[j - 1]);
    /* studs between, where the posts stand far apart */
    int base = n;
    for (int i = 0; i + 1 < base && n < 46; ++i) {
        float gap = px[i + 1] - px[i];
        if (gap > 1.5f) {
            int k = (int)(gap / 1.1f);
            for (int j = 1; j <= k && n < 46; ++j) px[n++] = px[i] + gap * j / (k + 1);
        }
    }
    float sp[12];
    for (int i = 0; i < n; ++i) {
        float x = rv_clampf(px[i], 0, len - bw);
        /* a post, in the lengths where the wall stands behind it */
        float y = 0;
        while (y < hb - 0.02f) {
            float y1 = hb;
            bool blocked = false;
            for (int k = 0; k < nop; ++k) {
                const Opening &q = op[k];
                if (x + bw <= q.t - q.w * 0.5f + 0.01f || x >= q.t + q.w * 0.5f - 0.01f) continue;
                float top = q.kind == OP_GAP ? hb : q.y1;
                if (q.y0 <= y + 0.01f && top > y) { y = top; blocked = true; break; }
                if (q.y0 > y) y1 = rv_min(y1, q.y0);
            }
            if (blocked) continue;
            if (y1 - y > 0.05f) b.box(x, y, 0, x + bw, y1, z, FRONT);
            y = y1 + 0.001f;
            if (y1 >= hb) break;
        }
    }
    float ry[3] = {0.0f, rail, hb - bw};
    for (int r = 0; r < 3; ++r) {
        if (r == 1 && (rail < 0.5f || rail > hb - 0.6f)) continue;
        int m = solid_spans(op, nop, 0, len, ry[r] + 0.01f, ry[r] + bw - 0.01f, sp, 6);
        for (int i = 0; i < m; ++i) b.box(sp[i * 2], ry[r], 0, sp[i * 2 + 1], ry[r] + bw, z + 0.004f, FRONT);
    }
    /* braces in the end panels, foot to rail */
    if (TIER >= 2 && rail > 0.6f && rail < hb - 0.6f) {
        float w = rv_min(0.9f, len * 0.2f);
        if (solid_rect(op, nop, 0, w + bw, bw, rail)) bar(b, bw, bw, bw + w, rail, bw * 0.8f, z - 0.004f);
        if (solid_rect(op, nop, len - w - bw, len, bw, rail)) bar(b, len - bw, bw, len - bw - w, rail, bw * 0.8f, z - 0.004f);
    }
    b.expo = e0;
    b.c = kc;
}

/* is there room on the wall beside an opening, from x0 to x1 over its
 * height, clear of the other openings and of the wall's ends? */
bool clear_beside(const Opening *op, int nop, int self, float x0, float x1, float len)
{
    if (x0 < 0.06f || x1 > len - 0.06f) return false;
    const Opening &s = op[self];
    for (int i = 0; i < nop; ++i) {
        if (i == self) continue;
        const Opening &q = op[i];
        if (q.y0 >= s.y1 || (q.kind != OP_GAP && q.y1 <= s.y0)) continue;
        /* its own shutters or casing want as much again */
        float m = x1 - x0;
        if (x1 > q.t - q.w * 0.5f - m && x0 < q.t + q.w * 0.5f + m) return false;
    }
    return true;
}

/* A hood along an arched head: pieces following the curve, a little out
 * from the opening and proud of the wall. */
void hood_mould(MB &b, const Opening &q, float off, float wd, float z)
{
    float hx[8], hy[8];
    int n = head_curve(q, hx, hy);
    if (n <= 0) return;
    float mx = q.t;
    for (int k = 0; k < n; ++k) {
        /* pushed out from the opening's middle */
        float x0 = hx[k], y0 = hy[k], x1 = hx[k + 1], y1 = hy[k + 1];
        float cx = mx, cy = hy[0];
        float d0 = rv_sqrt((x0 - cx) * (x0 - cx) + (y0 - cy) * (y0 - cy)), d1 = rv_sqrt((x1 - cx) * (x1 - cx) + (y1 - cy) * (y1 - cy));
        float k0 = d0 > 1e-3f ? (d0 + off) / d0 : 1, k1 = d1 > 1e-3f ? (d1 + off) / d1 : 1;
        float ax = cx + (x0 - cx) * k0, ay = cy + (y0 - cy) * k0, bx = cx + (x1 - cx) * k1, by = cy + (y1 - cy) * k1;
        bar(b, ax, ay, bx, by, wd, z);
        bar(b, 2 * mx - bx, by, 2 * mx - ax, ay, wd, z);
    }
}

/* The dressings of one opening and its ornament. b is the wall's own mesh:
 * what goes there shows from afar (a surround, shutters, a door's case and
 * hood). tr is the ornament: glazing bars, louvres, mouldings. */
void opening_dress(MB &b, MB &tr_far, const Dress &dr, const Opening *op, int nop, int i, float len, float t, u32 wall)
{
    const Opening &q = op[i];
    if (q.bare || q.kind == OP_GAP || TIER < 2) return;
    /* below the levels that keep ornament apart, what there is of it goes
     * in the shell: the ornament meshes are not drawn there at all */
    MB &tr = TIER >= 3 ? tr_far : b;
    float a = q.t - q.w * 0.5f, bb = q.t + q.w * 0.5f, zc = -t * 0.5f;
    u32 trim = dr.trim, frame = q.glass ? 0x3a3530 : dr.frame ? dr.frame : 0xd8d0c0;
    Col kb = b.c, kt = tr.c;
    u8 e0 = b.expo;
    b.expo = 255;
    float hx[8], hy[8];
    int hn = head_curve(q, hx, hy);
    float spring = hn > 0 ? hy[0] : q.y1;
    if (q.kind == OP_WINDOW && dr.win != WS_SLIT) {
        bool wide = false;
        if (dr.shutter && hn == 0) {
            float sw = rv_min(q.w * 0.5f, 0.48f), g = trim ? 0.09f : 0.02f;
            if (clear_beside(op, nop, i, a - g - sw, a - g, len) && clear_beside(op, nop, i, bb + g, bb + g + sw, len)) {
                wide = true;
                for (int side = 0; side < 2; ++side) {
                    float x0 = side ? bb + g : a - g - sw, x1 = x0 + sw;
                    b.hex(dr.shutter);
                    b.box(x0, q.y0, 0, x1, q.y1, 0.03f, FRONT);
                    if (TIER >= 4) {
                        /* louvres */
                        tr.hex(shade(dr.shutter, 0.72f));
                        for (float y = q.y0 + 0.09f; y < q.y1 - 0.08f; y += 0.075f) hline(tr, x0 + 0.05f, x1 - 0.05f, y, 0.03f, 0.05f);
                        tr.hex(shade(dr.shutter, 1.12f));
                        tr.box(x0, q.y0, 0.03f, x0 + 0.045f, q.y1, 0.042f, FRONT);
                        tr.box(x1 - 0.045f, q.y0, 0.03f, x1, q.y1, 0.042f, FRONT);
                    } else if (TIER >= 3) {
                        tr.hex(shade(dr.shutter, 0.8f));
                        float ym = (q.y0 + q.y1) * 0.5f;
                        tr.box(x0 + 0.06f, q.y0 + 0.07f, 0.03f, x1 - 0.06f, ym - 0.04f, 0.038f, FRONT);
                        tr.box(x0 + 0.06f, ym + 0.04f, 0.03f, x1 - 0.06f, q.y1 - 0.07f, 0.038f, FRONT);
                    }
                }
            }
        }
        (void)wide;
        if (trim) {
            b.hex(trim);
            b.box(a - 0.08f, q.y0, 0, a, spring, 0.035f, FRONT);
            b.box(bb, q.y0, 0, bb + 0.08f, spring, 0.035f, FRONT);
            if (hn == 0) {
                b.box(a - 0.1f, q.y1, 0, bb + 0.1f, q.y1 + 0.13f, 0.045f, FRONT);
                if (TIER >= 3 && dr.mat == WM_BRICK) {
                    /* a keystone */
                    tr.hex(trim);
                    tr.box(q.t - 0.08f, q.y1 - 0.01f, 0, q.t + 0.08f, q.y1 + 0.17f, 0.065f, FRONT);
                }
                if (TIER >= 4) {
                    tr.hex(shade(trim, 1.06f));
                    tr.box(a - 0.12f, q.y1 + 0.13f, 0, bb + 0.12f, q.y1 + 0.17f, 0.065f, FRONT);
                }
            } else {
                tr.hex(trim);
                hood_mould(tr, q, 0.07f, 0.12f, 0.04f);
                if (TIER >= 4) { tr.hex(shade(trim, 0.86f)); hood_mould(tr, q, 0.15f, 0.045f, 0.06f); }
            }
        }
        /* the glazing, in the manner of the house */
        if (TIER >= 3) {
            tr.hex(frame);
            float z0 = zc - 0.022f, z1 = zc + 0.022f;
            const int SIDES = 1 + 2 + 16 + 32, FLATS = 4 + 8 + 16 + 32;
            int win = dr.win;
            if (hn > 0 && win != WS_ROUND) win = WS_LANCET;
            if (win == WS_SASH || win == WS_PLAIN || win == WS_ROUND) {
                int nv = win == WS_PLAIN ? 1 : q.w >= 0.95f ? 2 : 1;
                int nh = win == WS_PLAIN ? 1 : rv_clamp((int)((spring - q.y0) / 0.42f + 0.5f) - 1, 1, 5);
                if (!(nh & 1)) ++nh;                     /* a meeting rail in the middle */
                for (int k = 1; k <= nv; ++k) {
                    float x = a + q.w * k / (nv + 1);
                    tr.box(x - 0.016f, q.y0, z0, x + 0.016f, q.y1, z1, SIDES);
                }
                for (int k = 1; k <= nh; ++k) {
                    float y = q.y0 + (spring - q.y0) * k / (nh + 1), th = k == (nh + 1) / 2 ? 0.028f : 0.016f;
                    tr.box(a, y - th, z0, bb, y + th, z1, FLATS);
                }
                if (hn > 0) {
                    /* a fanlight's spokes */
                    tr.box(a, spring - 0.02f, z0, bb, spring + 0.02f, z1, FLATS);
                    for (int k = 1; k < 4; ++k) {
                        float an = RV_PI * k / 4.0f;
                        bar(tr, q.t, spring, q.t + rv_cos(an) * q.w * 0.5f, spring + rv_sin(an) * (hy[hn] - spring), 0.03f, z1);
                        bar(tr, q.t + rv_cos(an) * q.w * 0.5f, spring + rv_sin(an) * (hy[hn] - spring), q.t, spring, 0.03f, z0);
                    }
                }
            } else if (win == WS_CASEMENT) {
                tr.box(q.t - 0.022f, q.y0, z0, q.t + 0.022f, q.y1, z1, SIDES);
                float yt = q.y0 + (q.y1 - q.y0) * 0.68f;
                tr.box(a, yt - 0.022f, z0, bb, yt + 0.022f, z1, FLATS);
                if (TIER >= 4) {
                    /* small leaded panes */
                    for (int k = 1; k <= 2; ++k) {
                        float y = q.y0 + (yt - q.y0) * k / 3.0f;
                        tr.box(a, y - 0.01f, z0, bb, y + 0.01f, z1, FLATS);
                    }
                    for (int k = 0; k < 2; ++k) {
                        float x = k ? q.t + q.w * 0.25f : q.t - q.w * 0.25f;
                        tr.box(x - 0.01f, q.y0, z0, x + 0.01f, q.y1, z1, SIDES);
                    }
                }
            } else if (win == WS_LANCET) {
                /* a mullion parting into the head, and saddle bars */
                bool two = q.w >= 0.85f;
                if (two) {
                    tr.box(q.t - 0.03f, q.y0, z0 - 0.02f, q.t + 0.03f, spring, z1 + 0.02f, SIDES);
                    float ux = hx[hn > 1 ? hn / 2 : 0], uy = hy[hn > 1 ? hn / 2 : 0];
                    if (hn > 1) {
                        for (int pass = 0; pass < 2; ++pass) {
                            float z = pass ? z0 - 0.02f : z1 + 0.02f;
                            if (!pass) { bar(tr, q.t, spring, ux, uy, 0.055f, z); bar(tr, q.t, spring, 2 * q.t - ux, uy, 0.055f, z); }
                            else { bar(tr, ux, uy, q.t, spring, 0.055f, z); bar(tr, 2 * q.t - ux, uy, q.t, spring, 0.055f, z); }
                        }
                    }
                }
                if (TIER >= 4)
                    for (float y = q.y0 + 0.45f; y < spring - 0.1f; y += 0.45f) tr.box(a, y - 0.012f, z0, bb, y + 0.012f, z1, FLATS);
            }
            if (TIER >= 4) {
                /* the frame the glass sits in */
                tr.box(a, q.y0, z0, a + 0.035f, q.y1, z1, 2 + 16 + 32);
                tr.box(bb - 0.035f, q.y0, z0, bb, q.y1, z1, 1 + 16 + 32);
                tr.box(a, q.y0, z0, bb, q.y0 + 0.035f, z1, 8 + 16 + 32);
            }
        }
    } else if (q.kind == OP_DOOR && q.y0 <= 0.01f) {
        int hood = dr.hood;
        u32 tc = trim ? trim : shade(wall, 0.86f);
        if (hood != DH_NONE && hn == 0 && clear_beside(op, nop, i, a - 0.16f, a - 0.02f, len) && clear_beside(op, nop, i, bb + 0.02f, bb + 0.16f, len)) {
            b.hex(tc);
            /* the case: pilasters or plain boards, and a head */
            b.box(a - 0.15f, 0, 0, a, q.y1, 0.05f, FRONT);
            b.box(bb, 0, 0, bb + 0.15f, q.y1, 0.05f, FRONT);
            b.box(a - 0.2f, q.y1, 0, bb + 0.2f, q.y1 + 0.2f, 0.07f, FRONT);
            float y = q.y1 + 0.2f;
            if (hood == DH_PEDIMENT) {
                float ph = 0.38f, x0 = a - 0.26f, x1 = bb + 0.26f;
                b.box(x0, y, 0, x1, y + 0.06f, 0.14f, FRONT);
                y += 0.06f;
                b.ftri(v3(x0, y, 0.1f), v3(x1, y, 0.1f), v3(q.t, y + ph, 0.1f));
                b.fquad(v3(x0, y, 0), v3(x0, y, 0.1f), v3(q.t, y + ph, 0.1f), v3(q.t, y + ph, 0));
                b.fquad(v3(x1, y, 0.1f), v3(x1, y, 0), v3(q.t, y + ph, 0), v3(q.t, y + ph, 0.1f));
                if (TIER >= 3) {
                    tr.hex(shade(tc, 1.08f));
                    bar(tr, x0 - 0.02f, y + 0.03f, q.t, y + ph + 0.04f, 0.07f, 0.16f);
                    bar(tr, q.t, y + ph + 0.04f, x1 + 0.02f, y + 0.03f, 0.07f, 0.16f);
                }
            } else if (hood == DH_HOOD) {
                /* a flat hood on brackets */
                float x0 = a - 0.3f, x1 = bb + 0.3f;
                b.box(x0, y, 0, x1, y + 0.08f, 0.55f, FRONT);
                if (TIER >= 3) {
                    tr.hex(tc);
                    for (int side = 0; side < 2; ++side) {
                        float x = side ? bb + 0.08f : a - 0.14f;
                        tr.ftri(v3(x, y - 0.45f, 0.05f), v3(x, y, 0.5f), v3(x, y, 0.05f));
                        tr.ftri(v3(x + 0.06f, y - 0.45f, 0.05f), v3(x + 0.06f, y, 0.05f), v3(x + 0.06f, y, 0.5f));
                        tr.fquad(v3(x, y - 0.45f, 0.05f), v3(x + 0.06f, y - 0.45f, 0.05f), v3(x + 0.06f, y, 0.5f), v3(x, y, 0.5f));
                    }
                }
            } else if (hood == DH_FAN) {
                /* a fanlight: a half round of dark glass and its spokes */
                float r = q.w * 0.5f;
                int sg = TIER >= 4 ? 10 : 6;
                b.hex(0x2a3238);
                for (int k = 0; k < sg; ++k) {
                    float a0 = RV_PI * k / sg, a1 = RV_PI * (k + 1) / sg;
                    b.ftri(v3(q.t, y, 0.03f), v3(q.t + rv_cos(a0) * r, y + rv_sin(a0) * r, 0.03f), v3(q.t + rv_cos(a1) * r, y + rv_sin(a1) * r, 0.03f));
                }
                b.hex(tc);
                for (int k = 0; k < sg; ++k) {
                    float a0 = RV_PI * k / sg, a1 = RV_PI * (k + 1) / sg;
                    bar(b, q.t + rv_cos(a0) * (r + 0.05f), y + rv_sin(a0) * (r + 0.05f), q.t + rv_cos(a1) * (r + 0.05f), y + rv_sin(a1) * (r + 0.05f), 0.11f, 0.05f);
                }
                if (TIER >= 3) {
                    tr.hex(0xd8d0c0);
                    for (int k = 1; k < 5; ++k) {
                        float an = RV_PI * k / 5.0f;
                        bar(tr, q.t, y, q.t + rv_cos(an) * r, y + rv_sin(an) * r, 0.025f, 0.04f);
                    }
                }
            }
            if (TIER >= 4) {
                /* the pilasters' caps and feet */
                tr.hex(shade(tc, 1.07f));
                for (int side = 0; side < 2; ++side) {
                    float x0 = side ? bb - 0.02f : a - 0.17f;
                    tr.box(x0, q.y1 - 0.1f, 0, x0 + 0.19f, q.y1, 0.07f, FRONT);
                    tr.box(x0, 0, 0, x0 + 0.19f, 0.16f, 0.07f, FRONT);
                }
            }
        } else if (hn > 0 && trim) {
            tr.hex(trim);
            hood_mould(tr, q, 0.08f, 0.14f, 0.045f);
            if (TIER >= 4) { tr.hex(shade(trim, 0.86f)); hood_mould(tr, q, 0.18f, 0.05f, 0.065f); }
        }
        /* a doorstep */
        b.hex(0x8a867c);
        b.box(a - 0.12f, -0.3f, 0, bb + 0.12f, 0.03f, 0.42f, FRONT);
    } else if (q.kind == OP_ARCH && trim && TIER >= 3) {
        tr.hex(trim);
        hood_mould(tr, q, 0.08f, 0.14f, 0.04f);
    }
    b.expo = e0;
    b.c = kb;
    tr.c = kt;
}

/* The dressings of one band of a wall: quoins at the corners (on the two
 * long sides, which own them), a string course at an upper storey's foot, a
 * cornice at the top. Plain forms go on the wall itself; their finer parts
 * (blocks, dentils, brackets) are ornament. */
void wall_dress(MB &b, MB &tr_far, const Dress &dr, u32 wall, int side, float len, float hb, float t, bool upper, bool top, bool gable_over, float pitch)
{
    if (TIER < 2) return;
    MB &tr = TIER >= 3 ? tr_far : b;
    Col kb = b.c, kt = tr.c;
    u8 e0 = b.expo;
    b.expo = 255;
    u32 trim = dr.trim ? dr.trim : shade(wall, 1.1f);
    bool own = !(side & 1);
    if (dr.quoins && own) {
        bool boards = dr.mat == WM_BOARD || dr.mat == WM_SHINGLE || dr.mat == WM_PLANK || dr.mat == WM_LOG;
        float qw = boards ? 0.16f : 0.34f, qd = boards ? 0.16f : rv_min(0.34f, t);
        b.hex(trim);
        b.box(-0.03f, 0, -qd, qw, hb, 0.03f, 1 + 4 + 8 + 32);
        b.box(len - qw, 0, -qd, len + 0.03f, hb, 0.03f, 2 + 4 + 8 + 32);
        if (!boards && TIER >= 3) {
            /* the blocks, long and short by turns */
            float bh = TIER >= 4 ? 0.3f : 0.42f;
            int n = rv_max(1, (int)(hb / bh + 0.5f));
            float step = hb / n;
            tr.hex(shade(trim, 1.05f));
            for (int k = 0; k < n; ++k) {
                bool lg = (k & 1) != 0;
                float w = lg ? 0.52f : 0.3f, dd = rv_min(lg ? 0.3f : 0.52f, t + 0.02f);
                float y0 = k * step + 0.012f, y1 = (k + 1) * step - 0.012f;
                tr.box(-0.05f, y0, -dd, w, y1, 0.05f, 1 + 4 + 8 + 32);
                tr.box(len - w, y0, -dd, len + 0.05f, y1, 0.05f, 2 + 4 + 8 + 32);
            }
        }
    }
    if (dr.string && upper) {
        float e = own ? 0.05f : 0.0f;
        b.hex(trim);
        b.box(-e, -0.07f, 0, len + e, 0.08f, 0.05f, FRONT);
    }
    bool eaves = top && !gable_over;
    float ctop = hb - 0.1f * pitch - 0.01f;
    if (dr.cornice && eaves) {
        float e = own ? 0.1f : 0.0f;
        b.hex(trim);
        b.box(-e, ctop - 0.2f, 0, len + e, ctop, 0.1f, FRONT);
        if (TIER >= 3) {
            e = own ? 0.05f : 0.0f;
            tr.hex(shade(trim, 0.94f));
            tr.box(-e, ctop - 0.3f, 0, len + e, ctop - 0.2f, 0.05f, FRONT);
        }
        if (TIER >= 4) {
            /* dentils */
            tr.hex(trim);
            for (float x = 0.06f; x < len - 0.1f; x += 0.19f) tr.box(x, ctop - 0.29f, 0.05f, x + 0.09f, ctop - 0.21f, 0.09f, FRONT);
        }
    }
    if (dr.brackets && eaves && TIER >= 3) {
        /* brackets under the eaves, their heads following the roof */
        tr.hex(trim);
        float sp = TIER >= 4 ? 0.62f : 1.24f, out = 0.26f;
        int n = rv_max(2, (int)(len / sp + 0.5f));
        float ya = hb - 0.03f, yb = hb - out * pitch - 0.03f, y0 = rv_min(yb, ya - 0.2f) - 0.2f;
        for (int k = 0; k <= n; ++k) {
            float x = rv_clampf(len * k / n, 0.06f, len - 0.06f) - 0.04f;
            tr.fquad(v3(x, y0, 0.0f), v3(x + 0.08f, y0, 0.0f), v3(x + 0.08f, yb, out), v3(x, yb, out));
            tr.ftri(v3(x, y0, 0), v3(x, yb, out), v3(x, ya, 0));
            tr.ftri(v3(x + 0.08f, y0, 0), v3(x + 0.08f, ya, 0), v3(x + 0.08f, yb, out));
        }
    }
    b.expo = e0;
    b.c = kb;
    tr.c = kt;
}

/* Steps up a gable (a crow-stepped gable): in wall space, the gable len
 * wide with its foot at h. */
void crow_steps(MB &b, float len, float h, float rh, float t)
{
    int n = rv_clamp((int)(len * 0.5f / 0.55f), 3, 9);
    float sw = len * 0.5f / (n + 0.5f);
    u8 e0 = b.expo;
    b.expo = 255;
    for (int k = 0; k < n; ++k) {
        float x0 = k * sw, x1 = x0 + sw + 0.02f;
        float yb = h + rh * (x0 / (len * 0.5f)) - 0.05f, yt = h + rh * ((x0 + sw) / (len * 0.5f)) + 0.26f;
        b.box(x0 - 0.02f, yb, -t, x1, yt, 0.02f);
        b.box(len - x1, yb, -t, len - x0 + 0.02f, yt, 0.02f);
    }
    b.box(len * 0.5f - sw * 0.5f - 0.02f, h + rh - rh * (sw * 0.5f / (len * 0.5f)) - 0.05f, -t, len * 0.5f + sw * 0.5f + 0.02f, h + rh + 0.34f, 0.02f);
    b.expo = e0;
}

/* a pyramid over w by dd whose planes pass through the wall tops */
int pyr_slopes(float w, float dd, float rh, float o, Slope *sl)
{
    float hw = w * 0.5f, hd = dd * 0.5f, k = o / rv_min(hw, hd);
    float X = hw * (1 + k), Z = hd * (1 + k), ye = -k * rh;
    V3 t = v3(0, rh, 0);
    sl[0].e0 = v3(-X, ye, Z); sl[0].e1 = v3(X, ye, Z);
    sl[1].e0 = v3(X, ye, Z); sl[1].e1 = v3(X, ye, -Z);
    sl[2].e0 = v3(X, ye, -Z); sl[2].e1 = v3(-X, ye, -Z);
    sl[3].e0 = v3(-X, ye, -Z); sl[3].e1 = v3(-X, ye, Z);
    for (int i = 0; i < 4; ++i) sl[i].r0 = sl[i].r1 = t;
    return 4;
}

/* The dressings and ornament of a roof, from its slopes. A thatch's
 * thickness, a gable's bargeboards and the house's dormers show from afar
 * and go in the roof's own mesh (b). The courses of slates, tiles or
 * shingles, the ridge and its cresting are ornament (tr). The first nmain
 * slopes are the ones that come down to the eaves; iback is the back one. */
void roof_dress(MB &b, MB &tr_far, const SecDesc &d, const Dress &dr, const Slope *sl, int ns, int nmain, int iback, bool gabled)
{
    MB &tr = TIER >= 3 ? tr_far : b;
    u32 roof = d.roof_col;
    bool thatch = dr.roof == RT_THATCH;
    Col kb = b.c;
    float jb = b.jitter, sn = b.snow;
    b.jitter = 0;
    V3 up = v3(0, 1, 0);
    if (TIER >= 1 && (thatch || TIER >= 2)) {
        /* the thickness of the roof at its eaves and verges */
        float th = thatch ? 0.24f : 0.07f;
        V3 dn = v3(0, -th, 0);
        b.snow = 0;
        b.hex(shade(roof, thatch ? 0.74f : 0.66f));
        for (int i = 0; i < nmain; ++i) b.fquad(sl[i].e0 + dn, sl[i].e1 + dn, sl[i].e1, sl[i].e0);
        if (gabled && (thatch || !dr.barge))
            for (int i = 0; i < ns; ++i) {
                b.fquad2(sl[i].e0 + dn, sl[i].e0, sl[i].r0, sl[i].r0 + dn);
                b.fquad2(sl[i].e1, sl[i].e1 + dn, sl[i].r1 + dn, sl[i].r1);
            }
    }
    if (gabled && dr.barge && !thatch && TIER >= 2) {
        /* bargeboards under the verges */
        V3 dn = v3(0, -0.2f, 0);
        b.snow = 0;
        b.hex(dr.trim ? dr.trim : shade(d.wall_col, 0.62f));
        for (int i = 0; i < ns; ++i) {
            b.fquad2(sl[i].e0 + dn, sl[i].e0, sl[i].r0, sl[i].r0 + dn);
            b.fquad2(sl[i].e1, sl[i].e1 + dn, sl[i].r1 + dn, sl[i].r1);
        }
    }
    b.snow = sn;
    /* dormers */
    if (TIER >= 1 && dr.ndorm > 0 && nmain > 0) {
        u32 dw = dr.trim && (dr.mat == WM_BOARD || dr.mat == WM_SHINGLE) ? d.wall_col : dr.trim ? dr.trim : d.wall_col;
        for (int k = 0; k < dr.ndorm; ++k) {
            dormer(b, sl[0], dr.dorm[k], dr.dorm_w > 0 ? dr.dorm_w : 1.15f, dr.dorm_h > 0 ? dr.dorm_h : 1.2f, dr.dorm_w > 0 ? dr.dorm_w * 0.42f : 0.5f, 0.25f, dw, roof, dr.frame);
            if (dr.dorm_back && iback > 0) dormer(b, sl[iback], -dr.dorm[k], dr.dorm_w > 0 ? dr.dorm_w : 1.15f, dr.dorm_h > 0 ? dr.dorm_h : 1.2f, dr.dorm_w > 0 ? dr.dorm_w * 0.42f : 0.5f, 0.25f, dw, roof, dr.frame);
        }
    }
    if (dr.gable_w > 0 && nmain > 0)
        dormer(b, sl[0], dr.gable_x, dr.gable_w, 0.35f, dr.gable_w * 0.46f, 0.02f, d.wall_col, roof, dr.frame);
    b.jitter = jb;
    b.c = kb;
    if (TIER < 3) return;
    /* the ridge, wherever two slopes meet along the top */
    float ytop = -1e9f;
    for (int i = 0; i < ns; ++i) ytop = rv_max(ytop, sl[i].r0.y);
    u32 rc = dr.roof == RT_SLATE ? 0x5c6064 : dr.roof == RT_TILE ? shade(roof, 0.86f) : dr.roof == RT_TURF ? 0x5a4a3a : shade(roof, 0.8f);
    V3 seen[4];
    int nseen = 0;
    for (int i = 0; i < ns; ++i) {
        const Slope &q = sl[i];
        if (q.r0.y < ytop - 0.01f || dist(q.r0, q.r1) < 0.05f) continue;
        V3 mid = (q.r0 + q.r1) * 0.5f;
        bool dup = false;
        for (int k = 0; k < nseen; ++k)
            if (dist(seen[k], mid) < 0.05f) dup = true;
        if (dup || nseen >= 4) continue;
        seen[nseen++] = mid;
        tr.hex(rc);
        tr.tube(q.r0 + up * 0.02f, q.r1 + up * 0.02f, 0.085f, 0.085f, 4);
        if (dr.cresting) {
            /* iron cresting: a rail and its spikes */
            V3 al = norm(q.r1 - q.r0);
            float L = dist(q.r0, q.r1), sp = TIER >= 4 ? 0.36f : 0.72f;
            tr.hex(0x26262a);
            tr.fquad2(q.r0 + up * 0.2f, q.r1 + up * 0.2f, q.r1 + up * 0.23f, q.r0 + up * 0.23f);
            for (float x = sp * 0.5f; x < L; x += sp) {
                V3 p = q.r0 + al * x;
                tr.ftri(p - al * 0.05f + up * 0.08f, p + al * 0.05f + up * 0.08f, p + up * 0.42f);
                tr.ftri(p + al * 0.05f + up * 0.08f, p - al * 0.05f + up * 0.08f, p + up * 0.42f);
            }
        }
    }
    /* the curb of a mansard, and at the finest the hips */
    if (d.roof == RF_MANSARD) {
        tr.hex(dr.trim ? dr.trim : shade(roof, 0.7f));
        for (int i = 0; i < 4; ++i) tr.tube(sl[i].r0, sl[i].r1, 0.07f, 0.07f, 4);
    }
    if (TIER >= 4 && !gabled) {
        tr.hex(rc);
        for (int i = 0; i < ns; ++i)
            if (dist(sl[i].e1, sl[i].r1) > 0.3f) tr.tube(sl[i].e1, sl[i].r1 + up * 0.02f, 0.05f, 0.05f, 4);
    }
    if (b.snow >= 0.5f) return;     /* under snow, no more shows */
    /* the courses it is laid in */
    float sp = dr.roof == RT_SLATE ? 0.32f : dr.roof == RT_TILE ? 0.3f : dr.roof == RT_SHINGLE ? 0.26f
             : dr.roof == RT_PLAIN ? 0.45f : 0.0f;
    if (TIER < 4) sp *= 2;
    tr.hex(shade(roof, dr.roof == RT_TILE ? 0.84f : 0.8f));
    for (int i = 0; i < ns; ++i) {
        const Slope &q = sl[i];
        V3 em = (q.e0 + q.e1) * 0.5f, rm = (q.r0 + q.r1) * 0.5f;
        V3 al = q.e1 - q.e0, us = rm - em;
        float L = len(us);
        if (L < 0.3f) continue;
        V3 nrm = norm(cross(al, us));
        if (nrm.y < 0) nrm = nrm * -1.0f;
        V3 lift = nrm * 0.018f;
        if (thatch) {
            /* the liggers that hold the thatch down by the ridge and the eaves */
            if (TIER < 4) continue;
            for (int k = 0; k < 2; ++k) {
                float f0 = k ? 1.0f - 0.34f / L : 0.3f / L, f1 = f0 + 0.05f / L;
                if (f0 < 0.02f || f1 > 0.98f) continue;
                tr.fquad(q.e0 + (q.r0 - q.e0) * f0 + lift, q.e1 + (q.r1 - q.e1) * f0 + lift,
                         q.e1 + (q.r1 - q.e1) * f1 + lift, q.e0 + (q.r0 - q.e0) * f1 + lift);
            }
            continue;
        }
        if (sp <= 0) continue;
        int n = (int)(L / sp);
        float w = 0.035f / L;
        for (int k = 1; k < n; ++k) {
            float f0 = (float)k / (float)n, f1 = f0 + w;
            tr.fquad(q.e0 + (q.r0 - q.e0) * f0 + lift, q.e1 + (q.r1 - q.e1) * f0 + lift,
                     q.e1 + (q.r1 - q.e1) * f1 + lift, q.e0 + (q.r0 - q.e0) * f1 + lift);
        }
    }
}

/* the timbers of a half-timbered gable: a beam under each rake, a king post
 * and a collar */
void gable_timber(MB &b, const Dress &dr, float L, float h, const float *pz, const float *py, int np)
{
    if (TIER < 1) return;
    const float bw = 0.15f, z = 0.022f;
    Col kc = b.c;
    b.hex(dr.beam ? dr.beam : 0x3a2c20);
    int mid = np / 2;
    float ax = L * 0.5f;
    for (int i = 0; i < mid; ++i) {
        /* inside the rake, so that nothing breaks through the roof */
        float x0 = pz[i], y0 = py[i], x1 = pz[i + 1], y1 = py[i + 1];
        float dx = x1 - x0, dy = y1 - y0, l = rv_sqrt(dx * dx + dy * dy);
        if (l < 1e-3f) continue;
        float nx = -dy / l * bw * 0.55f, ny = dx / l * bw * 0.55f;   /* toward the middle and down */
        if (ny > 0) { nx = -nx; ny = -ny; }
        bar(b, ax + x0 + nx, h + y0 + ny, ax + x1 + nx, h + y1 + ny, bw, z);
        bar(b, ax - x1 - nx, h + y1 + ny, ax - x0 - nx, h + y0 + ny, bw, z);
    }
    float top = py[mid];
    b.box(ax - bw * 0.5f, h, 0, ax + bw * 0.5f, h + top - bw, z, FRONT);
    float cy = top * 0.5f, hw = prof_half(pz, py, np, cy + bw) - bw;
    if (hw > 0.4f) {
        b.box(ax - hw, h + cy, 0, ax + hw, h + cy + bw, z + 0.004f, FRONT);
        if (TIER >= 2 && hw > 1.4f) {
            b.box(ax - hw * 0.55f, h, 0, ax - hw * 0.55f + bw, h + cy, z, FRONT);
            b.box(ax + hw * 0.55f - bw, h, 0, ax + hw * 0.55f, h + cy, z, FRONT);
        }
    }
    b.c = kc;
}

/* how steeply a roof leaves the top of its walls: what stands under the
 * eaves has to keep below it */
float eave_pitch(const SecDesc &d, const float *pz, const float *py, int np)
{
    float m = rv_min(d.w, d.d) * 0.5f;
    switch (d.roof) {
    case RF_HIP: case RF_PYRAMID: return d.roof_h / m;
    case RF_MANSARD: { float rl = d.roof_h * 0.8f; return rl / rv_min(rl * 0.36f, m * 0.45f); }
    case RF_FLAT: case RF_NONE: case RF_LEAN: return 0;
    default: return np >= 3 && pz[0] - pz[1] > 1e-3f ? py[1] / (pz[0] - pz[1]) : 0;
    }
}

/* Where a side has no wall (it opens into another part), its neighbours run
 * on to the corner: without that a slot stands open beside the join. */
void corner_fill(const SecDesc &d, int side, const M4 &m, float len, float hb, bool collide)
{
    if (!(side & 1)) return;
    bool at0 = side == 1 ? d.no_wall[0] : d.no_wall[2], at1 = side == 1 ? d.no_wall[2] : d.no_wall[0];
    float top = d.ragged > 0 ? hb * (1.0f - d.ragged * 0.5f) : hb;
    V3 ax = m.dir(v3(1, 0, 0));
    float wyaw = rv_atan2(ax.x, ax.z) - RV_PI * 0.5f;
    for (int e = 0; e < 2; ++e) {
        if (!(e ? at1 : at0)) continue;
        float x0 = e ? len : -d.t, x1 = e ? len + d.t : 0.0f;
        wall_box(mw, x0, x1, 0, top, d.t, true);
        if (collide) {
            V3 c = m.point(v3((x0 + x1) * 0.5f, 0, -d.t * 0.5f));
            int ci = W->add_box(c, d.t * 0.5f, d.t * 0.5f + 0.05f, wyaw, c.y - 1, c.y + hb, B->area);
            if (ci >= 0) W->col[ci].wall = true;
        }
    }
}

/* One band of one side of a section, dressed: its openings, then (in the
 * side's whole width, corners and all) its frame, corners, courses and the
 * lines of what it is built of. */
void band_dress(const SecDesc &d, const Dress &dr, int side, float len, float hb, float y0b, const Opening *op, int nop,
                bool upper, bool top, bool gable_over, float pitch)
{
    for (int k = 0; k < nop; ++k) opening_dress(mw, mwt, dr, op, nop, k, len, d.t, d.wall_col);
    float sh = (side & 1) ? d.t : 0.0f, L = len + 2 * sh;
    Opening so[16];
    for (int k = 0; k < nop; ++k) { so[k] = op[k]; so[k].t += sh; }
    mw.push(); mw.translate(-sh, 0, 0);
    mwt.push(); mwt.translate(-sh, 0, 0);
    if (dr.mat == WM_HALF) timber_frame(mw, dr, L, hb, so, nop);
    wall_dress(mw, mwt, dr, d.wall_col, side, L, hb, d.t, upper, top, gable_over, pitch);
    wall_lines(mwt, dr, d.wall_col, L, hb, y0b, so, nop);
    mwt.pop();
    mw.pop();
}

int build_section(const SecDesc &d)
{
    if (B->nsec >= RV_COUNT(B->sec)) return -1;
    int si = B->nsec++;
    Section &s = B->sec[si];
    s.c = v3(d.cx, 0, d.cz);
    s.yaw = d.yaw;
    s.w = d.w; s.d = d.d; s.wall_h = d.h;
    s.t = d.t;
    s.storey = d.ragged > 0 ? 0.0f : d.storey;
    s.roofless = d.roof == RF_NONE;
    bool gx = d.roof == RF_GABLE_X || d.roof == RF_THATCH_X || d.roof == RF_GAMBREL_X;
    bool gz = d.roof == RF_GABLE_Z || d.roof == RF_THATCH_Z || d.roof == RF_GAMBREL_Z;
    Dress dr = d.dr;
    if ((d.roof == RF_THATCH_X || d.roof == RF_THATCH_Z) && dr.roof == RT_PLAIN) dr.roof = RT_THATCH;
    bool dressed = d.ragged <= 0;
    float pz[5], py[5];
    int np = 0;
    if (gx || gz) np = roof_prof(d.roof, (gx ? d.d : d.w) * 0.5f, d.roof_h, pz, py);
    float pitch = eave_pitch(d, pz, py, np);
    for (int i = 0; i < 4; ++i) {
        float len;
        M4 m = side_matrix(s, i, d.t, &len);
        start(mw, m);
        start(mwt, m);
        if (d.no_wall[i]) {
            mw.finish(&s.wall[i]);
            mwt.finish(&s.trim[i]);
            if (s.storey > 0) { start(mw, m); mw.finish(&s.wall_up[i]); start(mwt, m); mwt.finish(&s.trim_up[i]); }
            continue;
        }
        mw.hex(d.wall_col);
        /* one even colour along a wall: shading face by face made bars of
         * the strips beside doors and windows */
        mw.jitter = 0.0f;
        mw.jseed = (u32)(BI * 17 + si * 5 + i);
        FRAME_COL = dr.frame;
        SILL_COL = dr.trim;
        float xb[34];
        int nxb = 0;
        xb[nxb++] = 0;
        xb[nxb++] = len;
        for (int k = 0; k < d.nop[i]; ++k) {
            xb[nxb++] = d.op[i][k].t - d.op[i][k].w * 0.5f;
            xb[nxb++] = d.op[i][k].t + d.op[i][k].w * 0.5f;
        }
        XB = xb;
        NXB = sort_breaks(xb, nxb, 0, len);
        bool gable_over = dressed && ((gx && (i & 1)) || (gz && !(i & 1)));
        /* the plinth along its foot, broken at the doors */
        {
            float sp[14];
            int n = solid_spans(d.op[i], d.nop[i], 0, len, 0.0f, 0.2f, sp, 7);
            mo.push();
            mo.m = m;
            mo.hex(0x6a675f);
            float prev = 0;
            for (int k = 0; k <= n; ++k) {
                float x0 = k < n ? sp[k * 2] : len, x1 = k < n ? sp[k * 2 + 1] : len;
                /* under a doorway it stops at the threshold */
                if (x0 > prev + 0.01f) mo.box(prev, -1.2f, 0, x0, 0.03f, 0.12f, 8 + 32);
                prev = x1;
                if (k == n) break;
                if (x0 < 0.01f) x0 = (i & 1) ? -d.t : -0.12f;
                if (x1 > len - 0.01f) x1 = (i & 1) ? len + d.t : len + 0.12f;
                mo.box(x0, -1.2f, 0, x1, 0.25f, 0.12f, 1 + 2 + 8 + 32);
            }
            mo.pop();
        }
        /* with an upper storey, the wall in two bands, each with the
         * openings (or the parts of them) that fall in it */
        Opening up[16];
        int nup = 0;
        if (s.storey > 0) {
            Opening lo[16];
            int nlo = 0;
            for (int k = 0; k < d.nop[i]; ++k) {
                const Opening &q = d.op[i][k];
                bool cut = q.y0 < s.storey - 0.01f && q.y1 > s.storey + 0.01f;
                if (q.y0 < s.storey - 0.01f) {
                    lo[nlo] = q;
                    lo[nlo].y1 = rv_min(q.y1, s.storey);
                    if (cut) { lo[nlo].head = HD_FLAT; lo[nlo].bare = true; }
                    ++nlo;
                }
                if (q.y1 > s.storey + 0.01f) {
                    up[nup] = q;
                    up[nup].y0 = rv_max(q.y0, s.storey) - s.storey;
                    up[nup].y1 = q.y1 - s.storey;
                    if (cut) up[nup].bare = true;
                    ++nup;
                }
            }
            WALL_COVERED = true;
            wall_run(mw, m, len, s.storey, d.t, lo, nlo, 0, true, B->area);
            corner_fill(d, i, m, len, s.storey, true);
            WALL_COVERED = false;
            if (dressed) band_dress(d, dr, i, len, s.storey, 0, lo, nlo, false, false, false, pitch);
        } else {
            wall_run(mw, m, len, d.h, d.t, d.op[i], d.nop[i], d.ragged, true, B->area);
            corner_fill(d, i, m, len, d.h, true);
            if (dressed) band_dress(d, dr, i, len, d.h, 0, d.op[i], d.nop[i], false, true, gable_over, pitch);
        }
        for (int k = 0; k < d.nop[i] && d.ragged <= 0; ++k) {
            const Opening &q = d.op[i][k];
            if (q.kind != OP_WINDOW || NWIN >= RV_COUNT(WIN)) continue;
            Win &wn = WIN[NWIN++];
            wn.c = m.point(v3(q.t, 0, -d.t));
            wn.n = m.dir(v3(0, 0, 1));
            wn.ax = m.dir(v3(1, 0, 0));
            wn.hw = q.w * 0.5f;
            wn.y0 = wn.c.y + q.y0;
            wn.y1 = wn.c.y + q.y1;
        }
        for (int k = 0; k < d.nop[i]; ++k) {
            const Opening &q = d.op[i][k];
            if (q.kind == OP_WINDOW || q.y0 > 0.01f) continue;
            add_clear(m.point(v3(q.t, 0, -d.t * 0.5f)), m.dir(v3(0, 0, 1)), m.dir(v3(1, 0, 0)), q.w * 0.5f, B->area);
        }
        float gh = d.h;
        if (s.storey > 0) {
            /* the upper band, standing on the lower */
            mw.finish(&s.wall[i]);
            mwt.finish(&s.trim[i]);
            M4 m2 = m * M4::translate(0, s.storey, 0);
            start(mw, m2);
            start(mwt, m2);
            mw.hex(d.wall_col);
            mw.jitter = 0.0f;
            GLASS = &mgu;
            wall_run(mw, m2, len, d.h - s.storey, d.t, up, nup, 0, true, B->area);
            corner_fill(d, i, m2, len, d.h - s.storey, true);
            GLASS = &mg;
            gh = d.h - s.storey;
            if (dressed) band_dress(d, dr, i, len, gh, s.storey, up, nup, true, true, gable_over, pitch);
        }
        if (gable_over) {
            /* the gable end spans the full side: widen it over the corners */
            float sh = (i & 1) ? d.t : 0.0f, L = len + 2 * sh;
            mw.push(); mw.translate(-sh, 0, 0);
            mwt.push(); mwt.translate(-sh, 0, 0);
            mw.hex(d.wall_col);
            gable_end(mw, L, gh, d.t, sh, pz, py, np);
            if (dr.crow) crow_steps(mw, L, gh, d.roof_h, d.t);
            if (dr.mat == WM_HALF) gable_timber(mw, dr, L, gh, pz, py, np);
            gable_lines(mwt, dr, d.wall_col, L, gh, pz, py, np);
            mwt.pop();
            mw.pop();
        }
        mw.finish(s.storey > 0 ? &s.wall_up[i] : &s.wall[i]);
        mwt.finish(s.storey > 0 ? &s.trim_up[i] : &s.trim[i]);
        XB = 0;
        NXB = 0;
        FRAME_COL = SILL_COL = 0;
    }
    /* roof */
    M4 sm = BM * M4::translate(d.cx, 0, d.cz) * M4::rot_y(d.yaw);
    start(mw, sm);
    start(mrt, sm);
    /* snow on the roof, or a light rime of frost */
    mw.snow = B->area != AREA_ISLAND ? 0.0f : g_snow >= 0.5f ? g_snow : g_snow * 0.6f;
    mrt.snow = mw.snow;
    mw.hex(d.roof_col);
    mw.jitter = 0.05f;
    mw.jseed = (u32)(BI * 31 + si);
    mw.translate(0, d.h, 0);
    mrt.translate(0, d.h, 0);
    float over = dr.roof == RT_THATCH ? 0.55f : 0.35f, verge = dr.crow ? -d.t * 0.5f : dr.roof == RT_THATCH ? 0.4f : 0.3f;
    Slope sl[10];
    int ns = 0, nmain = 0, iback = -1;
    bool gabled = false;
    switch (d.roof) {
    case RF_GABLE_X: case RF_THATCH_X: case RF_GAMBREL_X:
        /* where an end has no wall of its own the roof runs on into
         * whatever it stands against, stepped gable or no */
        ns = profile_slopes(d.w, over, d.no_wall[3] ? rv_max(verge, 0.05f) : verge, d.no_wall[1] ? rv_max(verge, 0.05f) : verge, pz, py, np, sl);
        nmain = ns; iback = ns - 1; gabled = true;
        break;
    case RF_GABLE_Z: case RF_THATCH_Z: case RF_GAMBREL_Z:
        mw.rotate_y(RV_PI * 0.5f);
        mrt.rotate_y(RV_PI * 0.5f);
        ns = profile_slopes(d.d, over, d.no_wall[0] ? rv_max(verge, 0.05f) : verge, d.no_wall[2] ? rv_max(verge, 0.05f) : verge, pz, py, np, sl);
        nmain = ns; iback = ns - 1; gabled = true;
        break;
    case RF_HIP: ns = hip_slopes(d.w, d.d, d.roof_h, over, 0, sl); nmain = 4; iback = 2; break;
    case RF_PYRAMID: ns = pyr_slopes(d.w, d.d, d.roof_h, 0.3f, sl); nmain = 4; iback = 2; break;
    case RF_MANSARD: ns = mansard_slopes(d.w, d.d, d.roof_h, 0.22f, sl); nmain = 4; iback = 2; break;
    case RF_FLAT:
        mw.box(-d.w / 2, -0.1f, -d.d / 2, d.w / 2, 0.1f, d.d / 2, 8 + 1 + 2 + 16 + 32);
        mw.hex(d.wall_col);
        mw.box(-d.w / 2, 0.1f, -d.d / 2, d.w / 2, 0.6f, -d.d / 2 + 0.3f);
        mw.box(-d.w / 2, 0.1f, d.d / 2 - 0.3f, d.w / 2, 0.6f, d.d / 2);
        mw.box(-d.w / 2, 0.1f, -d.d / 2 + 0.3f, -d.w / 2 + 0.3f, 0.6f, d.d / 2 - 0.3f);
        mw.box(d.w / 2 - 0.3f, 0.1f, -d.d / 2 + 0.3f, d.w / 2, 0.6f, d.d / 2 - 0.3f);
        break;
    case RF_LEAN: {
        /* one slope, high at the back */
        float x0 = -d.w / 2 - 0.3f, x1 = d.w / 2 + 0.3f, z0 = -d.d / 2 - 0.3f, z1 = d.d / 2 + 0.4f;
        mw.fquad(v3(x0, 0, z1), v3(x1, 0, z1), v3(x1, d.roof_h, z0), v3(x0, d.roof_h, z0));
        mw.fquad(v3(x1, 0, z1), v3(x0, 0, z1), v3(x0, d.roof_h, z0), v3(x1, d.roof_h, z0));
        break;
    }
    default: break;
    }
    if (ns > 0) {
        slope_faces(mw, sl, ns);
        roof_dress(mw, mrt, d, dr, sl, ns, nmain, iback, gabled);
    }
    if (d.roof == RF_LEAN) {
        /* fill the sides under a lean-to into the roof group */
        mw.hex(d.wall_col);
        mw.ftri(v3(d.w / 2, 0, d.d / 2), v3(d.w / 2, 0, -d.d / 2), v3(d.w / 2, d.roof_h, -d.d / 2));
        mw.ftri(v3(-d.w / 2, 0, -d.d / 2), v3(-d.w / 2, 0, d.d / 2), v3(-d.w / 2, d.roof_h, -d.d / 2));
        mw.ftri(v3(d.w / 2, 0, -d.d / 2), v3(d.w / 2, 0, d.d / 2), v3(d.w / 2, d.roof_h, -d.d / 2));
        mw.ftri(v3(-d.w / 2, 0, d.d / 2), v3(-d.w / 2, 0, -d.d / 2), v3(-d.w / 2, d.roof_h, -d.d / 2));
        mw.fquad(v3(-d.w / 2, 0, -d.d / 2), v3(d.w / 2, 0, -d.d / 2), v3(d.w / 2, d.roof_h, -d.d / 2), v3(-d.w / 2, d.roof_h, -d.d / 2));
    }
    mw.finish(&s.roof);
    mrt.finish(&s.roof_trim);
    /* floor */
    if (!d.no_floor) {
        mi.push();
        mi.m = sm;
        mi.hex(d.floor_col);
        mi.jitter = 0.05f;
        mi.box(-d.w / 2 + d.t, 0.0f, -d.d / 2 + d.t, d.w / 2 - d.t, 0.05f, d.d / 2 - d.t, 8);
        mi.jitter = 0;
        mi.pop();
    }
    V3 fc = wpt(d.cx, 0, d.cz);
    W->add_floor(v3(fc.x, B->floor_y + 0.05f, fc.z), d.w * 0.5f - d.t, d.d * 0.5f - d.t, BYAW + d.yaw, B->area, BI, si);
    return si;
}

/* ---- storeys ---- */

/* An inner wall between rooms, in the building's own space, from a to b
 * (heights ignored) on storey `level`, h high and th thick, with a doorway
 * gap_w wide and gap_h high centred gap_t along it (gap_w 0: none). */
void screen(V3 a, V3 b, float th, float h, int level, float gap_t, float gap_w, float gap_h, u32 colour)
{
    float base = level ? B->storey : 0.0f;
    float dx = b.x - a.x, dz = b.z - a.z, L = rv_sqrt(dx * dx + dz * dz);
    if (L < 0.05f) return;
    float yl = rv_atan2(-dz, dx);
    M4 m = BM * M4::translate(a.x, base, a.z) * M4::rot_y(yl) * M4::translate(0, 0, th * 0.5f);
    Opening op[1];
    int nop = 0;
    rv_memset(op, 0, sizeof op);
    if (gap_w > 0) {
        op[0].t = gap_t; op[0].w = gap_w; op[0].y0 = 0; op[0].y1 = gap_h; op[0].kind = OP_DOOR; op[0].glass = 0;
        nop = 1;
        add_clear(m.point(v3(gap_t, 0, -th * 0.5f)), m.dir(v3(0, 0, 1)), m.dir(v3(1, 0, 0)), gap_w * 0.5f, B->area);
    }
    MB &g = B->nscr < RV_COUNT(B->scr) ? mw : (level ? mu : mi);
    if (&g == &mw) start(mw, m);
    else { g.push(); g.m = m; }
    g.hex(colour);
    WALL_IN = true;
    wall_run(g, m, L, h, th, op, nop, 0, true, B->area);
    WALL_IN = false;
    if (&g != &mw) { g.pop(); return; }
    Screen &sc = B->scr[B->nscr++];
    mw.finish(&sc.g);
    sc.c = wpt((a.x + b.x) * 0.5f, base, (a.z + b.z) * 0.5f);
    sc.yaw = BYAW + yl;
    sc.hx = L * 0.5f;
    sc.hz = th * 0.5f;
    sc.h = h;
    sc.level = (u8)level;
    sc.gap_t = gap_t;
    sc.gap_w = gap_w;
}

/* A straight flight of stairs up to the upper storey, in the building's own
 * space: its foot at (x, z), climbing toward local yaw, w wide. The first
 * step can be taken from the sides too; after it, the flight is walled by
 * rails. open_l, open_r: banisters on that side (left and right going up). */
void stair_flight(float x, float z, float yaw, float w, bool open_l, bool open_r, u32 colour)
{
    float H = B->storey;
    int n = (int)(H / 0.33f + 0.999f);
    float rise = H / n, tread = 0.31f, run = n * tread;
    M4 fm = M4::translate(x, 0, z) * M4::rot_y(yaw);     /* flight space in building space */
    mi.push();
    mi.translate(x, 0, z);
    mi.rotate_y(yaw);
    mi.hex(colour);
    for (int k = 0; k < n; ++k) {
        mi.box(-w * 0.5f, 0, k * tread, w * 0.5f, (k + 1) * rise, (k + 1) * tread, 1 + 2 + 8 + 16);
        V3 c = fm.point(v3(0, (k + 1) * rise, (k + 0.5f) * tread));
        W->add_floor(wpt(c), w * 0.5f, tread * 0.5f, BYAW + yaw, B->area, BI, -2);
    }
    /* banisters on the open sides */
    mi.hex(0x3a2a1c);
    for (int side = -1; side <= 1; side += 2) {
        if ((side < 0 && !open_l) || (side > 0 && !open_r)) continue;
        float sx = side < 0 ? w * 0.5f - 0.05f : -w * 0.5f + 0.05f;
        for (int k = 1; k < n; k += 2) {
            float y = (k + 1) * rise, zz = (k + 0.5f) * tread;
            mi.box(sx - 0.03f, y, zz - 0.03f, sx + 0.03f, y + 0.9f, zz + 0.03f);
        }
        /* the handrail, in short level pieces up the slope */
        for (int k = 1; k < n; ++k) {
            float y = (k + 1) * rise + 0.9f;
            mi.box(sx - 0.04f, y - 0.03f, k * tread, sx + 0.04f, y + 0.03f, (k + 1) * tread);
        }
    }
    mi.pop();
    /* the flight's bulk keeps anyone on the ground out of it but by its
     * first step; rails keep those on it from stepping off the sides */
    {
        V3 c = fm.point(v3(0, 0, (tread + run) * 0.5f));
        W->add_box(wpt(c), w * 0.5f, (run - tread) * 0.5f, BYAW + yaw, B->floor_y - 1, B->floor_y + 0.3f + rise * 0.5f, B->area);
        for (int side = -1; side <= 1; side += 2) {
            V3 r = fm.point(v3(side * (w * 0.5f + 0.06f), 0, (tread + run) * 0.5f));
            W->add_box(wpt(r), 0.06f, (run - tread) * 0.5f, BYAW + yaw, B->floor_y - 1, B->floor_y + H + 1.0f, B->area);
        }
    }
    B->stair_foot = wpt(fm.point(v3(0, 0, tread * 0.5f)));   /* on the first step, which is open at the sides */
    B->stair_top = wpt(fm.point(v3(0, H, run + 0.7f)));
    /* a click on the stairs climbs them, or comes down */
    int lo = W->add_hotspot(HS_STAIRS, wpt(fm.point(v3(0, 0.9f, 0.5f))), 0.55f, 1.8f, "the stairs", PL, B->area);
    int hi = W->add_hotspot(HS_STAIRS, wpt(fm.point(v3(0, H + 0.9f, run - 0.35f))), 0.55f, 1.8f, "the stairs", PL, B->area);
    if (lo >= 0 && hi >= 0) {
        W->hs[lo].target = (short)hi;
        W->hs[hi].target = (short)lo;
        W->hs[lo].sub = "up";
        W->hs[hi].sub = "down";
        W->hs[lo].yaw = BYAW + yaw + RV_PI;
        W->hs[hi].yaw = BYAW + yaw;
        W->hs[lo].building = (short)BI;
        W->hs[hi].building = (short)BI;
    }
}

/* The floor of the upper storey over a section (given by its description),
 * with a hole for the stairs from (hx0, hz0) to (hx1, hz1) in the building's
 * space; rails round the hole on the sides in rail_mask (1 -x, 2 +x, 4 -z,
 * 8 +z), leaving open the side the stairs come up at. */
void upper_floor(const SecDesc &d, float hx0, float hz0, float hx1, float hz1, int rail_mask, u32 colour)
{
    float H = B->storey;
    float X0 = d.cx - d.w * 0.5f + d.t, X1 = d.cx + d.w * 0.5f - d.t, Z0 = d.cz - d.d * 0.5f + d.t, Z1 = d.cz + d.d * 0.5f - d.t;
    float r[4][4] = {{X0, Z0, X1, hz0}, {X0, hz1, X1, Z1}, {X0, hz0, hx0, hz1}, {hx1, hz0, X1, hz1}};
    mu.hex(colour);
    for (int i = 0; i < 4; ++i) {
        float x0 = rv_max(r[i][0], X0), z0 = rv_max(r[i][1], Z0), x1 = rv_min(r[i][2], X1), z1 = rv_min(r[i][3], Z1);
        if (x1 - x0 < 0.05f || z1 - z0 < 0.05f) continue;
        mu.box(x0, H - 0.16f, z0, x1, H + 0.03f, z1);
        W->add_floor(wpt((x0 + x1) * 0.5f, H + 0.03f, (z0 + z1) * 0.5f), (x1 - x0) * 0.5f, (z1 - z0) * 0.5f, BYAW, B->area, BI, -2);
    }
    /* rails */
    mu.hex(0x3a2a1c);
    for (int k = 0; k < 4; ++k) {
        if (!(rail_mask & (1 << k))) continue;
        V3 a = k == 0 ? v3(hx0, 0, hz0) : k == 1 ? v3(hx1, 0, hz0) : k == 2 ? v3(hx0, 0, hz0) : v3(hx0, 0, hz1);
        V3 b = k == 0 ? v3(hx0, 0, hz1) : k == 1 ? v3(hx1, 0, hz1) : k == 2 ? v3(hx1, 0, hz0) : v3(hx1, 0, hz1);
        float L = len(b - a);
        V3 dirn = (b - a) * (1.0f / rv_max(L, 0.01f));
        for (float u = 0; u <= L + 0.01f; u += 0.5f) {
            V3 p = a + dirn * u;
            mu.box(p.x - 0.03f, H, p.z - 0.03f, p.x + 0.03f, H + 0.95f, p.z + 0.03f);
        }
        mu.box(rv_min(a.x, b.x) - 0.04f, H + 0.92f, rv_min(a.z, b.z) - 0.04f, rv_max(a.x, b.x) + 0.04f, H + 1.0f, rv_max(a.z, b.z) + 0.04f);
        V3 c = wpt((a.x + b.x) * 0.5f, 0, (a.z + b.z) * 0.5f);
        float yl = rv_atan2(-(b.z - a.z), b.x - a.x);
        W->add_box(c, L * 0.5f, 0.08f, BYAW + yl, B->floor_y + H - 0.3f, B->floor_y + H + 1.0f, B->area);
    }
}

/* ---- doors ---- */

/* A door in side `side` of section si at position t along it. */
int add_door(const SecDesc &d, int si, int side, float t, float w, float h, u32 colour, bool gate = false)
{
    if (W->ndoor >= MAX_DOORS) return -1;
    const Section &s = B->sec[si];
    float len;
    M4 m = side_matrix(s, side, d.t, &len);
    int di = W->ndoor++;
    Door &dr = W->door[di];
    rv_memset(&dr, 0, sizeof dr);
    dr.hinge = m.point(v3(t - w * 0.5f, 0.0f, -d.t * 0.5f));
    V3 ax = m.dir(v3(1, 0, 0));
    dr.yaw = rv_atan2(ax.x, ax.z) - RV_PI * 0.5f;
    dr.width = w;
    dr.height = h;
    dr.building = (short)BI;
    dr.area = B->area;
    dr.gate = gate;
    /* the leaf, built about its hinge */
    start(mw, M4::identity());
    mw.hex(colour);
    if (gate) {
        for (int i = 0; i <= 6; ++i) mw.box(w * i / 6.0f - 0.015f, 0, -0.015f, w * i / 6.0f + 0.015f, h, 0.015f);
        mw.box(0, h * 0.15f, -0.02f, w, h * 0.15f + 0.05f, 0.02f);
        mw.box(0, h - 0.1f, -0.02f, w, h - 0.05f, 0.02f);
    } else {
        mw.jitter = 0.04f;
        mw.box(0.02f, 0, -0.04f, w - 0.02f, h, 0.04f);
        mw.jitter = 0;
        mw.hex(0x2a2622);
        mw.box(0.05f, h * 0.2f, 0.04f, w * 0.85f, h * 0.2f + 0.06f, 0.06f);
        mw.box(0.05f, h * 0.75f, 0.04f, w * 0.85f, h * 0.75f + 0.06f, 0.06f);
        mw.box(w - 0.18f, h * 0.48f, 0.04f, w - 0.1f, h * 0.52f, 0.09f);
    }
    mw.finish(&dr.leaf);
    V3 c = m.point(v3(t, 0, -d.t * 0.5f));
    dr.col = (short)W->add_box(c, w * 0.5f, d.t * 0.5f + 0.1f, dr.yaw, c.y - 1, c.y + h, B->area);
    W->col[dr.col].door = (short)di;
    int hi = W->add_hotspot(HS_DOOR, v3(c.x, c.y + h * 0.45f, c.z), w * 0.65f, h, gate ? "an iron gate" : "a door", PL, B->area);
    if (hi >= 0) {
        W->hs[hi].door = (short)di;
        W->hs[hi].yaw = dr.yaw;
        W->hs[hi].building = (short)BI;
    }
    dr.hs = (short)hi;
    return di;
}

/* ---- furniture ---- */

struct BoxSize { int kind; float w, d; };
const BoxSize BOXY[] = {
    {P_PEW, 3.0f, 0.6f}, {P_BED, 1.1f, 2.0f}, {P_TABLE, 1.4f, 0.8f}, {P_BOOKSHELF, 1.2f, 0.4f},
    {P_ORGAN, 2.4f, 1.1f}, {P_PIANO, 1.6f, 1.2f}, {P_WARDROBE, 1.2f, 0.6f}, {P_DESK, 1.4f, 0.7f},
    {P_COFFIN, 0.7f, 2.0f}, {P_SARCOPHAGUS, 1.0f, 2.2f}, {P_SLAB, 1.0f, 2.1f}, {P_BENCH, 1.6f, 0.5f},
    {P_CART, 1.6f, 3.0f}, {P_ROWBOAT, 1.3f, 3.8f}, {P_TOMB_CHEST, 1.0f, 2.1f}, {P_ALTAR, 2.0f, 0.9f},
    {P_DRESSER, 1.2f, 0.5f}, {P_CUPBOARD, 1.0f, 0.5f}, {P_FIREPLACE, 1.8f, 0.6f}, {P_STOVE, 0.8f, 0.7f},
    {P_CHEST, 0.9f, 0.5f}, {P_CRATE, 0.8f, 0.8f}, {P_BATH, 0.8f, 1.7f}, {P_BARREL_RACK, 1.8f, 0.8f}, {P_CHEVAL, 0.9f, 0.62f},
    {P_GALVANIC, 1.6f, 0.9f}, {P_SHELF_JARS, 1.2f, 0.35f}, {P_HULL_RIB, 0.4f, 0.4f}, {P_GRAVE_OPEN, 1.1f, 2.2f}
};

const char *hs_name_for(int kind)
{
    return prop_noun(kind);
}

/* a blocking prop's footprint: half sizes along its own x and z, and
 * whether it is a box (else a circle of radius hx) */
bool footprint(int kind, float scale, float *hx, float *hz)
{
    const PropInfo &pi = prop_info(kind);
    for (int i = 0; i < RV_COUNT(BOXY); ++i)
        if (BOXY[i].kind == kind) { *hx = BOXY[i].w * 0.5f * scale; *hz = BOXY[i].d * 0.5f * scale; return true; }
    if (pi.flags & PF_SEGMENT) { *hx = 1.0f * scale; *hz = rv_max(pi.radius, 0.15f) * scale; return true; }
    *hx = *hz = pi.radius * scale;
    return false;
}

/* how far the footprint reaches along world direction u */
float reach_along(int kind, float scale, float wy, V3 u)
{
    float hx, hz;
    if (!footprint(kind, scale, &hx, &hz)) return hx;
    float c = rv_cos(wy), s = rv_sin(wy);
    return hx * rv_fabs(c * u.x - s * u.z) + hz * rv_fabs(s * u.x + c * u.z);
}

/* Slides a tall piece of furniture, or a picture on the wall, along the
 * wall out of the way of any window it would stand or hang across. A
 * telescope, a harp, a globe may stand in a window: they are meant to. */
void keep_windows(int kind, float *x, float *z, float y, float yaw, float scale)
{
    const PropInfo &pi = prop_info(kind);
    if (kind == P_TELESCOPE || kind == P_HARP || kind == P_GLOBE || kind == P_CANDELABRA || kind == P_BIRDCAGE) return;
    if (!(pi.flags & (PF_BLOCK | PF_WALL))) return;
    float wy = BYAW + yaw;
    for (int pass = 0; pass < 3; ++pass) {
        bool moved = false;
        for (int i = 0; i < NWIN; ++i) {
            const Win &k = WIN[i];
            V3 wp = wpt(*x, y, *z);
            float bot = wp.y, top = wp.y + pi.height * scale;
            if (pi.flags & PF_WALL) { bot = wp.y - pi.height * scale * 0.5f; top = wp.y + pi.height * scale * 0.5f; }
            if (top < k.y0 + 0.15f || bot > k.y1 - 0.1f) continue;
            float dx = wp.x - k.c.x, dz = wp.z - k.c.z;
            float dn = dx * k.n.x + dz * k.n.z, da = dx * k.ax.x + dz * k.ax.z;
            float deep = (pi.flags & PF_WALL) ? 0.3f : reach_along(kind, scale, wy, k.n);
            if (dn > 0.3f || dn < -(deep + 0.5f)) continue;
            float half = (pi.flags & PF_WALL) ? rv_max(0.55f * scale, pi.radius * scale) : reach_along(kind, scale, wy, k.ax);
            float lim = k.hw + half + 0.12f;
            if (rv_fabs(da) >= lim) continue;
            float to = da >= 0 ? lim : -lim;
            V3 shift = k.ax * (to - da);
            /* back to building space */
            float c = rv_cos(BYAW), sn = rv_sin(BYAW);
            *x += shift.x * c - shift.z * sn;
            *z += shift.x * sn + shift.z * c;
            moved = true;
        }
        if (!moved) break;
    }
}

/* the collider for a blocking prop at world point wp */
void prop_collider(int kind, V3 wp, float wy, float scale, int area)
{
    const PropInfo &pi = prop_info(kind);
    if (!(pi.flags & PF_BLOCK)) return;
    float hx, hz;
    float top = wp.y + rv_max(0.5f, pi.height * scale);
    if (footprint(kind, scale, &hx, &hz)) W->add_box(wp, hx, hz, wy, wp.y - 1, top, area);
    else if (kind == P_BOULDER || kind == P_ROCK) W->add_circle(wp, hx * 0.7f, wp.y - 1, wp.y + pi.height * scale * 0.8f, area);
    else W->add_circle(wp, hx, wp.y - 1, top, area);
}

/* Moves a blocking prop at building-local x, z out of any doorway: along
 * the wall or further from it, whichever is less, so long as it stays on
 * the same side (indoors stays indoors). */
void keep_clear(int kind, float *x, float *z, float y, float yaw, float scale, int area)
{
    const PropInfo &pi = prop_info(kind);
    if (!(pi.flags & PF_BLOCK) || (pi.flags & PF_WALL) || W->nway == 0) return;
    float wy = BYAW + yaw;
    M4 inv;
    if (!BM.invert(inv)) return;
    for (int pass = 0; pass < 3; ++pass) {
        bool moved = false;
        for (int i = 0; i < W->nway; ++i) {
            const Doorway &k = W->way[i];
            if (k.area != area) continue;
            V3 wp = wpt(*x, y, *z);
            if (rv_fabs(wp.y - k.c.y) > 1.5f) continue;
            float dx = wp.x - k.c.x, dz = wp.z - k.c.z;
            float dn = dx * k.n.x + dz * k.n.z, da = dx * k.ax.x + dz * k.ax.z;
            float lim_n = 2.0f + reach_along(kind, scale, wy, k.n);
            float lim_a = k.hw + 0.4f + reach_along(kind, scale, wy, k.ax);
            if (rv_fabs(dn) >= lim_n || rv_fabs(da) >= lim_a) continue;
            bool was_in = W->inside(wp, area, 0) >= 0;
            /* candidates, smallest move first */
            V3 cand[3];
            float mv[3];
            mv[0] = da >= 0 ? lim_a - da : -lim_a - da;
            mv[1] = dn >= 0 ? lim_n - dn : -lim_n - dn;
            mv[2] = da >= 0 ? -lim_a - da : lim_a - da;
            cand[0] = wp + k.ax * mv[0];
            cand[1] = wp + k.n * mv[1];
            cand[2] = wp + k.ax * mv[2];
            int order[3] = {0, 1, 2};
            if (rv_fabs(mv[1]) < rv_fabs(mv[0])) { order[0] = 1; order[1] = 0; }
            for (int o = 0; o < 3; ++o) {
                int c = order[o];
                V3 dir = c == 1 ? k.n * (mv[1] < 0 ? -1.0f : 1.0f) : k.ax * (mv[c] < 0 ? -1.0f : 1.0f);
                float ext = reach_along(kind, scale, wy, dir);
                bool now_in = W->inside(cand[c] + dir * ext, area, 0) >= 0 && W->inside(cand[c], area, 0) >= 0;
                if (!was_in) now_in = W->inside(cand[c], area, 0) >= 0 || W->inside(cand[c] - dir * ext, area, 0) >= 0;
                if (now_in != was_in) continue;
                V3 l = inv.point(cand[c]);
                *x = l.x;
                *z = l.z;
                moved = true;
                break;
            }
        }
        if (!moved) break;
    }
}

/* Furnish: a prop at building-local x, z, turned by yaw. Adds a collider and,
 * if hk is not HS_NONE, a hotspot (returned). */
/* where a piece of furniture can have things laid on it: the height of its
 * top, the middle of the usable part and its half sizes, in its own frame */
struct SurfDef { int kind; float top, ox, oz, sx, sz; int flags; };
const SurfDef SURF[] = {
    {P_TABLE, 0.76f, 0, 0, 0.55f, 0.27f, SU_PAPER | SU_THINGS},
    {P_DESK, 0.76f, 0, 0.06f, 0.5f, 0.18f, SU_PAPER | SU_THINGS},
    {P_DRESSER, 0.89f, 0, 0.12f, 0.45f, 0.08f, SU_PAPER | SU_THINGS | SU_SMALL},
    {P_ALTAR, 1.01f, 0, 0.12f, 0.7f, 0.16f, SU_PAPER | SU_THINGS | SU_HOLY},
    {P_WASHSTAND, 0.80f, 0.15f, 0.06f, 0.05f, 0.07f, SU_THINGS | SU_SMALL},
    {P_LECTERN, 1.09f, 0, 0, 0.06f, 0.05f, SU_PAPER | SU_SMALL | SU_HOLY},
    {P_FIREPLACE, 1.16f, 0, 0.14f, 0.62f, 0.03f, SU_THINGS | SU_SMALL},
    {P_SLAB, 0.9f, 0, 0, 0.25f, 0.7f, SU_THINGS},
    {P_CRATE, 0.7f, 0, 0, 0.15f, 0.15f, SU_THINGS | SU_SMALL},
    {P_BARREL, 0.9f, 0, 0, 0.1f, 0.1f, SU_THINGS | SU_SMALL},
    {P_BENCH, 0.44f, 0, 0, 0.6f, 0.07f, SU_THINGS},
    {P_TOMB_CHEST, 0.92f, 0, 0, 0.3f, 0.75f, SU_THINGS},
};

/* at world position wp, turned wy */
int add_surface(int kind, V3 wp, float wy, float scale, int area)
{
    for (int i = 0; i < RV_COUNT(SURF); ++i) {
        const SurfDef &d = SURF[i];
        if (d.kind != kind) continue;
        M4 m = M4::translate(wp.x, wp.y, wp.z) * M4::rot_y(wy);
        Surface &u = W->surfs.push();
        u.pos = m.point(v3(d.ox * scale, d.top * scale, d.oz * scale));
        u.yaw = wy;
        u.hx = d.sx * scale;
        u.hz = d.sz * scale;
        u.prop = (short)kind;
        u.building = (short)(B ? BI : -1);
        u.place = (short)PL;
        u.hs = -1;
        u.area = (u8)area;
        u.flags = (u8)d.flags;
        return W->surfs.n - 1;
    }
    return -1;
}

/* a looking-glass's glass, kept for drawing what it reflects */
int add_mirror(int kind, u32 seed, float x, float y, float z, float yaw, float scale)
{
    float xy[2 * MIRROR_PTS], gz;
    int n;
    if (W->nmirror >= MAX_MIRRORS || !mirror_glass(kind, seed, xy, &n, MIRROR_PTS, &gz) || n < 3) return -1;
    Mirror &m = W->mirror[W->nmirror];
    M4 lm = BM * M4::translate(x, y, z) * M4::rot_y(yaw) * M4::scale(scale, scale, scale);
    V3 c = v3(0, 0, 0);
    for (int i = 0; i < n; ++i) {
        m.pt[i] = lm.point(v3(xy[i * 2], xy[i * 2 + 1], gz));
        c = c + m.pt[i];
    }
    m.n = n;
    m.c = c * (1.0f / (float)n);
    m.nrm = norm(lm.dir(v3(0, 0, 1)));
    m.rad = 0;
    for (int i = 0; i < n; ++i) m.rad = rv_max(m.rad, dist(m.pt[i], m.c));
    m.hs = -1;
    m.bld = (short)(B ? BI : -1);
    m.area = (u8)(B ? (int)B->area : CUR_AREA);
    return W->nmirror++;
}

int furn(MB &b, int kind, float x, float z, float yaw, float scale, int hk, const char *sub = 0, float y = 0)
{
    if (kind < 0 || kind >= P_COUNT) return -1;
    const PropInfo &pi = prop_info(kind);
    keep_clear(kind, &x, &z, y, yaw, scale, B ? (int)B->area : CUR_AREA);
    if (B) keep_windows(kind, &x, &z, y, yaw, scale);
    u32 seed = rv_hash3((u32)BI, (u32)(int)(x * 10), (u32)(int)(z * 10)) ^ W->seed;
    b.push();
    b.translate(x, y, z);
    b.rotate_y(yaw);
    prop_build(b, kind, seed, scale);
    b.pop();
    V3 wp = wpt(x, y, z);
    float wy = BYAW + yaw;
    prop_collider(kind, wp, wy, scale, B ? (int)B->area : CUR_AREA);
    if (pi.flags & PF_LIGHT) {
        u32 lc = kind == P_FIREPLACE || kind == P_STOVE ? 0xff8a3a : 0xffc070;
        float range = kind == P_FIREPLACE ? 9.0f : kind == P_LAMP_POST ? 12.0f : 6.0f;
        float ly = kind == P_FIREPLACE ? 0.6f : pi.height * scale;
        V3 lp = wpt(x, y + ly, z);
        if (kind == P_FIREPLACE) lp = wpt(x + rv_sin(yaw) * 0.6f, y + ly, z + rv_cos(yaw) * 0.6f);
        W->add_light(lp, lc, range, B ? (int)B->area : CUR_AREA, true);
    }
    /* its soft shadow on the floor it stands on */
    {
        MB *sh = &b == &mi || &b == &mw ? &msh : &b == &mu ? &mshu : 0;
        float fl = &b == &mu && B ? B->storey : 0.0f;
        if (sh && rv_fabs(y - fl) < 0.12f && !(pi.flags & (PF_WALL | PF_PLANT)) && pi.height * scale > 0.12f) {
            float bw = 0, bd = 0;
            for (int i = 0; i < RV_COUNT(BOXY); ++i)
                if (BOXY[i].kind == kind) { bw = BOXY[i].w * 0.5f * scale; bd = BOXY[i].d * 0.5f * scale; }
            if (bw > 0) {
                sh->blob_rect(v3(x, y, z), bw, bd, yaw, 0.22f, 0.3f, true, 0, 0, 0.02f);
            } else {
                float r = rv_max(pi.radius * scale * 1.25f, 0.2f);
                sh->blob(v3(x, y, z), r, r, yaw, 0.3f, 8, 0, 0, 0.02f);
            }
        }
    }
    int si = add_surface(kind, wp, wy, scale, B ? (int)B->area : CUR_AREA);
    int mi = add_mirror(kind, seed, x, y, z, yaw, scale);
    if (hk == HS_NONE) return -1;
    float h = rv_max(0.6f, pi.height * scale);
    float r = rv_max(0.45f, pi.radius * scale);
    for (int i = 0; i < RV_COUNT(BOXY); ++i)
        if (BOXY[i].kind == kind) r = rv_max(r, rv_max(BOXY[i].w, BOXY[i].d) * 0.5f * scale);
    int hi = W->add_hotspot(hk, v3(wp.x, wp.y + h * 0.5f, wp.z), r, h + 0.2f, hs_name_for(kind), PL, B ? (int)B->area : CUR_AREA);
    if (hi >= 0) {
        W->hs[hi].prop = (short)kind;
        W->hs[hi].sub = sub;
        W->hs[hi].yaw = wy;
        W->hs[hi].building = (short)(B ? BI : -1);
        W->hs[hi].seed = seed;
        if (si >= 0 && hk == HS_CONTAINER) W->surfs[si].hs = (short)hi;
        if (mi >= 0) W->mirror[mi].hs = (short)hi;
    }
    return hi;
}

/* a hiding place with a spot id from spots.txt, without a prop of its own */
int spot(float x, float y, float z, float r, const char *spot_id, const char *name)
{
    V3 wp = wpt(x, y, z);
    int hi = W->add_hotspot(HS_SPOT, wp, r, r * 2.0f, name, PL, B ? (int)B->area : CUR_AREA);
    if (hi >= 0) { W->hs[hi].sub = spot_id; W->hs[hi].building = (short)(B ? BI : -1); }
    return hi;
}

/* ---- outdoor pieces that are not buildings ---- */

/* a prop on the island baked into the flora chunks, at building-local x, z */
V3 outdoor(int kind, float x, float z, float yaw, float scale)
{
    keep_clear(kind, &x, &z, 0, yaw, scale, AREA_ISLAND);
    V3 wp = wpt(x, 0, z);
    wp.y = W->T.height(wp.x, wp.z);
    W->add_prop(kind, wp, BYAW + yaw, scale, AREA_ISLAND, rv_hash3(W->seed, (u32)(int)(wp.x * 7), (u32)(int)(wp.z * 7)));
    prop_collider(kind, wp, BYAW + yaw, scale, AREA_ISLAND);
    add_surface(kind, wp, BYAW + yaw, scale, AREA_ISLAND);
    return wp;
}

/* an outdoor hotspot at building-local x, z on the ground */
int outdoor_hs(int hk, float x, float z, float r, float h, const char *name, const char *sub = 0, int prop = -1)
{
    V3 wp = wpt(x, 0, z);
    wp.y = W->T.height(wp.x, wp.z) + h * 0.5f;
    int hi = W->add_hotspot(hk, wp, r, h, name, PL, AREA_ISLAND);
    if (hi >= 0) { W->hs[hi].sub = sub; W->hs[hi].prop = (short)prop; }
    return hi;
}

/* a column */
void column(MB &b, float x, float z, float h, float r, u32 c)
{
    b.push();
    b.translate(x, 0, z);
    b.hex(c);
    b.box(-r * 1.3f, 0, -r * 1.3f, r * 1.3f, 0.25f, r * 1.3f);
    b.translate(0, 0.25f, 0);
    b.cyl(r, r * 0.88f, h - 0.5f, b.segs(8), 0, true);
    b.translate(0, h - 0.5f, 0);
    b.box(-r * 1.35f, 0, -r * 1.35f, r * 1.35f, 0.25f, r * 1.35f);
    b.pop();
}

/* steps rising toward -z from z0, n of them */
void steps(MB &b, float x, float z0, float w, int n, float rise, float run, u32 c)
{
    b.hex(c);
    for (int i = 0; i < n; ++i)
        b.box(x - w / 2, -0.5f, z0 - run * n, x + w / 2, rise * (i + 1), z0 - run * i);
}

/* a chimney stack at building-local x, z from the ground to height h */
void chimney(MB &b, float x, float z, float h, u32 c)
{
    b.hex(c);
    b.jitter = 0.05f;
    b.box(x - 0.45f, 0, z - 0.35f, x + 0.45f, h, z + 0.35f);
    b.jitter = 0;
    if (TIER >= 2) {
        /* an oversailing course at its head */
        b.hex(shade(c, 0.86f));
        b.box(x - 0.52f, h - 0.22f, z - 0.42f, x + 0.52f, h - 0.04f, z + 0.42f);
    }
    b.hex(0x5a3a30);
    if (TIER >= 3) {
        for (int k = 0; k < 2; ++k) {
            b.push();
            b.translate(x + (k ? 0.2f : -0.2f), h, z);
            b.cyl(0.1f, 0.075f, 0.42f, b.segs(6), 2, false);
            b.pop();
        }
    } else {
        b.box(x - 0.15f, h, z - 0.1f, x + 0.15f, h + 0.4f, z + 0.1f);
    }
}

/* both faces of a triangle */
void tri2(MB &b, V3 p0, V3 p1, V3 p2)
{
    b.ftri(p0, p1, p2);
    b.ftri(p2, p1, p0);
}

/* A square church tower standing at x, z. `top`: 0 battlements, 1 a spire,
 * 2 a low cap, 3 a boarded belfry stage under a slender spire. The body,
 * the stage and the spire stand at every level; the courses, lancets,
 * louvres, pinnacles and the clock come with the finer ones. */
void tower(MB &b, float x, float z, float w, float h, u32 c, int top, u32 roof, u32 trim)
{
    bool board = top == 3;
    float hw = w * 0.5f;
    u32 tc = trim ? trim : shade(c, 1.13f);
    b.push();
    b.translate(x, 0, z);
    b.hex(c);
    b.jitter = board ? 0.0f : 0.06f;
    b.box(-hw, -1.0f, -hw, hw, h, hw);
    b.jitter = 0;
    if (TIER >= 2) {
        b.hex(tc);
        if (board) {
            /* corner boards, a water table and a belt */
            for (int i = 0; i < 4; ++i) {
                float cx = ((i & 1) ? 1.0f : -1.0f) * (hw - 0.07f), cz = ((i & 2) ? 1.0f : -1.0f) * (hw - 0.07f);
                b.box(cx - 0.1f, 0.3f, cz - 0.1f, cx + 0.1f, h, cz + 0.1f, 1 + 2 + 16 + 32);
            }
            b.box(-hw - 0.05f, -0.2f, -hw - 0.05f, hw + 0.05f, 0.3f, hw + 0.05f, 1 + 2 + 8 + 16 + 32);
            b.box(-hw - 0.04f, h * 0.52f, -hw - 0.04f, hw + 0.04f, h * 0.52f + 0.12f, hw + 0.04f);
        } else {
            /* a plinth and two string courses */
            b.box(-hw - 0.1f, -0.4f, -hw - 0.1f, hw + 0.1f, 0.55f, hw + 0.1f, 1 + 2 + 8 + 16 + 32);
            b.box(-hw - 0.06f, h * 0.42f, -hw - 0.06f, hw + 0.06f, h * 0.42f + 0.14f, hw + 0.06f);
            b.box(-hw - 0.06f, h - 3.9f, -hw - 0.06f, hw + 0.06f, h - 3.76f, hw + 0.06f);
        }
    }
    /* the belfry: where the bells sound from */
    float by0 = board ? h + 0.55f : h - 3.3f, by1 = board ? h + 1.6f : h - 1.9f;
    float sw = board ? hw * 0.8f : hw;          /* half the width of the stage they open in */
    float sh = 2.7f;                            /* a boarded stage's height */
    if (board) {
        b.hex(tc);
        b.box(-hw - 0.14f, h, -hw - 0.14f, hw + 0.14f, h + 0.2f, hw + 0.14f);
        b.hex(c);
        b.box(-sw, h + 0.2f, -sw, sw, h + sh, sw, 1 + 2 + 16 + 32);
        b.hex(tc);
        b.box(-sw - 0.12f, h + sh, -sw - 0.12f, sw + 0.12f, h + sh + 0.18f, sw + 0.12f);
    }
    for (int i = 0; i < 4; ++i) {
        b.push();
        b.rotate_y(RV_PI * 0.5f * i);
        float zf = sw + 0.02f;
        b.hex(0x18161a);
        if (TIER < 1) {
            b.box(-0.35f, by0, sw, 0.35f, by1 + 0.4f, zf, 32);
        } else if (board) {
            /* one round-headed opening */
            float r = 0.42f;
            b.box(-r, by0, sw, r, by1, zf, 32);
            int n = TIER >= 3 ? 6 : 3;
            for (int k = 0; k < n; ++k) {
                float a0 = RV_PI * k / n, a1 = RV_PI * (k + 1) / n;
                b.ftri(v3(0, by1, zf), v3(rv_cos(a0) * r, by1 + rv_sin(a0) * r, zf), v3(rv_cos(a1) * r, by1 + rv_sin(a1) * r, zf));
            }
        } else {
            /* a pair of lancets */
            for (int k = -1; k <= 1; k += 2) {
                float cx = k * 0.36f;
                b.box(cx - 0.22f, by0, sw, cx + 0.22f, by1, zf, 32);
                b.ftri(v3(cx - 0.22f, by1, zf), v3(cx + 0.22f, by1, zf), v3(cx, by1 + 0.45f, zf));
            }
            /* and slits lighting the stair below */
            if (i != 1) {
                b.box(-0.07f, h * 0.22f, sw, 0.07f, h * 0.22f + 0.9f, zf, 32);
                b.box(-0.07f, h * 0.6f, sw, 0.07f, h * 0.6f + 0.9f, zf, 32);
            }
        }
        if (TIER >= 3) {
            /* louvres across the openings */
            mot.push();
            mot.m = b.m;
            mot.hex(board ? shade(c, 0.82f) : 0x4a4640);
            float lw = board ? 0.42f : 0.58f;
            for (int k = 0; k < 5; ++k) {
                float y = by0 + 0.1f + (by1 - by0 - 0.1f) * k / 5.0f;
                mot.fquad(v3(-lw, y, zf + 0.05f), v3(lw, y, zf + 0.05f), v3(lw, y + 0.13f, zf + 0.005f), v3(-lw, y + 0.13f, zf + 0.005f));
            }
            if (i == 0 && top != 2) {
                /* the clock, on the face that looks down the path */
                float cy = board ? h * 0.76f : h - 5.0f, cr = rv_min(0.62f, hw * 0.34f);
                mot.hex(0xd8d2bc);
                for (int k = 0; k < 12; ++k) {
                    float a0 = RV_TAU * k / 12.0f, a1 = RV_TAU * (k + 1) / 12.0f;
                    mot.ftri(v3(0, cy, sw + 0.05f), v3(rv_cos(a0) * cr, cy + rv_sin(a0) * cr, sw + 0.05f), v3(rv_cos(a1) * cr, cy + rv_sin(a1) * cr, sw + 0.05f));
                }
                mot.hex(0x1e1c1a);
                for (int k = 0; k < 4; ++k) {
                    float an = RV_PI * 0.5f * k, cs = rv_cos(an), sn = rv_sin(an);
                    mot.box(cs * cr * 0.82f - 0.03f, cy + sn * cr * 0.82f - 0.03f, sw + 0.05f, cs * cr * 0.82f + 0.03f, cy + sn * cr * 0.82f + 0.03f, sw + 0.06f, 32);
                }
                mot.box(-0.02f, cy, sw + 0.05f, 0.02f, cy + cr * 0.72f, sw + 0.065f, 32);
                mot.box(0.0f, cy - 0.02f, sw + 0.05f, cr * 0.5f, cy + 0.02f, sw + 0.065f, 32);
            }
            mot.pop();
        }
        b.pop();
    }
    b.hex(c);
    float th = 0;
    if (top == 0) {
        /* battlements */
        for (int i = 0; i < 4; ++i) {
            b.push();
            b.rotate_y(RV_PI * 0.5f * i);
            for (int k = 0; k < 3; ++k) {
                float bx = -w / 2 + w * (k * 2 + 0.5f) / 6.0f;
                b.box(bx, h, w / 2 - 0.35f, bx + w / 6.0f, h + 0.7f, w / 2);
            }
            b.pop();
        }
        b.box(-w / 2, h, -w / 2, w / 2, h + 0.25f, w / 2, 8);
        if (TIER >= 2) {
            /* a pinnacle at each corner */
            b.hex(tc);
            for (int i = 0; i < 4; ++i) {
                float cx = ((i & 1) ? 1.0f : -1.0f) * (hw - 0.2f), cz = ((i & 2) ? 1.0f : -1.0f) * (hw - 0.2f);
                b.box(cx - 0.2f, h, cz - 0.2f, cx + 0.2f, h + 1.0f, cz + 0.2f, 1 + 2 + 16 + 32);
                b.push();
                b.translate(cx, h + 1.0f, cz);
                b.pyramid(0.5f, 0.5f, 0.9f);
                b.pop();
            }
        }
    } else {
        float y = board ? h + sh + 0.18f : h;
        float bw = board ? sw : hw;
        b.hex(roof);
        b.push();
        b.translate(0, y, 0);
        if (!board) {
            b.box(-bw - 0.15f, 0, -bw - 0.15f, bw + 0.15f, 0.3f, bw + 0.15f);
            b.translate(0, 0.3f, 0);
            y += 0.3f;
        }
        if (top == 2) {
            th = w * 0.6f;
            b.pyramid(w + 0.3f, w + 0.3f, th);
        } else if (TIER < 1) {
            th = board ? w * 2.0f : w * 2.4f;
            b.pyramid(bw * 1.8f, bw * 1.8f, th);
        } else {
            /* eight-sided, its flats to the tower's faces, with a broach
             * at each corner where the square meets it */
            th = board ? w * 2.0f : w * 2.4f;
            float ap = bw * (board ? 0.92f : 0.96f), rr = ap / 0.92388f;
            b.push();
            b.rotate_y(RV_PI * 0.125f);
            b.cyl(rr, 0.0f, th, 8, 0, false);
            b.pop();
            float bh = th * 0.24f, q = ap * 0.41421f;
            for (int i = 0; i < 4; ++i) {
                float sx = (i & 1) ? 1.0f : -1.0f, sz = (i & 2) ? 1.0f : -1.0f;
                float rd = rr * (1.0f - bh / th) * 0.7071f;
                V3 cn = v3(sx * ap, 0, sz * ap), v1 = v3(sx * ap, 0, sz * q), v2 = v3(sx * q, 0, sz * ap), apx = v3(sx * rd, bh, sz * rd);
                tri2(b, cn, v1, apx);
                tri2(b, cn, apx, v2);
            }
        }
        b.pop();
        /* a weathercock or cross */
        b.hex(0x2a2a2a);
        b.box(-0.03f, y + th - 0.1f, -0.03f, 0.03f, y + th + 0.9f, 0.03f);
        b.box(-0.25f, y + th + 0.55f, -0.03f, 0.25f, y + th + 0.61f, 0.03f);
    }
    b.jitter = 0;
    b.pop();
    V3 c0 = wpt(x, 0, z);
    W->add_box(c0, w * 0.5f, w * 0.5f, BYAW, c0.y - 1, c0.y + h, AREA_ISLAND);
}

/* A stepped buttress against a wall, in the wall's own space: at x along
 * it, standing out from its face (z = 0), `h` high. */
void buttress(MB &b, const M4 &m, float x, float h, float out, u32 c)
{
    float hw = 0.3f, h1 = h * 0.5f, h2 = h * 0.86f, o2 = out * 0.55f;
    b.push();
    b.m = m;
    b.hex(c);
    b.jitter = 0.04f;
    b.box(x - hw, -1.0f, 0, x + hw, h1, out, 1 + 2 + 32);
    b.box(x - hw, h1, 0, x + hw, h2, o2, 1 + 2 + 32);
    b.jitter = 0;
    b.hex(shade(c, 1.1f));
    /* the weathered set-offs */
    float s1 = h1 + (out - o2) * 0.9f, s2 = h2 + o2 * 0.9f;
    b.fquad(v3(x - hw, h1, out), v3(x + hw, h1, out), v3(x + hw, s1, o2), v3(x - hw, s1, o2));
    b.ftri(v3(x - hw, h1, out), v3(x - hw, s1, o2), v3(x - hw, h1, o2));
    b.ftri(v3(x + hw, h1, out), v3(x + hw, h1, o2), v3(x + hw, s1, o2));
    b.fquad(v3(x - hw, h2, o2), v3(x + hw, h2, o2), v3(x + hw, s2, 0), v3(x - hw, s2, 0));
    b.ftri(v3(x - hw, h2, o2), v3(x - hw, s2, 0), v3(x - hw, h2, 0));
    b.ftri(v3(x + hw, h2, o2), v3(x + hw, h2, 0), v3(x + hw, s2, 0));
    b.pop();
    V3 cw = m.point(v3(x, 0, out * 0.5f)), ax = m.dir(v3(1, 0, 0));
    W->add_box(cw, hw, out * 0.5f, rv_atan2(ax.x, ax.z) - RV_PI * 0.5f, cw.y - 1, cw.y + h1, AREA_ISLAND);
}

/* a round tower */
void round_tower(MB &b, float x, float z, float r0, float r1, float h, u32 c, bool cap, u32 roof)
{
    b.push();
    b.translate(x, -1.0f, z);
    b.hex(c);
    b.jitter = 0.05f;
    b.cyl(r0, r1, h + 1.0f, b.segs(12), 2, false);
    b.jitter = 0;
    if (cap) {
        b.translate(0, h + 1.0f, 0);
        b.hex(roof);
        b.cyl(r1 + 0.3f, 0.0f, r1 * 1.6f, b.segs(12), 1, false);
    }
    b.pop();
    V3 c0 = wpt(x, 0, z);
    W->add_circle(c0, r0, c0.y - 1, c0.y + h, AREA_ISLAND);
}

}  // namespace

/* ---- the buildings ---- */

namespace {

/* where a point at `t` along side `side` of a section lies, a little out from the wall */
V3 side_point(const SecDesc &d, int si, int side, float t, float out)
{
    float len;
    M4 m = side_matrix(B->sec[si], side, d.t, &len);
    return m.point(v3(t, 0, out));
}

void set_entry(V3 wp, float yaw_out)
{
    if (PL < 0) return;
    Place &p = W->place[PL];
    p.entry = wp + v3(rv_sin(yaw_out), 0, rv_cos(yaw_out)) * 1.8f;
    p.entry.y = W->ground(p.entry, AREA_ISLAND);
}

/* the stairs down to an underground place below this one, if there is one */
void crypt_stairs(float x, float z, float yaw)
{
    for (int i = 0; i < W->nplace; ++i) {
        Place &c = W->place[i];
        if (c.parent != PL) continue;
        if (!rv_streq(c.type, "crypt") && !rv_streq(c.type, "cellar")) continue;
        mi.push();
        mi.translate(x, 0.0f, z);
        mi.rotate_y(yaw);
        mi.hex(0x0c0b0a);
        mi.box(-0.6f, 0.03f, -1.0f, 0.6f, 0.07f, 1.0f, 8);
        mi.hex(0x5e5a52);
        mi.box(-0.75f, 0.0f, -1.15f, 0.75f, 0.1f, -1.0f);
        mi.box(-0.75f, 0.0f, 1.0f, 0.75f, 0.1f, 1.15f);
        mi.box(-0.75f, 0.0f, -1.0f, -0.6f, 0.1f, 1.0f);
        mi.box(0.6f, 0.0f, -1.0f, 0.75f, 0.1f, 1.0f);
        mi.pop();
        V3 wp = wpt(x, 0.5f, z);
        int h = W->add_hotspot(HS_STAIRS, wp, 0.9f, 1.2f, "steps going down", i, B->area);
        if (h >= 0) { W->hs[h].sub = "down"; W->hs[h].building = (short)BI; W->hs[h].yaw = BYAW + yaw; }
        return;
    }
}

/* ---- how each region builds ---- */

const u32 CLAPBOARD[] = {0xe4e0d4, 0xd8d3c2, 0xc8b88a, 0x93a0a6, 0x9c6a58, 0xb9c2b2, 0xe4e0d4};
const u32 SHINGLE_GREY[] = {0x8c877b, 0x7f7c72, 0x979181};
const u32 FALU[] = {0x8a3026, 0x7e2b23, 0xc7a14c, 0xe2ddce, 0x94352b};
const u32 LIMESTONE[] = {0xcfc6ae, 0xd6ceb8, 0xc4b99e};
const u32 GRANITE[] = {0x8e8a84, 0x99948c, 0x837f7a};
const u32 HARL[] = {0xd9d6cc, 0xcfccc0, 0xe2dfd6};
const u32 CREAM[] = {0xd9d0b8, 0xe0d8c2, 0xd2c8ae};
const u32 TARRED[] = {0x2e2a26, 0x38322c, 0x26241f};
const u32 SHUT_EU[] = {0x5f7f8f, 0x6a8a74, 0x8a3a34, 0x4f6a8a, 0x7a8a6a, 0x2f4a3a};
const u32 SHUT_AM[] = {0x2a3a2c, 0x1e2a36, 0x22201e, 0x5a2a26};
const u32 WOOD_ROOF[] = {0x5a5248, 0x666050, 0x4e4a42};
const u32 TURF[] = {0x4f5a34, 0x56623a, 0x465230};
const u32 PAINTED[] = {0x7a8f8a, 0xa7684f, 0x6f7f5a, 0xc9b07a, 0x8a7a9a, 0xb7a58a};
const u32 WHITE_PAINT = 0xe2ded2;

enum { RL_HUMBLE, RL_HOUSE, RL_GRAND, RL_CHURCH, RL_WORK };

void roof_of(SecDesc &s, int kind, u32 colour) { s.dr.roof = (u8)kind; s.roof_col = colour; }

/* The walls, roof and dressings of a section, in the manner of the island:
 * what a cottage, a house, a great house, a church or a shed is built of
 * there. The builder sets the shape first, and may overrule any of it. */
void style_section(SecDesc &s, int role)
{
    Dress &dr = s.dr;
    int k = R->below(100);
    bool gabled = s.roof == RF_GABLE_X || s.roof == RF_GABLE_Z || s.roof == RF_THATCH_X || s.roof == RF_THATCH_Z;
    if (s.roof == RF_THATCH_X) s.roof = RF_GABLE_X;
    if (s.roof == RF_THATCH_Z) s.roof = RF_GABLE_Z;
    switch (ST.manner) {
    default:
    case BM_BRITISH:
        switch (role) {
        case RL_HUMBLE:
            if (k < 40) { dr.mat = WM_PLASTER; s.wall_col = PICK(WHITEWASH); }
            else { dr.mat = WM_RUBBLE; s.wall_col = k < 72 ? PICK(STONE_GREY) : PICK(STONE_WARM); dr.trim = shade(s.wall_col, 1.14f); }
            if (R->chance(0.5f)) roof_of(s, RT_THATCH, PICK(THATCH)); else roof_of(s, RT_SLATE, PICK(SLATE));
            dr.win = WS_CASEMENT;
            break;
        case RL_HOUSE:
            if (k < 34) { dr.mat = WM_PLASTER; s.wall_col = PICK(WHITEWASH); dr.win = WS_SASH; dr.hood = DH_CASE; dr.trim = 0; }
            else if (k < 68) { dr.mat = k < 50 ? WM_ASHLAR : WM_RUBBLE; s.wall_col = PICK(STONE_WARM); dr.trim = shade(s.wall_col, 1.13f); dr.win = WS_SASH; dr.hood = DH_HOOD; dr.quoins = k < 50; }
            else { dr.mat = WM_HALF; s.wall_col = PICK(WHITEWASH); dr.beam = 0x3a2c20; dr.win = WS_CASEMENT; dr.barge = true; dr.frame = 0x3a2c20; }
            if (R->chance(0.4f)) roof_of(s, RT_TILE, PICK(TILE_RED)); else roof_of(s, RT_SLATE, PICK(SLATE));
            break;
        case RL_GRAND:
            if (k < 55) { dr.mat = WM_ASHLAR; s.wall_col = k < 30 ? PICK(STONE_WARM) : PICK(LIMESTONE); dr.trim = shade(s.wall_col, 1.1f); }
            else { dr.mat = WM_BRICK; s.wall_col = PICK(BRICK); dr.trim = 0xd8d0bc; }
            dr.quoins = dr.cornice = dr.string = true;
            dr.win = WS_SASH;
            dr.hood = DH_PEDIMENT;
            roof_of(s, RT_SLATE, PICK(SLATE));
            break;
        case RL_CHURCH:
            dr.mat = k < 60 ? WM_RUBBLE : WM_ASHLAR;
            s.wall_col = R->chance(0.6f) ? PICK(STONE_GREY) : PICK(STONE_WARM);
            dr.trim = shade(s.wall_col, 1.16f);
            dr.win = WS_LANCET;
            roof_of(s, RT_SLATE, PICK(SLATE));
            break;
        default:
            if (k < 60) { dr.mat = WM_PLANK; s.wall_col = PICK(TIMBER); dr.barge = true; }
            else { dr.mat = WM_RUBBLE; s.wall_col = PICK(STONE_GREY); }
            roof_of(s, RT_SLATE, PICK(SLATE));
            break;
        }
        break;
    case BM_CELTIC:
        switch (role) {
        case RL_HUMBLE: {
            if (k < 60) { dr.mat = WM_RUBBLE; s.wall_col = PICK(STONE_GREY); }
            else { dr.mat = WM_PLASTER; s.wall_col = PICK(HARL); }
            int r = R->below(100);
            if (r < 45) roof_of(s, RT_THATCH, PICK(THATCH)); else if (r < 65) roof_of(s, RT_TURF, PICK(TURF)); else roof_of(s, RT_SLATE, PICK(SLATE));
            dr.win = WS_CASEMENT;
            break;
        }
        case RL_HOUSE:
            if (k < 55) { dr.mat = WM_PLASTER; s.wall_col = PICK(HARL); dr.trim = 0x8a8780; }
            else { dr.mat = WM_RUBBLE; s.wall_col = PICK(STONE_GREY); dr.trim = shade(s.wall_col, 1.15f); }
            dr.win = WS_SASH;
            dr.hood = DH_CASE;
            dr.crow = gabled && R->chance(0.35f);
            roof_of(s, RT_SLATE, PICK(SLATE));
            break;
        case RL_GRAND:
            if (k < 50) { dr.mat = WM_RUBBLE; s.wall_col = PICK(STONE_GREY); dr.trim = shade(s.wall_col, 1.16f); }
            else { dr.mat = WM_PLASTER; s.wall_col = PICK(HARL); dr.trim = 0x8a8780; }
            dr.quoins = true;
            dr.crow = gabled;
            dr.win = WS_SASH;
            dr.hood = DH_CASE;
            roof_of(s, RT_SLATE, PICK(SLATE));
            break;
        case RL_CHURCH:
            dr.mat = WM_RUBBLE;
            s.wall_col = PICK(STONE_GREY);
            dr.trim = shade(s.wall_col, 1.14f);
            dr.win = WS_LANCET;
            roof_of(s, RT_SLATE, PICK(SLATE));
            break;
        default:
            if (k < 55) { dr.mat = WM_RUBBLE; s.wall_col = PICK(STONE_GREY); }
            else { dr.mat = WM_PLANK; s.wall_col = PICK(TARRED); }
            if (R->chance(0.3f)) roof_of(s, RT_TURF, PICK(TURF)); else roof_of(s, RT_SLATE, PICK(SLATE));
            break;
        }
        break;
    case BM_FRENCH:
        switch (role) {
        case RL_HUMBLE:
            if (k < 50) { dr.mat = WM_RUBBLE; s.wall_col = PICK(GRANITE); dr.trim = shade(s.wall_col, 1.13f); roof_of(s, RT_SLATE, PICK(SLATE)); }
            else { dr.mat = WM_HALF; s.wall_col = PICK(CREAM); dr.beam = 0x4a3626; dr.barge = true; roof_of(s, RT_THATCH, PICK(THATCH)); }
            dr.win = WS_CASEMENT;
            dr.shutter = PICK(SHUT_EU);
            break;
        case RL_HOUSE:
            if (k < 40) { dr.mat = WM_PLASTER; s.wall_col = PICK(CREAM); dr.trim = shade(s.wall_col, 0.86f); }
            else if (k < 70) { dr.mat = WM_ASHLAR; s.wall_col = PICK(LIMESTONE); dr.trim = shade(s.wall_col, 1.08f); dr.quoins = true; }
            else { dr.mat = WM_HALF; s.wall_col = PICK(CREAM); dr.beam = 0x4a3626; dr.barge = true; }
            dr.win = WS_CASEMENT;
            dr.shutter = PICK(SHUT_EU);
            dr.hood = DH_CASE;
            if (R->chance(0.35f)) roof_of(s, RT_TILE, PICK(TILE_RED)); else roof_of(s, RT_SLATE, PICK(SLATE));
            break;
        case RL_GRAND:
            dr.mat = WM_ASHLAR;
            s.wall_col = PICK(LIMESTONE);
            dr.trim = shade(s.wall_col, 1.07f);
            dr.quoins = dr.cornice = dr.string = true;
            dr.win = WS_CASEMENT;
            dr.hood = DH_PEDIMENT;
            roof_of(s, RT_SLATE, PICK(SLATE));
            break;
        case RL_CHURCH:
            dr.mat = k < 55 ? WM_RUBBLE : WM_ASHLAR;
            s.wall_col = k < 55 ? PICK(GRANITE) : PICK(LIMESTONE);
            dr.trim = shade(s.wall_col, 1.12f);
            dr.win = WS_LANCET;
            roof_of(s, RT_SLATE, PICK(SLATE));
            break;
        default:
            if (k < 50) { dr.mat = WM_RUBBLE; s.wall_col = PICK(GRANITE); }
            else { dr.mat = WM_PLANK; s.wall_col = PICK(TIMBER); dr.barge = true; }
            roof_of(s, RT_SLATE, PICK(SLATE));
            break;
        }
        break;
    case BM_LOWLAND:
        switch (role) {
        case RL_HUMBLE:
            if (k < 60) { dr.mat = WM_BRICK; s.wall_col = PICK(BRICK); dr.trim = WHITE_PAINT; }
            else { dr.mat = WM_HALF; s.wall_col = PICK(WHITEWASH); dr.beam = 0x2e2620; dr.barge = true; }
            if (k >= 60 || R->chance(0.3f)) roof_of(s, RT_THATCH, PICK(THATCH)); else roof_of(s, RT_TILE, PICK(TILE_RED));
            dr.win = WS_CASEMENT;
            dr.shutter = R->chance(0.6f) ? PICK(SHUT_EU) : 0;
            break;
        case RL_HOUSE:
            dr.mat = WM_BRICK;
            s.wall_col = PICK(BRICK);
            dr.trim = WHITE_PAINT;
            dr.crow = gabled && R->chance(0.5f);
            dr.win = WS_SASH;
            dr.shutter = R->chance(0.5f) ? PICK(SHUT_EU) : 0;
            dr.hood = DH_FAN;
            dr.string = true;
            roof_of(s, RT_TILE, PICK(TILE_RED));
            break;
        case RL_GRAND:
            dr.mat = WM_BRICK;
            s.wall_col = PICK(BRICK);
            dr.trim = 0xcfc4a8;
            dr.crow = gabled;
            dr.quoins = dr.string = true;
            dr.cornice = !gabled;
            dr.win = WS_SASH;
            dr.hood = DH_PEDIMENT;
            if (R->chance(0.5f)) roof_of(s, RT_TILE, PICK(TILE_RED)); else roof_of(s, RT_SLATE, PICK(SLATE));
            break;
        case RL_CHURCH:
            dr.mat = WM_BRICK;
            s.wall_col = PICK(BRICK);
            dr.trim = shade(s.wall_col, 0.8f);
            dr.win = WS_LANCET;
            if (R->chance(0.5f)) roof_of(s, RT_TILE, PICK(TILE_RED)); else roof_of(s, RT_SLATE, PICK(SLATE));
            break;
        default:
            dr.mat = WM_PLANK;
            s.wall_col = k < 60 ? PICK(TARRED) : 0x3f5a44;
            dr.trim = WHITE_PAINT;
            dr.barge = true;
            roof_of(s, RT_TILE, PICK(TILE_RED));
            break;
        }
        break;
    case BM_NORDIC:
        switch (role) {
        case RL_HUMBLE:
            if (k < 45) { dr.mat = WM_LOG; s.wall_col = PICK(TIMBER); dr.frame = WHITE_PAINT; }
            else { dr.mat = WM_BOARD; s.wall_col = PICK(FALU); dr.trim = WHITE_PAINT; dr.quoins = true; }
            if (R->chance(0.55f)) roof_of(s, RT_TURF, PICK(TURF)); else roof_of(s, RT_SHINGLE, PICK(WOOD_ROOF));
            dr.win = WS_CASEMENT;
            dr.barge = true;
            break;
        case RL_HOUSE:
            dr.mat = k < 75 ? WM_BOARD : WM_PLANK;
            s.wall_col = PICK(FALU);
            dr.trim = WHITE_PAINT;
            dr.quoins = dr.barge = true;
            dr.win = WS_CASEMENT;
            dr.hood = DH_CASE;
            if (R->chance(0.5f)) roof_of(s, RT_TILE, PICK(TILE_RED)); else roof_of(s, RT_SLATE, PICK(SLATE));
            break;
        case RL_GRAND:
            dr.mat = WM_BOARD;
            s.wall_col = k < 50 ? 0xc7a14c : k < 80 ? 0xe2ddce : 0xb9c2b2;
            dr.trim = WHITE_PAINT;
            dr.quoins = dr.cornice = dr.barge = true;
            dr.win = WS_SASH;
            dr.hood = DH_PEDIMENT;
            if (R->chance(0.5f)) roof_of(s, RT_TILE, PICK(TILE_RED)); else roof_of(s, RT_SLATE, PICK(SLATE));
            break;
        case RL_CHURCH:
            if (k < 35) { dr.mat = WM_BOARD; s.wall_col = WHITE_PAINT; dr.trim = 0xcfcabb; }
            else if (k < 65) { dr.mat = WM_PLANK; s.wall_col = PICK(TARRED); dr.trim = shade(s.wall_col, 1.5f); }
            else {
                /* an old whitewashed stone church, its gables stepped */
                dr.mat = WM_PLASTER;
                s.wall_col = PICK(WHITEWASH);
                dr.trim = 0;
                dr.crow = gabled;
                dr.win = WS_LANCET;
                roof_of(s, RT_TILE, PICK(TILE_RED));
                break;
            }
            dr.quoins = dr.barge = true;
            dr.win = WS_ROUND;
            roof_of(s, RT_SHINGLE, PICK(WOOD_ROOF));
            break;
        default:
            dr.mat = WM_PLANK;
            s.wall_col = k < 70 ? PICK(FALU) : PICK(TARRED);
            dr.trim = WHITE_PAINT;
            dr.quoins = dr.barge = true;
            if (R->chance(0.4f)) roof_of(s, RT_TURF, PICK(TURF)); else roof_of(s, RT_SHINGLE, PICK(WOOD_ROOF));
            break;
        }
        break;
    case BM_AMERICAN:
        switch (role) {
        case RL_HUMBLE:
            if (k < 45) { dr.mat = WM_SHINGLE; s.wall_col = PICK(SHINGLE_GREY); }
            else { dr.mat = WM_BOARD; s.wall_col = PICK(CLAPBOARD); }
            dr.trim = WHITE_PAINT;
            dr.quoins = dr.barge = true;
            dr.win = WS_SASH;
            dr.shutter = R->chance(0.4f) ? PICK(SHUT_AM) : 0;
            roof_of(s, RT_SHINGLE, PICK(WOOD_ROOF));
            break;
        case RL_HOUSE:
            dr.mat = WM_BOARD;
            s.wall_col = PICK(CLAPBOARD);
            dr.trim = WHITE_PAINT;
            dr.quoins = dr.barge = dr.cornice = true;
            dr.win = WS_SASH;
            dr.shutter = R->chance(0.65f) ? PICK(SHUT_AM) : 0;
            dr.hood = k < 50 ? DH_PEDIMENT : DH_FAN;
            if (R->chance(0.6f)) roof_of(s, RT_SHINGLE, PICK(WOOD_ROOF)); else roof_of(s, RT_SLATE, PICK(SLATE));
            break;
        case RL_GRAND:
            if (k < 70) { dr.mat = WM_BOARD; s.wall_col = PICK(PAINTED); dr.trim = 0xe6e0cc; }
            else { dr.mat = WM_BRICK; s.wall_col = PICK(BRICK); dr.trim = 0xd8d0bc; }
            dr.quoins = dr.cornice = dr.brackets = dr.barge = true;
            dr.win = WS_SASH;
            dr.hood = DH_HOOD;
            roof_of(s, RT_SLATE, PICK(SLATE));
            break;
        case RL_CHURCH:
            if (k >= 78) {
                /* fieldstone or brownstone, in the Gothic taste of the day */
                dr.mat = WM_RUBBLE;
                s.wall_col = k < 90 ? PICK(GRANITE) : 0x6e5246;
                dr.trim = shade(s.wall_col, 1.15f);
                dr.win = WS_LANCET;
                roof_of(s, RT_SLATE, PICK(SLATE));
                break;
            }
            dr.mat = WM_BOARD;
            s.wall_col = k < 62 ? WHITE_PAINT : 0xd8d3c2;
            dr.trim = 0xf0ece0;
            dr.quoins = dr.cornice = dr.barge = true;
            dr.win = WS_SASH;
            dr.shutter = R->chance(0.5f) ? PICK(SHUT_AM) : 0;
            dr.hood = DH_PEDIMENT;
            if (R->chance(0.5f)) roof_of(s, RT_SHINGLE, PICK(WOOD_ROOF)); else roof_of(s, RT_SLATE, PICK(SLATE));
            break;
        default:
            if (k < 50) { dr.mat = WM_SHINGLE; s.wall_col = PICK(SHINGLE_GREY); }
            else { dr.mat = WM_BOARD; s.wall_col = k < 80 ? 0x7a2e26 : PICK(CLAPBOARD); }
            dr.trim = WHITE_PAINT;
            dr.quoins = dr.barge = true;
            roof_of(s, RT_SHINGLE, PICK(WOOD_ROOF));
            break;
        }
        break;
    }
}

/* give every window of a section the same head */
void sec_heads(SecDesc &s, int head)
{
    for (int i = 0; i < 4; ++i)
        for (int k = 0; k < s.nop[i]; ++k)
            if (s.op[i][k].kind == OP_WINDOW) s.op[i][k].head = (u8)head;
}

/* A round turret standing outside a corner: a conical cap, a finial, and
 * windows looking out along `faces` directions (angles about y). */
void turret(float x, float z, float r, float h, u32 wall, u32 roof, float cap_h, u32 trim, const float *faces, int nfaces, float win_y)
{
    MB &b = mo;
    int sg = b.segs(12);
    b.push();
    b.translate(x, -1.0f, z);
    b.hex(wall);
    b.cyl(r, r, h + 1.0f, sg, 0, true);
    b.translate(0, h + 1.0f, 0);
    if (TIER >= 2) {
        b.push();
        b.translate(0, -0.22f, 0);
        b.hex(trim ? trim : shade(wall, 1.1f));
        b.cyl(r + 0.09f, r + 0.09f, 0.22f, sg, 1, true);
        b.pop();
    }
    b.hex(roof);
    b.cyl(r + 0.3f, 0.0f, cap_h, sg, 1, false);
    b.hex(0x26262a);
    b.box(-0.03f, cap_h - 0.1f, -0.03f, 0.03f, cap_h + 0.75f, 0.03f);
    if (TIER >= 3) {
        mot.push();
        mot.m = b.m;
        mot.hex(0x26262a);
        mot.translate(0, cap_h + 0.45f, 0);
        mot.sphere(0.09f, 6, 4);
        mot.pop();
    }
    b.pop();
    /* its windows */
    for (int i = 0; i < nfaces; ++i) {
        for (float y = win_y; y + 1.2f < h - 0.3f; y += 3.4f) {
            b.push();
            b.translate(x, 0, z);
            b.rotate_y(faces[i]);
            float sn = b.snow;
            b.snow = 0;
            b.hex(0x1c2024);
            b.box(-0.26f, y, r - 0.05f, 0.26f, y + 1.15f, r + 0.02f, 32);
            if (TIER >= 2) {
                b.hex(trim ? trim : shade(wall, 1.12f));
                b.box(-0.34f, y - 0.07f, r - 0.05f, 0.34f, y, r + 0.07f, FRONT);
                b.box(-0.32f, y + 1.15f, r - 0.05f, 0.32f, y + 1.24f, r + 0.05f, FRONT);
            }
            if (TIER >= 3) {
                mot.push();
                mot.m = b.m;
                mot.hex(0xd8d0c0);
                mot.box(-0.015f, y, r, 0.015f, y + 1.15f, r + 0.035f, FRONT);
                mot.box(-0.26f, y + 0.56f, r, 0.26f, y + 0.59f, r + 0.035f, FRONT);
                mot.pop();
            }
            b.snow = sn;
            b.pop();
        }
    }
    V3 c0 = wpt(x, 0, z);
    W->add_circle(c0, r, c0.y - 1, c0.y + h, AREA_ISLAND);
}

/* A veranda along a front: a boarded floor, posts with a rail between them
 * (none in the bay before the door), and a lean-to roof. From x0 to x1 at
 * the wall z0, `dep` deep; door_x: the bay left open. */
void veranda(float x0, float x1, float z0, float dep, float ph, float door_x, u32 paint, u32 roof)
{
    MB &b = mo;
    float z1 = z0 + dep;
    b.hex(0x6a5a48);
    b.box(x0, -0.5f, z0, x1, 0.04f, z1, 1 + 2 + 8 + 32);
    /* the posts: one at each end, the rest set out from the door's bay */
    float px[26];
    int npx = 0;
    const float bay = 2.4f;
    px[npx++] = x0 + 0.08f;
    px[npx++] = x1 - 0.08f;
    for (int k = -10; k < 10 && npx < 24; ++k) {
        float x = door_x + (k + 0.5f) * bay;
        if (x > x0 + 0.9f && x < x1 - 0.9f) px[npx++] = x;
    }
    for (int i = 1; i < npx; ++i)
        for (int j = i; j > 0 && px[j] < px[j - 1]; --j) rv_swap(px[j], px[j - 1]);
    int nb = npx - 1;
    b.hex(paint);
    for (int i = 0; i < npx; ++i) {
        float x = px[i];
        b.box(x - 0.07f, 0.04f, z1 - 0.2f, x + 0.07f, ph, z1 - 0.06f);
        V3 c0 = wpt(x, 0, z1 - 0.13f);
        W->add_circle(c0, 0.12f, c0.y - 1, c0.y + ph, AREA_ISLAND);
        if (TIER >= 3) {
            /* brackets at the post's head */
            mot.hex(paint);
            for (int sd = -1; sd <= 1; sd += 2) {
                if ((sd < 0 && i == 0) || (sd > 0 && i == nb)) continue;
                mot.ftri(v3(x, ph - 0.5f, z1 - 0.13f), v3(x + sd * 0.45f, ph - 0.05f, z1 - 0.13f), v3(x, ph - 0.05f, z1 - 0.13f));
                mot.ftri(v3(x, ph - 0.5f, z1 - 0.13f), v3(x, ph - 0.05f, z1 - 0.13f), v3(x + sd * 0.45f, ph - 0.05f, z1 - 0.13f));
            }
        }
    }
    /* the rail, bay by bay, and across the ends */
    for (int i = 0; i < nb + 2; ++i) {
        float ax, az, bx, bz;
        if (i < nb) {
            ax = px[i]; bx = px[i + 1]; az = bz = z1 - 0.13f;
            if (door_x > ax && door_x < bx) continue;
        } else {
            ax = bx = i == nb ? x0 + 0.08f : x1 - 0.08f;
            az = z0; bz = z1 - 0.13f;
        }
        b.hex(paint);
        if (i < nb) { b.box(ax, 0.82f, az - 0.03f, bx, 0.9f, az + 0.03f); b.box(ax, 0.14f, az - 0.025f, bx, 0.2f, az + 0.025f); }
        else { b.box(ax - 0.03f, 0.82f, az, ax + 0.03f, 0.9f, bz); b.box(ax - 0.025f, 0.14f, az, ax + 0.025f, 0.2f, bz); }
        if (TIER >= 3) {
            float L = i < nb ? bx - ax : bz - az, sp = TIER >= 4 ? 0.16f : 0.32f;
            mot.hex(paint);
            for (float u = sp; u < L - 0.05f; u += sp) {
                if (i < nb) mot.box(ax + u - 0.015f, 0.2f, az - 0.015f, ax + u + 0.015f, 0.82f, az + 0.015f, 1 + 2 + 16 + 32);
                else mot.box(ax - 0.015f, 0.2f, az + u - 0.015f, ax + 0.015f, 0.82f, az + u + 0.015f, 1 + 2 + 16 + 32);
            }
        }
        V3 c0 = wpt((ax + bx) * 0.5f, 0, (az + bz) * 0.5f);
        if (i < nb) W->add_box(c0, (bx - ax) * 0.5f, 0.06f, BYAW, c0.y - 1, c0.y + 0.9f, AREA_ISLAND);
        else W->add_box(c0, 0.06f, (bz - az) * 0.5f, BYAW, c0.y - 1, c0.y + 0.9f, AREA_ISLAND);
    }
    /* the beam on the posts and the roof over it */
    b.hex(paint);
    b.box(x0, ph, z1 - 0.22f, x1, ph + 0.16f, z1 - 0.04f);
    b.hex(roof);
    float ya = ph + 0.7f, yb = ph + 0.14f, zo = z1 + 0.22f;
    b.fquad2(v3(x0 - 0.15f, yb, zo), v3(x1 + 0.15f, yb, zo), v3(x1 + 0.15f, ya, z0), v3(x0 - 0.15f, ya, z0));
    b.hex(paint);
    b.ftri(v3(x0, ph + 0.16f, z1 - 0.04f), v3(x0, ph + 0.16f, z0), v3(x0, ya - 0.02f, z0));
    b.ftri(v3(x0, ph + 0.16f, z0), v3(x0, ph + 0.16f, z1 - 0.04f), v3(x0, ya - 0.02f, z0));
    b.ftri(v3(x1, ph + 0.16f, z1 - 0.04f), v3(x1, ph + 0.16f, z0), v3(x1, ya - 0.02f, z0));
    b.ftri(v3(x1, ph + 0.16f, z0), v3(x1, ph + 0.16f, z1 - 0.04f), v3(x1, ya - 0.02f, z0));
}

/* A window painted on a solid piece (a tower, a turret's flat): dark glass,
 * and from the middle level a frame and bars. On the plane z = zf facing
 * +z in b's space. head_r > 0: a round head. */
void blind_window(MB &b, float x, float y0, float y1, float w, float zf, u32 trim, bool round)
{
    float sn = b.snow;
    b.snow = 0;
    b.hex(0x1c2024);
    b.box(x - w * 0.5f, y0, zf - 0.05f, x + w * 0.5f, y1, zf + 0.015f, 32);
    if (round) {
        int sg = TIER >= 3 ? 8 : 4;
        for (int k = 0; k < sg; ++k) {
            float a0 = RV_PI * k / sg, a1 = RV_PI * (k + 1) / sg;
            b.ftri(v3(x, y1, zf + 0.015f), v3(x + rv_cos(a0) * w * 0.5f, y1 + rv_sin(a0) * w * 0.5f, zf + 0.015f),
                   v3(x + rv_cos(a1) * w * 0.5f, y1 + rv_sin(a1) * w * 0.5f, zf + 0.015f));
        }
    }
    if (TIER >= 2) {
        b.hex(trim);
        b.box(x - w * 0.5f - 0.08f, y0 - 0.08f, zf - 0.05f, x + w * 0.5f + 0.08f, y0, zf + 0.08f, FRONT);
        b.box(x - w * 0.5f - 0.08f, y0, zf - 0.05f, x - w * 0.5f, y1, zf + 0.04f, FRONT);
        b.box(x + w * 0.5f, y0, zf - 0.05f, x + w * 0.5f + 0.08f, y1, zf + 0.04f, FRONT);
        if (!round) b.box(x - w * 0.5f - 0.1f, y1, zf - 0.05f, x + w * 0.5f + 0.1f, y1 + 0.1f, zf + 0.05f, FRONT);
    }
    if (TIER >= 3) {
        mot.push();
        mot.m = b.m;
        mot.hex(0xd8d0c0);
        mot.box(x - 0.015f, y0, zf, x + 0.015f, y1, zf + 0.035f, FRONT);
        mot.box(x - w * 0.5f, (y0 + y1) * 0.5f - 0.015f, zf, x + w * 0.5f, (y0 + y1) * 0.5f + 0.015f, zf + 0.035f, FRONT);
        mot.pop();
    }
    b.snow = sn;
}

/* A tower standing before the door, the way in through its foot: tw wide
 * and td deep against the wall at z0, th high, with a roof of its own. */
void entry_tower(float z0, float tw, float td, float th, float arch_h, u32 wall, u32 trim, u32 roof, int cap, float H)
{
    MB &b = mo;
    float x0 = -tw * 0.5f, x1 = tw * 0.5f, z1 = z0 + td, wt = 0.42f, aw = 0.85f;
    b.hex(wall);
    /* its foot: two side walls, two piers and the arch between them */
    b.box(x0, -1.0f, z0, x0 + wt, arch_h, z1);
    b.box(x1 - wt, -1.0f, z0, x1, arch_h, z1);
    b.box(x0 + wt, -1.0f, z1 - wt, -aw, arch_h, z1);
    b.box(aw, -1.0f, z1 - wt, x1 - wt, arch_h, z1);
    b.box(x0, arch_h, z0, x1, th, z1);
    b.hex(shade(wall, 0.7f));
    b.box(x0 + wt, arch_h - 0.02f, z0, x1 - wt, arch_h, z1 - wt, 4);
    /* the head of the archway */
    b.hex(trim);
    b.box(-aw - 0.12f, arch_h - 0.26f, z1 - wt, aw + 0.12f, arch_h, z1 + 0.05f);
    W->add_box(wpt(x0 + wt * 0.5f, 0, z0 + td * 0.5f), wt * 0.5f, td * 0.5f, BYAW, B->floor_y - 1, B->floor_y + arch_h, AREA_ISLAND);
    W->add_box(wpt(x1 - wt * 0.5f, 0, z0 + td * 0.5f), wt * 0.5f, td * 0.5f, BYAW, B->floor_y - 1, B->floor_y + arch_h, AREA_ISLAND);
    float pw = (tw * 0.5f - wt - aw) * 0.5f;
    W->add_box(wpt(-aw - pw, 0, z1 - wt * 0.5f), pw, wt * 0.5f, BYAW, B->floor_y - 1, B->floor_y + arch_h, AREA_ISLAND);
    W->add_box(wpt(aw + pw, 0, z1 - wt * 0.5f), pw, wt * 0.5f, BYAW, B->floor_y - 1, B->floor_y + arch_h, AREA_ISLAND);
    /* windows up its face and sides */
    for (int f = 0; f < 3; ++f) {
        b.push();
        b.translate(0, 0, z0 + td * 0.5f);
        if (f) b.rotate_y(f == 1 ? RV_PI * 0.5f : -RV_PI * 0.5f);
        float zf = f ? tw * 0.5f : td * 0.5f;
        float hw = f ? td * 0.5f : tw * 0.5f;
        (void)hw;
        if (H + 2.4f < th - 0.4f) blind_window(b, 0, H + 0.6f, H + 2.3f, f ? 0.8f : 1.1f, zf, trim, cap != 0);
        if (th - (H + 2.4f) > 2.6f) blind_window(b, 0, th - 1.9f, th - 0.9f, 0.8f, zf, trim, true);
        b.pop();
    }
    /* string courses and the cornice */
    if (TIER >= 2) {
        b.hex(trim);
        b.box(x0 - 0.06f, H - 0.07f, z0, x1 + 0.06f, H + 0.08f, z1 + 0.06f, 1 + 2 + 4 + 8 + 32);
        b.box(x0 - 0.12f, th - 0.24f, z0 - 0.12f, x1 + 0.12f, th, z1 + 0.12f);
    }
    /* the roof */
    b.push();
    b.translate(0, th, z0 + td * 0.5f);
    b.hex(roof);
    Slope sl[10];
    int ns;
    if (cap == 0) {
        ns = mansard_slopes(tw, td, 2.4f, 0.15f, sl);
        slope_faces(b, sl, ns);
        if (TIER >= 3) {
            mot.push();
            mot.m = b.m;
            mot.hex(0x26262a);
            float cx = sl[4].e1.x, cz = sl[4].e0.z, cy = sl[4].e0.y;
            for (int i = 0; i < 4; ++i) {
                V3 p0 = v3(i == 0 || i == 3 ? -cx : cx, cy, i < 2 ? cz : -cz), p1 = v3(i == 0 || i == 1 ? cx : -cx, cy, i == 1 || i == 2 ? -cz : cz);
                mot.fquad2(p0 + v3(0, 0.22f, 0), p1 + v3(0, 0.22f, 0), p1 + v3(0, 0.25f, 0), p0 + v3(0, 0.25f, 0));
                V3 al = norm(p1 - p0);
                float L = dist(p0, p1);
                for (float u = 0.18f; u < L; u += 0.36f) {
                    V3 p = p0 + al * u;
                    mot.ftri(p - al * 0.05f, p + al * 0.05f, p + v3(0, 0.45f, 0));
                    mot.ftri(p + al * 0.05f, p - al * 0.05f, p + v3(0, 0.45f, 0));
                }
            }
            mot.pop();
        }
    } else {
        ns = pyr_slopes(tw, td, cap == 1 ? 3.6f : 1.6f, 0.25f, sl);
        slope_faces(b, sl, ns);
        b.hex(0x26262a);
        float ah = cap == 1 ? 3.6f : 1.6f;
        b.box(-0.03f, ah - 0.1f, -0.03f, 0.03f, ah + 0.8f, 0.03f);
    }
    b.pop();
}

/* what a house's chimney stack is built of */
u32 stack_col(const SecDesc &s)
{
    switch (s.dr.mat) {
    case WM_BRICK: case WM_RUBBLE: case WM_ASHLAR: return s.wall_col;
    case WM_BOARD: case WM_SHINGLE: case WM_PLANK: case WM_LOG: case WM_HALF: return ST.manner == BM_NORDIC ? 0x8a8780 : 0x84483a;
    default: return 0x7d7a72;
    }
}

/* a cottage, a witch's hut, a fisherman's hut, a hermit's cell */
void build_cottage(int kind, V3 pos, float yaw)
{
    if (begin_building(kind, pos, yaw) < 0) return;
    bool witch = kind == BK_WITCH_HUT, fisher = kind == BK_FISHER_HUT, hermit = kind == BK_HERMITAGE;
    /* room enough for what stands in them and for two people to pass */
    float w = witch ? 6.8f : fisher ? 6.2f : hermit ? 5.4f : R->f(7.4f, 8.6f);
    float d = witch ? 5.8f : fisher ? 5.0f : hermit ? 4.8f : R->f(5.6f, 6.4f);
    float h = witch ? 2.3f : fisher ? 2.3f : hermit ? 2.2f : 2.6f;
    bool am = ST.manner == BM_AMERICAN;
    SecDesc s;
    sec_init(s, 0, 0, w, d, h, 0.42f);
    s.roof = fisher ? RF_LEAN : RF_GABLE_X;
    style_section(s, RL_HUMBLE);
    if (witch) {
        /* dark boards under a steep roof, whatever the neighbours build */
        s.wall_col = 0x5c5040;
        s.dr.mat = WM_PLANK;
        s.dr.trim = 0; s.dr.shutter = 0; s.dr.quoins = false;
        s.dr.frame = 0x3a3024;
        s.dr.win = WS_CASEMENT;
        s.dr.barge = true;
        if (s.dr.roof == RT_SLATE || s.dr.roof == RT_TILE) roof_of(s, am ? RT_SHINGLE : RT_THATCH, am ? PICK(WOOD_ROOF) : PICK(THATCH));
    } else if (fisher) {
        if (s.dr.mat != WM_SHINGLE && s.dr.mat != WM_PLANK && s.dr.mat != WM_BOARD) {
            s.dr.mat = WM_PLANK;
            s.wall_col = PICK(TIMBER);
            s.dr.trim = 0; s.dr.quoins = false;
        }
        s.dr.shutter = 0;
        if (s.dr.roof == RT_THATCH || s.dr.roof == RT_TURF) s.roof_col = PICK(SLATE);
    } else if (hermit) {
        s.dr.mat = WM_RUBBLE;
        s.wall_col = PICK(STONE_GREY);
        s.dr.trim = 0; s.dr.shutter = 0; s.dr.quoins = false; s.dr.barge = false;
        s.dr.win = WS_PLAIN;
        roof_of(s, RT_TURF, 0x4f5a34);
    } else if (am) {
        /* a Cape Cod house under a plain roof with dormers, or a gambrel */
        if (R->chance(0.4f)) s.roof = RF_GAMBREL_X;
        else if (R->chance(0.6f)) { s.dr.dorm[0] = -w * 0.24f; s.dr.dorm[1] = w * 0.24f; s.dr.ndorm = 2; }
    }
    s.roof_h = witch ? 3.0f : fisher ? 1.0f : s.roof == RF_GAMBREL_X ? 3.0f : s.dr.roof == RT_THATCH ? 2.6f : 2.3f;
    s.floor_col = hermit || witch ? 0x4a4036 : 0x6b5a46;
    float door_t = mid(s, 0, witch ? 0.6f : -w * 0.18f);
    sec_open(s, 0, door_t, 1.15f, 0, 2.0f, OP_DOOR);
    if (!hermit) sec_open(s, 0, mid(s, 0, w * 0.22f), 0.8f, 0.95f, 1.85f, OP_WINDOW);
    sec_open(s, 1, mid(s, 1, 0), 0.7f, 1.0f, 1.8f, OP_WINDOW);
    if (!fisher) sec_open(s, 2, mid(s, 2, 0.5f), 0.7f, 1.0f, 1.8f, OP_WINDOW);
    int si = build_section(s);
    add_door(s, si, 0, door_t, 1.15f, 2.0f, witch ? 0x3a3024 : PICK(TIMBER));
    set_entry(side_point(s, si, 0, door_t, 0), BYAW);
    /* chimney on the left gable */
    if (!fisher) {
        mo.push();
        if (witch) { mo.translate(-w * 0.5f, 0, 0); mo.rotate_z(0.08f); mo.translate(w * 0.5f, 0, 0); }
        chimney(mo, -w * 0.5f, 0, h + s.roof_h + 0.4f, witch ? 0x4a4038 : stack_col(s));
        mo.pop();
    } else {
        mo.hex(0x2a2a2a);
        mo.push(); mo.translate(w * 0.3f, h, -d * 0.3f); mo.cyl(0.09f, 0.09f, 1.6f, 6, 2); mo.pop();
    }
    if (hermit) {
        /* a cross on the gable */
        mo.hex(0x5a4a3a);
        mo.box(w * 0.5f - 0.1f, h + s.roof_h, -0.05f, w * 0.5f + 0.0f, h + s.roof_h + 1.1f, 0.05f);
        mo.box(w * 0.5f - 0.1f, h + s.roof_h + 0.6f, -0.35f, w * 0.5f + 0.0f, h + s.roof_h + 0.7f, 0.35f);
    }
    /* the hearth on the left wall, the rest about the room */
    float lx = -w * 0.5f + 0.42f;
    if (!fisher) {
        /* the witch's cauldron stands before her hearth, out of the way
         * from the door to the back of the room */
        int fh = furn(mi, witch ? P_CAULDRON : P_FIREPLACE, witch ? lx + 1.65f : lx + 0.35f, 0.0f,
                      witch ? 0.0f : RV_PI * 0.5f, witch ? 1.0f : 0.85f, witch ? HS_MECH : HS_FIRE, witch ? "cauldron" : "hearth");
        (void)fh;
        if (witch) furn(mi, P_FIREPLACE, lx + 0.35f, 0.0f, RV_PI * 0.5f, 0.75f, HS_FIRE, "hearth");
        else spot(lx + 0.4f, 1.6f, 0.0f, 0.5f, "chimney", "the chimney breast");
    } else {
        furn(mi, P_STOVE, -w * 0.5f + 0.9f, -d * 0.5f + 0.8f, 0, 1, HS_FIRE, "stove");
    }
    float bx = w * 0.5f - 0.42f - 0.65f, bz = -d * 0.5f + 0.42f + 1.05f;
    int bed = furn(mi, P_BED, bx, bz, RV_PI, hermit ? 0.85f : 1.0f, HS_SPOT, "mattress");
    if (bed >= 0) W->hs[bed].name = hermit ? "a straw pallet" : "a narrow bed";
    if (witch) {
        /* her table by the east wall, so the middle of the floor is clear */
        furn(mi, P_TABLE, w * 0.5f - 0.42f - 0.75f, 1.2f, RV_PI * 0.5f, 0.9f, HS_NONE);
        furn(mi, P_CHAIR, w * 0.5f - 0.42f - 1.75f, 1.2f, RV_PI * 0.5f, 1, HS_NONE);
    } else if (!hermit) {
        furn(mi, P_TABLE, 0.6f, 0.4f, 0.0f, 0.9f, HS_NONE);
        furn(mi, P_CHAIR, 0.6f, 1.15f, RV_PI, 1, HS_NONE);
        furn(mi, P_CHAIR, -0.4f, 0.4f, RV_PI * 0.5f, 1, HS_NONE);
    } else {
        furn(mi, P_TABLE, -0.6f, -0.9f, 0.0f, 0.6f, HS_NONE);
        furn(mi, P_SKULL, -0.6f, -0.9f, 0.3f, 1.0f, HS_FEATURE, "skull", 0.62f);
        furn(mi, P_CANDLESTICK, -0.3f, -1.0f, 0, 0.6f, HS_NONE, 0, 0.62f);
    }
    int chest_kind = witch ? P_SHELF_JARS : fisher ? P_CHEST : hermit ? P_CHEST : (R->chance(0.5f) ? P_DRESSER : P_CUPBOARD);
    float cy = 0;
    if (chest_kind == P_SHELF_JARS) cy = 0.0f;
    int c = furn(mi, chest_kind, witch ? -1.7f : -0.9f, -d * 0.5f + 0.42f + 0.3f, 0, 1, HS_CONTAINER, witch ? "jars" : "cupboard", cy);
    (void)c;
    if (witch) {
        furn(mi, P_CRYSTAL_BALL, w * 0.5f - 0.42f - 0.5f, 0.05f, 0, 1, HS_MECH, "crystal_ball");
        furn(mi, P_BIRDCAGE, -w * 0.5f + 0.9f, d * 0.5f - 0.9f, 0.4f, 1, HS_FEATURE, "birdcage");
        furn(mi, P_SPINNING_WHEEL, 0.2f, -d * 0.5f + 0.42f + 0.55f, 2.2f, 1, HS_NONE);
        spot(0.0f, h - 0.2f, 0.0f, 0.6f, "rafter", "bundles of herbs in the rafters");
        /* a skull on a post outside, and a besom by the door */
        outdoor(P_SKULL, door_t - w * 0.5f + 1.4f, d * 0.5f + 1.3f, 0.2f, 1.0f);
        outdoor(P_WOODPILE, -w * 0.5f - 0.9f, -0.8f, RV_PI * 0.5f, 0.8f);
    } else if (fisher) {
        outdoor(P_NET_RACK, -w * 0.5f - 1.4f, 0.8f, RV_PI * 0.5f, 1.0f);
        outdoor(P_LOBSTER_POT, w * 0.5f + 0.8f, d * 0.5f + 0.6f, 0.4f, 1.0f);
        outdoor(P_LOBSTER_POT, w * 0.5f + 1.3f, d * 0.5f + 0.2f, 1.1f, 1.0f);
        outdoor(P_BARREL, w * 0.5f + 0.7f, -0.6f, 0.0f, 1.0f);
        outdoor_hs(HS_SPOT, w * 0.5f + 1.05f, d * 0.5f + 0.4f, 0.6f, 0.8f, "lobster pots", "lobster_pot");
    } else if (!hermit) {
        furn(mi, P_RUG, 0.4f, 0.3f, 0, 1, HS_NONE);
        spot(0.4f, 0.1f, 0.3f, 0.6f, "floorboard", "a loose floorboard");
        /* a picture on the back wall, between the window and the bed */
        furn(mi, P_PAINTING, 1.45f, -d * 0.5f + 0.43f, 0, 0.72f, HS_FEATURE, "painting", 1.4f);
        outdoor(P_WOODPILE, -w * 0.5f - 0.8f, -1.2f, RV_PI * 0.5f, 0.8f);
        if (R->chance(0.5f)) outdoor(P_BEEHIVE, w * 0.5f + 1.5f, -d * 0.5f - 1.0f, 0, 1.0f);
    }
    W->add_light(wpt(witch ? 0.0f : 0.6f, 1.2f, 0.4f), 0xffb060, 5.0f, AREA_ISLAND, true);
    end_building(rv_max(w, d) * 0.8f + 2);
}

void build_inn(V3 pos, float yaw)
{
    if (begin_building(BK_INN, pos, yaw) < 0) return;
    float w = 11.0f, d = 7.6f, h = 5.4f, t = 0.5f, H = 2.7f;
    B->storey = H;
    SecDesc s;
    sec_init(s, 0, 0, w, d, h, t);
    s.roof = RF_GABLE_X;
    style_section(s, RL_HOUSE);
    s.roof_h = 3.0f;
    /* an American tavern as often as not under a gambrel roof */
    if (ST.manner == BM_AMERICAN && R->chance(0.5f)) { s.roof = RF_GAMBREL_X; s.roof_h = 3.5f; }
    s.floor_col = 0x5a4232;
    s.storey = H;
    float zb = -d * 0.5f + t, zf = d * 0.5f - t;
    /* The taproom below; above, a bedroom on the west and a landing on the
     * east, where the stairs come up along the east wall. The windows go in
     * rows and columns, each upper one over a lower one (over the door
     * above), clear of the stairs, the inner wall and the chimney. */
    float door_t = mid(s, 0, 0);
    sec_open(s, 0, door_t, 1.2f, 0, 2.2f, OP_DOOR);
    sec_open(s, 0, mid(s, 0, 0), 1.0f, 3.3f, 4.5f, OP_WINDOW);
    for (int k = -1; k <= 1; k += 2) {
        for (int f = 0; f < 2; ++f) {
            float y0 = f ? 3.3f : 0.9f, y1 = f ? 4.5f : 2.1f;
            sec_open(s, 0, mid(s, 0, 3.3f * k), 1.0f, y0, y1, OP_WINDOW);
            /* the back (side 2 runs from east to west) */
            sec_open(s, 2, mid(s, 2, 3.3f * k), 1.0f, y0, y1, OP_WINDOW);
            /* the west end: either side of the chimney stack */
            sec_open(s, 3, mid(s, 3, 1.8f * k), 1.0f, y0, y1, OP_WINDOW);
        }
    }
    /* the east end: past the top of the stairs, both storeys (the flight
     * climbs past where a second column would be) */
    sec_open(s, 1, mid(s, 1, 1.9f), 1.0f, 0.9f, 2.1f, OP_WINDOW);
    sec_open(s, 1, mid(s, 1, 1.9f), 1.0f, 3.3f, 4.5f, OP_WINDOW);
    if (ST.manner == BM_FRENCH && s.dr.mat != WM_HALF) sec_heads(s, HD_SEG);
    int si = build_section(s);
    add_door(s, si, 0, door_t, 1.2f, 2.2f, PICK(TIMBER));
    set_entry(side_point(s, si, 0, door_t, 0), BYAW);
    chimney(mo, -w * 0.5f - 0.3f, 0, h + s.roof_h + 0.5f, stack_col(s));
    /* the sign on a bracket */
    mo.hex(0x2a2622);
    mo.box(1.0f, 3.0f, d * 0.5f, 1.08f, 3.08f, d * 0.5f + 1.1f);
    mo.hex(0x6a3a22);
    mo.box(1.0f, 2.15f, d * 0.5f + 0.35f, 1.06f, 2.95f, d * 0.5f + 1.05f);
    /* the picture is painted once the inn has its name (paint_inn_signs) */
    B->sign_o = wpt(1.03f, 2.55f, d * 0.5f + 0.7f);
    B->sign_u = BM.dir(v3(0, 0, 1)) * 0.33f;
    B->sign_v = BM.dir(v3(0, 1, 0)) * 0.37f;
    B->sign_n = BM.dir(v3(1, 0, 0)) * 0.033f;
    W->add_hotspot(HS_SIGN, wpt(1.0f, 2.5f, d * 0.5f + 0.7f), 0.6f, 1.0f, "the inn sign", PL, AREA_ISLAND);
    /* the bar along the back, a fire on the west */
    mi.hex(0x4a3424);
    mi.box(-1.5f, 0, -d * 0.5f + 1.6f, 3.3f, 1.1f, -d * 0.5f + 2.1f);
    W->add_box(wpt(0.9f, 0, -d * 0.5f + 1.85f), 2.4f, 0.3f, BYAW, pos.y - 1, pos.y + 1.1f, AREA_ISLAND);
    W->add_hotspot(HS_FEATURE, wpt(0.9f, 0.6f, -d * 0.5f + 1.85f), 1.2f, 1.2f, "the bar", PL, AREA_ISLAND);
    furn(mi, P_BARREL_RACK, 1.0f, -d * 0.5f + 0.9f, 0, 1, HS_CONTAINER, "barrels");
    furn(mi, P_FIREPLACE, -w * 0.5f + 0.85f, 0.0f, RV_PI * 0.5f, 1.0f, HS_FIRE, "hearth");
    /* over the mantelpiece */
    furn(mi, P_PAINTING, -w * 0.5f + t + 0.02f, 0.0f, RV_PI * 0.5f, 0.9f, HS_FEATURE, "painting", 1.65f);
    /* The tables run from front to back, chairs along their sides, with a
     * clear aisle from the door to the bar down the middle and room to walk
     * all round each: one either side of the aisle, and a small one under
     * the west window past the cellar steps. */
    static const float TBL[3][3] = {{-2.6f, 1.3f, 2}, {2.3f, 0.6f, 2}, {-4.3f, -2.3f, 1}};
    for (int i = 0; i < 3; ++i) {
        float tx = TBL[i][0], tz = TBL[i][1];
        int per_side = (int)TBL[i][2];
        furn(mi, P_TABLE, tx, tz, RV_PI * 0.5f, i == 2 ? 0.75f : 0.9f, HS_NONE);
        for (int k = 0; k < per_side; ++k) {
            float cz = per_side == 2 ? tz + (k ? 0.36f : -0.36f) : tz;
            furn(mi, P_CHAIR, tx + 0.7f, cz, -RV_PI * 0.5f, 1, HS_NONE);
            if (i != 2) furn(mi, P_CHAIR, tx - 0.7f, cz, RV_PI * 0.5f, 1, HS_NONE);
        }
    }
    furn(mi, P_BARREL, -w * 0.5f + 0.9f, zf - 0.45f, 0, 1, HS_NONE);
    furn(mi, P_BARREL, -w * 0.5f + 1.6f, zf - 0.45f, 0.5f, 1, HS_NONE);
    W->add_light(wpt(0, 2.2f, 1.0f), 0xffb060, 8.0f, AREA_ISLAND, true);
    crypt_stairs(-2.5f, -1.8f, 0);
    /* the stairs up the east wall, climbing toward the back */
    stair_flight(w * 0.5f - t - 0.7f, 2.0f, RV_PI, 1.1f, true, false, 0x4a3424);
    upper_floor(s, w * 0.5f - t - 1.3f, 2.0f - 9 * 0.31f, w * 0.5f - t, 2.3f, 1 | 8, 0x5a4232);
    /* the bedroom's wall, its doorway near the back, well clear of the
     * window over the door */
    screen(v3(1.6f, 0, zb), v3(1.6f, 0, zf), 0.24f, h - H, 1, 1.3f, 1.1f, 2.1f, 0x8a7a62);
    /* the bedroom: the bed between the back windows */
    furn(mu, P_BED, -1.4f, zb + 1.1f, 0, 1.0f, HS_SPOT, "mattress", H);
    furn(mu, P_CHEST, -1.4f, zb + 2.5f, 0, 0.9f, HS_CONTAINER, "chest", H);
    furn(mu, P_WASHSTAND, -w * 0.5f + t + 0.4f, zf - 0.45f, RV_PI * 0.5f, 1, HS_NONE, 0, H);
    furn(mu, P_MIRROR, -w * 0.5f + t + 0.02f, zf - 0.45f, RV_PI * 0.5f, 0.55f, HS_FEATURE, "mirror", H + 1.2f);
    furn(mu, P_WARDROBE, 1.05f, zf - 0.8f, -RV_PI * 0.5f, 1, HS_CONTAINER, "wardrobe", H);
    furn(mu, P_CHAIR, -w * 0.5f + t + 0.8f, zb + 0.7f, 0.8f, 1, HS_NONE, 0, H);
    furn(mu, P_RUG, -2.4f, 0.6f, 0, 1.0f, HS_NONE, 0, H);
    /* the landing */
    furn(mu, P_CHEST, 2.2f, zf - 0.4f, RV_PI, 0.9f, HS_CONTAINER, "linen_chest", H);
    furn(mu, P_CHAIR, 2.3f, zb + 0.5f, 0.4f, 1, HS_NONE, 0, H);
    W->add_light(wpt(-2.2f, H + 2.0f, 0.4f), 0xffb060, 6.0f, AREA_ISLAND, true);
    end_building(9);
}

/* a church, a ruined church, a chapel, an abbey */
void build_church(int kind, V3 pos, float yaw)
{
    if (begin_building(kind, pos, yaw) < 0) return;
    bool ruin = kind == BK_RUINED_CHURCH || kind == BK_ABBEY;
    bool chapel = kind == BK_CHAPEL, abbey = kind == BK_ABBEY;
    float nw = chapel ? 6.0f : abbey ? 12.5f : 8.5f;
    float nd = chapel ? 11.5f : abbey ? 28.0f : 17.0f;
    float nh = chapel ? 4.5f : abbey ? 9.0f : 6.5f;
    float t = chapel ? 0.55f : abbey ? 1.0f : 0.75f;
    SecDesc s;
    sec_init(s, 0, 0, nw, nd, nh, t);
    s.roof = ruin ? RF_NONE : RF_GABLE_Z;
    s.roof_h = chapel ? 3.0f : 4.5f;
    style_section(s, RL_CHURCH);
    if (ruin) {
        /* what has stood long enough to fall was built of stone */
        s.dr.mat = WM_RUBBLE;
        s.wall_col = R->chance(0.6f) ? PICK(STONE_GREY) : PICK(STONE_WARM);
        s.dr.trim = shade(s.wall_col, 1.14f);
        s.dr.win = WS_LANCET;
        s.dr.crow = false;
    }
    /* a boarded church: thinner walls, clear glass, and a steeple */
    bool board = s.dr.mat == WM_BOARD || s.dr.mat == WM_PLANK;
    bool gothic = !board || (ST.manner == BM_AMERICAN && R->chance(0.35f));   /* pointed windows, even in wood */
    int whead = gothic ? HD_POINT : ST.manner == BM_AMERICAN ? HD_FLAT : HD_ROUND;
    if (board) { t = chapel ? 0.35f : 0.45f; s.t = t; }
    u32 stone = s.wall_col;
    s.ragged = ruin ? 0.45f : 0.0f;
    s.no_floor = ruin;
    s.floor_col = board ? 0x6a5a48 : 0x6e6a62;
    float tw = abbey ? 6.0f : 4.4f;     /* the tower's width */
    float door_w = chapel ? 1.3f : 1.7f, door_h = chapel ? 2.8f : 3.4f;
    float lh = door_h - door_w * 0.55f; /* the height of the door itself */
    /* a stone doorway comes to a point over the tympanum */
    float open_h = !board ? lh + door_w * 0.8f + 0.05f : door_h;
    float door_t = mid(s, 0, 0);
    Opening *dq = sec_open(s, 0, door_t, door_w, 0, open_h, ruin ? OP_ARCH : OP_DOOR);
    if (!board) dq->head = HD_POINT;
    if (!chapel) {
        Opening *q = sec_open(s, 0, door_t, 1.6f, door_h + (board ? 1.1f : 0.8f), nh - 0.6f, ruin ? OP_ARCH : OP_WINDOW, ruin || board ? 0 : PICK(STAINED));
        if (board) q->head = (u8)(whead == HD_FLAT ? (int)HD_ROUND : whead);
    }
    int nwin = chapel ? 2 : abbey ? 7 : 4;
    float wy0 = board ? 1.5f : 2.1f;
    for (int side = 1; side <= 3; side += 2)
        for (int i = 0; i < nwin; ++i) {
            float L = side_len(s, side);
            float tt = L * (i + 0.5f) / nwin;
            /* none where the tower stands against the wall */
            if (side == 3 && !chapel && tt + 0.8f > L - (tw - t)) continue;
            if (ruin) sec_open(s, side, tt, abbey ? 1.6f : 1.1f, 2.0f, nh - 1.4f, OP_ARCH);
            else sec_open(s, side, tt, board ? 1.1f : 1.0f, wy0, nh - 1.2f, OP_WINDOW, board ? 0 : PICK(STAINED))->head = (u8)whead;
        }
    /* the chancel arch, or the east window of a chapel */
    if (chapel) sec_open(s, 2, mid(s, 2, 0), 1.6f, 1.8f, nh - 0.8f, OP_WINDOW, board ? 0 : PICK(STAINED))->head = (u8)(whead == HD_FLAT ? (int)HD_ROUND : whead);
    else sec_open(s, 2, mid(s, 2, 0), nw * 0.55f, 0, nh - 1.2f, OP_ARCH)->bare = true;
    int si = build_section(s);
    if (!board) {
        /* buttresses between the windows, and at the ends of the walls */
        for (int side = 1; side <= 3; side += 2) {
            float len;
            M4 m = side_matrix(B->sec[si], side, s.t, &len);
            for (int i = 0; i <= nwin; ++i) {
                float x = i == 0 ? 0.1f : i == nwin ? len - 0.1f : len * i / nwin;
                if (side == 3 && !chapel && x + 0.5f > len - (tw - t)) continue;
                float bh = nh * (ruin ? R->f(0.45f, 0.9f) : 0.9f);
                buttress(mo, m, x, bh, chapel ? 0.55f : abbey ? 1.0f : 0.75f, stone);
            }
        }
    }
    int door = -1;
    if (!ruin) {
        door = add_door(s, si, 0, door_t, door_w, lh, board ? 0x3a2c22 : 0x4a3424);
        /* the tympanum over the door: a stone panel filling the opening,
         * a lintel under it and a cross cut in relief */
        float len;
        M4 m = side_matrix(B->sec[si], 0, s.t, &len);
        float x0 = door_t - door_w * 0.5f, x1 = door_t + door_w * 0.5f, zc = -s.t * 0.5f;
        mo.push();
        mo.m = m;
        u32 r = (stone >> 16) & 255, g = (stone >> 8) & 255, bl = stone & 255;
        mo.hex(((r * 7 / 8) << 16) | ((g * 7 / 8) << 8) | (bl * 7 / 8));
        mo.box(x0, lh, zc - 0.12f, x1, open_h + 0.02f, zc + 0.12f);
        mo.hex(stone);
        mo.box(x0 - 0.12f, lh - 0.02f, zc + 0.12f, x1 + 0.12f, lh + 0.16f, zc + 0.2f);
        float cy = lh + (door_h - lh) * 0.55f;
        mo.box(door_t - 0.05f, lh + 0.24f, zc + 0.12f, door_t + 0.05f, door_h - 0.1f, zc + 0.17f);
        mo.box(door_t - 0.22f, cy - 0.05f, zc + 0.12f, door_t + 0.22f, cy + 0.05f, zc + 0.17f);
        mo.pop();
    }
    (void)door;
    set_entry(side_point(s, si, 0, door_t, 0), BYAW);
    float altar_z;
    if (!chapel) {
        /* the chancel, narrower, with a great east window */
        SecDesc c;
        float cw = nw * 0.7f, cd = abbey ? 10.0f : 7.0f;
        sec_init(c, 0, -nd * 0.5f - cd * 0.5f, cw, cd, nh * 0.85f, t);
        c.wall_col = stone;
        c.dr = s.dr;
        c.roof = ruin ? RF_NONE : RF_GABLE_Z;
        c.roof_h = 3.5f;
        c.roof_col = s.roof_col;
        c.ragged = ruin ? 0.5f : 0.0f;
        c.no_floor = ruin;
        c.floor_col = board ? 0x6a5a48 : 0x75706a;
        c.no_wall[0] = true;
        u32 cg = ruin || board ? 0 : PICK(STAINED);
        sec_open(c, 1, mid(c, 1, 0), 1.0f, board ? 1.5f : 2.0f, c.h - 1.1f, ruin ? OP_ARCH : OP_WINDOW, cg)->head = (u8)whead;
        sec_open(c, 3, mid(c, 3, 0), 1.0f, board ? 1.5f : 2.0f, c.h - 1.1f, ruin ? OP_ARCH : OP_WINDOW, cg)->head = (u8)whead;
        /* the east window: the one great window even of a plain church */
        sec_open(c, 2, mid(c, 2, 0), board ? 1.8f : 2.6f, 1.8f, c.h - 0.7f, ruin ? OP_ARCH : OP_WINDOW, ruin ? 0 : PICK(STAINED))->head = (u8)(board && !gothic ? (int)HD_ROUND : (int)HD_POINT);
        build_section(c);
        altar_z = -nd * 0.5f - cd + t + 0.8f;
        /* the tower at the north-west corner */
        int top = ruin ? 0 : board ? 3 : R->below(3);
        if (ruin) {
            mo.hex(stone);
            mo.jitter = 0.06f;
            float th = abbey ? 14.0f : 9.0f;
            for (int i = 0; i < 4; ++i) {
                mo.push();
                mo.translate(-nw * 0.5f - tw * 0.5f, 0, nd * 0.5f - tw * 0.5f);
                mo.rotate_y(RV_PI * 0.5f * i);
                mo.box(-tw / 2, -1, tw / 2 - 0.8f, tw / 2, th * R->f(0.55f, 1.0f), tw / 2);
                mo.pop();
            }
            mo.jitter = 0;
            V3 c0 = wpt(-nw * 0.5f - tw * 0.5f, 0, nd * 0.5f - tw * 0.5f);
            W->add_box(c0, tw * 0.5f, tw * 0.5f, BYAW, c0.y - 1, c0.y + th, AREA_ISLAND);
        } else {
            tower(mo, -nw * 0.5f - tw * 0.5f, nd * 0.5f - tw * 0.5f, tw, board ? 11.5f : 15.0f, stone, top, s.roof_col, s.dr.trim);
            /* the bells: a rope by the tower, the frame high above */
            int bh = W->add_hotspot(HS_MECH, wpt(-nw * 0.5f + t + 0.4f, 1.2f, nd * 0.5f - tw * 0.5f), 0.5f, 2.4f, "a bell rope", PL, AREA_ISLAND);
            if (bh >= 0) W->hs[bh].sub = "bells";
            spot(-nw * 0.5f - tw * 0.5f, board ? 12.4f : 11.0f, nd * 0.5f - tw * 0.5f + tw * 0.5f + 0.2f, 1.2f, "bell_frame", "the bell frame");
        }
    } else {
        altar_z = -nd * 0.5f + t + 0.8f;
        /* a bellcote on the west gable */
        mo.hex(stone);
        mo.box(-0.6f, nh + s.roof_h - 0.6f, nd * 0.5f - 0.5f, 0.6f, nh + s.roof_h + 1.2f, nd * 0.5f);
        mo.hex(0x1a1816);
        mo.box(-0.35f, nh + s.roof_h, nd * 0.5f + 0.001f, 0.35f, nh + s.roof_h + 0.9f, nd * 0.5f + 0.01f, 32);
        mo.hex(s.roof_col);
        mo.push(); mo.translate(0, nh + s.roof_h + 1.2f, nd * 0.5f - 0.25f); mo.gable(1.2f, 0.5f, 0.5f, 0.1f); mo.pop();
        int bh = W->add_hotspot(HS_MECH, wpt(-nw * 0.5f + t + 0.4f, 1.2f, nd * 0.5f - t - 0.5f), 0.5f, 2.4f, "a bell rope", PL, AREA_ISLAND);
        if (bh >= 0) W->hs[bh].sub = "bells";
    }
    /* the altar, candles, lectern, font, pews */
    int alt = furn(mi, ruin ? P_ALTAR_STONE : P_ALTAR, 0, altar_z, 0, 1, HS_ALTAR, "under_altar");
    (void)alt;
    if (!ruin) {
        furn(mi, P_CANDLESTICK, -1.3f, altar_z - 0.1f, 0, 1, HS_NONE);
        furn(mi, P_CANDLESTICK, 1.3f, altar_z - 0.1f, 0, 1, HS_NONE);
        furn(mi, P_LECTERN, nw * 0.25f, -nd * 0.5f + 1.6f, 0.4f, 1, HS_SIGN, "lectern");
    }
    furn(mi, P_FONT, -nw * 0.5f + t + 1.0f, nd * 0.5f - t - 1.4f, 0, 1, HS_WATER, "font");
    int rows = chapel ? 4 : abbey ? 0 : 6;
    for (int i = 0; i < rows; ++i) {
        float pz = nd * 0.5f - 3.2f - i * 1.5f;
        float px = nw * 0.25f + 0.2f;
        if (ruin && R->chance(0.4f)) continue;
        furn(mi, P_PEW, -px, pz, RV_PI, chapel ? 0.8f : 1.0f, HS_NONE);
        furn(mi, P_PEW, px, pz, RV_PI, chapel ? 0.8f : 1.0f, HS_NONE);
    }
    if (!chapel && !ruin) {
        int org = furn(mi, P_ORGAN, nw * 0.5f - t - 0.7f, -nd * 0.5f + 2.6f, -RV_PI * 0.5f, 0.9f, HS_MECH, "organ");
        (void)org;
        spot(nw * 0.5f - t - 0.6f, 2.6f, -nd * 0.5f + 2.6f, 0.6f, "organ_pipe", "the organ pipes");
        furn(mi, P_CHEST, -nw * 0.5f + t + 0.6f, nd * 0.5f - t - 3.0f, RV_PI * 0.5f, 0.8f, HS_CONTAINER, "poor_box");
        W->add_hotspot(HS_SIGN, wpt(nw * 0.5f - t - 0.05f, 2.0f, 0.0f), 0.6f, 1.0f, "a memorial tablet", PL, AREA_ISLAND);
    }
    if (ruin) {
        /* fallen masonry */
        /* fallen from the walls and lying against them, never across the
         * way down the middle */
        for (int i = 0; i < (abbey ? 4 : 3); ++i) {
            float sc = R->f(0.25f, 0.45f);
            float side = R->chance(0.5f) ? -1.0f : 1.0f;
            outdoor(P_BOULDER, side * (nw * 0.5f - t - 0.35f - sc), R->f(-nd * 0.4f, nd * 0.4f), R->f(0, 6.28f), sc);
        }
        spot(-nw * 0.5f + t + 0.1f, 1.0f, R->f(-nd * 0.3f, nd * 0.3f), 0.5f, "loose_stone", "a loose stone in the wall");
        if (abbey) {
            /* the arcades */
            mo.hex(stone);
            for (int side = -1; side <= 1; side += 2)
                for (int i = 0; i < 6; ++i) {
                    float cz = nd * 0.5f - 3.0f - i * 4.4f;
                    float ch = (R->chance(0.3f)) ? R->f(1.5f, 4.0f) : 7.0f;
                    column(mo, side * nw * 0.28f, cz, ch, 0.45f, stone);
                    V3 c0 = wpt(side * nw * 0.28f, 0, cz);
                    W->add_circle(c0, 0.55f, c0.y - 1, c0.y + ch, AREA_ISLAND);
                }
            furn(mo, P_TOMB_CHEST, nw * 0.25f, -nd * 0.5f - 3.0f, 0, 1, HS_CONTAINER, "tomb");
            furn(mo, P_SARCOPHAGUS, -nw * 0.25f, -nd * 0.5f - 3.0f, 0, 1, HS_FEATURE, "effigy");
        }
    } else {
        furn(mi, P_SAINT, -nw * 0.5f + t + 0.5f, -nd * 0.5f + 1.2f, RV_PI * 0.4f, 1, HS_SPOT, "statue_base");
    }
    if (!ruin) {
        W->add_light(wpt(0, 1.8f, altar_z + 0.4f), 0xffc070, 7.0f, AREA_ISLAND, true);
        if (!chapel) W->add_light(wpt(0, 3.0f, 2.0f), 0xd0c0a0, 9.0f, AREA_ISLAND, false);
    }
    crypt_stairs(chapel ? nw * 0.25f : nw * 0.22f, chapel ? altar_z + 1.8f : -nd * 0.5f - 2.0f, 0);
    end_building(chapel ? 9 : abbey ? 22 : 16);
}

void build_mausoleum(V3 pos, float yaw)
{
    float plinth = 0.9f;
    if (begin_building(BK_MAUSOLEUM, pos + v3(0, plinth, 0), yaw) < 0) return;
    B->floor_y = pos.y + plinth;
    u32 stone = R->chance(0.5f) ? 0xb4b0a4 : PICK(STONE_GREY);
    float w = 4.6f, d = 5.2f, h = 3.6f;
    /* the plinth and steps */
    mo.hex(stone);
    mo.jitter = 0.04f;
    mo.box(-w * 0.5f - 0.6f, -plinth - 0.6f, -d * 0.5f - 0.6f, w * 0.5f + 0.6f, 0, d * 0.5f + 2.4f);
    mo.jitter = 0;
    /* steps from the ground at their foot up to the top of the plinth, never
     * more than 0.3 m each */
    {
        V3 foot = wpt(0, 0, d * 0.5f + 2.4f + 0.45f * 3 + 0.3f);
        float gy = rv_min(-0.3f, W->T.height(foot.x, foot.z) - (pos.y + plinth));   /* below the floor */
        int n = rv_clamp((int)(-gy / 0.3f) + 1, 3, 8);
        for (int i = 0; i < n; ++i) {
            float sy = i + 1 == n ? 0.0f : gy * (1.0f - (i + 1) / (float)n);
            float sz = d * 0.5f + 2.4f + 0.45f * (n - i);
            mo.box(-1.4f, -plinth - 0.6f, d * 0.5f + 2.4f, 1.4f, sy, sz);
            V3 fc = wpt(0, 0, sz - 0.22f);
            W->add_floor(v3(fc.x, pos.y + plinth + sy, fc.z), 1.4f, 0.23f, BYAW, AREA_ISLAND, BI, -1);
        }
    }
    V3 pc = wpt(0, 0, 0.9f);
    W->add_floor(v3(pc.x, pos.y + plinth, pc.z), w * 0.5f + 0.6f, d * 0.5f + 1.5f, BYAW, AREA_ISLAND, BI, -1);
    SecDesc s;
    sec_init(s, 0, 0, w, d, h, 0.45f);
    s.wall_col = stone;
    s.roof = RF_GABLE_Z;
    s.roof_h = 1.3f;
    s.roof_col = stone;
    s.floor_col = 0x8a867c;
    s.jitter = false;
    float door_t = mid(s, 0, 0);
    sec_open(s, 0, door_t, 1.2f, 0, 2.3f, OP_DOOR);
    int si = build_section(s);
    add_door(s, si, 0, door_t, 1.2f, 2.3f, 0x2f3a30);
    set_entry(wpt(0, 0, d * 0.5f + 4.0f), BYAW);
    /* the portico: four columns and a pediment */
    for (int i = 0; i < 4; ++i) {
        /* a wide space between the middle pair, in front of the door */
        float cx = (i < 2 ? -1.0f : 1.0f) * ((i == 0 || i == 3) ? w * 0.5f - 0.35f : 1.05f);
        column(mo, cx, d * 0.5f + 1.7f, h, 0.22f, stone);
        V3 c0 = wpt(cx, 0, d * 0.5f + 1.7f);
        W->add_circle(c0, 0.26f, c0.y - 1, c0.y + h, AREA_ISLAND);
    }
    mo.hex(stone);
    mo.box(-w * 0.5f - 0.1f, h, d * 0.5f, w * 0.5f + 0.1f, h + 0.35f, d * 0.5f + 2.1f);
    mo.push();
    mo.translate(0, h + 0.35f, d * 0.5f + 1.05f);
    mo.rotate_y(RV_PI * 0.5f);
    mo.gable(2.2f, w + 0.2f, 1.0f, 0.05f);
    mo.pop();
    mo.ftri(v3(-w * 0.5f - 0.1f, h + 0.35f, d * 0.5f + 2.1f), v3(w * 0.5f + 0.1f, h + 0.35f, d * 0.5f + 2.1f), v3(0, h + 1.35f, d * 0.5f + 2.1f));
    /* inside */
    furn(mi, P_SARCOPHAGUS, 0, -0.4f, 0, 1, HS_CONTAINER, "coffin");
    furn(mi, P_URN, -w * 0.5f + 0.75f, -d * 0.5f + 0.75f, 0, 1, HS_SPOT, "urn");
    furn(mi, P_URN, w * 0.5f - 0.75f, -d * 0.5f + 0.75f, 0, 1, HS_NONE);
    W->add_hotspot(HS_SIGN, wpt(0, 1.8f, -d * 0.5f + 0.5f), 0.7f, 1.0f, "an inscription", PL, AREA_ISLAND);
    W->add_hotspot(HS_SIGN, wpt(0, h + 0.1f, d * 0.5f + 2.2f), 1.2f, 0.6f, "the name carved over the door", PL, AREA_ISLAND);
    crypt_stairs(w * 0.25f, 1.2f, 0);
    end_building(6);
}

/* the great house, Georgian or Gothic */
void build_mansion(V3 pos, float yaw)
{
    if (begin_building(BK_MANSION, pos, yaw) < 0) return;
    /* The great house of the island, in the manner of its country: a
     * Georgian or a Gothic house, a baronial tower house with crow-stepped
     * gables and turrets, a château with round towers under a steep roof,
     * a brick manor with stepped gables, a timber manor; and in America a
     * Queen Anne house with a turret and a veranda, or a mansard roof and
     * a tower over the door. All stand on the same plan. */
    enum { F_GEORGIAN, F_GOTHIC, F_BARONIAL, F_CHATEAU, F_LOWLAND, F_NORDIC, F_QUEEN_ANNE, F_EMPIRE };
    int form;
    switch (ST.manner) {
    case BM_AMERICAN: form = R->chance(0.5f) ? F_QUEEN_ANNE : F_EMPIRE; break;
    case BM_FRENCH: form = R->chance(0.75f) ? F_CHATEAU : F_GEORGIAN; break;
    case BM_CELTIC: form = R->chance(0.7f) ? F_BARONIAL : F_GEORGIAN; break;
    case BM_LOWLAND: form = F_LOWLAND; break;
    case BM_NORDIC: form = F_NORDIC; break;
    default: form = R->chance(0.45f) ? F_GOTHIC : F_GEORGIAN; break;
    }
    bool gothic = form == F_GOTHIC;
    bool gabled = form == F_GOTHIC || form == F_BARONIAL || form == F_LOWLAND || form == F_QUEEN_ANNE;
    float w = R->f(17.0f, 20.0f), d = R->f(11.0f, 12.5f), h = 7.4f, t = 0.55f, H = 3.6f;
    B->storey = H;
    SecDesc s;
    sec_init(s, 0, 0, w, d, h, t);
    s.roof = gabled ? RF_GABLE_X : form == F_EMPIRE ? RF_MANSARD : RF_HIP;
    style_section(s, RL_GRAND);
    s.roof_h = form == F_QUEEN_ANNE ? 4.6f : gabled ? 4.2f : form == F_CHATEAU ? 4.8f : form == F_EMPIRE ? 3.0f : 3.2f;
    if (gothic) {
        s.dr.mat = WM_RUBBLE;
        s.wall_col = PICK(STONE_GREY);
        s.dr.trim = shade(s.wall_col, 1.16f);
        s.dr.cornice = false;
        s.dr.barge = true;
        s.dr.win = WS_LANCET;
        s.dr.hood = DH_NONE;
    }
    if (form == F_EMPIRE) { s.dr.cresting = true; s.dr.hood = DH_CASE; }
    if (form == F_QUEEN_ANNE) s.dr.cornice = false;
    u32 wall = s.wall_col;
    s.floor_col = 0x5a4232;
    s.storey = H;
    /* three rooms a storey: the hall between inner walls at x = +-px, the
     * library and the drawing room below, two bedrooms above. The windows
     * stand in rows and columns, each upper one over a lower one, clear of
     * the inner walls: two to a room, centred in it. */
    float px = 3.0f;
    float lx0 = -w * 0.5f + t, rx1 = w * 0.5f - t, zb = -d * 0.5f + t, zf = d * 0.5f - t;
    float room_c = (lx0 - px) * 0.5f, room_w = -px - lx0;      /* the west rooms' middle (east mirrors it) */
    float off = rv_min(1.4f, room_w * 0.25f);
    float door_t = mid(s, 0, 0);
    sec_open(s, 0, door_t, 1.5f, 0, 2.7f, OP_DOOR);
    u32 glass = gothic ? 0x8a9aa0 : 0;
    /* the window above the door, over the porch roof (a tower before the
     * door stands in its place) */
    if (form != F_EMPIRE) sec_open(s, 0, door_t, 1.2f, H + 0.6f, H + 2.4f, OP_WINDOW, glass);
    /* what stands on the roof: dormers over the window columns, a gable
     * over the front */
    {
        float in = -room_c - off, out = -room_c + off;     /* the columns of each room */
        switch (form) {
        case F_CHATEAU: case F_NORDIC:
            s.dr.dorm[0] = -in; s.dr.dorm[1] = in; s.dr.ndorm = 2;
            s.dr.dorm_back = true;
            if (form == F_NORDIC) { s.dr.gable_x = 0; s.dr.gable_w = 4.4f; }
            else s.dr.dorm[s.dr.ndorm++] = 0;
            break;
        case F_EMPIRE:
            s.dr.dorm[0] = -out; s.dr.dorm[1] = -in; s.dr.dorm[2] = in; s.dr.dorm[3] = out; s.dr.ndorm = 4;
            s.dr.dorm_back = true;
            break;
        case F_LOWLAND:
            s.dr.dorm[0] = room_c; s.dr.dorm[1] = -room_c; s.dr.ndorm = 2;
            s.dr.gable_x = 0; s.dr.gable_w = 4.8f;
            break;
        case F_QUEEN_ANNE:
            s.dr.gable_x = room_c; s.dr.gable_w = 5.4f;
            s.dr.dorm[0] = 0; s.dr.ndorm = 1;
            break;
        case F_BARONIAL: case F_GOTHIC:
            s.dr.dorm[0] = room_c; s.dr.dorm[1] = -room_c; s.dr.ndorm = 2;
            break;
        default: break;
        }
    }
    for (int f = 0; f < 2; ++f) {
        float y0 = f ? H + 0.6f : 0.8f, y1 = f ? H + 2.4f : 2.9f;
        for (int k = -1; k <= 1; k += 2) {
            /* the front: the hall either side of the door, and each room */
            sec_open(s, 0, mid(s, 0, 1.85f * k), 0.9f, y0, y1, OP_WINDOW, glass);
            sec_open(s, 0, mid(s, 0, room_c - off * k), 1.1f, y0, y1, OP_WINDOW, glass);
            sec_open(s, 0, mid(s, 0, -room_c - off * k), 1.1f, y0, y1, OP_WINDOW, glass);
            /* the back: each room, and the hall either side of the great
             * staircase, at its foot and under the landing (it climbs the
             * wall between them) */
            sec_open(s, 2, mid(s, 2, 2.1f * k), 0.9f, y0, y1, OP_WINDOW, glass);
            sec_open(s, 2, mid(s, 2, room_c - off * k), 1.1f, y0, y1, OP_WINDOW, glass);
            sec_open(s, 2, mid(s, 2, -room_c - off * k), 1.1f, y0, y1, OP_WINDOW, glass);
            /* the ends: either side of the chimney breast */
            sec_open(s, 1, mid(s, 1, 2.6f * k), 1.1f, y0, y1, OP_WINDOW, glass);
            sec_open(s, 3, mid(s, 3, 2.6f * k), 1.1f, y0, y1, OP_WINDOW, glass);
        }
    }
    if (form == F_CHATEAU || form == F_EMPIRE) sec_heads(s, HD_SEG);
    int si = build_section(s);
    add_door(s, si, 0, door_t, 1.5f, 2.7f, gothic || form == F_BARONIAL ? 0x3a2a1e : form == F_QUEEN_ANNE ? 0x4a2a22 : 0x1e2a22);
    set_entry(side_point(s, si, 0, door_t, 0) + v3(rv_sin(BYAW), 0, rv_cos(BYAW)) * 2.2f, BYAW);
    u32 trim = s.dr.trim ? s.dr.trim : 0xd8d2c4;
    /* round towers at the corners, standing clear of the end windows */
    {
        static const float FA[4][3] = {{0, RV_PI * 0.5f, RV_PI * 0.25f}, {0, -RV_PI * 0.5f, -RV_PI * 0.25f},
                                       {RV_PI, RV_PI * 0.5f, RV_PI * 0.75f}, {RV_PI, -RV_PI * 0.5f, -RV_PI * 0.75f}};
        int nt = form == F_CHATEAU ? 4 : form == F_BARONIAL ? 2 : 0;
        float tr = form == F_CHATEAU ? 1.75f : 1.5f, tho = form == F_CHATEAU ? 0.5f : 1.3f, cap = form == F_CHATEAU ? 4.4f : 3.4f;
        for (int i = 0; i < nt; ++i) {
            float sx = (i & 1) ? -1.0f : 1.0f, sz = i < 2 ? 1.0f : -1.0f;
            turret(sx * (w * 0.5f + 0.7f), sz * (d * 0.5f + 0.7f), tr, h + tho, wall, s.roof_col, cap, s.dr.trim, FA[i], 3, 1.0f);
        }
        if (form == F_QUEEN_ANNE)
            turret(w * 0.5f + 0.7f, d * 0.5f + 0.7f, 1.7f, h + 1.0f, wall, s.roof_col, 3.8f, s.dr.trim, FA[0], 3, 1.0f);
    }
    /* before the door: a veranda, a tower with the way in through its foot,
     * columns and a pediment, or a gothic gable, each topping out under the
     * sills of the windows above */
    bool columns = form == F_GEORGIAN || form == F_CHATEAU || form == F_NORDIC;
    if (form == F_QUEEN_ANNE) {
        veranda(-w * 0.5f, w * 0.5f - 1.3f, d * 0.5f, 2.3f, 2.95f, 0.0f, trim, s.roof_col);
    } else if (form == F_EMPIRE) {
        entry_tower(d * 0.5f, 3.8f, 2.4f, h + 2.8f, 3.1f, wall, trim, s.roof_col, 0, H);
    } else if (columns) {
        for (int i = 0; i < 4; ++i) {
            float cx = -2.4f + i * 1.6f;
            column(mo, cx, d * 0.5f + 2.2f, 3.2f, 0.25f, trim);
            V3 c0 = wpt(cx, 0, d * 0.5f + 2.2f);
            W->add_circle(c0, 0.3f, c0.y - 1, c0.y + 3.2f, AREA_ISLAND);
        }
        mo.hex(trim);
        mo.box(-2.9f, 3.2f, d * 0.5f, 2.9f, 3.5f, d * 0.5f + 2.6f);
        mo.push(); mo.translate(0, 3.5f, d * 0.5f + 1.3f); mo.rotate_y(RV_PI * 0.5f); mo.gable(2.6f, 5.8f, 0.55f, 0.05f); mo.pop();
        mo.ftri(v3(-2.9f, 3.5f, d * 0.5f + 2.6f), v3(2.9f, 3.5f, d * 0.5f + 2.6f), v3(0, 4.05f, d * 0.5f + 2.6f));
    } else {
        mo.hex(wall);
        mo.box(-1.6f, 0, d * 0.5f, -1.1f, 3.0f, d * 0.5f + 2.0f);
        mo.box(1.1f, 0, d * 0.5f, 1.6f, 3.0f, d * 0.5f + 2.0f);
        W->add_box(wpt(-1.35f, 0, d * 0.5f + 1.0f), 0.25f, 1.0f, BYAW, pos.y - 1, pos.y + 3.0f, AREA_ISLAND);
        W->add_box(wpt(1.35f, 0, d * 0.5f + 1.0f), 0.25f, 1.0f, BYAW, pos.y - 1, pos.y + 3.0f, AREA_ISLAND);
        mo.hex(s.roof_col);
        mo.push(); mo.translate(0, 3.0f, d * 0.5f + 1.0f); mo.rotate_y(RV_PI * 0.5f); mo.gable(2.0f, 3.2f, 1.05f, 0.2f); mo.pop();
        mo.hex(wall);
        mo.ftri(v3(-1.6f, 3.0f, d * 0.5f + 2.0f), v3(1.6f, 3.0f, d * 0.5f + 2.0f), v3(0, 4.05f, d * 0.5f + 2.0f));
    }
    steps(mo, 0, d * 0.5f + 3.2f, 3.0f, 1, 0.12f, 0.6f, 0x9a958a);
    /* chimney stacks up the end walls, over the fireplaces, between the
     * windows */
    chimney(mo, -w * 0.5f - 0.3f, -0.4f, h + s.roof_h * 0.6f + 1.2f, stack_col(s));
    chimney(mo, w * 0.5f + 0.3f, 0.4f, h + s.roof_h * 0.6f + 1.2f, stack_col(s));
    /* inner walls, both storeys, doorways near the middle */
    u32 inner = 0x8a7a62;
    for (int side = -1; side <= 1; side += 2) {
        float x = side * px;
        screen(v3(x, 0, zb), v3(x, 0, zf), 0.24f, H, 0, 0.45f - zb, 1.3f, 2.4f, inner);
        screen(v3(x, 0, zb), v3(x, 0, zf), 0.24f, h - H, 1, 0.6f - zb, 1.2f, 2.3f, inner);
    }
    /* the great staircase up the hall's back wall, to a landing on the west */
    stair_flight(px - 0.9f, zb + 0.6f, -RV_PI * 0.5f, 1.1f, true, false, 0x4a3020);
    upper_floor(s, px - 0.9f - 3.45f, zb - 0.02f, px - 0.12f, zb + 1.2f, 8, 0x5a4232);
    /* the library */
    for (int i = 0; i < 3; ++i) furn(mi, P_BOOKSHELF, room_c - 1.3f + i * 1.3f, zb + 0.25f, 0, 1, i == 1 ? HS_SPOT : HS_NONE, i == 1 ? "bookshelf" : 0);
    furn(mi, P_DESK, room_c, 0.5f, 0, 1, HS_CONTAINER, "desk");
    furn(mi, P_CHAIR, room_c, -0.2f, 0, 1, HS_NONE);
    furn(mi, P_GLOBE, lx0 + 1.0f, zf - 1.0f, 0.3f, 1, HS_FEATURE, "globe");
    furn(mi, P_FIREPLACE, lx0 + 0.4f, -0.4f, RV_PI * 0.5f, 1, HS_FIRE, "hearth");
    furn(mi, P_RUG, room_c, 0.6f, 0, 1.2f, HS_NONE);
    /* the hall */
    furn(mi, P_CLOCK, -px + 0.45f, zf - 0.6f, RV_PI * 0.5f, 1, HS_MECH, "clock");
    furn(mi, P_PAINTING, -px + 0.15f, 2.6f, RV_PI * 0.5f, 1.2f, HS_SPOT, "behind_painting", 1.6f);
    furn(mi, P_MIRROR, px - 0.15f, 2.4f, -RV_PI * 0.5f, 1, HS_FEATURE, "mirror", 1.1f);
    furn(mi, P_TABLE, -1.0f, 2.2f, 0, 0.8f, HS_NONE);
    furn(mi, P_CANDELABRA, -1.0f, 2.2f, 0, 0.8f, HS_NONE, 0, 0.75f);
    furn(mi, P_RUG, 0.0f, 2.0f, RV_PI * 0.5f, 1.3f, HS_NONE);
    /* the drawing room */
    furn(mi, P_PIANO, rx1 - 1.3f, zb + 1.0f, -RV_PI * 0.75f, 1, HS_MECH, "piano");
    furn(mi, P_HARP, px + 1.0f, zb + 0.7f, 0.3f, 1, HS_FEATURE, "harp");
    furn(mi, P_FIREPLACE, rx1 - 0.4f, 0.4f, -RV_PI * 0.5f, 1, HS_FIRE, "chimney");
    furn(mi, P_PAINTING, -room_c, zb, 0, 1.1f, HS_FEATURE, "portrait", 1.7f);
    furn(mi, P_CUPBOARD, px + 0.6f, zf - 0.4f, RV_PI, 1, HS_CONTAINER, "cabinet");
    furn(mi, P_BENCH, -room_c, 1.4f, RV_PI, 1, HS_NONE);
    furn(mi, P_RUG, -room_c, 0.6f, 0, 1.2f, HS_NONE);
    W->add_light(wpt(0, 2.4f, 1.4f), 0xffc070, 8.0f, AREA_ISLAND, true);
    /* upstairs: the landing and the gallery over the hall */
    furn(mu, P_PAINTING, -px + 0.15f, 2.4f, RV_PI * 0.5f, 1.1f, HS_FEATURE, "ancestor", H + 1.7f);
    furn(mu, P_CHEST, px - 0.45f, 2.6f, -RV_PI * 0.5f, 0.9f, HS_CONTAINER, "linen_chest", H);
    furn(mu, P_TELESCOPE, 0.0f, zf - 0.9f, 0, 0.9f, HS_FEATURE, "telescope", H);
    /* the west bedroom */
    furn(mu, P_BED, room_c, zb + 1.2f, 0, 1.1f, HS_SPOT, "mattress", H);
    furn(mu, P_WARDROBE, lx0 + 0.45f, zf - 1.2f, RV_PI * 0.5f, 1, HS_CONTAINER, "wardrobe", H);
    furn(mu, P_DRESSER, room_c + 1.2f, zf - 0.35f, RV_PI, 1, HS_CONTAINER, "dresser", H);
    furn(mu, P_WASHSTAND, lx0 + 0.4f, 0.0f, RV_PI * 0.5f, 1, HS_NONE, 0, H);
    furn(mu, P_MIRROR, lx0 + 0.02f, 0.0f, RV_PI * 0.5f, 0.6f, HS_FEATURE, "mirror", H + 1.2f);
    furn(mu, P_CHEVAL, -px - 0.7f, zf - 1.1f, -RV_PI * 0.5f - 0.45f, 1, HS_FEATURE, "cheval", H);
    furn(mu, P_RUG, room_c, 0.3f, 0, 1.1f, HS_NONE, 0, H);
    /* the east room: a nursery, or a study */
    if (R->chance(0.5f)) {
        furn(mu, P_CRADLE, -room_c, 0.0f, 0.4f, 1, HS_FEATURE, "cradle", H);
        furn(mu, P_ROCKING_CHAIR, -room_c + 1.2f, 1.2f, -0.6f, 1, HS_FEATURE, "rocking_chair", H);
        furn(mu, P_BED, -room_c, zb + 1.0f, 0, 0.8f, HS_SPOT, "mattress", H);
    } else {
        furn(mu, P_DESK, -room_c, zb + 0.6f, 0, 1, HS_CONTAINER, "desk", H);
        furn(mu, P_CHAIR, -room_c, zb + 1.3f, RV_PI, 1, HS_NONE, 0, H);
        furn(mu, P_BOOKSHELF, rx1 - 0.3f, 0.0f, -RV_PI * 0.5f, 1, HS_SPOT, "bookshelf", H);
    }
    furn(mu, P_RUG, -room_c, 0.3f, 0, 1.1f, HS_NONE, 0, H);
    W->add_light(wpt(0, H + 2.2f, 0.8f), 0xffc070, 7.0f, AREA_ISLAND, true);
    /* the gardens' edge: urns at the porch */
    float uz = form == F_QUEEN_ANNE ? d * 0.5f + 3.3f : d * 0.5f + 2.6f;
    outdoor(P_URN, -3.6f, uz, 0, 1.0f);
    outdoor(P_URN, 3.6f, uz, 0, 1.0f);
    crypt_stairs(-px + 1.2f, d * 0.5f - t - 1.3f, 0);
    end_building(w * 0.8f + 4);
}

}  // namespace

namespace {

void build_boathouse(V3 pos, float yaw)
{
    if (begin_building(BK_BOATHOUSE, pos, yaw) < 0) return;
    float w = 6.0f, d = 9.0f, h = 3.2f;
    SecDesc s;
    sec_init(s, 0, 0, w, d, h, 0.25f);
    s.roof = RF_GABLE_Z;
    s.roof_h = 2.2f;
    style_section(s, RL_WORK);
    if (s.dr.mat == WM_RUBBLE) s.t = 0.4f;
    s.dr.win = WS_CASEMENT;
    s.floor_col = 0x5a4a38;
    s.jitter = false;
    sec_open(s, 0, mid(s, 0, 0), 4.2f, 0, 2.8f, OP_GAP)->bare = true;
    float door_t = mid(s, 2, 0);
    sec_open(s, 2, door_t, 1.15f, 0, 2.0f, OP_DOOR);
    sec_open(s, 1, mid(s, 1, 0), 0.8f, 1.1f, 1.9f, OP_WINDOW);
    int si = build_section(s);
    add_door(s, si, 2, door_t, 1.15f, 2.0f, 0x3a3024);
    set_entry(side_point(s, si, 2, door_t, 0), BYAW + RV_PI);
    bool row = W->escape && rv_streq(W->escape, "rowboat");
    int b = furn(mi, P_ROWBOAT, 0, 0.8f, 0, 1, row ? HS_NONE : HS_SPOT, row ? 0 : "boat_hull");
    if (b >= 0) W->hs[b].name = "an old rowing boat, stove in";
    furn(mi, P_CRATE, -w * 0.5f + 0.8f, -d * 0.5f + 0.9f, 0.2f, 1, HS_CONTAINER, "crate");
    furn(mi, P_BARREL, w * 0.5f - 0.7f, -d * 0.5f + 0.8f, 0, 1, HS_NONE);
    furn(mi, P_NET_RACK, w * 0.5f - 0.4f, 0.5f, -RV_PI * 0.5f, 0.8f, HS_NONE);
    furn(mi, P_LOBSTER_POT, -w * 0.5f + 0.7f, 2.0f, 0.4f, 1, HS_SPOT, "lobster_pot");
    end_building(7);
}

/* the escape, waiting at the end of the pier */
void escape_vehicle(MB &b, float x, float z, float deck)
{
    const char *e = W->escape ? W->escape : "rowboat";
    b.push();
    b.translate(x, 0, z);
    float sea = W->sea_y - B->floor_y;   /* the water line in building space */
    int hk = HS_BOAT;
    const char *name = "the boat";
    float hr = 2.0f, hh = 2.0f;
    V3 hp = v3(x, sea + 1.0f, z);
    if (rv_streq(e, "steam_launch") || rv_streq(e, "cutter") || rv_streq(e, "ferry")) {
        bool steam = rv_streq(e, "steam_launch"), ferry = rv_streq(e, "ferry");
        float L = ferry ? 9.0f : 7.5f, Wd = ferry ? 3.2f : 2.2f;
        b.translate(0, sea - 0.4f, 0);
        b.hex(steam ? 0x1e2a3a : ferry ? 0x3a2a22 : 0x2a3a2a);
        /* hull: a lathe squashed into a long boat */
        b.push();
        b.scale(Wd * 0.5f, 1.0f, L * 0.5f);
        float prof[] = {0.0f, 0.0f, 0.55f, 0.15f, 0.95f, 0.6f, 1.0f, 1.2f};
        b.rotate_x(0);
        b.lathe(prof, 4, b.segs(12), false);
        b.pop();
        b.hex(0x8a6a48);
        b.box(-Wd * 0.45f, 1.15f, -L * 0.42f, Wd * 0.45f, 1.22f, L * 0.42f, 8);
        if (steam) {
            b.hex(0xc8c0a8);
            b.box(-0.8f, 1.2f, -1.6f, 0.8f, 2.6f, 0.8f);
            b.hex(0x2a2a2a);
            b.push(); b.translate(0, 2.6f, -0.4f); b.cyl(0.25f, 0.25f, 1.6f, b.segs(8), 2); b.pop();
            b.hex(0xb08a3a);
            b.push(); b.translate(0, 3.6f, -0.4f); b.cyl(0.27f, 0.27f, 0.15f, b.segs(8), 2); b.pop();
            name = "the steam launch";
        } else if (ferry) {
            b.hex(0x6a5a48);
            b.box(-Wd * 0.48f, 1.2f, -L * 0.45f, -Wd * 0.45f, 2.0f, L * 0.45f);
            b.box(Wd * 0.45f, 1.2f, -L * 0.45f, Wd * 0.48f, 2.0f, L * 0.45f);
            b.hex(0x3a3024);
            b.box(-0.6f, 1.2f, -L * 0.4f, 0.6f, 2.6f, -L * 0.25f);
            name = "the ferry";
        } else {
            b.hex(0x6a5038);
            b.box(-0.08f, 1.2f, 0.4f, 0.08f, 10.0f, 0.56f);
            b.box(-0.06f, 2.6f, 0.48f, 0.06f, 2.72f, -3.0f);
            b.hex(0xcfc6b0);
            b.push(); b.translate(0, 2.8f, -1.2f); b.rotate_x(RV_PI * 0.5f); b.cyl(0.18f, 0.18f, 3.2f, b.segs(6), 3); b.pop();
            name = "the cutter";
        }
        hr = L * 0.45f; hh = 3.0f;
        hp = v3(x, sea + 1.5f, z);
    } else if (rv_streq(e, "signal")) {
        /* a beacon basket on a post */
        b.translate(0, deck, 0);
        b.hex(0x2a2a2a);
        b.box(-0.1f, 0, -0.1f, 0.1f, 3.0f, 0.1f);
        b.push(); b.translate(0, 3.0f, 0); b.cyl(0.25f, 0.55f, 0.6f, b.segs(8), 1); b.pop();
        b.hex(0x5a4030);
        b.push(); b.translate(0, 3.2f, 0); b.cyl(0.4f, 0.2f, 0.4f, b.segs(6), 2); b.pop();
        hk = HS_FIRE;
        name = "the signal beacon";
        hr = 1.0f; hh = 4.0f;
        hp = v3(x, deck + 2.0f, z);
    } else if (rv_streq(e, "balloon")) {
        /* the balloon's basket and its slack envelope, tethered on the pier */
        b.translate(0, deck, 0);
        b.hex(0x7a5a30);
        b.box(-0.8f, 0, -0.8f, 0.8f, 1.1f, 0.8f);
        b.hex(0x8a2a2a);
        b.push(); b.translate(0, 1.1f, -2.0f); b.ellipsoid(2.2f, 1.0f, 2.4f, b.segs(10), 5); b.pop();
        b.hex(0x3a3024);
        b.box(-0.05f, 1.1f, -0.05f, 0.05f, 2.2f, 0.05f);
        name = "the balloon";
        hr = 1.6f; hh = 2.5f;
        hp = v3(x, deck + 1.0f, z);
    } else {
        b.translate(0, sea - 0.1f, 0);
        b.push();
        b.rotate_y(0.1f);
        prop_build(b, P_ROWBOAT, W->seed, 1.0f);
        b.pop();
        name = "the rowing boat";
        hr = 1.8f; hh = 1.6f;
        hp = v3(x, sea + 0.6f, z);
    }
    b.pop();
    int h = W->add_hotspot(hk, wpt(hp), hr, hh, name, PL, AREA_ISLAND);
    if (h >= 0) { W->hs[h].sub = e; W->hs[h].building = (short)BI; W->hs[h].flags |= HF_STORY; }
}

void build_dock(V3 pos, float yaw)
{
    /* pos is at the water's edge, +z out to sea; the deck stands above the tide */
    float deck = W->sea_y + 1.3f;
    V3 base = v3(pos.x, deck, pos.z);
    if (begin_building(BK_DOCK, base, yaw) < 0) return;
    B->floor_y = deck;
    float L = 22.0f, hw = 1.6f;
    /* run the pier back onto the land until it meets the ground */
    float back = 0;
    for (int i = 0; i < 12; ++i) {
        V3 p = wpt(0, 0, -back);
        if (W->T.height(p.x, p.z) > deck - 0.2f) break;
        back += 1.0f;
    }
    mo.hex(0x6a5038);
    mo.jitter = 0.08f;
    for (float z = -back; z < L; z += 0.5f) mo.box(-hw, -0.12f, z + 0.02f, hw, 0.0f, z + 0.48f);
    mo.jitter = 0;
    mo.hex(0x4a3828);
    for (float z = -back + 0.5f; z < L; z += 3.0f)
        for (int s2 = -1; s2 <= 1; s2 += 2) {
            mo.push(); mo.translate(s2 * (hw - 0.15f), -6.0f, z); mo.cyl(0.14f, 0.14f, 6.4f, mo.segs(6), 2); mo.pop();
        }
    mo.box(-hw, -0.3f, -back, hw, -0.12f, L, 2 + 1 + 4 + 16 + 32);
    for (int i = 0; i < 3; ++i) {
        mo.push(); mo.translate(hw - 0.3f, 0, L * (0.3f + i * 0.3f)); prop_build(mo, P_BOLLARD, W->seed + i, 1); mo.pop();
    }
    V3 fc = wpt(0, 0, (L - back) * 0.5f);
    W->add_floor(v3(fc.x, deck, fc.z), hw, (L + back) * 0.5f, BYAW, AREA_ISLAND, -1, -1);
    /* keep the walker on the boards */
    for (int s2 = -1; s2 <= 1; s2 += 2) {
        V3 c = wpt(s2 * (hw + 0.15f), 0, (L + 0.5f - back * 0.0f) * 0.5f);
        W->add_box(v3(c.x, deck, c.z), 0.15f, L * 0.5f, BYAW, deck - 0.5f, deck + 1.5f, AREA_ISLAND);
    }
    V3 ce = wpt(0, 0, L + 0.15f);
    W->add_box(v3(ce.x, deck, ce.z), hw, 0.15f, BYAW, deck - 0.5f, deck + 1.5f, AREA_ISLAND);
    escape_vehicle(mo, rv_streq(W->escape ? W->escape : "", "signal") || rv_streq(W->escape ? W->escape : "", "balloon") ? 0.0f : hw + 2.0f,
                   L - 4.5f, 0.0f);
    /* the clutter of a landing stage */
    furn(mo, P_CRATE, -hw + 0.5f, 3.0f, 0.3f, 1, HS_CONTAINER, "crate");
    furn(mo, P_BARREL, -hw + 0.45f, 4.2f, 0, 1, HS_NONE);
    furn(mo, P_LOBSTER_POT, hw - 0.5f, 6.5f, 0.6f, 1, HS_SPOT, "lobster_pot");
    furn(mo, P_LANTERN, -hw + 0.2f, L - 0.3f, 0, 1, HS_NONE);
    if (W->escape && rv_streq(W->escape, "ferry")) {
        furn(mo, P_BELL, 0.0f, L - 1.2f, 0, 0.6f, HS_MECH, "ferry_bell");
    }
    W->add_hotspot(HS_WATER, wpt(0, -0.8f, L + 1.5f), 2.0f, 1.6f, "the sea", PL, AREA_ISLAND);
    if (PL >= 0) {
        Place &p = W->place[PL];
        p.entry = wpt(0, 0, -back - 1.5f);
        p.entry.y = W->ground(p.entry, AREA_ISLAND);
    }
    end_building(L + 6);
}

void build_shipwreck(V3 pos, float yaw)
{
    if (begin_building(BK_SHIPWRECK, pos, yaw) < 0) return;
    float L = 16.0f;
    mo.push();
    mo.rotate_z(0.32f);
    mo.translate(0, -0.6f, 0);
    for (int i = 0; i < 9; ++i) {
        float z = -L * 0.5f + i * L / 8.0f;
        float s2 = 1.0f - rv_fabs(z) / L * 0.9f;
        mo.push(); mo.translate(0, 0, z); prop_build(mo, P_HULL_RIB, W->seed + i, s2 * 1.4f); mo.pop();
    }
    /* planks on the low side, and the keel */
    mo.hex(0x4a3a2c);
    mo.jitter = 0.1f;
    for (int k = 0; k < 4; ++k) {
        float y = 0.2f + k * 0.55f;
        float z0 = -L * 0.45f + R->f(0, 2), z1 = L * 0.45f - R->f(0, 3);
        mo.box(-2.4f + k * 0.15f, y, z0, -2.2f + k * 0.15f, y + 0.45f, z1);
    }
    mo.box(-0.2f, -0.2f, -L * 0.52f, 0.2f, 0.3f, L * 0.52f);
    mo.jitter = 0;
    mo.pop();
    /* the broken mast */
    mo.push();
    mo.translate(1.5f, 0.0f, 1.0f);
    mo.rotate_x(1.2f);
    mo.rotate_z(-0.3f);
    prop_build(mo, P_MAST, W->seed, 0.8f);
    mo.pop();
    W->add_box(pos, 2.4f, L * 0.5f, BYAW, pos.y - 1, pos.y + 3, AREA_ISLAND);
    /* at the keel line, so it can be reached from whichever side is dry */
    W->add_hotspot(HS_SPOT, wpt(0.0f, 1.2f, 0.0f), 2.4f, 2.4f, "the wreck's hull", PL, AREA_ISLAND);
    int hs = W->nhs - 1;
    if (hs >= 0) W->hs[hs].sub = "boat_hull";
    outdoor(P_CRATE, 3.5f, -3.0f, 0.5f, 1.0f);
    outdoor(P_BARREL, 4.0f, 2.0f, 0.0f, 1.0f);
    int ch = outdoor_hs(HS_CONTAINER, 3.6f, 4.5f, 0.6f, 0.8f, "a sea chest", "sea_chest", P_CHEST);
    (void)ch;
    outdoor(P_CHEST, 3.6f, 4.5f, 0.9f, 1.0f);
    outdoor(P_ANCHOR, -3.5f, 6.0f, 0.8f, 1.0f);
    outdoor_hs(HS_FEATURE, 0.0f, L * 0.5f + 0.8f, 1.0f, 2.0f, "the figurehead", "figurehead", P_STATUE);
    outdoor(P_STATUE, 0.0f, L * 0.5f + 0.8f, 0.0f, 0.8f);
    if (PL >= 0) { W->place[PL].entry = wpt(4.5f, 0, 0); W->place[PL].entry.y = W->T.height(W->place[PL].entry.x, W->place[PL].entry.z); }
    end_building(L * 0.6f + 4);
}

void build_lighthouse(V3 pos, float yaw)
{
    if (begin_building(BK_LIGHTHOUSE, pos, yaw) < 0) return;
    float H = 18.0f;
    /* the tower, white with a red band */
    mo.push();
    mo.translate(0, -1.0f, 0);
    mo.hex(0xe0dcd2);
    mo.cyl(3.0f, 2.5f, 8.0f, mo.segs(14), 0, true);
    mo.translate(0, 8.0f, 0);
    mo.hex(0x9a2a24);
    mo.cyl(2.5f, 2.3f, 4.0f, mo.segs(14), 0, true);
    mo.translate(0, 4.0f, 0);
    mo.hex(0xe0dcd2);
    mo.cyl(2.3f, 2.1f, H - 11.0f, mo.segs(14), 2, true);
    mo.pop();
    /* the gallery, railing, lamp room and cap */
    mo.push();
    mo.translate(0, H, 0);
    mo.hex(0x2a2a2a);
    mo.cyl(3.2f, 3.2f, 0.25f, mo.segs(16), 3, false);
    for (int i = 0; i < 16; ++i) {
        float a = RV_TAU * i / 16.0f;
        mo.box(rv_cos(a) * 3.1f - 0.03f, 0.25f, rv_sin(a) * 3.1f - 0.03f, rv_cos(a) * 3.1f + 0.03f, 1.25f, rv_sin(a) * 3.1f + 0.03f);
    }
    mo.push(); mo.translate(0, 1.2f, 0); mo.torus(3.1f, 0.04f, mo.segs(16), 4); mo.pop();
    mo.hex(0x3a3a3a);
    for (int i = 0; i < 8; ++i) {
        float a = RV_TAU * i / 8.0f;
        mo.box(rv_cos(a) * 1.6f - 0.06f, 0.25f, rv_sin(a) * 1.6f - 0.06f, rv_cos(a) * 1.6f + 0.06f, 2.85f, rv_sin(a) * 1.6f + 0.06f);
    }
    mo.translate(0, 2.85f, 0);
    mo.hex(0x7a2a22);
    mo.cyl(1.9f, 0.3f, 1.4f, mo.segs(12), 1, true);
    mo.translate(0, 1.4f, 0);
    mo.hex(0x2a2a2a);
    mo.sphere(0.3f, 6, 4);
    mo.pop();
    /* glass lamp room */
    mg.push();
    mg.translate(0, H + 0.25f, 0);
    mg.color(col(0.75f, 0.82f, 0.8f, 0.3f));
    mg.cyl(1.6f, 1.6f, 2.6f, mg.segs(12), 0, false);
    mg.pop();
    /* the lamp */
    mo.push();
    mo.translate(0, H + 0.9f, 0);
    mo.hex(0xd8c070);
    mo.cyl(0.5f, 0.5f, 0.3f, 8, 3);
    mo.translate(0, 0.3f, 0);
    mo.sphere(0.5f, 8, 5);
    mo.pop();
    /* a door at the foot */
    mo.hex(0x2a3a4a);
    mo.box(-0.6f, 0, 2.95f, 0.6f, 2.2f, 3.15f);
    mo.hex(0x9a958a);
    mo.box(-0.8f, 0, 2.9f, 0.8f, 0.2f, 3.6f);
    V3 c0 = wpt(0, 0, 0);
    W->add_circle(c0, 3.0f, c0.y - 1, c0.y + H, AREA_ISLAND);
    int down = W->add_hotspot(HS_STAIRS, wpt(0, 1.1f, 3.2f), 0.9f, 2.2f, "the lighthouse door", PL, AREA_ISLAND);
    /* the gallery is walkable: a square inside the ring, the lamp room in the middle */
    float gy = pos.y + H + 0.25f;
    W->add_floor(v3(c0.x, gy, c0.z), 2.6f, 2.6f, BYAW, AREA_ISLAND, BI, -1);
    W->add_circle(c0, 1.7f, gy - 0.2f, gy + 3.0f, AREA_ISLAND);
    for (int i = 0; i < 4; ++i) {
        float a = BYAW + RV_PI * 0.5f * i;
        V3 e = c0 + v3(rv_sin(a), 0, rv_cos(a)) * 2.75f;
        W->add_box(v3(e.x, gy, e.z), 2.8f, 0.15f, a, gy - 0.2f, gy + 1.5f, AREA_ISLAND);
    }
    int up = W->add_hotspot(HS_STAIRS, wpt(0, H + 1.4f, 1.75f), 0.6f, 2.2f, "the stair door", PL, AREA_ISLAND);
    if (down >= 0 && up >= 0) {
        W->hs[down].target = (short)up;
        W->hs[up].target = (short)down;
        W->hs[down].sub = "up";
        W->hs[up].sub = "down";
        W->hs[down].yaw = BYAW;
        /* out onto the gallery beside the door, facing round it, so the
         * lamp room is not between the player and the camera */
        W->hs[up].yaw = BYAW + RV_PI * 0.5f;
    }
    /* the iron door out of the lamp room onto the stair, where the gallery
     * meets it: plain to see from up there, and drawn with the things
     * inside, so it stays solid while the tower about it fades */
    mi.push();
    mi.hex(0x22262a);
    mi.box(-0.5f, H + 0.25f, 1.5f, 0.5f, H + 2.35f, 1.72f);
    mi.hex(0x4a4f55);
    mi.box(-0.42f, H + 0.3f, 1.72f, 0.42f, H + 2.2f, 1.76f);
    mi.hex(0xb09040);
    mi.box(0.26f, H + 1.15f, 1.76f, 0.34f, H + 1.25f, 1.82f);
    mi.pop();
    /* small enough to leave the stair door to itself */
    int lamp = W->add_hotspot(HS_FIRE, wpt(0, H + 1.3f, 0), 1.0f, 2.4f, "the great lamp", PL, AREA_ISLAND);
    if (lamp >= 0) {
        W->hs[lamp].sub = "lamp";
        int li = W->add_light(wpt(0, H + 1.3f, 0), 0xfff0c0, 60.0f, AREA_ISLAND, false);
        if (li >= 0) { W->light[li].on = false; W->light[li].hs = (short)lamp; }
    }
    /* the keeper's cottage */
    SecDesc s;
    sec_init(s, 6.0f, -0.5f, 6.0f, 5.0f, 2.6f, 0.45f);
    s.roof = RF_GABLE_X;
    s.roof_h = 2.0f;
    style_section(s, RL_HUMBLE);
    /* nothing that a gale off the sea would lift */
    if (s.dr.roof == RT_THATCH || s.dr.roof == RT_TURF) roof_of(s, ST.manner == BM_NORDIC || ST.american ? RT_SHINGLE : RT_SLATE, ST.manner == BM_NORDIC || ST.american ? PICK(WOOD_ROOF) : PICK(SLATE));
    if (s.dr.mat == WM_HALF || s.dr.mat == WM_LOG) { s.dr.mat = WM_PLASTER; s.wall_col = 0xe0dcd2; s.dr.beam = 0; }
    float door_t = mid(s, 0, -1.0f);
    sec_open(s, 0, door_t, 1.15f, 0, 2.0f, OP_DOOR);
    sec_open(s, 0, mid(s, 0, 1.4f), 0.8f, 0.95f, 1.85f, OP_WINDOW);
    /* the east end: beside the chimney stack, not behind it */
    sec_open(s, 1, mid(s, 1, 1.25f), 0.8f, 0.95f, 1.85f, OP_WINDOW);
    int si = build_section(s);
    add_door(s, si, 0, door_t, 1.15f, 2.0f, 0x2a3a4a);
    chimney(mo, 6.0f + 3.0f, -0.5f, 2.6f + 2.0f + 0.4f, stack_col(s));
    furn(mi, P_BED, 7.6f, -1.5f, RV_PI * 0.5f, 0.9f, HS_SPOT, "mattress");
    furn(mi, P_DESK, 4.4f, -2.1f, 0, 0.9f, HS_CONTAINER, "desk");
    furn(mi, P_STOVE, 8.3f, 0.9f, -RV_PI * 0.5f, 1, HS_FIRE, "stove");
    furn(mi, P_TELESCOPE, 5.0f, 0.9f, 2.6f, 1, HS_FEATURE, "telescope");
    set_entry(wpt(0, 0, 4.8f), BYAW);
    end_building(10);
}

/* a dark window on the leaning face of a mill, looking out along +z */
void mill_window(float y, float r_lo, float r_hi, float w, float h, u32 frame)
{
    float hw = w * 0.5f;
    if (TIER >= 2 && frame) {
        mo.hex(frame);
        mo.fquad(v3(-hw - 0.07f, y - 0.07f, r_lo + 0.02f), v3(hw + 0.07f, y - 0.07f, r_lo + 0.02f), v3(hw + 0.07f, y + h + 0.07f, r_hi + 0.02f), v3(-hw - 0.07f, y + h + 0.07f, r_hi + 0.02f));
    }
    mo.hex(0x1a1816);
    mo.fquad(v3(-hw, y, r_lo + 0.035f), v3(hw, y, r_lo + 0.035f), v3(hw, y + h, r_hi + 0.035f), v3(-hw, y + h, r_hi + 0.035f));
}

void build_windmill(V3 pos, float yaw)
{
    if (begin_building(BK_WINDMILL, pos, yaw) < 0) return;
    /* a stone tower mill where they build in stone; a boarded smock mill,
     * eight-sided on a low base, where they build in wood or brick */
    bool smock = ST.manner == BM_AMERICAN || ST.manner == BM_LOWLAND || ST.manner == BM_NORDIC;
    u32 c = R->chance(0.5f) ? 0xd8d2c4 : PICK(STONE_GREY);
    u32 capc = 0x4a3a2c, frame = 0xd8d2c4;
    float H = 9.0f, r0 = 3.2f, r1 = 2.3f;
    float base_h = 1.5f;
    if (smock) {
        u32 base = ST.manner == BM_NORDIC ? PICK(GRANITE) : PICK(BRICK);
        c = ST.manner == BM_AMERICAN ? PICK(SHINGLE_GREY) : ST.manner == BM_NORDIC ? PICK(FALU) : R->chance(0.5f) ? PICK(TARRED) : 0x3f5a44;
        capc = ST.manner == BM_LOWLAND ? 0x3a4a3a : ST.manner == BM_AMERICAN ? shade(c, 0.7f) : 0x2e2a26;
        frame = WHITE_PAINT;
        /* flats to the front and the sides */
        mo.push();
        mo.translate(0, -1.0f, 0);
        mo.rotate_y(RV_PI * 0.125f);
        mo.hex(base);
        mo.jitter = 0.04f;
        mo.cyl(r0 / 0.92388f + 0.12f, r0 / 0.92388f + 0.1f, base_h + 1.0f, 8, 2, false);
        mo.jitter = 0;
        mo.translate(0, base_h + 1.0f, 0);
        mo.hex(c);
        mo.cyl(r0 / 0.92388f, r1 / 0.92388f, H - base_h, 8, 0, false);
        if (TIER >= 2) {
            /* the cant posts at the eight corners */
            mo.hex(frame);
            for (int i = 0; i < 8; ++i) {
                float an = RV_TAU * i / 8.0f, cs = rv_cos(an), sn = rv_sin(an);
                float a = r0 / 0.92388f + 0.01f, bq = r1 / 0.92388f + 0.01f;
                mo.tube(v3(cs * a, 0, sn * a), v3(cs * bq, H - base_h, sn * bq), 0.07f, 0.06f, 4);
            }
        }
        mo.pop();
        V3 c0 = wpt(0, 0, 0);
        W->add_circle(c0, r0, c0.y - 1, c0.y + H, AREA_ISLAND);
    } else {
        round_tower(mo, 0, 0, r0, r1, H, c, false, 0);
        if (TIER >= 2) {
            /* a tarred skirt against the wet, and a band under the cap */
            mo.hex(0x2e2a28);
            mo.push(); mo.translate(0, -0.6f, 0); mo.cyl(r0 + 0.05f, r0 - 0.03f, 1.3f, mo.segs(12), 0, false); mo.pop();
            mo.hex(shade(c, 0.85f));
            mo.push(); mo.translate(0, H - 0.3f, 0); mo.cyl(r1 + 0.09f, r1 + 0.09f, 0.3f, mo.segs(12), 0, false); mo.pop();
        }
    }
    /* the cap: a dome that turns to face the wind */
    {
        float cr = r1 + 0.35f;
        float prof[] = {cr, 0.0f, cr * 0.96f, 0.5f, cr * 0.72f, 1.05f, cr * 0.36f, 1.4f, 0.0f, 1.5f};
        mo.push();
        mo.translate(0, H, 0);
        mo.hex(capc);
        if (smock && ST.manner != BM_NORDIC) {
            /* boat-shaped, longer fore and aft */
            mo.scale(0.9f, 1.0f, 1.12f);
        }
        mo.lathe(prof, 5, mo.segs(10), false);
        mo.disk(cr, mo.segs(10));
        mo.pop();
        if (TIER >= 1) {
            mo.hex(0x2a2a2a);
            mo.box(-0.03f, H + 1.5f, -0.03f, 0.03f, H + 2.1f, 0.03f);
        }
    }
    /* windows up the front, and one behind */
    float fr0 = smock ? r0 : r0, fr1 = smock ? r1 : r1;
    for (int k = 0; k < 2; ++k) {
        float y = k ? 6.3f : 3.6f, h = 0.8f;
        float lo = fr0 + (fr1 - fr0) * (y - (smock ? base_h : -1.0f)) / (smock ? H - base_h : H + 1.0f);
        float hi = fr0 + (fr1 - fr0) * (y + h - (smock ? base_h : -1.0f)) / (smock ? H - base_h : H + 1.0f);
        mill_window(y, lo, hi, 0.6f, h, frame);
        if (TIER >= 1) {
            mo.push();
            mo.rotate_y(RV_PI * (k ? 1.0f : 0.5f));
            mill_window(y, lo, hi, 0.6f, h, frame);
            mo.pop();
        }
    }
    /* the sails */
    mo.push();
    mo.translate(0, H + 0.45f, r1 + 0.3f);
    mo.hex(0x3a3024);
    mo.box(-0.15f, -0.15f, 0, 0.15f, 0.15f, 0.8f);
    mo.translate(0, 0, 0.8f);
    float turn = R->f(0, 1.5f);
    for (int i = 0; i < 4; ++i) {
        mo.push();
        mo.rotate_z(turn + RV_PI * 0.5f * i);
        mo.hex(0x4a3a2c);
        mo.box(-0.08f, 0, -0.05f, 0.08f, 7.5f, 0.05f);
        mo.hex(0xcfc4a8);
        mo.box(0.08f, 1.4f, -0.02f, 1.3f, 7.2f, 0.02f);
        if (TIER >= 3) {
            /* the sail's frame: the hemlath down its edge and the bars across */
            mot.push();
            mot.m = mo.m;
            mot.hex(0x4a3a2c);
            mot.box(1.27f, 1.4f, -0.035f, 1.33f, 7.2f, 0.035f);
            for (int k = 0; k < 8; ++k) {
                float y = 1.4f + 5.8f * k / 7.0f;
                mot.box(0.08f, y - 0.025f, -0.035f, 1.3f, y + 0.025f, 0.035f);
            }
            mot.pop();
        }
        mo.pop();
    }
    mo.pop();
    if (TIER >= 3 && !smock) {
        /* the fantail behind the cap, that keeps the sails to the wind */
        mot.push();
        mot.m = mo.m;
        mot.hex(0x4a3a2c);
        mot.tube(v3(-0.5f, H + 0.5f, -r1), v3(-0.5f, H + 1.9f, -r1 - 1.5f), 0.05f, 0.05f, 4);
        mot.tube(v3(0.5f, H + 0.5f, -r1), v3(0.5f, H + 1.9f, -r1 - 1.5f), 0.05f, 0.05f, 4);
        mot.translate(0, H + 1.9f, -r1 - 1.5f);
        mot.hex(0xcfc4a8);
        for (int k = 0; k < 6; ++k) {
            mot.push();
            mot.rotate_x(RV_TAU * k / 6.0f);
            mot.box(-0.02f, 0.1f, -0.16f, 0.02f, 0.85f, 0.16f);
            mot.pop();
        }
        mot.pop();
    }
    /* the door, in the foot of the tower */
    mo.hex(0x3a3024);
    mo.box(-0.6f, 0, r0 - 0.15f, 0.6f, 2.1f, r0 + 0.05f);
    if (TIER >= 2) {
        mo.hex(smock ? frame : shade(c, 0.8f));
        mo.box(-0.72f, 2.1f, r0 - 0.15f, 0.72f, 2.26f, r0 + 0.09f);
        mo.box(-0.72f, 0, r0 - 0.15f, -0.6f, 2.1f, r0 + 0.07f);
        mo.box(0.6f, 0, r0 - 0.15f, 0.72f, 2.1f, r0 + 0.07f);
        mo.hex(0x6a675f);
        mo.box(-0.8f, -0.6f, r0, 0.8f, 0.06f, r0 + 0.4f);
    }
    outdoor_hs(HS_CONTAINER, 0, 3.6f, 0.9f, 2.2f, "the mill door", "mill");
    outdoor(P_CART, 3.5f, 4.0f, 0.4f, 1.0f);
    outdoor(P_CRATE, -3.2f, 3.0f, 0.2f, 1.0f);
    set_entry(wpt(0, 0, 4.5f), BYAW);
    end_building(9);
}

/* arrow slits round a tower's outward half, and a ragged crown of
 * fallen battlements on its head */
void tower_dress(float x, float z, float r, float h, float out_yaw, u32 c)
{
    mo.push();
    mo.translate(x, 0, z);
    if (TIER >= 1) {
        mo.hex(0x141312);
        for (int k = -1; k <= 1; ++k) {
            mo.push();
            mo.rotate_y(out_yaw + k * 0.9f);
            float y = h * (k == 0 ? 0.55f : 0.3f);
            mo.box(-0.06f, y, r - 0.3f, 0.06f, y + 1.1f, r + 0.02f, 32);
            mo.pop();
        }
    }
    if (TIER >= 2) {
        /* a battered foot */
        mo.hex(shade(c, 0.9f));
        mo.push(); mo.translate(0, -1.0f, 0); mo.cyl(r + 0.4f, r + 0.02f, 2.4f, mo.segs(12), 0, false); mo.pop();
        /* what is left of the battlements */
        mo.hex(c);
        mo.jitter = 0.06f;
        int n = 7;
        for (int i = 0; i < n; ++i) {
            if (TR.chance(0.35f)) continue;
            mo.push();
            mo.rotate_y(RV_TAU * i / n + 0.2f);
            mo.box(-0.42f, h - 0.3f, r - 0.75f, 0.42f, h + TR.f(0.3f, 1.1f), r - 0.08f);
            mo.pop();
        }
        mo.jitter = 0;
    }
    mo.pop();
}

void build_castle(V3 pos, float yaw)
{
    if (begin_building(BK_CASTLE, pos, yaw) < 0) return;
    /* the stone of the country; and across the ocean no castle but an old
     * fort, lower and plainer, its blockhouse where a keep would stand */
    bool fort = ST.american;
    u32 stone = ST.manner == BM_FRENCH ? (R->chance(0.5f) ? PICK(LIMESTONE) : PICK(GRANITE))
              : ST.manner == BM_LOWLAND ? (R->chance(0.55f) ? PICK(BRICK) : PICK(STONE_GREY))
              : ST.manner == BM_BRITISH ? (R->chance(0.6f) ? PICK(STONE_GREY) : PICK(STONE_WARM))
              : ST.manner == BM_AMERICAN ? (R->chance(0.6f) ? PICK(GRANITE) : PICK(STONE_WARM))
              : PICK(STONE_GREY);
    float S = R->f(26.0f, 32.0f);
    float wall_h = fort ? 4.6f : 7.0f;
    SecDesc s;
    sec_init(s, 0, 0, S, S, wall_h, 1.6f);
    s.dr.mat = WM_RUBBLE;
    s.wall_col = stone;
    s.roof = RF_NONE;
    s.ragged = 0.35f;
    s.no_floor = true;
    sec_open(s, 0, mid(s, 0, 0), 4.0f, 0, fort ? 3.6f : 4.5f, OP_ARCH)->head = fort ? HD_ROUND : HD_POINT;
    for (int i = 1; i <= 3; ++i)
        if (R->chance(0.6f)) sec_open(s, i, mid(s, i, R->f(-S * 0.3f, S * 0.3f)), R->f(3, 6), 0, 7.0f, OP_GAP);
    build_section(s);
    set_entry(wpt(0, 0, S * 0.5f + 2.5f), BYAW);
    for (int i = 0; i < 4; ++i) {
        float cx = (i & 1 ? 1 : -1) * S * 0.5f, cz = (i & 2 ? 1 : -1) * S * 0.5f;
        float th = R->f(6.0f, 11.0f) * (fort ? 0.6f : 1.0f);
        round_tower(mo, cx, cz, 3.0f, 2.8f, th, stone, false, 0);
        tower_dress(cx, cz, 2.8f, th, rv_atan2(cx, cz), stone);
    }
    if (!fort) {
        /* the gate between two drum towers */
        for (int i = -1; i <= 1; i += 2) {
            float gx = i * 3.9f, gz = S * 0.5f + 0.5f, gh = 8.6f + i * 0.7f;
            round_tower(mo, gx, gz, 1.7f, 1.6f, gh, stone, false, 0);
            tower_dress(gx, gz, 1.6f, gh, i * 0.5f, stone);
        }
    }
    /* the keep */
    SecDesc k;
    sec_init(k, 0, -S * 0.25f, 10.0f, 10.0f, fort ? 8.5f : 12.0f, 1.4f);
    k.dr.mat = WM_RUBBLE;
    k.wall_col = stone;
    k.roof = RF_NONE;
    k.ragged = 0.3f;
    k.no_floor = true;
    sec_open(k, 0, mid(k, 0, 0), 1.8f, 0, 3.4f, OP_ARCH);
    sec_open(k, 1, mid(k, 1, 0), 1.0f, 3.0f, 5.0f, OP_ARCH);
    sec_open(k, 3, mid(k, 3, 0), 1.0f, 6.0f, 8.0f, OP_ARCH);
    build_section(k);
    furn(mo, P_WELL, 2.0f, -S * 0.25f - 1.5f, 0, 1, HS_WATER, "well");
    W->hs[W->nhs - 1].name = fort ? "the well of the fort" : "the castle well";
    spot(-3.6f, 1.0f, -S * 0.25f - 5.0f + 1.4f + 0.05f, 0.5f, "loose_stone", "a loose stone");
    furn(mo, P_ALTAR_STONE, -2.0f, -S * 0.25f + 2.0f, 0.3f, 0.8f, HS_FEATURE, "throne");
    W->hs[W->nhs - 1].name = "a stone seat";
    /* tumbled masonry along the curtain walls, leaving the yard open */
    for (int i = 0; i < 3; ++i) {
        float sc = R->f(0.3f, 0.5f);
        float side = R->chance(0.5f) ? -1.0f : 1.0f;
        outdoor(P_BOULDER, side * (S * 0.5f - 1.4f - sc), R->f(0, S * 0.4f), R->f(0, 6), sc);
    }
    crypt_stairs(-2.5f, -S * 0.25f - 2.5f, 0);
    end_building(S * 0.75f);
}

void build_folly(V3 pos, float yaw)
{
    if (begin_building(BK_FOLLY, pos, yaw) < 0) return;
    u32 stone = 0xd0cabc;
    mo.hex(stone);
    mo.push(); mo.translate(0, -1.0f, 0); mo.cyl(3.6f, 3.6f, 1.5f, mo.segs(16), 2); mo.pop();
    W->add_floor(v3(pos.x, pos.y + 0.5f, pos.z), 2.5f, 2.5f, BYAW, AREA_ISLAND, BI, -1);
    for (int i = 0; i < 8; ++i) {
        float a = RV_TAU * i / 8.0f;
        float cx = rv_cos(a) * 2.9f, cz = rv_sin(a) * 2.9f;
        mo.push(); mo.translate(0, 0.5f, 0); column(mo, cx, cz, 4.2f, 0.24f, stone); mo.pop();
        V3 c0 = wpt(cx, 0, cz);
        W->add_circle(c0, 0.3f, c0.y - 1, c0.y + 5, AREA_ISLAND);
    }
    mo.hex(stone);
    mo.push();
    mo.translate(0, 4.7f, 0);
    mo.cyl(3.3f, 3.3f, 0.55f, mo.segs(16), 3);
    mo.translate(0, 0.55f, 0);
    float dome[] = {3.2f, 0.0f, 2.9f, 1.0f, 2.2f, 1.9f, 1.1f, 2.5f, 0.0f, 2.7f};
    mo.lathe(dome, 5, mo.segs(14), true);
    mo.pop();
    furn(mo, P_STATUE, 0, 0, RV_PI, 1, HS_SPOT, "statue_base", 0.5f);
    W->add_hotspot(HS_SIGN, wpt(0, 5.0f, 3.3f), 1.5f, 0.6f, "a Latin inscription", PL, AREA_ISLAND);
    set_entry(wpt(0, 0, 4.8f), BYAW);
    end_building(6);
}

void build_orangery(V3 pos, float yaw)
{
    if (begin_building(BK_ORANGERY, pos, yaw) < 0) return;
    float w = 12.0f, d = 6.5f, lowh = 0.9f, h = 3.8f;
    SecDesc s;
    sec_init(s, 0, 0, w, d, lowh, 0.3f);
    s.wall_col = PICK(BRICK);
    s.roof = RF_NONE;
    s.floor_col = 0x9a8a72;
    sec_open(s, 0, mid(s, 0, 0), 1.4f, 0, 2.6f, OP_GAP);
    int si = build_section(s);
    (void)si;
    /* glass walls above the brick, white glazing bars, a glass roof */
    mg.color(col(0.7f, 0.82f, 0.8f, 0.28f));
    float hw = w * 0.5f, hd = d * 0.5f;
    mg.fquad2(v3(-hw, lowh, hd), v3(-0.7f, lowh, hd), v3(-0.7f, h, hd), v3(-hw, h, hd));
    mg.fquad2(v3(0.7f, lowh, hd), v3(hw, lowh, hd), v3(hw, h, hd), v3(0.7f, h, hd));
    mg.fquad2(v3(-0.7f, 2.6f, hd), v3(0.7f, 2.6f, hd), v3(0.7f, h, hd), v3(-0.7f, 2.6f + 1.2f, hd));
    mg.fquad2(v3(hw, lowh, -hd), v3(-hw, lowh, -hd), v3(-hw, h, -hd), v3(hw, h, -hd));
    mg.fquad2(v3(hw, lowh, hd), v3(hw, lowh, -hd), v3(hw, h, -hd), v3(hw, h, hd));
    mg.fquad2(v3(-hw, lowh, -hd), v3(-hw, lowh, hd), v3(-hw, h, hd), v3(-hw, h, -hd));
    mg.push(); mg.translate(0, h, 0); mg.gable(w, d, 1.6f, 0.1f); mg.pop();
    mo.hex(0xe8e4da);
    for (float x = -hw; x <= hw + 0.01f; x += 1.5f) {
        mo.box(x - 0.04f, lowh, hd - 0.04f, x + 0.04f, h, hd + 0.04f);
        mo.box(x - 0.04f, lowh, -hd - 0.04f, x + 0.04f, h, -hd + 0.04f);
    }
    mo.box(-hw, h - 0.06f, -hd - 0.06f, hw, h + 0.06f, -hd + 0.06f);
    mo.box(-hw, h - 0.06f, hd - 0.06f, hw, h + 0.06f, hd + 0.06f);
    mo.box(-hw, h + 1.55f, -0.06f, hw, h + 1.65f, 0.06f);
    /* tall glass blocks walking, too */
    W->add_box(wpt(0, 0, hd - 0.15f), hw, 0.2f, BYAW, pos.y - 1, pos.y + h, AREA_ISLAND);
    for (int i = 0; i < 4; ++i) {
        float x = -hw + 1.5f + i * 3.0f;
        if (rv_fabs(x) < 1.0f) continue;
        furn(mi, P_URN, x, -hd + 0.9f, 0, 1.2f, i == 1 ? HS_SPOT : HS_NONE, i == 1 ? "urn" : 0);
        mi.push(); mi.translate(x, 0.9f, -hd + 0.9f); prop_build(mi, P_APPLE, W->seed + i, 0.28f); mi.pop();
    }
    furn(mi, P_FOUNTAIN, 0, -0.3f, 0, 0.6f, HS_WATER, "fountain");
    furn(mi, P_BENCH, -3.5f, 1.6f, RV_PI, 1, HS_NONE);
    furn(mi, P_STATUE, 4.0f, 0.8f, -0.6f, 0.8f, HS_FEATURE, "statue");
    set_entry(wpt(0, 0, hd + 2.0f), BYAW);
    end_building(9);
}

}  // namespace

namespace {

void build_small(int kind, V3 pos, float yaw)
{
    if (begin_building(kind, pos, yaw) < 0) return;
    float rad = 4;
    switch (kind) {
    case BK_WELL: {
        int h = furn(mo, P_WELL, 0, 0, 0, 1, HS_WATER, "well");
        if (h >= 0) W->hs[h].name = "the well";
        spot(0.0f, 0.9f, 0.0f, 0.5f, "well_bucket", "the well bucket");
        break;
    }
    case BK_HOLY_WELL: {
        u32 st = PICK(STONE_GREY);
        mo.hex(st);
        mo.jitter = 0.06f;
        mo.box(-1.1f, 0, -1.0f, 1.1f, 1.6f, -0.7f);
        mo.box(-1.1f, 0, -0.7f, -0.8f, 1.6f, 0.4f);
        mo.box(0.8f, 0, -0.7f, 1.1f, 1.6f, 0.4f);
        mo.jitter = 0;
        mo.push(); mo.translate(0, 1.6f, -0.3f); mo.rotate_y(RV_PI * 0.5f); mo.gable(1.6f, 2.6f, 0.8f, 0.15f); mo.pop();
        mo.ftri(v3(-1.1f, 1.6f, 0.4f), v3(1.1f, 1.6f, 0.4f), v3(0, 2.4f, 0.4f));
        mo.hex(0x5a5850);
        mo.box(-0.15f, 2.4f, 0.3f, 0.15f, 2.5f, 0.45f);
        mo.box(-0.04f, 2.4f, 0.33f, 0.04f, 2.9f, 0.42f);
        mo.box(-0.18f, 2.62f, 0.33f, 0.18f, 2.7f, 0.42f);
        mo.hex(0x8a8680);
        mo.push(); mo.translate(0, 0, -0.2f); mo.cyl(0.55f, 0.6f, 0.55f, mo.segs(10), 2); mo.pop();
        mo.hex(0x2a4a5a);
        mo.push(); mo.translate(0, 0.5f, -0.2f); mo.disk(0.48f, mo.segs(10)); mo.pop();
        W->add_box(wpt(0, 0, -0.3f), 1.1f, 0.7f, BYAW, pos.y - 1, pos.y + 2, AREA_ISLAND);
        int h = W->add_hotspot(HS_WATER, wpt(0, 0.5f, 0.0f), 0.8f, 1.0f, "the holy well", PL, AREA_ISLAND);
        if (h >= 0) W->hs[h].sub = "holy";
        outdoor(P_HAWTHORN, 2.6f, -1.2f, 0.3f, 0.8f);
        break;
    }
    case BK_GIBBET: {
        int h = furn(mo, P_GIBBET, 0, 0, 0, 1, HS_CONTAINER, "cage");
        if (h >= 0) {
            /* the cage hangs from the arm, 1.3 m out from the post and from
             * 1.6 to 3.7 m up (gibbet() in rv_props.cpp): it is what is
             * searched, so it is what the pointer finds, and not a column
             * about the post, which would stand before anyone at its foot.
             * Its middle keeps the height furn() gave it, 2.3 m, as near the
             * ground as before for reaching it; the column runs up to the
             * cage's top */
            Hotspot &e = W->hs[h];
            V3 foot = wpt(0, 0, 0), cage = wpt(1.3f, 0, 0);
            e.name = "the gibbet cage";
            e.pos.x += cage.x - foot.x;
            e.pos.z += cage.z - foot.z;
            e.h = 2.8f;
        }
        outdoor(P_BONES, 0.8f, 0.6f, 0.4f, 1.0f);
        rad = 3;
        break;
    }
    case BK_WAYSIDE_CROSS: {
        int h = furn(mo, P_WAYSIDE_CROSS, 0, 0, 0, 1, HS_SIGN, "cross");
        if (h >= 0) W->hs[h].name = "the wayside cross";
        spot(0.0f, 0.3f, 0.4f, 0.4f, "statue_base", "the cross's worn plinth");
        rad = 2;
        break;
    }
    case BK_STANDING_STONE: {
        int h = furn(mo, P_STANDING_STONE, 0, 0, 0, 1.5f, HS_SIGN, "carving");
        if (h >= 0) W->hs[h].name = "the standing stone";
        rad = 3;
        break;
    }
    case BK_STONE_CIRCLE: {
        int n = R->range(9, 13);
        float rr = R->f(8.0f, 11.0f);
        int marks = 0;
        for (int i = 0; i < n; ++i) {
            float a = RV_TAU * i / n + R->f(-0.08f, 0.08f);
            float x = rv_sin(a) * rr, z = rv_cos(a) * rr;
            if (R->chance(0.18f)) { outdoor(P_BOULDER, x, z, R->f(0, 6), R->f(0.9f, 1.3f)); continue; }
            int k = (i == 0 && R->chance(0.5f)) ? P_TRILITHON : P_STANDING_STONE;
            float sc = R->f(0.8f, 1.25f);
            int h = furn(mo, k, x, z, -a + RV_PI, sc, marks < 6 ? HS_MECH : HS_NONE, marks < 6 ? "stone" : 0);
            if (h >= 0) {
                static const char *const MARKS[] = {"a standing stone cut with one mark", "a standing stone cut with two marks",
                                                    "a standing stone cut with three marks", "a standing stone cut with four marks",
                                                    "a standing stone cut with five marks", "a standing stone cut with six marks"};
                if (marks < 6) {
                    W->hs[h].name = MARKS[marks];
                    W->hs[h].code[0] = (char)('1' + marks);
                } else {
                    W->hs[h].name = "a standing stone";
                }
                ++marks;
            }
        }
        int h = furn(mo, P_ALTAR_STONE, 0, 0, R->f(0, 3), 1, HS_ALTAR, "stones");
        if (h >= 0) W->hs[h].name = "the altar stone";
        rad = rr + 2;
        break;
    }
    case BK_FAIRY_CIRCLE: {
        float rr = R->f(2.8f, 3.8f);
        for (int i = 0; i < 14; ++i) {
            float a = RV_TAU * i / 14.0f;
            outdoor(P_TOADSTOOL, rv_sin(a) * rr, rv_cos(a) * rr, R->f(0, 6), R->f(0.8f, 1.4f));
        }
        int h = outdoor_hs(HS_ALTAR, 0, 0, rr * 0.8f, 0.6f, "a ring of toadstools", "fairy");
        (void)h;
        outdoor(P_HAWTHORN, rr + 3.0f, -1.0f, 0.5f, 1.0f);
        rad = rr + 2;
        break;
    }
    case BK_BRIDGE: {
        /* a little humped bridge, for the look of it */
        u32 st = PICK(STONE_GREY);
        mo.hex(st);
        mo.jitter = 0.05f;
        for (int i = 0; i < 6; ++i) {
            float z0 = -3.0f + i, y = 0.25f + rv_sin((i + 0.5f) / 6.0f * RV_PI) * 0.6f;
            mo.box(-1.3f, -0.6f, z0, 1.3f, y, z0 + 1.0f);
            mo.box(-1.5f, -0.6f, z0, -1.3f, y + 0.6f, z0 + 1.0f);
            mo.box(1.3f, -0.6f, z0, 1.5f, y + 0.6f, z0 + 1.0f);
            V3 fc = wpt(0, 0, z0 + 0.5f);
            W->add_floor(v3(fc.x, pos.y + y, fc.z), 1.3f, 0.5f, BYAW, AREA_ISLAND, -1, -1);
        }
        mo.jitter = 0;
        W->add_box(wpt(-1.4f, 0, 0), 0.1f, 3.0f, BYAW, pos.y - 1, pos.y + 1.5f, AREA_ISLAND);
        W->add_box(wpt(1.4f, 0, 0), 0.1f, 3.0f, BYAW, pos.y - 1, pos.y + 1.5f, AREA_ISLAND);
        W->add_hotspot(HS_SPOT, wpt(1.5f, 0.2f, 2.5f), 0.5f, 0.6f, "a loose stone in the parapet", PL, AREA_ISLAND);
        W->hs[W->nhs - 1].sub = "loose_stone";
        break;
    }
    }
    set_entry(wpt(0, 0, rad), BYAW);
    end_building(rad + 2);
}

/* A square stone pier at building-local (x, z): hw its half width, h its
 * height over the ground (or over the building's floor, where a wall it
 * ends stands level), a cap and a finial on top: 0 a pyramid, 1 a ball. */
void pier(float x, float z, float hw, float h, u32 c, int top, bool follow)
{
    V3 wp = wpt(x, 0, z);
    float gy = W->T.height(wp.x, wp.z) - BPOS.y;
    float y0 = rv_min(gy, 0.0f) - 0.5f, y1 = (follow ? gy : rv_max(gy, 0.0f)) + h;
    mo.hex(c);
    mo.jitter = 0.03f;
    mo.box(x - hw, y0, z - hw, x + hw, y1, z + hw);
    mo.jitter = 0;
    mo.box(x - hw - 0.07f, y1, z - hw - 0.07f, x + hw + 0.07f, y1 + 0.1f, z + hw + 0.07f);
    mo.push();
    mo.translate(x, y1 + 0.1f, z);
    if (top == 0) mo.pyramid(hw * 1.7f, hw * 1.7f, hw * 1.1f);
    else {
        mo.box(-hw * 0.3f, 0, -hw * 0.3f, hw * 0.3f, hw * 0.25f, hw * 0.3f);
        mo.translate(0, hw * 0.25f + hw * 0.55f, 0);
        mo.sphere(hw * 0.6f, 8, 5, false);
    }
    mo.pop();
    W->add_box(wp, hw + 0.02f, hw + 0.02f, BYAW, BPOS.y + y0, BPOS.y + y1 + 0.4f, AREA_ISLAND);
}

void build_cemetery(V3 pos, float yaw)
{
    if (begin_building(BK_CEMETERY, pos, yaw) < 0) return;
    float w = R->f(22.0f, 28.0f), d = R->f(17.0f, 21.0f);
    SecDesc s;
    sec_init(s, 0, 0, w, d, 1.15f, 0.4f);
    s.wall_col = PICK(STONE_GREY);
    s.roof = RF_NONE;
    s.no_floor = true;
    float gate_t = mid(s, 0, 0);
    sec_open(s, 0, gate_t, 1.8f, 0, 1.15f, OP_GAP);
    int si = build_section(s);
    /* gate piers and the iron gate, and a pier at each corner */
    pier(-1.15f, d * 0.5f - 0.2f, 0.25f, 1.75f, s.wall_col, 1, false);
    pier(1.15f, d * 0.5f - 0.2f, 0.25f, 1.75f, s.wall_col, 1, false);
    for (int c = 0; c < 4; ++c)
        pier((c & 1 ? 1.0f : -1.0f) * (w * 0.5f - 0.2f), (c & 2 ? 1.0f : -1.0f) * (d * 0.5f - 0.2f), 0.32f, 1.4f, s.wall_col, 0, false);
    add_door(s, si, 0, gate_t, 1.8f, 1.6f, 0x1e1e20, true);
    set_entry(side_point(s, si, 0, gate_t, 0), BYAW);
    /* the graves in rows, a yew in a corner */
    int rows = 4, cols = (int)(w / 3.4f);
    int vases = 0;
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c) {
            float x = -w * 0.5f + 1.8f + c * (w - 3.6f) / (cols - 1);
            float z = d * 0.5f - 3.2f - r * (d - 5.0f) / (rows - 1);
            if (rv_fabs(x) < 1.6f) continue;               /* the path */
            if (x < -w * 0.5f + 4 && z < -d * 0.5f + 5) continue;   /* the yew */
            if (R->chance(0.12f)) continue;
            float pk = R->f();
            int k = pk < 0.48f ? P_HEADSTONE : pk < 0.62f ? P_CELTIC_CROSS : pk < 0.70f ? P_TOMB_CHEST
                  : pk < 0.76f ? P_OBELISK : pk < 0.80f ? P_GRAVE_ANGEL : pk < 0.97f ? P_GRAVE_MOUND : P_GRAVE_OPEN;
            x += R->f(-0.4f, 0.4f);
            z += R->f(-0.3f, 0.3f);
            float yw = RV_PI + R->f(-0.12f, 0.12f);
            V3 wp = outdoor(k, x, z, yw, R->f(0.9f, 1.1f));
            const PropInfo &pi = prop_info(k);
            int h = W->add_hotspot(HS_GRAVE, wp + v3(0, rv_max(0.5f, pi.height) * 0.5f, 0), rv_max(0.6f, pi.radius + 0.2f),
                                   rv_max(1.0f, pi.height + 0.3f), prop_noun(k), PL, AREA_ISLAND);
            if (h >= 0) {
                W->hs[h].prop = (short)k;
                W->hs[h].sub = pi.name;
                W->hs[h].yaw = BYAW + yw;
                if (k == P_GRAVE_ANGEL && R->chance(0.7f)) W->hs[h].sub = "statue_base";
            }
            if (k == P_HEADSTONE && vases < 2 && R->chance(0.25f)) {
                ++vases;
                spot(x, 0.2f, z - 0.5f, 0.35f, "grave_vase", "a grave vase of dead flowers");
            }
        }
    /* the yew in a corner whose crown hangs over no other building */
    for (int c = 0; c < 4; ++c) {
        float yx = (c & 1 ? 1.0f : -1.0f) * (w * 0.5f - 2.5f), yz = (c & 2 ? 1.0f : -1.0f) * (d * 0.5f - 2.5f);
        V3 yp = wpt(yx, 0, yz);
        if (W->near_building(yp.x, yp.z, 4.0f)) continue;
        outdoor(P_YEW, yx, yz, R->f(0, 6), 1.1f);
        break;
    }
    outdoor(P_BENCH, w * 0.5f - 2.0f, d * 0.5f - 1.4f, RV_PI, 1.0f);
    if (R->chance(0.5f)) outdoor(P_LAMP_POST, 2.0f, d * 0.5f + 0.8f, 0, 1.0f);
    end_building(rv_max(w, d) * 0.6f + 2);
}

void build_garden(V3 pos, float yaw)
{
    if (begin_building(BK_GARDEN, pos, yaw) < 0) return;
    float S = R->f(16.0f, 22.0f), hS = S * 0.5f;
    u32 stone = R->chance(0.5f) ? PICK(STONE_WARM) : PICK(STONE_GREY);
    /* hedges from pier to pier: a stone pier at each corner, and a pair
     * either side of the way in; each run is cut into even lengths so it
     * meets its piers */
    float gate = 1.5f, ph = 0.5f;
    for (int side = 0; side < 4; ++side)
        for (int run = 0; run < (side == 0 ? 2 : 1); ++run) {
            float t0 = -hS + ph, t1 = hS - ph;
            if (side == 0) { if (run == 0) t1 = -gate - 0.4f; else t0 = gate + 0.4f; }
            int n = rv_max(1, (int)((t1 - t0) / 2.0f + 0.5f));
            float step = (t1 - t0) / n;
            for (int k = 0; k < n; ++k) {
                float t = t0 + step * (k + 0.5f);
                float x, z, yw;
                if (side == 0) { x = t; z = hS; yw = 0; }
                else if (side == 1) { x = hS; z = t; yw = RV_PI * 0.5f; }
                else if (side == 2) { x = t; z = -hS; yw = 0; }
                else { x = -hS; z = t; yw = RV_PI * 0.5f; }
                outdoor(P_HEDGE, x, z, yw, step * 0.52f);
            }
        }
    for (int c = 0; c < 4; ++c) pier((c & 1 ? 1.0f : -1.0f) * hS, (c & 2 ? 1.0f : -1.0f) * hS, ph, 2.0f, stone, 0, true);
    pier(-gate, hS, 0.4f, 2.3f, stone, 1, true);
    pier(gate, hS, 0.4f, 2.3f, stone, 1, true);
    furn(mo, P_FOUNTAIN, 0, 0, 0, 1, HS_WATER, "fountain");
    for (int i = 0; i < 4; ++i) {
        float cx = (i & 1 ? 1 : -1) * hS * 0.6f, cz = (i & 2 ? 1 : -1) * hS * 0.6f;
        if (i == 0) furn(mo, P_STATUE, cx, cz, RV_PI * 0.25f, 1, HS_SPOT, "statue_base");
        else if (i == 1) furn(mo, P_SUNDIAL, cx, cz, 0, 1, HS_MECH, "sundial");
        else if (i == 2) furn(mo, P_URN, cx, cz, 0, 1.2f, HS_SPOT, "urn");
        else furn(mo, P_STATUE, cx, cz, -RV_PI * 0.25f, 1, HS_FEATURE, "statue");
        for (int k = 0; k < 3; ++k) outdoor(P_ROSE, cx + R->f(-1.5f, 1.5f), cz + R->f(-1.5f, 1.5f), R->f(0, 6), 1.0f);
    }
    furn(mo, P_BENCH, 0, -hS + 1.2f, 0, 1, HS_NONE);
    set_entry(wpt(0, 0, hS + 1.5f), BYAW);
    end_building(hS + 2);
}

void build_cave_mouth(V3 pos, float yaw)
{
    if (begin_building(BK_CAVE_MOUTH, pos, yaw) < 0) return;
    /* boulders heaped into an arch, and darkness inside */
    mo.hex(0x5a5650);
    mo.jitter = 0.12f;
    for (int i = 0; i < 9; ++i) {
        float a = RV_PI * (i / 8.0f);
        float x = rv_cos(a) * 2.6f, y = rv_sin(a) * 2.8f;
        mo.push(); mo.translate(x, y - 0.4f, -0.3f); mo.ellipsoid(1.3f, 1.1f, 1.6f, 6, 4, false); mo.pop();
    }
    mo.push(); mo.translate(0, 1.0f, -3.0f); mo.ellipsoid(4.2f, 4.0f, 3.2f, 8, 5, false); mo.pop();
    mo.jitter = 0;
    mo.hex(0x050505);
    mo.fquad(v3(-2.0f, -0.2f, 0.2f), v3(2.0f, -0.2f, 0.2f), v3(1.4f, 2.4f, 0.2f), v3(-1.4f, 2.4f, 0.2f));
    W->add_box(wpt(0, 0, -2.5f), 3.5f, 2.5f, BYAW, pos.y - 1, pos.y + 4, AREA_ISLAND);
    int h = W->add_hotspot(HS_STAIRS, wpt(0, 1.2f, 0.6f), 1.6f, 2.6f, "the mouth of a cave", PL, AREA_ISLAND);
    if (h >= 0) { W->hs[h].sub = "down"; W->hs[h].yaw = BYAW; }
    set_entry(wpt(0, 0, 2.5f), BYAW);
    end_building(6);
}

void build_crypt_stair(V3 pos, float yaw)
{
    if (begin_building(BK_CRYPT_STAIR, pos, yaw) < 0) return;
    u32 st = PICK(STONE_GREY);
    mo.hex(st);
    mo.jitter = 0.05f;
    mo.box(-1.4f, 0, -2.0f, -1.0f, 1.3f, 1.2f);
    mo.box(1.0f, 0, -2.0f, 1.4f, 1.3f, 1.2f);
    mo.box(-1.4f, 0, -2.4f, 1.4f, 2.2f, -2.0f);
    mo.push(); mo.translate(0, 2.2f, -2.2f); mo.box(-0.7f, 0, -0.05f, 0.7f, 0.5f, 0.05f); mo.pop();
    mo.jitter = 0;
    mo.hex(0x0a0908);
    mo.box(-1.0f, 0.01f, -2.0f, 1.0f, 0.03f, 1.2f, 8);
    mo.hex(0x4a4840);
    for (int i = 0; i < 4; ++i) mo.box(-1.0f, -0.3f * i, 1.2f - 0.5f * (i + 1), 1.0f, -0.3f * i + 0.02f, 1.2f - 0.5f * i, 8);
    W->add_box(wpt(-1.2f, 0, -0.4f), 0.2f, 1.6f, BYAW, pos.y - 1, pos.y + 1.3f, AREA_ISLAND);
    W->add_box(wpt(1.2f, 0, -0.4f), 0.2f, 1.6f, BYAW, pos.y - 1, pos.y + 1.3f, AREA_ISLAND);
    W->add_box(wpt(0, 0, -2.2f), 1.4f, 0.2f, BYAW, pos.y - 1, pos.y + 2.2f, AREA_ISLAND);
    W->add_box(wpt(0, 0, -0.6f), 1.0f, 1.3f, BYAW, pos.y - 1, pos.y + 1.0f, AREA_ISLAND);
    int h = W->add_hotspot(HS_STAIRS, wpt(0, 0.8f, 1.0f), 1.1f, 1.8f, "steps going down", PL, AREA_ISLAND);
    if (h >= 0) { W->hs[h].sub = "down"; W->hs[h].yaw = BYAW; }
    W->add_hotspot(HS_SIGN, wpt(0, 2.4f, -2.0f), 0.7f, 0.6f, "a carved lintel", PL, AREA_ISLAND);
    set_entry(wpt(0, 0, 2.6f), BYAW);
    end_building(4);
}

/* the natural places: a few things to find */
void build_nature(const char *type, V3 pos, float yaw)
{
    B = 0;
    BI = -1;
    BM = M4::translate(pos.x, pos.y, pos.z) * M4::rot_y(yaw);
    BYAW = yaw;
    BPOS = pos;
    Place &p = W->place[PL];
    p.entry = pos;
    if (rv_streq(type, "beach")) {
        outdoor(P_WOODPILE, 2.0f, 0.5f, R->f(0, 6), 0.7f);
        outdoor(P_ROCK, -3.0f, 2.0f, R->f(0, 6), 1.4f);
        outdoor_hs(HS_SPOT, -2.0f, 3.5f, 0.9f, 0.5f, "a rock pool", "tide_pool");
        outdoor_hs(HS_FEATURE, 2.0f, 0.5f, 1.0f, 0.6f, "driftwood", "driftwood");
    } else if (rv_streq(type, "cliffs")) {
        outdoor(P_BOULDER, 1.5f, 0.0f, R->f(0, 6), 1.2f);
        outdoor_hs(HS_SPOT, 0.0f, 2.0f, 0.8f, 3.2f, "a gull's nest on a ledge", "birds_nest");
        outdoor_hs(HS_FEATURE, -2.0f, 1.0f, 1.0f, 1.2f, "the cliff edge", "edge");
    } else if (rv_streq(type, "woods")) {
        outdoor(P_DEAD_TREE, 0, 0, R->f(0, 6), 1.1f);
        W->add_circle(pos, 0.7f, pos.y - 1, pos.y + 8, AREA_ISLAND);
        outdoor_hs(HS_SPOT, 0.0f, 0.6f, 0.9f, 2.0f, "a hollow tree", "hollow_tree");
        outdoor_hs(HS_SPOT, 3.0f, -2.0f, 0.5f, 0.5f, "a rabbit hole", "rabbit_hole");
    } else if (rv_streq(type, "marsh")) {
        outdoor(P_REED, 0, 0, 0, 1.2f);
        outdoor(P_SMALL_STONE, 2.0f, 1.0f, 0.4f, 1.0f);
        outdoor_hs(HS_SPOT, 2.0f, 1.0f, 0.6f, 0.8f, "a sunken stone", "drain");
        outdoor_hs(HS_FEATURE, -2.0f, 1.5f, 1.4f, 0.8f, "the black water", "bog");
    } else if (rv_streq(type, "hill")) {
        for (int i = 0; i < 5; ++i) outdoor(P_ROCK, R->f(-1, 1), R->f(-1, 1), R->f(0, 6), R->f(0.6f, 1.0f));
        outdoor_hs(HS_SPOT, 0, 0, 1.0f, 1.2f, "a cairn", "loose_stone");
        outdoor(P_WOODPILE, 3.0f, 1.0f, 0.3f, 1.0f);
        int h = outdoor_hs(HS_FIRE, 3.0f, 1.0f, 1.0f, 1.4f, "an old beacon pile", "beacon");
        (void)h;
    } else if (rv_streq(type, "orchard")) {
        for (int i = 0; i < 12; ++i) {
            float x = (i % 4) * 5.0f - 7.5f + R->f(-0.6f, 0.6f), z = (i / 4) * 5.0f - 5.0f + R->f(-0.6f, 0.6f);
            outdoor(P_APPLE, x, z, R->f(0, 6), R->f(0.8f, 1.1f));
            V3 wp = wpt(x, 0, z);
            W->add_circle(wp, 0.35f, wp.y - 1, wp.y + 4, AREA_ISLAND);
        }
        outdoor(P_BEEHIVE, 9.0f, 0.0f, 0.0f, 1.0f);
        outdoor_hs(HS_SPOT, 9.0f, 0.0f, 0.6f, 1.0f, "a straw beehive", "beehive");
    } else if (rv_streq(type, "pond")) {
        if (W->T.has_pond) {
            V3 pp = v3(W->T.pond_x, W->T.pond_y, W->T.pond_z);
            int h = W->add_hotspot(HS_WATER, pp + v3(0, 0.2f, 0), W->T.pond_r * 0.8f, 1.2f, "the pond", PL, AREA_ISLAND);
            if (h >= 0) W->hs[h].sub = "pond";
            p.entry = pp + v3(W->T.pond_r + 1.5f, 0, 0);
            p.entry.y = W->ground(p.entry, AREA_ISLAND);
        }
    }
    if (!rv_streq(type, "pond")) p.entry.y = W->ground(p.entry, AREA_ISLAND);
}

}  // namespace

/* ---- what the rest of the game calls ---- */

int build_kind_for(const char *t)
{
    static const struct { const char *t; int k; } map[] = {
        {"church", BK_CHURCH}, {"ruined_church", BK_RUINED_CHURCH}, {"chapel", BK_CHAPEL}, {"abbey", BK_ABBEY},
        {"cemetery", BK_CEMETERY}, {"crypt", BK_CRYPT_STAIR}, {"mausoleum", BK_MAUSOLEUM}, {"mansion", BK_MANSION},
        {"witch_hut", BK_WITCH_HUT}, {"cottage", BK_COTTAGE}, {"inn", BK_INN}, {"docks", BK_DOCK},
        {"boathouse", BK_BOATHOUSE}, {"shipwreck", BK_SHIPWRECK}, {"castle", BK_CASTLE},
        {"stone_circle", BK_STONE_CIRCLE}, {"standing_stone", BK_STANDING_STONE}, {"fairy_circle", BK_FAIRY_CIRCLE},
        {"fisher_hut", BK_FISHER_HUT}, {"lighthouse", BK_LIGHTHOUSE}, {"well", BK_WELL}, {"windmill", BK_WINDMILL},
        {"folly", BK_FOLLY}, {"orangery", BK_ORANGERY}, {"hermitage", BK_HERMITAGE}, {"holy_well", BK_HOLY_WELL},
        {"gibbet", BK_GIBBET}, {"wayside_cross", BK_WAYSIDE_CROSS}, {"bridge", BK_BRIDGE}, {"cave", BK_CAVE_MOUTH},
        {"garden", BK_GARDEN}
    };
    for (int i = 0; i < RV_COUNT(map); ++i)
        if (rv_streq(map[i].t, t)) return map[i].k;
    return -1;
}

float build_footprint(int k, float *w, float *d)
{
    float a = 6, b = 6;
    switch (k) {
    case BK_CHURCH: a = 14; b = 34; break;
    case BK_RUINED_CHURCH: a = 14; b = 34; break;
    case BK_CHAPEL: a = 9; b = 13; break;
    case BK_ABBEY: a = 20; b = 46; break;
    case BK_MAUSOLEUM: a = 7; b = 12; break;
    case BK_MANSION: a = 32; b = 20; break;
    case BK_WITCH_HUT: case BK_COTTAGE: case BK_FISHER_HUT: case BK_HERMITAGE: a = 10; b = 8; break;
    case BK_INN: a = 13; b = 10; break;
    case BK_BOATHOUSE: a = 8; b = 11; break;
    case BK_LIGHTHOUSE: a = 18; b = 12; break;
    case BK_WINDMILL: a = 10; b = 12; break;
    case BK_CASTLE: a = 38; b = 38; break;
    case BK_FOLLY: a = 9; b = 9; break;
    case BK_ORANGERY: a = 14; b = 9; break;
    case BK_CEMETERY: a = 30; b = 23; break;
    case BK_GARDEN: a = 24; b = 24; break;
    case BK_STONE_CIRCLE: a = 26; b = 26; break;
    case BK_FAIRY_CIRCLE: a = 12; b = 12; break;
    case BK_SHIPWRECK: a = 12; b = 20; break;
    case BK_CRYPT_STAIR: a = 4; b = 6; break;
    case BK_CAVE_MOUTH: a = 8; b = 8; break;
    default: break;
    }
    *w = a;
    *d = b;
    return rv_sqrt(a * a + b * b) * 0.5f;
}

/* How an island builds: by its region's `build:` (regions.txt), or by its
 * continent where a region names none. */
const char *build_manner_name(int manner)
{
    static const char *N[BM_COUNT] = {"british", "celtic", "french", "lowland", "nordic", "american"};
    return manner >= 0 && manner < BM_COUNT ? N[manner] : "british";
}

void build_style_for(const Rec *region, bool american, BuildStyle *out)
{
    out->american = american;
    out->manner = (u8)(american ? BM_AMERICAN : BM_BRITISH);
    const char *b = region ? region->get_def("build", "") : "";
    for (int i = 0; i < BM_COUNT; ++i)
        if (rv_streq(b, build_manner_name(i))) out->manner = (u8)i;
    if (american) out->manner = BM_AMERICAN;
    else if (out->manner == BM_AMERICAN) out->manner = BM_BRITISH;
}

/* How far off a building's fine ornament is drawn. It is all smaller than
 * a pixel long before this, so nothing is seen to come or go. */
float build_trim_range(int detail)
{
    return detail >= 4 ? 70.0f : detail >= 3 ? 52.0f : 0.0f;
}

void build_place(World &w, int place, Rng &r)
{
    mbs();
    W = &w;
    R = &r;
    TIER = rv_clamp((int)w.q.detail, 0, (int)DETAIL_MAX);
    ST = w.style;
    PL = place;
    B = 0;
    Place &p = w.place[place];
    int k = build_kind_for(p.type);
    V3 pos = p.pos;
    float yaw = p.yaw;
    switch (k) {
    case BK_CHURCH: case BK_RUINED_CHURCH: case BK_CHAPEL: case BK_ABBEY: build_church(k, pos, yaw); break;
    case BK_MAUSOLEUM: build_mausoleum(pos, yaw); break;
    case BK_MANSION: build_mansion(pos, yaw); break;
    case BK_WITCH_HUT: case BK_COTTAGE: case BK_FISHER_HUT: case BK_HERMITAGE: build_cottage(k, pos, yaw); break;
    case BK_INN: build_inn(pos, yaw); break;
    case BK_BOATHOUSE: build_boathouse(pos, yaw); break;
    case BK_DOCK: build_dock(pos, yaw); break;
    case BK_SHIPWRECK: build_shipwreck(pos, yaw); break;
    case BK_LIGHTHOUSE: build_lighthouse(pos, yaw); break;
    case BK_WINDMILL: build_windmill(pos, yaw); break;
    case BK_CASTLE: build_castle(pos, yaw); break;
    case BK_FOLLY: build_folly(pos, yaw); break;
    case BK_ORANGERY: build_orangery(pos, yaw); break;
    case BK_CEMETERY: build_cemetery(pos, yaw); break;
    case BK_GARDEN: build_garden(pos, yaw); break;
    case BK_CAVE_MOUTH: build_cave_mouth(pos, yaw); break;
    case BK_CRYPT_STAIR:
        /* a crypt under another building has its stairs there */
        if (p.parent >= 0 && w.place[p.parent].building >= 0 && build_kind_for(w.place[p.parent].type) != BK_CEMETERY) break;
        build_crypt_stair(pos, yaw);
        break;
    case BK_WELL: case BK_HOLY_WELL: case BK_GIBBET: case BK_WAYSIDE_CROSS: case BK_STANDING_STONE:
    case BK_STONE_CIRCLE: case BK_FAIRY_CIRCLE: case BK_BRIDGE:
        build_small(k, pos, yaw);
        break;
    default:
        build_nature(p.type, pos, yaw);
        break;
    }
    B = 0;
}

const char *prop_noun(int k)
{
    switch (k) {
    case P_HEADSTONE: return "a headstone";
    case P_CELTIC_CROSS: return "a Celtic cross";
    case P_GRAVE_ANGEL: return "a stone angel";
    case P_TOMB_CHEST: return "a chest tomb";
    case P_OBELISK: return "an obelisk";
    case P_GRAVE_MOUND: return "a grassy grave";
    case P_GRAVE_OPEN: return "an open grave";
    case P_STANDING_STONE: return "a standing stone";
    case P_ALTAR_STONE: return "an altar stone";
    case P_WELL: return "a well";
    case P_TABLE: return "a table";
    case P_BED: return "a bed";
    case P_PEW: return "a pew";
    case P_ALTAR: return "the altar";
    case P_BOOKSHELF: return "a bookcase";
    case P_FIREPLACE: return "the fireplace";
    case P_CLOCK: return "a longcase clock";
    case P_PIANO: return "a piano";
    case P_ORGAN: return "the organ";
    case P_COFFIN: return "a coffin";
    case P_CHEST: return "a chest";
    case P_CAULDRON: return "a cauldron";
    case P_PAINTING: return "a painting";
    case P_MIRROR: return "a looking-glass";
    case P_LECTERN: return "the lectern";
    case P_FONT: return "the font";
    case P_SAINT: return "a statue of a saint";
    case P_SARCOPHAGUS: return "a sarcophagus";
    case P_DESK: return "a writing desk";
    case P_WARDROBE: return "a wardrobe";
    case P_STOVE: return "a stove";
    case P_BELL: return "a bell";
    case P_SHELF_JARS: return "a shelf of jars";
    case P_CUPBOARD: return "a cupboard";
    case P_GLOBE: return "a globe";
    case P_TELESCOPE: return "a telescope";
    case P_GALVANIC: return "a galvanic apparatus";
    case P_SLAB: return "a dissecting slab";
    case P_CRYSTAL_BALL: return "a crystal ball";
    case P_SPINNING_WHEEL: return "a spinning wheel";
    case P_CRADLE: return "a cradle";
    case P_BIRDCAGE: return "a birdcage";
    case P_HARP: return "a harp";
    case P_DRESSER: return "a dresser";
    case P_BARREL_RACK: return "a rack of barrels";
    case P_CHEVAL: return "a cheval glass";
    case P_CRATE: return "a crate";
    case P_BARREL: return "a barrel";
    case P_ROWBOAT: return "a rowing boat";
    case P_STATUE: return "a statue";
    case P_SUNDIAL: return "a sundial";
    case P_URN: return "an urn";
    case P_FOUNTAIN: return "a fountain";
    case P_GIBBET: return "a gibbet";
    case P_WAYSIDE_CROSS: return "a wayside cross";
    case P_SKULL: return "a skull";
    case P_BONES: return "bones";
    case P_LOBSTER_POT: return "a lobster pot";
    case P_CANDLESTICK: return "a candlestick";
    case P_CANDELABRA: return "a candelabrum";
    default: break;
    }
    return "something";
}

/* ---- underground ---- */

namespace {

/* an inward-facing wall from a to b (seen from the left of a->b, looking down) */
void in_wall(MB &b, V3 a, V3 c, float h, int area)
{
    b.fquad(v3(a.x, a.y, a.z), v3(c.x, a.y, c.z), v3(c.x, a.y + h, c.z), v3(a.x, a.y + h, a.z));
    V3 m = (a + c) * 0.5f;
    V3 d = c - a;
    float l = len(d);
    if (l < 0.01f) return;
    float yaw = rv_atan2(d.x, d.z) - RV_PI * 0.5f;
    V3 n = norm(v3(-d.z, 0, d.x));    /* points into the room */
    V3 cc = BM.point(m - n * 0.25f);
    W->add_box(cc, l * 0.5f + 0.2f, 0.3f, yaw, cc.y - 1, cc.y + h, CUR_AREA);
}

void build_crypt(Area &A)
{
    MB &b = mw;
    u32 stone = 0x6a665e;
    float H = 3.2f;
    /* the stair passage, z from 12 down to 6; the chamber z 6 .. -8, x +-5 */
    b.hex(0x3e3a34);
    b.box(-5, -0.1f, -8, 5, 0, 6, 8);
    b.box(-1.2f, -0.1f, 6, 1.2f, 0, 12, 8);
    b.hex(stone);
    b.jitter = 0.08f;
    in_wall(b, v3(-1.2f, 0, 12), v3(-1.2f, 0, 6), 2.6f, CUR_AREA);
    in_wall(b, v3(1.2f, 0, 6), v3(1.2f, 0, 12), 2.6f, CUR_AREA);
    in_wall(b, v3(1.2f, 0, 12), v3(-1.2f, 0, 12), 2.6f, CUR_AREA);
    in_wall(b, v3(-1.2f, 0, 6), v3(-5, 0, 6), H, CUR_AREA);
    in_wall(b, v3(-5, 0, 6), v3(-5, 0, -8), H, CUR_AREA);
    in_wall(b, v3(-5, 0, -8), v3(5, 0, -8), H, CUR_AREA);
    in_wall(b, v3(5, 0, -8), v3(5, 0, 6), H, CUR_AREA);
    in_wall(b, v3(5, 0, 6), v3(1.2f, 0, 6), H, CUR_AREA);
    /* vaulted ceiling, facing down */
    b.hex(0x4e4a44);
    for (int i = 0; i < 6; ++i) {
        float a0 = RV_PI * i / 6.0f, a1 = RV_PI * (i + 1) / 6.0f;
        float x0 = -rv_cos(a0) * 5, y0 = H - 0.6f + rv_sin(a0) * 1.2f, x1 = -rv_cos(a1) * 5, y1 = H - 0.6f + rv_sin(a1) * 1.2f;
        b.fquad(v3(x0, y0, 6), v3(x0, y0, -8), v3(x1, y1, -8), v3(x1, y1, 6));
    }
    b.fquad(v3(-1.2f, 2.6f, 12), v3(-1.2f, 2.6f, 6), v3(1.2f, 2.6f, 6), v3(1.2f, 2.6f, 12));
    b.jitter = 0;
    /* steps up at the far end of the passage */
    b.hex(0x5a564e);
    for (int i = 0; i < 5; ++i) b.box(-1.2f, 0, 12 - 0.4f * (i + 1), 1.2f, 0.3f * (5 - i), 12 - 0.4f * i);
    /* pillars */
    for (int i = 0; i < 4; ++i) {
        float x = (i & 1 ? 2.3f : -2.3f), z = (i & 2 ? 2.0f : -3.5f);
        b.push(); b.translate(x, 0, z); b.hex(stone); b.cyl(0.32f, 0.3f, H, b.segs(8), 0, true); b.pop();
        W->add_circle(BM.point(v3(x, 0, z)), 0.4f, -1, H, CUR_AREA);
    }
    /* loculi in the side walls */
    b.hex(0x14120f);
    for (int s2 = -1; s2 <= 1; s2 += 2)
        for (int r = 0; r < 2; ++r)
            for (int k = 0; k < 4; ++k) {
                float z = 4.5f - k * 3.3f, y = 0.4f + r * 1.1f;
                float x = s2 * 4.98f;
                if (s2 < 0) b.fquad(v3(x + 0.01f, y, z + 0.9f), v3(x + 0.01f, y, z - 0.9f), v3(x + 0.01f, y + 0.8f, z - 0.9f), v3(x + 0.01f, y + 0.8f, z + 0.9f));
                else b.fquad(v3(x - 0.01f, y, z - 0.9f), v3(x - 0.01f, y, z + 0.9f), v3(x - 0.01f, y + 0.8f, z + 0.9f), v3(x - 0.01f, y + 0.8f, z - 0.9f));
            }
    spot(-4.6f, 0.8f, 1.2f, 0.7f, "coffin", "a coffin in a wall niche");
    spot(4.6f, 1.9f, -2.1f, 0.6f, "urn", "a burial urn in a niche");
    furn(b, P_SARCOPHAGUS, -2.3f, -6.3f, 0, 1, HS_CONTAINER, "sarcophagus");
    furn(b, P_SARCOPHAGUS, 2.3f, -6.3f, 0, 1, HS_CONTAINER, "sarcophagus");
    int g = furn(b, P_TOMB_CHEST, 0, -1.0f, 0, 1, HS_GRAVE, "tomb");
    if (g >= 0) W->hs[g].name = "the founder's tomb";
    furn(b, P_COFFIN, 3.2f, 3.6f, 0.3f, 1, HS_CONTAINER, "coffin");
    furn(b, P_BONES, -3.0f, 3.0f, 0.8f, 1, HS_NONE);
    furn(b, P_CANDLESTICK, 0.8f, -1.0f, 0, 0.8f, HS_NONE);
    A.spawn = BM.point(v3(0, 0, 9.0f));
    A.spawn_yaw = RV_PI;
    A.w = 10; A.d = 20;
    A.ceil_y = H;
    int ex = W->add_hotspot(HS_STAIRS, BM.point(v3(0, 1.2f, 11.0f)), 1.1f, 2.4f, "the steps up", PL, CUR_AREA);
    /* it faces down the passage: whoever comes by it stands at its foot,
     * not behind the wall at its head */
    if (ex >= 0) { W->hs[ex].sub = "up"; W->hs[ex].yaw = RV_PI; }
    A.exit_hs = (short)ex;
}

void build_cave(Area &A)
{
    MB &b = mw;
    const int N = 16;
    float rx = 9.0f, rz = 13.0f;
    float pr[N], ph[N];
    for (int i = 0; i < N; ++i) { pr[i] = R->f(0.8f, 1.15f); ph[i] = R->f(3.5f, 5.5f); }
    /* the floor */
    b.hex(0x6a5e4a);
    b.jitter = 0.1f;
    int c = b.vert(v3(0, 0, 0), v3(0, 1, 0));
    for (int i = 0; i < N; ++i) {
        float a = RV_TAU * i / N;
        b.vert(v3(rv_sin(a) * rx * pr[i] * 1.05f, 0, rv_cos(a) * rz * pr[i] * 1.05f), v3(0, 1, 0));
    }
    for (int i = 0; i < N; ++i) b.tri(c, c + 1 + i, c + 1 + (i + 1) % N);
    /* walls inward, with the entrance passage at +z (p0) */
    b.hex(0x4a4640);
    b.jitter = 0.15f;
    float pz = rz * pr[0];
    V3 ring[N + 1];
    int nr = 0;
    ring[nr++] = v3(1.6f, 0, pz);
    for (int i = 1; i < N; ++i) {
        float a = RV_TAU * i / N;
        ring[nr++] = v3(rv_sin(a) * rx * pr[i], 0, rv_cos(a) * rz * pr[i]);
    }
    ring[nr++] = v3(-1.6f, 0, pz);
    for (int i = 0; i + 1 < nr; ++i) {
        float hh = rv_min(ph[i % N], ph[(i + 1) % N]);
        in_wall(b, ring[i + 1], ring[i], hh, CUR_AREA);
    }
    /* the passage out */
    in_wall(b, v3(1.6f, 0, pz), v3(1.4f, 0, pz + 6), 3.0f, CUR_AREA);
    in_wall(b, v3(-1.4f, 0, pz + 6), v3(-1.6f, 0, pz), 3.0f, CUR_AREA);
    b.hex(0x6a5e4a);
    b.box(-1.6f, -0.1f, pz - 0.5f, 1.6f, 0, pz + 6, 8);
    b.hex(0xcfd8d0);
    b.fquad(v3(1.4f, 0, pz + 6), v3(-1.4f, 0, pz + 6), v3(-1.4f, 3.0f, pz + 6), v3(1.4f, 3.0f, pz + 6));
    /* the roof, facing down */
    b.hex(0x3a3632);
    int top = b.vert(v3(0, 6.5f, 0), v3(0, -1, 0));
    for (int i = 0; i < N; ++i) {
        float a = RV_TAU * i / N;
        b.vert(v3(rv_sin(a) * rx * pr[i], ph[i], rv_cos(a) * rz * pr[i]), v3(0, -1, 0));
    }
    for (int i = 0; i < N; ++i) b.tri(top, top + 1 + (i + 1) % N, top + 1 + i);
    b.fquad(v3(-1.6f, 3.0f, pz), v3(1.6f, 3.0f, pz), v3(1.4f, 3.0f, pz + 6), v3(-1.4f, 3.0f, pz + 6));
    b.jitter = 0;
    /* stalagmites, a pool, the smugglers' leavings */
    for (int i = 0; i < 7; ++i) {
        float a = R->f(0, RV_TAU), rr = R->f(0.5f, 0.8f);
        float x = rv_sin(a) * rx * rr, z = rv_cos(a) * rz * rr;
        if (z > rz * 0.5f && rv_fabs(x) < 2.5f) continue;
        b.push(); b.translate(x, 0, z); b.hex(0x5a554c); b.cyl(R->f(0.2f, 0.45f), 0.02f, R->f(0.8f, 2.2f), 6, 1); b.pop();
        W->add_circle(BM.point(v3(x, 0, z)), 0.4f, -1, 3, CUR_AREA);
    }
    b.hex(0x18303a);
    b.color(col(0.08f, 0.18f, 0.22f, 1));
    b.push(); b.translate(-3.5f, 0.02f, -4.0f); b.disk(2.2f, 12); b.pop();
    int pool = W->add_hotspot(HS_WATER, BM.point(v3(-3.5f, 0.3f, -4.0f)), 2.0f, 0.8f, "a black pool", PL, CUR_AREA);
    if (pool >= 0) W->hs[pool].sub = "tide_pool";
    furn(b, P_CRATE, 4.0f, -6.0f, 0.3f, 1, HS_CONTAINER, "crate");
    furn(b, P_BARREL, 5.0f, -4.5f, 0, 1, HS_NONE);
    furn(b, P_BARREL, 4.6f, -3.5f, 0.8f, 1, HS_NONE);
    furn(b, P_CHEST, -5.0f, 3.0f, 1.2f, 1, HS_CONTAINER, "smugglers_chest");
    int sk = furn(b, P_BONES, 1.0f, -9.0f, 0.4f, 1, HS_FEATURE, "skeleton");
    if (sk >= 0) W->hs[sk].name = "a skeleton";
    spot(-6.5f, 2.2f, 1.0f, 0.6f, "loose_stone", "a cleft in the rock");
    A.spawn = BM.point(v3(0, 0, pz + 3.5f));
    A.spawn_yaw = RV_PI;
    A.w = rx * 2.4f; A.d = rz * 2.4f + 6;
    A.ceil_y = 6.5f;
    int ex = W->add_hotspot(HS_STAIRS, BM.point(v3(0, 1.4f, pz + 5.5f)), 1.3f, 2.8f, "daylight", PL, CUR_AREA);
    if (ex >= 0) { W->hs[ex].sub = "up"; W->hs[ex].yaw = RV_PI; }
    /* nothing lies beyond the mouth: the daylight is the way out */
    W->add_box(BM.point(v3(0, 0, pz + 6.3f)), 1.8f, 0.3f, 0, -1, 4.0f, CUR_AREA);
    A.exit_hs = (short)ex;
}

}  // namespace

void build_areas(World &w, Rng &r)
{
    TIER = rv_clamp((int)w.q.detail, 0, (int)DETAIL_MAX);
    ST = w.style;
    mbs();
    W = &w;
    R = &r;
    for (int i = 0; i < w.nplace; ++i) {
        Place &p = w.place[i];
        bool crypt = rv_streq(p.type, "crypt"), cave = rv_streq(p.type, "cave");
        if (!crypt && !cave) continue;
        if (w.narea >= MAX_AREAS) break;
        int ai = w.narea++;
        Area &A = w.area[ai];
        rv_memset(&A, 0, sizeof A);
        A.kind = crypt ? AK_CRYPT : AK_CAVE;
        A.place = (short)i;
        A.origin = v3(4000.0f + ai * 300.0f, 0, 4000.0f);
        A.floor_y = 0;
        A.dark = true;
        A.ambient[0] = 0.05f; A.ambient[1] = 0.05f; A.ambient[2] = 0.06f;
        A.exit_hs = -1;
        p.area = (short)ai;
        PL = i;
        B = 0;
        BI = -1;
        CUR_AREA = ai;
        BM = M4::translate(A.origin.x, A.origin.y, A.origin.z);
        BYAW = 0;
        BPOS = A.origin;
        A.col0 = w.ncol;
        start(mw, BM);
        mw.exposure(0.25f);
        start(msh, BM);
        if (crypt) build_crypt(A); else build_cave(A);
        mw.finish(&A.mesh);
        msh.finish(&A.shade);
        A.col1 = w.ncol;
        /* join the stairs */
        for (int h = 0; h < w.nhs; ++h) {
            Hotspot &e = w.hs[h];
            if (e.kind == HS_STAIRS && e.place == i && e.area == AREA_ISLAND && e.sub && rv_streq(e.sub, "down")) {
                e.target = A.exit_hs;
                if (A.exit_hs >= 0) w.hs[A.exit_hs].target = (short)h;
                break;
            }
        }
    }
    CUR_AREA = 0;
}

/* ------------------------------------------------------- the inn's sign */

namespace {

enum {
    IC_NONE, IC_SHIP, IC_ANCHOR, IC_CROWN, IC_KINGS_HEAD, IC_BELL, IC_DOG, IC_STARS, IC_MOON, IC_SUN, IC_RISING_SUN,
    IC_WHEEL, IC_LION, IC_HORSE, IC_STAG, IC_LAMB, IC_DOLPHIN, IC_FISH, IC_LOBSTER, IC_FIDDLE, IC_PLOUGH, IC_TUNS,
    IC_LIGHTHOUSE, IC_TANKARD, IC_GRAPES, IC_KEYS, IC_WRECK, IC_MERMAID, IC_DROWNED, IC_COUNT
};

const char *const IC_WORDS[IC_COUNT] = {
    "", "a ship in full sail", "an anchor", "a crown", "a crowned head, with a fine beard", "a bell", "a black dog",
    "seven stars", "a crescent moon", "a sun in splendour", "a sun coming up out of the sea", "a wheel", "a lion",
    "a grey mare", "a white hart", "a lamb with a flag", "a leaping dolphin", "a fish", "a scarlet lobster",
    "a fiddle and its bow", "a plough", "three tuns", "a lighthouse", "a foaming tankard", "a bunch of grapes",
    "crossed keys", "a ship heeled over on a rock", "a mermaid combing her yellow hair",
    "a pale hand reaching up out of green water"};

struct Board { u32 c; const char *name; };
const Board BOARDS[] = {{0x1f3a2a, "bottle green"}, {0x5a1a18, "oxblood"}, {0x1a2a4a, "navy blue"},
                        {0x1c1a18, "black"}, {0x3a2a4a, "plum"}, {0xe2d6b8, "cream"}};

int icon_for(const char *name, Rng &r)
{
    char low[64];
    int i = 0;
    for (; name[i] && i < 63; ++i) low[i] = (char)(name[i] >= 'A' && name[i] <= 'Z' ? name[i] + 32 : name[i]);
    low[i] = 0;
    struct K { const char *w; int ic; };
    static const K KEYS[] = {
        {"aground", IC_WRECK}, {"drowned", IC_DROWNED}, {"mermaid", IC_MERMAID}, {"ferry", IC_SHIP}, {"anchor", IC_ANCHOR}, {"kings head", IC_KINGS_HEAD}, {"king's head", IC_KINGS_HEAD},
        {"crown", IC_CROWN}, {"bell", IC_BELL}, {"dog", IC_DOG}, {"star", IC_STARS}, {"moon", IC_MOON},
        {"rising sun", IC_RISING_SUN}, {"sun", IC_SUN}, {"wheel", IC_WHEEL}, {"lion", IC_LION}, {"mare", IC_HORSE},
        {"hart", IC_STAG}, {"lamb", IC_LAMB}, {"dolphin", IC_DOLPHIN}, {"pilchard", IC_FISH}, {"lobster", IC_LOBSTER},
        {"fiddle", IC_FIDDLE}, {"plough", IC_PLOUGH}, {"tun", IC_TUNS}, {"lighthouse", IC_LIGHTHOUSE},
        {"ship", IC_SHIP}, {"sloop", IC_SHIP}, {"lugger", IC_SHIP}, {"pilot", IC_SHIP}, {"mariner", IC_SHIP},
        {"sailor", IC_ANCHOR}, {"benbow", IC_SHIP}, {"keys", IC_KEYS}, {"grapes", IC_GRAPES}};
    for (int k = 0; k < RV_COUNT(KEYS); ++k)
        if (rv_strstr(low, KEYS[k].w)) return KEYS[k].ic;
    static const int ANY[] = {IC_TANKARD, IC_GRAPES, IC_KEYS, IC_SHIP, IC_ANCHOR, IC_BELL};
    return ANY[r.below(RV_COUNT(ANY))];
}

/* paints flat shapes on both faces of the board, each a hair proud of the
 * last so nothing fights; x and y run -1..1 across the board */
struct Painter {
    MB *b;
    V3 o, u, v, n;
    int layer;
    void tri(float x0, float y0, float x1, float y1, float x2, float y2, u32 c)
    {
        b->hex(c);
        V3 nn = norm(n);
        for (int f = -1; f <= 1; f += 2) {
            V3 ctr = o + n * (float)f + nn * ((float)f * 0.0012f * (float)layer);
            V3 uf = u * (float)f;
            V3 p0 = ctr + uf * x0 + v * y0, p1 = ctr + uf * x1 + v * y1, p2 = ctr + uf * x2 + v * y2;
            if (dot(cross(p1 - p0, p2 - p0), nn * (float)f) < 0) b->ftri(p0, p2, p1);
            else b->ftri(p0, p1, p2);
        }
    }
    void quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, u32 c)
    {
        tri(x0, y0, x1, y1, x2, y2, c);
        tri(x0, y0, x2, y2, x3, y3, c);
        ++layer;
    }
    void rect(float x0, float y0, float x1, float y1, u32 c) { quad(x0, y0, x1, y0, x1, y1, x0, y1, c); }
    void line(float xa, float ya, float xb, float yb, float w, u32 c)
    {
        float dx = xb - xa, dy = yb - ya, l = rv_sqrt(dx * dx + dy * dy);
        if (l < 1e-4f) return;
        float px = -dy / l * w * 0.5f, py = dx / l * w * 0.5f;
        quad(xa + px, ya + py, xb + px, yb + py, xb - px, yb - py, xa - px, ya - py, c);
    }
    void oval(float cx, float cy, float rx, float ry, int segs, u32 c)
    {
        for (int i = 0; i < segs; ++i) {
            float a0 = RV_PI * 2 * (float)i / (float)segs, a1 = RV_PI * 2 * (float)(i + 1) / (float)segs;
            tri(cx, cy, cx + rv_cos(a0) * rx, cy + rv_sin(a0) * ry, cx + rv_cos(a1) * rx, cy + rv_sin(a1) * ry, c);
        }
        ++layer;
    }
    void circle(float cx, float cy, float r, u32 c) { oval(cx, cy, r, r, r > 0.25f ? 14 : 8, c); }
    void tri1(float x0, float y0, float x1, float y1, float x2, float y2, u32 c) { tri(x0, y0, x1, y1, x2, y2, c); ++layer; }
    void star(float cx, float cy, float r, u32 c)
    {
        for (int i = 0; i < 5; ++i) {
            float a = RV_PI * 0.5f + RV_PI * 2 * (float)i / 5.0f, l = a - RV_PI / 5, rr = a + RV_PI / 5;
            tri(cx + rv_cos(a) * r, cy + rv_sin(a) * r, cx + rv_cos(l) * r * 0.4f, cy + rv_sin(l) * r * 0.4f,
                cx + rv_cos(rr) * r * 0.4f, cy + rv_sin(rr) * r * 0.4f, c);
            tri(cx, cy, cx + rv_cos(l) * r * 0.4f, cy + rv_sin(l) * r * 0.4f, cx + rv_cos(rr) * r * 0.4f, cy + rv_sin(rr) * r * 0.4f, c);
        }
        ++layer;
    }
};

void paint_icon(Painter &p, int ic, u32 bg, u32 gilt, u32 ink, Rng &r)
{
    const u32 WHITE = 0xece4d0, RED = 0xa82a22, BROWN = 0x6a4226, SEA = 0x2c5a7a, SKIN = 0xd8a888, DARK = 0x1c1a18;
    switch (ic) {
    case IC_SHIP: case IC_WRECK: {
        float tilt = ic == IC_WRECK ? 0.25f : 0.0f;
        if (ic == IC_WRECK) p.quad(-0.2f, -0.7f, 0.5f, -0.7f, 0.3f, -0.35f, 0.0f, -0.4f, 0x4a4640);
        p.quad(-0.75f, -0.25f + tilt, 0.75f, -0.25f - tilt, 0.55f, -0.5f - tilt, -0.55f, -0.5f + tilt, BROWN);
        p.line(0.0f, -0.3f, 0.0f + tilt * 0.6f, 0.75f, 0.07f, BROWN);
        p.quad(-0.05f, 0.65f, -0.05f, -0.15f, -0.6f, -0.1f + tilt * 0.4f, -0.5f, 0.55f, WHITE);
        p.quad(0.06f, 0.6f, 0.06f, -0.1f, 0.55f, -0.05f - tilt * 0.4f, 0.45f, 0.5f, WHITE);
        p.tri1(0.02f + tilt * 0.6f, 0.75f, 0.35f, 0.7f, 0.02f + tilt * 0.6f, 0.65f, RED);
        if (ic == IC_SHIP)
            for (int i = 0; i < 4; ++i) p.tri1(-0.9f + i * 0.45f, -0.62f, -0.45f + i * 0.45f, -0.62f, -0.68f + i * 0.45f, -0.5f, SEA);
        break;
    }
    case IC_ANCHOR:
        p.circle(0, 0.62f, 0.16f, gilt);
        p.circle(0, 0.62f, 0.09f, bg);
        p.rect(-0.07f, -0.6f, 0.07f, 0.48f, gilt);
        p.rect(-0.42f, 0.3f, 0.42f, 0.4f, gilt);
        p.line(-0.05f, -0.62f, -0.55f, -0.25f, 0.12f, gilt);
        p.line(0.05f, -0.62f, 0.55f, -0.25f, 0.12f, gilt);
        p.tri1(-0.68f, -0.1f, -0.62f, -0.38f, -0.4f, -0.22f, gilt);
        p.tri1(0.68f, -0.1f, 0.62f, -0.38f, 0.4f, -0.22f, gilt);
        break;
    case IC_CROWN: case IC_KINGS_HEAD: {
        float y = ic == IC_CROWN ? -0.3f : 0.35f, s = ic == IC_CROWN ? 1.0f : 0.6f;
        if (ic == IC_KINGS_HEAD) {
            p.circle(0, -0.15f, 0.42f, SKIN);
            p.oval(0, -0.45f, 0.36f, 0.22f, 10, r.chance(0.5f) ? 0x5a3a22 : 0x8a8478);
            p.circle(-0.15f, -0.05f, 0.04f, DARK);
            p.circle(0.15f, -0.05f, 0.04f, DARK);
        }
        p.rect(-0.55f * s, y, 0.55f * s, y + 0.22f * s, gilt);
        for (int i = 0; i < 5; ++i) {
            float x = (-0.55f + 0.275f * (float)i) * s;
            p.tri1(x - 0.12f * s, y + 0.2f * s, x + 0.12f * s, y + 0.2f * s, x, y + 0.62f * s, gilt);
            p.circle(x, y + 0.64f * s, 0.06f * s, i % 2 ? RED : WHITE);
        }
        p.circle(0, y + 0.11f * s, 0.07f * s, RED);
        break;
    }
    case IC_BELL:
        p.rect(-0.05f, 0.5f, 0.05f, 0.66f, ink);
        p.oval(0, 0.32f, 0.26f, 0.22f, 10, gilt);
        p.quad(-0.26f, 0.32f, 0.26f, 0.32f, 0.48f, -0.35f, -0.48f, -0.35f, gilt);
        p.rect(-0.55f, -0.46f, 0.55f, -0.33f, gilt);
        p.circle(0, -0.56f, 0.09f, gilt);
        break;
    case IC_DOG: case IC_LION: case IC_HORSE: case IC_STAG: case IC_LAMB: {
        u32 c = ic == IC_DOG ? DARK : ic == IC_LION ? gilt : ic == IC_HORSE ? 0x9a968e : ic == IC_STAG ? WHITE : WHITE;
        bool tall = ic == IC_HORSE || ic == IC_STAG;
        if (ic == IC_LAMB) {
            p.line(0.45f, -0.6f, 0.45f, 0.75f, 0.05f, ink);
            p.quad(0.47f, 0.72f, 0.85f, 0.65f, 0.85f, 0.35f, 0.47f, 0.42f, WHITE);
            p.rect(0.62f, 0.38f, 0.69f, 0.69f, RED);
            p.rect(0.48f, 0.5f, 0.85f, 0.57f, RED);
        }
        float lx[4] = {-0.38f, -0.24f, 0.22f, 0.36f};
        for (int i = 0; i < 4; ++i) p.rect(lx[i] - 0.045f, tall ? -0.65f : -0.55f, lx[i] + 0.045f, -0.1f, ic == IC_LAMB ? DARK : c);
        if (ic == IC_LAMB) {
            for (int i = 0; i < 5; ++i) p.circle(-0.3f + 0.15f * (float)i, -0.02f + (i % 2) * 0.1f, 0.2f, WHITE);
            p.oval(-0.55f, 0.15f, 0.14f, 0.11f, 8, DARK);
            break;
        }
        p.oval(0.0f, 0.0f, 0.48f, ic == IC_LION ? 0.21f : 0.19f, 12, c);
        if (ic == IC_LION) {
            p.circle(-0.45f, 0.18f, 0.28f, 0x9a6a1a);
            p.circle(-0.5f, 0.15f, 0.16f, c);
            p.line(0.45f, 0.02f, 0.72f, 0.35f, 0.05f, c);
            p.circle(0.74f, 0.38f, 0.07f, 0x9a6a1a);
        } else if (tall) {
            p.quad(-0.45f, 0.0f, -0.25f, 0.1f, -0.42f, 0.5f, -0.58f, 0.42f, c);
            p.quad(-0.58f, 0.42f, -0.42f, 0.55f, -0.75f, 0.35f, -0.8f, 0.28f, c);
            if (ic == IC_HORSE) {
                p.line(0.46f, 0.05f, 0.6f, -0.4f, 0.09f, 0x6e6a62);
                p.quad(-0.45f, 0.5f, -0.3f, 0.12f, -0.26f, 0.15f, -0.38f, 0.55f, 0x6e6a62);
            } else {
                p.line(-0.5f, 0.52f, -0.42f, 0.88f, 0.035f, 0x8a6a42);
                p.line(-0.46f, 0.7f, -0.3f, 0.82f, 0.035f, 0x8a6a42);
                p.line(-0.56f, 0.52f, -0.7f, 0.86f, 0.035f, 0x8a6a42);
                p.line(-0.65f, 0.72f, -0.82f, 0.78f, 0.035f, 0x8a6a42);
                p.tri1(0.42f, 0.1f, 0.55f, 0.18f, 0.48f, 0.0f, c);
            }
        } else {
            p.circle(-0.55f, 0.2f, 0.17f, c);
            p.rect(-0.85f, 0.1f, -0.6f, 0.24f, c);
            p.tri1(-0.52f, 0.34f, -0.42f, 0.42f, -0.44f, 0.22f, c);
            p.line(0.45f, 0.05f, 0.72f, 0.32f, 0.07f, c);
        }
        break;
    }
    case IC_STARS: {
        static const float SP[7][2] = {{0, 0}, {-0.45f, 0.35f}, {0.45f, 0.35f}, {-0.55f, -0.25f}, {0.55f, -0.25f},
                                      {0, 0.6f}, {0, -0.55f}};
        for (int i = 0; i < 7; ++i) p.star(SP[i][0], SP[i][1], i ? 0.2f : 0.26f, gilt);
        break;
    }
    case IC_MOON:
        p.circle(0, 0, 0.58f, gilt);
        p.circle(0.24f, 0.12f, 0.5f, bg);
        p.star(0.45f, -0.45f, 0.14f, gilt);
        break;
    case IC_SUN: case IC_RISING_SUN: {
        float cy = ic == IC_SUN ? 0.0f : -0.3f;
        for (int i = 0; i < 12; ++i) {
            float a = RV_PI * 2 * (float)i / 12.0f, l = a - 0.13f, rr = a + 0.13f;
            p.tri(rv_cos(l) * 0.4f, cy + rv_sin(l) * 0.4f, rv_cos(rr) * 0.4f, cy + rv_sin(rr) * 0.4f,
                  rv_cos(a) * 0.78f, cy + rv_sin(a) * 0.78f, gilt);
        }
        ++p.layer;
        p.circle(0, cy, 0.36f, gilt);
        p.circle(-0.12f, cy + 0.08f, 0.05f, 0x8a5a12);
        p.circle(0.12f, cy + 0.08f, 0.05f, 0x8a5a12);
        if (ic == IC_RISING_SUN) {
            p.rect(-0.95f, -0.95f, 0.95f, -0.3f, SEA);
            for (int i = 0; i < 4; ++i) p.rect(-0.7f + 0.35f * (float)i, -0.45f - 0.12f * (float)(i % 2), -0.5f + 0.35f * (float)i, -0.42f - 0.12f * (float)(i % 2), WHITE);
        }
        break;
    }
    case IC_WHEEL:
        p.circle(0, 0, 0.66f, gilt);
        p.circle(0, 0, 0.53f, bg);
        for (int i = 0; i < 6; ++i) {
            float a = RV_PI * (float)i / 6.0f;
            p.line(rv_cos(a) * 0.56f, rv_sin(a) * 0.56f, -rv_cos(a) * 0.56f, -rv_sin(a) * 0.56f, 0.07f, gilt);
        }
        p.circle(0, 0, 0.13f, gilt);
        break;
    case IC_DOLPHIN: case IC_FISH: {
        u32 c = ic == IC_DOLPHIN ? 0x5a7a8a : 0x9ab0b8;
        if (ic == IC_DOLPHIN) {
            for (int i = 0; i < 6; ++i) {
                float a0 = RV_PI * (0.95f - 0.15f * (float)i), a1 = RV_PI * (0.95f - 0.15f * (float)(i + 1));
                float w0 = 0.12f + 0.06f * rv_sin(RV_PI * (float)i / 6.0f), w1 = 0.12f + 0.06f * rv_sin(RV_PI * (float)(i + 1) / 6.0f);
                p.quad(rv_cos(a0) * (0.6f + w0), rv_sin(a0) * (0.6f + w0) - 0.3f, rv_cos(a1) * (0.6f + w1), rv_sin(a1) * (0.6f + w1) - 0.3f,
                       rv_cos(a1) * (0.6f - w1), rv_sin(a1) * (0.6f - w1) - 0.3f, rv_cos(a0) * (0.6f - w0), rv_sin(a0) * (0.6f - w0) - 0.3f, c);
            }
            p.tri1(0.48f, -0.18f, 0.82f, -0.5f, 0.55f, -0.42f, c);
            p.tri1(0.48f, -0.18f, 0.5f, -0.65f, 0.62f, -0.3f, c);
            p.tri1(-0.05f, 0.42f, 0.18f, 0.55f, 0.15f, 0.36f, c);
            p.line(-0.6f, -0.12f, -0.78f, -0.18f, 0.06f, c);
            p.circle(-0.45f, 0.0f, 0.03f, DARK);
        } else {
            p.oval(-0.1f, 0, 0.55f, 0.22f, 12, c);
            p.tri1(0.4f, 0, 0.75f, 0.3f, 0.75f, -0.3f, c);
            p.tri1(-0.1f, 0.18f, 0.15f, 0.36f, 0.2f, 0.15f, c);
            p.circle(-0.45f, 0.05f, 0.04f, DARK);
            p.line(-0.3f, -0.1f, 0.3f, -0.1f, 0.03f, 0x6a8088);
        }
        break;
    }
    case IC_LOBSTER:
        for (int i = 0; i < 4; ++i) p.oval(0, 0.25f - 0.2f * (float)i, 0.18f - 0.02f * (float)i, 0.12f, 8, RED);
        p.tri1(-0.2f, -0.62f, 0.2f, -0.62f, 0, -0.45f, RED);
        for (int s = -1; s <= 1; s += 2) {
            p.line(0.12f * (float)s, 0.3f, 0.35f * (float)s, 0.5f, 0.07f, RED);
            p.oval(0.4f * (float)s, 0.62f, 0.12f, 0.18f, 8, RED);
            p.tri1(0.4f * (float)s, 0.62f, 0.36f * (float)s, 0.85f, 0.46f * (float)s, 0.84f, bg);
            p.line(0.05f * (float)s, 0.38f, 0.25f * (float)s, 0.9f, 0.02f, RED);
            for (int k = 0; k < 3; ++k) p.line(0.15f * (float)s, 0.15f - 0.15f * (float)k, 0.4f * (float)s, 0.05f - 0.18f * (float)k, 0.03f, RED);
        }
        break;
    case IC_FIDDLE:
        p.circle(0, -0.32f, 0.3f, 0x8a4a1a);
        p.circle(0, 0.12f, 0.23f, 0x8a4a1a);
        p.rect(-0.05f, 0.3f, 0.05f, 0.8f, DARK);
        p.circle(0, 0.84f, 0.07f, DARK);
        p.rect(-0.12f, -0.35f, 0.12f, -0.3f, DARK);
        p.line(-0.65f, -0.65f, 0.65f, 0.55f, 0.035f, ink);
        break;
    case IC_PLOUGH:
        p.line(-0.7f, -0.1f, 0.45f, 0.25f, 0.08f, BROWN);
        p.line(0.3f, 0.2f, 0.75f, 0.65f, 0.06f, BROWN);
        p.line(0.4f, 0.22f, 0.65f, 0.75f, 0.06f, BROWN);
        p.quad(-0.25f, -0.05f, 0.05f, 0.03f, -0.1f, -0.45f, -0.4f, -0.4f, 0x8a8a8a);
        p.circle(-0.72f, -0.3f, 0.18f, DARK);
        p.circle(-0.72f, -0.3f, 0.06f, gilt);
        break;
    case IC_TUNS: {
        static const float TP[3][2] = {{-0.38f, -0.32f}, {0.38f, -0.32f}, {0, 0.35f}};
        for (int i = 0; i < 3; ++i) {
            p.oval(TP[i][0], TP[i][1], 0.32f, 0.26f, 12, BROWN);
            p.rect(TP[i][0] - 0.3f, TP[i][1] + 0.1f, TP[i][0] + 0.3f, TP[i][1] + 0.14f, DARK);
            p.rect(TP[i][0] - 0.3f, TP[i][1] - 0.14f, TP[i][0] + 0.3f, TP[i][1] - 0.1f, DARK);
            p.oval(TP[i][0] - 0.3f, TP[i][1], 0.05f, 0.24f, 8, 0x8a5a36);
        }
        break;
    }
    case IC_LIGHTHOUSE:
        p.quad(-0.9f, -0.95f, 0.9f, -0.95f, 0.5f, -0.62f, -0.55f, -0.6f, 0x3a3834);
        p.quad(-0.2f, -0.65f, 0.2f, -0.65f, 0.12f, 0.3f, -0.12f, 0.3f, WHITE);
        p.quad(-0.18f, -0.4f, 0.18f, -0.4f, 0.165f, -0.2f, -0.165f, -0.2f, RED);
        p.quad(-0.15f, 0.0f, 0.15f, 0.0f, 0.135f, 0.17f, -0.135f, 0.17f, RED);
        p.rect(-0.12f, 0.3f, 0.12f, 0.48f, 0xf0d060);
        p.tri1(-0.16f, 0.48f, 0.16f, 0.48f, 0, 0.66f, RED);
        p.tri1(0.1f, 0.4f, 0.9f, 0.6f, 0.9f, 0.25f, 0xf0d060);
        p.tri1(-0.1f, 0.4f, -0.9f, 0.6f, -0.9f, 0.25f, 0xf0d060);
        break;
    case IC_TANKARD:
        p.oval(0.32f, 0, 0.22f, 0.25f, 10, 0x8a8a90);
        p.oval(0.32f, 0, 0.12f, 0.15f, 10, bg);
        p.rect(-0.35f, -0.55f, 0.3f, 0.35f, 0x8a8a90);
        p.rect(-0.35f, -0.45f, 0.3f, -0.4f, 0x5a5a60);
        for (int i = 0; i < 4; ++i) p.circle(-0.28f + 0.17f * (float)i, 0.42f + 0.05f * (float)(i % 2), 0.14f, WHITE);
        break;
    case IC_GRAPES: {
        p.line(0, 0.55f, 0.1f, 0.85f, 0.05f, BROWN);
        p.tri1(0.05f, 0.62f, 0.6f, 0.8f, 0.45f, 0.45f, 0x3a6a2a);
        static const float GP[10][2] = {{-0.3f, 0.4f}, {-0.1f, 0.42f}, {0.1f, 0.42f}, {0.3f, 0.4f}, {-0.2f, 0.15f},
                                        {0, 0.17f}, {0.2f, 0.15f}, {-0.1f, -0.1f}, {0.1f, -0.1f}, {0, -0.35f}};
        for (int i = 0; i < 10; ++i) p.circle(GP[i][0], GP[i][1], 0.12f, 0x5a2a5a);
        break;
    }
    case IC_KEYS:
        for (int s = -1; s <= 1; s += 2) {
            float sx = (float)s;
            p.line(-0.55f * sx, -0.55f, 0.45f * sx, 0.45f, 0.08f, s < 0 ? gilt : 0xb8b8c0);
            p.circle(0.55f * sx, 0.55f, 0.15f, s < 0 ? gilt : 0xb8b8c0);
            p.circle(0.55f * sx, 0.55f, 0.07f, bg);
            p.quad(-0.55f * sx, -0.55f, -0.35f * sx, -0.75f, -0.25f * sx, -0.65f, -0.45f * sx, -0.45f, s < 0 ? gilt : 0xb8b8c0);
        }
        break;
    case IC_MERMAID:
        for (int i = 0; i < 4; ++i) p.tri1(-0.95f + i * 0.5f, -0.95f, -0.45f + i * 0.5f, -0.95f, -0.7f + i * 0.5f, -0.75f, SEA);
        p.quad(-0.15f, -0.05f, 0.18f, -0.05f, 0.3f, -0.45f, 0.0f, -0.5f, 0x3a7a5a);
        p.quad(0.0f, -0.5f, 0.3f, -0.45f, 0.5f, -0.62f, 0.3f, -0.68f, 0x3a7a5a);
        p.tri1(0.4f, -0.65f, 0.72f, -0.45f, 0.65f, -0.8f, 0x3a7a5a);
        p.quad(-0.14f, -0.05f, 0.17f, -0.05f, 0.12f, 0.35f, -0.1f, 0.35f, SKIN);
        p.quad(-0.12f, 0.3f, -0.28f, 0.75f, -0.45f, 0.1f, -0.2f, 0.0f, 0xd8b030);
        p.circle(0.0f, 0.5f, 0.17f, SKIN);
        p.oval(-0.08f, 0.6f, 0.2f, 0.1f, 8, 0xd8b030);
        p.line(0.14f, 0.25f, 0.42f, 0.45f, 0.06f, SKIN);
        p.circle(0.5f, 0.52f, 0.13f, 0xb8b8c0);
        p.circle(0.5f, 0.52f, 0.09f, 0x8ab0c8);
        p.line(0.5f, 0.38f, 0.5f, 0.12f, 0.05f, 0x8a6a42);
        break;
    case IC_DROWNED:
        p.rect(-0.95f, -0.95f, 0.95f, -0.1f, 0x1e4a3a);
        for (int i = 0; i < 5; ++i) p.tri1(-0.98f + i * 0.4f, -0.12f, -0.58f + i * 0.4f, -0.12f, -0.78f + i * 0.4f, 0.0f, 0x1e4a3a);
        p.quad(-0.1f, -0.15f, 0.1f, -0.15f, 0.12f, 0.35f, -0.12f, 0.35f, 0xc8ccc0);
        p.oval(0.0f, 0.42f, 0.16f, 0.12f, 8, 0xc8ccc0);
        for (int i = 0; i < 4; ++i) p.rect(-0.14f + 0.09f * (float)i, 0.45f, -0.08f + 0.09f * (float)i, 0.68f - 0.04f * (float)(i % 3), 0xc8ccc0);
        p.line(-0.12f, 0.38f, -0.3f, 0.55f, 0.06f, 0xc8ccc0);
        for (int i = 0; i < 3; ++i) p.oval(-0.5f + 0.5f * (float)i, -0.5f, 0.18f, 0.03f, 6, 0x4a7a6a);
        break;
    default: break;
    }
}

}  // namespace

void paint_inn_signs(World &w, u32 seed)
{
    MB b;
    b.init(&g_frame, 6000, 9000);
    for (int i = 0; i < w.nbld; ++i) {
        Building &B = w.bld[i];
        if (len(B.sign_n) < 1e-4f || B.place < 0) continue;
        Rng r;
        r.seed(rv_hash2(seed, (u32)i * 977u + 13u));
        int ic = icon_for(w.place[B.place].name, r);
        int bi = r.below(RV_COUNT(BOARDS));
        if (ic == IC_DOG || ic == IC_LIGHTHOUSE) bi = RV_COUNT(BOARDS) - 1;   /* a black dog wants a light ground */
        if (ic == IC_STAG && bi == RV_COUNT(BOARDS) - 1) bi = 0;
        B.sign_icon = ic | (bi << 8);
        u32 bg = BOARDS[bi].c;
        bool light = bi == RV_COUNT(BOARDS) - 1;
        u32 gilt = light ? 0x8a5a1a : 0xd4a83a, ink = light ? 0x2a2420 : 0xe2d6b8;
        b.reset();
        b.m = M4::identity();
        b.jitter = 0;
        b.c = col(1, 1, 1, 1);
        b.expo = 255;
        Painter p;
        p.b = &b;
        p.o = B.sign_o; p.u = B.sign_u; p.v = B.sign_v; p.n = B.sign_n;
        p.layer = 1;
        p.rect(-1.02f, -1.02f, 1.02f, 1.02f, bg);
        p.rect(-0.98f, 0.9f, 0.98f, 0.96f, gilt);
        p.rect(-0.98f, -0.96f, 0.98f, -0.9f, gilt);
        p.rect(-0.96f, -0.92f, -0.9f, 0.92f, gilt);
        p.rect(0.9f, -0.92f, 0.96f, 0.92f, gilt);
        paint_icon(p, ic, bg, gilt, ink, r);
        b.finish(&B.sign);
    }
}

const char *inn_sign_words(const World &w, int bi)
{
    if (bi < 0 || bi >= w.nbld) return 0;
    const Building &B = w.bld[bi];
    int ic = B.sign_icon & 0xff, bd = (B.sign_icon >> 8) & 0xff;
    if (ic <= IC_NONE || ic >= IC_COUNT || bd >= RV_COUNT(BOARDS)) return 0;
    static char buf[160];
    bool light = bd == RV_COUNT(BOARDS) - 1;
    rv_fmt(buf, sizeof buf, "%s, painted %son %s", IC_WORDS[ic], light ? "" : "in gilt and colours ", BOARDS[bd].name);
    return buf;
}
