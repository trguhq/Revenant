/* Revenant Risen: people. A Look becomes a jointed figure: body, head,
 * two arms bending at the elbow (upper arm and forearm), two legs, and up
 * to three parts for the clothes that must move on their own (a long
 * skirt, and the two skirts of a coat or the two panels of a tabard), each
 * built around its own joint; char_draw poses them with a little
 * procedural animation.
 *
 * The model stands with its feet at the origin, facing +z, its left hand
 * at +x. The body turns about the middle of the hips, the head about the
 * base of the neck, the arms about the middles of the shoulders (hanging
 * down -y), the forearms about the elbows and the legs about the hip
 * joints (reaching down to the ground).
 *
 * Where two parts meet, one runs on inside the other far enough that no
 * swing of the joint opens a gap: the arms end in round caps that turn in
 * place at the shoulders, the tops of the legs stay inside the seat of the
 * trousers, the neck inside the head and the collar, the skirt and the
 * bodice under a waistband or a cord. Garments are lofted with an even
 * number of faces, so the left and right sides match, and whatever is laid
 * on them (lapels, waistcoats, aprons, buttons) is cut to lie flat on their
 * faces.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_char.h"

namespace {

/* ---------------------------------------------------------------- names */

const char *const DRESS_NAMES[DR_COUNT] = {
    "frock_coat", "cassock", "fisher", "sailor", "dress", "mourning", "nightgown", "apron",
    "servant", "gentleman", "lady", "witch_robe", "monk_robe", "nun_habit", "knight",
    "child", "rags", "doctor", "keeper", "workman", "cloak"
};
const char *const HAT_NAMES[HAT_COUNT] = {
    "none", "top", "bowler", "cap", "bonnet", "veil", "witch", "hood", "souwester", "helm", "tricorn", "wimple"
};
const char *const HAIR_NAMES[HAIR_COUNT] = { "bald", "short", "parted", "long", "bun", "ringlets", "braid", "wild" };
const char *const BEARD_NAMES[BEARD_COUNT] = { "none", "moustache", "muttonchops", "full", "goatee" };

/* fair to olive, then brown to dark */
const u32 SKIN_TONES[] = {
    0xf2d8c6, 0xecc9b0, 0xe5bc9e, 0xdcad8a, 0xd09d78, 0xc49068, 0xb3835a,
    0x94643f, 0x74492d, 0x52331f
};
const int FAIR_TONES = 7;

/* ---------------------------------------------------------- the builder */

MB cb;
bool cb_ok;
int cb_detail = 2;
u32 rag_seed;

MB &builder()
{
    if (!cb_ok) { cb.init(&g_perm, 20000, 60000); cb_ok = true; }
    return cb;
}

Col hc(u32 rgb) { return hexcol(rgb, 1.0f); }

/* A horizontal ring of a lofted surface: half width rx, depth zf to the
 * front and zb to the back, centred at (cx, cz); ty raises the front and
 * lowers the back. */
struct Ring { float y, rx, zf, zb, cx, cz, ty; };

Ring rg(float y, float rx, float zf, float zb, float cx = 0, float cz = 0, float ty = 0)
{
    Ring r;
    r.y = y; r.rx = rx; r.zf = zf; r.zb = zb; r.cx = cx; r.cz = cz; r.ty = ty;
    return r;
}
Ring rgr(float y, float r, float cx = 0, float cz = 0) { return rg(y, r, r, r, cx, cz); }
Ring grow(Ring r, float d) { r.rx += d; r.zf += d; r.zb += d; return r; }
Ring rscale(Ring r, float k) { r.rx *= k; r.zf *= k; r.zb *= k; return r; }
/* the larger of two rings at the height of the first */
Ring rmax(Ring a, const Ring &b) { a.rx = rv_max(a.rx, b.rx); a.zf = rv_max(a.zf, b.zf); a.zb = rv_max(a.zb, b.zb); return a; }
Ring rlerp(const Ring &a, const Ring &b, float t)
{
    return rg(rv_lerp(a.y, b.y, t), rv_lerp(a.rx, b.rx, t), rv_lerp(a.zf, b.zf, t), rv_lerp(a.zb, b.zb, t),
              rv_lerp(a.cx, b.cx, t), rv_lerp(a.cz, b.cz, t), rv_lerp(a.ty, b.ty, t));
}

V3 ring_pt(const Ring &r, float u)
{
    float c = rv_cos(u), s = rv_sin(u);
    return v3(r.cx + r.rx * c, r.y + r.ty * s, r.cz + (s >= 0 ? r.zf : r.zb) * s);
}

/* an even number of faces keeps the left and right sides alike */
int esegs(const MB &b, int base)
{
    int k = b.segs(base);
    return k + (k & 1);
}
/* the angle of the first corner that puts a face, not a corner, at the front */
float face_ph(int sg) { return RV_PI * 0.5f - RV_PI / (float)sg; }
/* how far the corners of sg faces stand out from the middles of the faces */
float corner_k(int sg) { return 1.0f / rv_cos(RV_PI / (float)sg); }

enum { L_CAPBOT = 1, L_CAPTOP = 2, L_FLAT = 4 };

/* A surface through rings, bottom to top, over angles u0..u1 (a whole turn
 * unless given). rag tears the lowest edge; inner adds the inside in that
 * colour (for open coats, hoods, brims); rc colours each ring; dome lifts
 * the middles of the caps into a point. */
void loft(MB &b, const Ring *r, int n, int sg, int flags, float u0 = 0, float u1 = RV_TAU,
          float rag = 0, const Col *inner = 0, const Col *rc = 0, float dome = 0)
{
    enum { MR = 8, MS = 33 };
    if (n < 2) return;
    if (n > MR) n = MR;
    if (sg < 3) sg = 3;
    if (sg > MS - 1) sg = MS - 1;
    bool full = u1 - u0 > RV_TAU - 0.001f;
    V3 P[MR][MS], N[MR][MS];
    for (int j = 0; j < n; ++j)
        for (int i = 0; i <= sg; ++i) {
            float u = u0 + (u1 - u0) * (float)i / (float)sg;
            P[j][i] = ring_pt(r[j], u);
            if (j == 0 && rag > 0) {
                int k = full ? i % sg : i;
                float h = rv_hashf(rv_hash2((u32)k, rag_seed));
                P[j][i].y += rag * ((k & 1) ? 0.35f + 0.65f * h : 0.15f * h);
            }
        }
    for (int j = 0; j < n; ++j)
        for (int i = 0; i <= sg; ++i) {
            int ia, ib;
            if (full) { ia = i == 0 ? sg - 1 : i - 1; ib = i == sg ? 1 : i + 1; }
            else { ia = i > 0 ? i - 1 : i; ib = i < sg ? i + 1 : i; }
            int ja = j > 0 ? j - 1 : j, jb = j < n - 1 ? j + 1 : j;
            V3 nn = cross(P[jb][i] - P[ja][i], P[j][ib] - P[j][ia]);
            float l = len(nn);
            N[j][i] = l > 1e-9f ? nn * (1.0f / l) : v3(0, j == 0 ? -1.0f : 1.0f, 0);
        }
    Col c0 = b.c;
    for (int side = 0; side < (inner ? 2 : 1); ++side) {
        bool in = side == 1;
        if (flags & L_FLAT) {
            for (int j = 0; j < n - 1; ++j) {
                b.c = in ? *inner : rc ? rc[j] : c0;
                for (int i = 0; i < sg; ++i) {
                    if (!in) b.fquad(P[j][i], P[j + 1][i], P[j + 1][i + 1], P[j][i + 1]);
                    else b.fquad(P[j][i + 1], P[j + 1][i + 1], P[j + 1][i], P[j][i]);
                }
            }
        } else {
            b.reserve((sg + 1) * n, sg * (n - 1) * 6);
            int base = b.nv;
            for (int j = 0; j < n; ++j) {
                Col k = in ? *inner : rc ? rc[j] : c0;
                for (int i = 0; i <= sg; ++i) b.vert(P[j][i], in ? -N[j][i] : N[j][i], k);
            }
            for (int j = 0; j < n - 1; ++j)
                for (int i = 0; i < sg; ++i) {
                    int k = base + j * (sg + 1) + i;
                    if (!in) { b.tri(k, k + sg + 1, k + sg + 2); b.tri(k, k + sg + 2, k + 1); }
                    else { b.tri(k, k + sg + 2, k + sg + 1); b.tri(k, k + 1, k + sg + 2); }
                }
        }
    }
    b.c = c0;
    if (!full) return;
    for (int e = 0; e < 2; ++e) {
        if (!(flags & (e ? L_CAPTOP : L_CAPBOT))) continue;
        int j = e ? n - 1 : 0;
        V3 up = v3(0, e ? 1.0f : -1.0f, 0);
        Col k = rc ? rc[j] : c0;
        b.reserve(sg + 1, sg * 3);
        int cn = b.vert(v3(r[j].cx, r[j].y + up.y * dome, r[j].cz), up, k);
        for (int i = 0; i < sg; ++i) b.vert(P[j][i], dome > 0 ? norm(N[j][i] + up) : up, k);
        for (int i = 0; i < sg; ++i) {
            if (e) b.tri(cn, cn + 1 + (i + 1) % sg, cn + 1 + i);
            else b.tri(cn, cn + 1 + i, cn + 1 + (i + 1) % sg);
        }
    }
}

/* a whole ring of sg faces from its first corner at ph */
void lofts(MB &b, const Ring *r, int n, int sg, float ph, int flags = 0, float rag = 0, float dome = 0)
{
    loft(b, r, n, sg, flags, ph, ph + RV_TAU, rag, 0, 0, dome);
}

/* a flat lid on a ring, facing up or down, in its own colour */
void ring_cap(MB &b, const Ring &r, int sg, float ph, bool up, Col k)
{
    V3 n = v3(0, up ? 1.0f : -1.0f, 0);
    b.reserve(sg + 1, sg * 3);
    int cn = b.vert(v3(r.cx, r.y, r.cz), n, k);
    for (int i = 0; i < sg; ++i) b.vert(ring_pt(r, ph + RV_TAU * (float)i / (float)sg), n, k);
    for (int i = 0; i < sg; ++i) {
        if (up) b.tri(cn, cn + 1 + (i + 1) % sg, cn + 1 + i);
        else b.tri(cn, cn + 1 + i, cn + 1 + (i + 1) % sg);
    }
}

/* An ellipsoid about the origin, smooth, poles as single corners, from the
 * top down to latitude vmax (pi for the whole of it). u0 turns the first
 * meridian; rough wobbles the radius. */
void blob(MB &b, float rx, float ry, float rz, int sg, int rings, float vmax = RV_PI, float u0 = RV_PI / 2,
          float rough = 0)
{
    if (sg < 3) sg = 3;
    if (rings < 2) rings = 2;
    bool closed = vmax > RV_PI - 0.01f;
    int nr = closed ? rings - 1 : rings;
    b.reserve(2 + nr * sg, (2 * sg + 2 * sg * nr) * 3);
    int top = b.vert(v3(0, ry, 0), v3(0, 1, 0));
    for (int j = 1; j <= nr; ++j) {
        float v = vmax * (float)j / (float)rings, sv = rv_sin(v), cv = rv_cos(v);
        for (int i = 0; i < sg; ++i) {
            float u = u0 + RV_TAU * (float)i / (float)sg;
            V3 d = v3(rv_cos(u) * sv, cv, rv_sin(u) * sv);
            float k = 1.0f;
            if (rough > 0) k += rough * (rv_hashf(rv_hash3((u32)i, (u32)j, rag_seed)) * 2.0f - 1.0f);
            b.vert(v3(d.x * rx * k, d.y * ry * k, d.z * rz * k), norm(v3(d.x / rx, d.y / ry, d.z / rz)));
        }
    }
    int bot = closed ? b.vert(v3(0, -ry, 0), v3(0, -1, 0)) : -1;
    for (int i = 0; i < sg; ++i) b.tri(top, top + 1 + (i + 1) % sg, top + 1 + i);
    for (int j = 0; j < nr - 1; ++j) {
        int A = top + 1 + j * sg, B = A + sg;
        for (int i = 0; i < sg; ++i) {
            int i1 = (i + 1) % sg;
            b.tri(B + i, A + i, A + i1);
            b.tri(B + i, A + i1, B + i1);
        }
    }
    if (closed) {
        int L = top + 1 + (nr - 1) * sg;
        for (int i = 0; i < sg; ++i) b.tri(bot, L + i, L + (i + 1) % sg);
    }
}

bool same(const V3 &a, const V3 &b) { return a.x == b.x && a.y == b.y && a.z == b.z; }

/* Hair: the head's shape a little larger, on the head's own meridians (the
 * first at the front) and its own latitudes (hr rings from crown to chin),
 * so that no corner of the head pokes through it; its edge is at latitude
 * front over the brow, side over the ears and back at the nape (radians
 * down from the crown). */
void hair_cap(MB &b, float rx, float ry, float rz, int sg, int hr, float front, float side, float back, float rough)
{
    enum { MS = 24, MR = 6 };
    if (sg < 3) sg = 3;
    if (sg > MS) sg = MS;
    float top = rv_max(front, rv_max(side, back)), lat[MR];
    int nr = 0;
    for (int j = 1; j < hr && nr < MR - 1; ++j) {
        float v = RV_PI * (float)j / (float)hr;
        if (v < top - 0.02f) lat[nr++] = v;
    }
    lat[nr++] = RV_PI;   /* the edge */
    V3 P[MS * MR];
    b.reserve(1 + nr * sg, (sg + 2 * sg * (nr - 1)) * 3);
    int t0 = b.vert(v3(0, ry, 0), v3(0, 1, 0));
    for (int j = 0; j < nr; ++j)
        for (int i = 0; i < sg; ++i) {
            float u = RV_PI * 0.5f + RV_TAU * (float)i / (float)sg, fz = rv_sin(u);
            float rim = fz >= 0 ? rv_lerp(side, front, fz) : rv_lerp(side, back, -fz);
            float v = rv_min(lat[j], rim), sv = rv_sin(v), cv = rv_cos(v);
            V3 &p = P[j * sg + i];
            if (j > 0 && v <= rv_min(lat[j - 1], rim)) p = P[(j - 1) * sg + i];   /* the edge, again */
            else {
                float k = 1.0f;
                if (rough > 0) k += rough * (rv_hashf(rv_hash3((u32)i, (u32)j, rag_seed)) * 2.0f - 1.0f);
                p = v3(rv_cos(u) * sv * rx * k, cv * ry * k, fz * sv * rz * k);
            }
            V3 d = v3(rv_cos(u) * sv, cv, fz * sv);
            b.vert(p, norm(v3(d.x / rx, d.y / ry, d.z / rz)));
        }
    for (int i = 0; i < sg; ++i) b.tri(t0, t0 + 1 + (i + 1) % sg, t0 + 1 + i);
    /* the edge slants, so the quads are skewed: split each along its
     * shorter diagonal, and leave out what has closed up at the edge */
    for (int j = 0; j < nr - 1; ++j) {
        int A = t0 + 1 + j * sg, B = A + sg;
        const V3 *pa = P + j * sg, *pb = pa + sg;
        for (int i = 0; i < sg; ++i) {
            int i1 = (i + 1) % sg;
            bool s0 = same(pa[i], pb[i]), s1 = same(pa[i1], pb[i1]);
            if (s0 && s1) continue;
            V3 d0 = pb[i] - pa[i1], d1 = pa[i] - pb[i1];
            if (dot(d0, d0) <= dot(d1, d1)) {
                if (!s0) b.tri(B + i, A + i, A + i1);
                if (!s1) b.tri(B + i, A + i1, B + i1);
            } else {
                if (!s1) b.tri(A + i, A + i1, B + i1);
                if (!s0) b.tri(A + i, B + i1, B + i);
            }
        }
    }
}

/* a flat oval at height y, facing up or down */
void oval(MB &b, float y, float rx, float rz, int sg, bool up, float cz = 0)
{
    V3 n = v3(0, up ? 1.0f : -1.0f, 0);
    b.reserve(sg + 1, sg * 3);
    int cn = b.vert(v3(0, y, cz), n);
    for (int i = 0; i < sg; ++i) {
        float u = RV_TAU * (float)i / (float)sg;
        b.vert(v3(rv_cos(u) * rx, y, cz + rv_sin(u) * rz), n);
    }
    for (int i = 0; i < sg; ++i) {
        if (up) b.tri(cn, cn + 1 + (i + 1) % sg, cn + 1 + i);
        else b.tri(cn, cn + 1 + i, cn + 1 + (i + 1) % sg);
    }
}

/* ------------------------------------------- things laid on a surface */

Ring ring_at(const Ring *r, int n, float y)
{
    if (y <= r[0].y) { Ring q = r[0]; q.y = y; return q; }
    for (int j = 0; j < n - 1; ++j)
        if (y <= r[j + 1].y) return rlerp(r[j], r[j + 1], (y - r[j].y) / (r[j + 1].y - r[j].y + 1e-6f));
    Ring q = r[n - 1];
    q.y = y;
    return q;
}

/* A lofted surface as it was built (all the way round, sg faces, its first
 * corner at ph), so that what is laid on it can follow its faces. */
struct Surf { const Ring *r; int n, sg; float ph; };

Surf surf(const Ring *r, int n, int sg, float ph)
{
    Surf s;
    s.r = r; s.n = n; s.sg = sg; s.ph = ph;
    return s;
}

/* corner k of the surface's ring at height y */
V3 surf_corner(const Surf &s, int k, float y)
{
    V3 p = ring_pt(ring_at(s.r, s.n, y), s.ph + RV_TAU * (float)k / (float)s.sg);
    p.y = y;
    return p;
}

/* keep the part of a polygon (x, y pairs) where a x + b y + c >= 0 */
int clip_half(float *p, int n, float a, float b, float c)
{
    enum { MP = 24 };
    float o[MP * 2];
    int m = 0;
    for (int i = 0; i < n && m < MP - 1; ++i) {
        int j = (i + 1) % n;
        float xi = p[i * 2], yi = p[i * 2 + 1], xj = p[j * 2], yj = p[j * 2 + 1];
        float di = a * xi + b * yi + c, dj = a * xj + b * yj + c;
        if (di >= 0) { o[m * 2] = xi; o[m * 2 + 1] = yi; ++m; }
        if ((di >= 0) != (dj >= 0) && m < MP) {
            float t = di / (di - dj);
            o[m * 2] = xi + (xj - xi) * t;
            o[m * 2 + 1] = yi + (yj - yi) * t;
            ++m;
        }
    }
    for (int i = 0; i < m * 2; ++i) p[i] = o[i];
    return m;
}

/* A convex polygon (x, y pairs, counter-clockwise as the viewer sees it,
 * x to the viewer's right, so mirrored on the back) laid on a surface off
 * above it, cut where the surface bends so that it lies flat on every face
 * and neither floats nor sinks. */
void decal(MB &b, const Surf &s, const float *xy, int np, bool back, float off)
{
    enum { MP = 24 };
    if (np < 3 || np > 8) return;
    float y0 = xy[1], y1 = xy[1];
    for (int i = 1; i < np; ++i) { y0 = rv_min(y0, xy[i * 2 + 1]); y1 = rv_max(y1, xy[i * 2 + 1]); }
    float ys[12];
    int ny = 0;
    ys[ny++] = y0;
    for (int j = 0; j < s.n && ny < 10; ++j)
        if (s.r[j].y > y0 + 1e-4f && s.r[j].y < y1 - 1e-4f) ys[ny++] = s.r[j].y;
    ys[ny++] = y1;
    float sd = back ? -1.0f : 1.0f;
    for (int bd = 0; bd + 1 < ny; ++bd) {
        float ya = ys[bd], yb = ys[bd + 1];
        if (yb - ya < 1e-5f) continue;
        float cz = ring_at(s.r, s.n, (ya + yb) * 0.5f).cz;
        for (int k = 0; k < s.sg; ++k) {
            V3 a0 = surf_corner(s, k, ya), a1 = surf_corner(s, k + 1, ya);
            V3 b0 = surf_corner(s, k, yb), b1 = surf_corner(s, k + 1, yb);
            if (((a0.z + a1.z + b0.z + b1.z) * 0.25f - cz) * sd <= 0) continue;
            /* the face's edges in the viewer's x, left and right */
            float la = sd * a0.x, lb = sd * b0.x, ra = sd * a1.x, rb = sd * b1.x;
            if (la + lb > ra + rb) { float t = la; la = ra; ra = t; t = lb; lb = rb; rb = t; }
            float p[MP * 2];
            for (int i = 0; i < np * 2; ++i) p[i] = xy[i];
            int m = np;
            m = clip_half(p, m, 0, 1, -ya);
            m = clip_half(p, m, 0, -1, yb);
            float kl = (lb - la) / (yb - ya), kr = (rb - ra) / (yb - ya);
            m = clip_half(p, m, 1, -kl, kl * ya - la);
            m = clip_half(p, m, -1, kr, ra - kr * ya);
            if (m < 3) continue;
            b.reserve(m, (m - 2) * 3);
            int base = b.nv;
            for (int i = 0; i < m; ++i) {
                float x = sd * p[i * 2], y = p[i * 2 + 1];
                V3 c0 = surf_corner(s, k, y), c1 = surf_corner(s, k + 1, y);
                float dx = c1.x - c0.x;
                float t = rv_fabs(dx) > 1e-6f ? rv_clampf((x - c0.x) / dx, 0, 1) : 0.5f;
                V3 up = (b0 + (b1 - b0) * t) - (a0 + (a1 - a0) * t);
                V3 nn = norm(cross(up, c1 - c0));
                b.vert(c0 + (c1 - c0) * t + nn * off, nn);
            }
            for (int i = 1; i + 1 < m; ++i) b.tri(base, base + i, base + i + 1);
        }
    }
}

/* a V from the top edge (half width hw at ytop) down to a point at ybot */
void vee(MB &b, const Surf &s, float hw, float ytop, float ybot, bool back, float off, float cx = 0)
{
    float p[6] = { cx - hw, ytop, cx, ybot, cx + hw, ytop };
    decal(b, s, p, 3, back, off);
}

/* a trapezoid from the bottom edge (xb0..xb1 at y0) to the top (xt0..xt1 at y1) */
void panel(MB &b, const Surf &s, float xb0, float xb1, float y0, float xt0, float xt1, float y1, bool back, float off)
{
    float p[8] = { xb0, y0, xb1, y0, xt1, y1, xt0, y1 };
    decal(b, s, p, 4, back, off);
}

/* a small square button or stud at (x, y) */
void stud(MB &b, const Surf &s, float x, float y, float r, bool back, float off)
{
    float p[8] = { x, y - r, x + r, y, x, y + r, x - r, y };
    decal(b, s, p, 4, back, off);
}

/* a band round a surface (a belt, a waistband), out from it at the bottom
 * and at the top */
void band(MB &b, const Surf &s, float y0, float y1, float out0, float out1)
{
    Ring q[2] = { grow(ring_at(s.r, s.n, y0), out0), grow(ring_at(s.r, s.n, y1), out1) };
    q[0].y = y0;
    q[1].y = y1;
    lofts(b, q, 2, s.sg, s.ph);
}

/* the depth of a surface's front (or back) at x, height y */
float surf_z(const Surf &s, float x, float y, bool back)
{
    float best = back ? 1e9f : -1e9f;
    for (int k = 0; k < s.sg; ++k) {
        V3 c0 = surf_corner(s, k, y), c1 = surf_corner(s, k + 1, y);
        float lo = rv_min(c0.x, c1.x), hi = rv_max(c0.x, c1.x);
        if (x < lo || x > hi || hi - lo < 1e-6f) continue;
        float z = rv_lerp(c0.z, c1.z, (x - c0.x) / (c1.x - c0.x));
        best = back ? rv_min(best, z) : rv_max(best, z);
    }
    return best;
}

/* ------------------------------------------------------------- figures */

enum { SK_NONE, SK_BELL, SK_ROBE, SK_GOWN, SK_SHORT };
enum { CT_NONE, CT_FROCK, CT_TAILS, CT_CLOAK, CT_TABARD, CT_JACKET, CT_APRON };
enum { SL_PLAIN, SL_PUFF, SL_WIDE, SL_RAGGED };
enum { FT_BOOT, FT_TALL, FT_SHOE, FT_BARE, FT_METAL, FT_GAITER };
enum { LW_TROUSERS, LW_BREECHES, LW_SHORTS, LW_FLARED, LW_SKIRTED };

/* Everything the parts are built from: proportions and what is worn. */
struct Fig {
    int dress, hat, hair, beard;
    bool woman, child, huge, creature, specs, narrow, straw;
    float H, s, ws;
    /* hip_y, neck_y, sh_y from the ground; the *_l heights in the body's space (from the hip joints) */
    float hip_y, neck_y, sh_y, hip_x, sh_x, knee_l, waist_l, chest_l, sh_l, neck_l, neck_len, neck_r;
    float head_rx, head_ry, head_rz, head_cy;   /* head_cy: its centre above the neck's base */
    float w_rx, w_zf, w_zb, c_rx, c_zf, c_zb, s_rx, s_zf, s_zb, h_rx, h_zf, h_zb, n_rx;
    float arm_r, rc, ua, fa, bend;              /* rc: the round cap of the sleeve at the shoulder */
    float thigh_r, knee_r, ankle_r, foot_l, foot_w, foot_h;
    int sk, ct, sl, ft, lw;
    float hem, rag, coat_hem;
    bool vest, shirtv, cravat, bow, collar, wcollar, shawl, apron, belt, rope, cross, bib, sailor, kerchief,
         front, pauldron, tab, brooch, lapels, sash, buttons, mantle;
    Col skin, hair_c, eye, torso, pelvis, skirt, coat, lining, vest_c, shirt, tie, sleeve, hand, leg, stock,
        boot, shaft, neck, shawl_c, apron_c, belt_c, hat_c, hat2_c, kerchief_c, metal, cuff, lapel_c;
    int tsg;          /* the faces of the torso and the seat, and the angle of their first corner */
    float tph;
    Ring tr[8];       /* the torso */
    int ntr;
    Ring pr[4];       /* the seat of the trousers */
    int npr;
    Ring skr[8];      /* the skirt, in the body's space */
    int nskr, ssg;
    float sph, sk_y;  /* sk_y: the skirt's pivot, at its top */
    Ring fr[4];       /* the skirts of a coat, or a tabard's panels */
    int nfr, fsg;
    float fl_y, fu0, fu1, fgap;   /* fl_y: their pivot; fu0..fu1 the angles of the left (or front) one */
    Ring nk[2];       /* the neck */
    Ring cr[5];       /* a cloak */
    float band0, band1;           /* the waistband, if any */
    float top;        /* the highest point, in the head's space */
    V3 mouth;         /* the middle of the lips, out from the face or the beard, in the head's space */
};

bool is_light(u32 c) { return ((c >> 16) & 255) + ((c >> 8) & 255) + (c & 255) > 330; }

void fig_setup(Fig &f, const Look &lk)
{
    rv_memset(&f, 0, sizeof f);
    f.dress = lk.dress < DR_COUNT ? (int)lk.dress : (int)DR_FROCK_COAT;
    f.hat = lk.hat < HAT_COUNT ? (int)lk.hat : (int)HAT_NONE;
    f.hair = lk.hair < HAIR_COUNT ? (int)lk.hair : (int)HAIR_SHORT;
    f.beard = lk.beard < BEARD_COUNT ? (int)lk.beard : (int)BEARD_NONE;
    f.specs = lk.spectacles != 0;
    f.woman = lk.sex == 1;
    f.child = f.dress == DR_CHILD || lk.age < 14;
    /* a man in a woman's dress: mourning is a black frock coat, a lady's
     * gown his evening tails; a veil or a wimple on him is a top hat or a
     * hood, and he goes without a bonnet */
    if (!f.woman && !f.child) {
        if (f.dress == DR_DRESS || f.dress == DR_MOURNING) f.dress = DR_FROCK_COAT;
        else if (f.dress == DR_LADY) f.dress = DR_GENTLEMAN;
        if (f.hat == HAT_VEIL) f.hat = HAT_TOP;
        else if (f.hat == HAT_WIMPLE) f.hat = HAT_HOOD;
        else if (f.hat == HAT_BONNET) f.hat = HAT_NONE;
    }
    f.huge = lk.build >= 3;
    f.creature = f.huge && ((lk.skin >> 8) & 255) >= ((lk.skin >> 16) & 255);
    rag_seed = rv_hash3(lk.main_col, lk.trim_col ^ lk.skin, lk.lower_col + lk.age);
    u32 h = rag_seed;

    f.H = rv_clampf(lk.height > 0.1f ? lk.height : 1.72f, 0.8f, 2.5f);
    f.s = f.H / 1.75f;
    static const float BW[4] = { 0.9f, 1.0f, 1.13f, 1.3f };
    float bw = BW[lk.build < 4 ? lk.build : 3];
    f.ws = rv_pow(f.s, 0.85f) * bw * (f.child ? 1.06f : 1.0f);
    float s = f.s, w = f.ws;

    float hh = 0.232f * rv_pow(f.s, 0.45f) * (f.woman ? 0.96f : 1.0f) * (f.huge ? 1.08f : 1.0f);
    f.head_ry = hh * 0.5f;
    f.head_rx = f.head_ry * (f.creature ? 0.86f : 0.76f);
    f.head_rz = f.head_ry * 0.88f;
    f.neck_len = (f.child ? 0.035f : 0.05f) * s;
    f.head_cy = f.neck_len + f.head_ry * 0.92f;
    f.neck_y = f.H - f.neck_len - f.head_ry * 1.92f;
    f.hip_y = f.H * (f.child ? 0.47f : 0.5f);
    f.knee_l = -0.44f * f.hip_y;
    f.waist_l = (f.woman && !f.child ? 0.2f : 0.16f) * s;
    f.neck_l = f.neck_y - f.hip_y;
    f.chest_l = f.neck_l - 0.175f * s;

    if (f.woman && !f.child) {
        f.w_rx = 0.112f * w; f.w_zf = 0.082f * w; f.w_zb = 0.08f * w;
        f.c_rx = 0.148f * w; f.c_zf = 0.118f * w; f.c_zb = 0.09f * w;
        f.s_rx = 0.172f * w; f.s_zf = 0.074f * w; f.s_zb = 0.08f * w;
        f.h_rx = 0.165f * w; f.h_zf = 0.115f * w; f.h_zb = 0.13f * w;
        f.n_rx = 0.05f * w;
    } else {
        f.w_rx = 0.145f * w; f.w_zf = 0.1f * w; f.w_zb = 0.095f * w;
        f.c_rx = 0.165f * w; f.c_zf = 0.112f * w; f.c_zb = 0.105f * w;
        f.s_rx = 0.195f * w; f.s_zf = 0.085f * w; f.s_zb = 0.09f * w;
        f.h_rx = 0.152f * w; f.h_zf = 0.1f * w; f.h_zb = 0.108f * w;
        f.n_rx = 0.058f * w;
    }
    if (lk.build == 2) { f.w_rx *= 1.1f; f.w_zf *= 1.45f; f.c_zf *= 1.15f; f.h_zf *= 1.15f; }
    if (f.huge) { f.s_rx *= 1.12f; f.c_rx *= 1.06f; f.s_zb *= 1.3f; f.c_zb *= 1.15f; }
    if (f.child) { f.w_rx = f.c_rx * 0.94f; f.w_zf = f.c_zf * 0.96f; }
    f.sh_x = f.s_rx * 0.93f;
    f.hip_x = (f.woman ? 0.08f : 0.086f) * w;
    f.arm_r = (f.woman ? 0.039f : 0.046f) * w;
    f.thigh_r = (f.woman ? 0.07f : 0.074f) * w;
    f.knee_r = (f.woman ? 0.05f : 0.056f) * w;
    f.ankle_r = (f.woman ? 0.042f : 0.048f) * w;
    f.foot_l = 0.25f * s;
    f.foot_w = (f.woman ? 0.08f : 0.095f) * w;
    f.foot_h = 0.075f * s;
    f.neck_r = (f.woman ? 0.036f : 0.043f) * w;
    if (f.dress == DR_KNIGHT) {
        f.arm_r *= 1.25f; f.thigh_r *= 1.15f; f.knee_r *= 1.2f; f.ankle_r *= 1.2f;
        f.c_rx *= 1.06f; f.c_zf *= 1.1f; f.w_rx *= 1.06f; f.w_zf *= 1.08f;
    }
    /* the arm hangs from the middle of the round cap of its sleeve, which
     * stands a little proud of the line of the shoulder */
    f.rc = f.arm_r * 1.13f;
    f.sh_y = f.neck_y - 0.03f * s - 0.72f * f.rc;
    f.sh_l = f.sh_y - f.hip_y;
    float al = f.sh_y - (f.child ? 0.5f : 0.485f) * f.H;
    f.bend = 0.24f;
    f.ua = al * 0.54f;
    f.fa = al * 0.46f / rv_cos(f.bend);

    /* colours */
    f.skin = hc(lk.skin);
    f.hair_c = hc(lk.hair_col);
    f.eye = colmix(hc(lk.eye_col), col(0.05f, 0.04f, 0.04f), 0.65f);
    Col mc = hc(lk.main_col), tc = hc(lk.trim_col), lc = hc(lk.lower_col);
    f.torso = mc; f.coat = mc; f.skirt = mc; f.sleeve = mc;
    f.lining = colscale(mc, 0.45f);
    f.lapel_c = colmix(colscale(mc, 1.3f), hc(0x60605c), 0.12f);
    f.vest_c = tc;
    f.pelvis = lc; f.leg = lc;
    f.shirt = hc(0xe6e1d4);
    f.tie = hc(0x18181a);
    f.hand = f.skin; f.neck = f.skin;
    f.boot = hc(0x1e1915);
    f.shaft = f.boot;
    f.stock = hc(0x26262a);
    f.belt_c = hc(0x2e2016);
    f.metal = hc(0x9aa0a6);
    f.shawl_c = tc; f.apron_c = tc;
    f.kerchief_c = hc(0x7a2420);
    f.sk = SK_NONE; f.ct = CT_NONE; f.sl = SL_PLAIN; f.ft = FT_BOOT; f.lw = LW_TROUSERS;
    f.hem = f.waist_l;
    f.coat_hem = -0.42f * s;

    switch (f.dress) {
    default:
    case DR_FROCK_COAT:
    case DR_DOCTOR:
        f.ct = CT_FROCK; f.vest = true; f.shirtv = true; f.cravat = true; f.collar = true; f.lapels = true;
        f.buttons = true;
        if (f.dress == DR_FROCK_COAT && (h & 8)) f.tie = colscale(tc, 0.6f);
        break;
    case DR_GENTLEMAN:
        f.ct = CT_TAILS; f.vest = true; f.shirtv = true; f.collar = true; f.bow = true; f.lapels = true;
        f.tie = (h & 2) ? hc(0xe8e4da) : hc(0x141416);
        f.lapel_c = colmix(mc, hc(0x8a8a90), 0.16f);
        f.coat_hem = -0.46f * s;
        break;
    case DR_SERVANT:
        if (f.woman) {
            f.sk = SK_BELL; f.apron = true; f.wcollar = true; f.neck = mc; f.ft = FT_SHOE; f.lw = LW_SKIRTED;
            f.cuff = f.shirt;
        } else {
            f.ct = CT_TAILS; f.vest = true; f.shirtv = true; f.collar = true; f.bow = true; f.lapels = true;
            f.coat_hem = -0.4f * s;
        }
        break;
    case DR_FISHER:
        /* a jersey to the hips, its neck rolled */
        f.hem = -0.07f * s; f.neck = mc; f.ft = FT_TALL;
        f.shaft = (h & 1) ? hc(0x1c1a18) : hc(0x3a2c20);
        break;
    case DR_SAILOR:
        f.hem = -0.06f * s; f.sailor = true; f.shirtv = true; f.kerchief = true; f.kerchief_c = hc(0x141416);
        f.lw = LW_FLARED; f.ft = FT_SHOE;
        break;
    case DR_WORKMAN:
        /* his shirt sleeves and a waistcoat */
        f.sleeve = tc; f.shirt = tc; f.shirtv = true; f.kerchief = (h & 3) != 0; f.buttons = true;
        f.kerchief_c = (h & 4) ? hc(0x7a2420) : hc(0x2a3a6a);
        f.boot = hc(0x3a2a1c); f.belt = (h & 16) != 0;
        break;
    case DR_KEEPER:
        /* a belted tweed jacket over breeches and gaiters */
        f.ct = CT_JACKET; f.belt = true; f.belt_c = colscale(mc, 0.7f); f.shirtv = true; f.cravat = true;
        f.collar = true; f.lapels = true; f.lapel_c = colscale(mc, 0.85f); f.coat_hem = -0.2f * s;
        f.tie = hc(0x3a2a20); f.lw = LW_BREECHES; f.ft = FT_GAITER; f.shaft = tc; f.boot = hc(0x2e2218);
        break;
    case DR_CASSOCK:
        f.sk = SK_ROBE; f.neck = mc; f.tab = true; f.lw = LW_SKIRTED; f.ft = FT_SHOE; f.buttons = true;
        f.sash = true; f.belt_c = colscale(mc, 1.6f);
        break;
    case DR_MONK_ROBE:
        f.sk = SK_ROBE; f.rope = true; f.belt_c = tc; f.sl = SL_WIDE; f.ft = FT_BARE; f.lw = LW_SKIRTED;
        break;
    case DR_NUN_HABIT:
        f.sk = SK_ROBE; f.bib = true; f.sl = SL_WIDE; f.neck = mc; f.ft = FT_SHOE; f.lw = LW_SKIRTED;
        f.belt = true; f.belt_c = colscale(mc, 0.7f);
        break;
    case DR_WITCH_ROBE:
        f.sk = SK_ROBE; f.rag = 0.1f * s; f.shawl = true; f.sl = SL_RAGGED; f.lw = LW_SKIRTED;
        f.rope = true; f.belt_c = colscale(tc, 0.7f);
        f.ft = (h & 1) ? FT_BARE : FT_SHOE;
        break;
    case DR_KNIGHT:
        /* a surcoat over mail */
        f.ct = CT_TABARD; f.cross = true; f.belt = true; f.belt_c = hc(0x3a2818); f.torso = lc;
        f.sleeve = lc; f.pelvis = lc; f.pauldron = true; f.hand = f.metal; f.ft = FT_METAL; f.coat_hem = -0.3f * s;
        break;
    case DR_CHILD:
        if (f.woman) {
            f.sk = SK_SHORT; f.apron = true; f.wcollar = true; f.ft = FT_SHOE; f.sash = true;
            f.lw = LW_SHORTS; f.stock = lc; f.leg = lc;
        } else {
            f.hem = -0.04f * s; f.lw = LW_SHORTS; f.ft = FT_SHOE; f.wcollar = true; f.buttons = true;
            f.stock = (h & 2) ? hc(0x2a2a2e) : hc(0x5a5650);
        }
        break;
    case DR_RAGS:
        f.rag = 0.09f * s; f.sl = SL_RAGGED; f.ft = (h & 1) ? FT_BARE : FT_BOOT; f.boot = hc(0x3a2c20);
        if (f.woman) { f.sk = SK_BELL; f.shawl = true; f.lw = LW_SKIRTED; f.rope = true; f.belt_c = colscale(tc, 0.6f); }
        else f.hem = -0.08f * s;
        break;
    case DR_CLOAK:
        f.ct = CT_CLOAK; f.lining = tc; f.torso = colscale(tc, 0.8f); f.shirtv = true; f.cravat = true;
        f.tie = hc(0xe6e1d4); f.collar = true; f.lw = LW_BREECHES; f.ft = FT_TALL; f.lapels = true;
        f.lapel_c = colscale(tc, 0.62f); f.vest = true; f.vest_c = colscale(tc, 0.55f);
        f.shaft = (h & 1) ? hc(0x1c1814) : hc(0x3e2a1a); f.coat_hem = -0.5f * s;
        break;
    case DR_DRESS:
        f.sk = SK_BELL; f.ft = FT_SHOE; f.lw = LW_SKIRTED; f.shawl = (h & 1) != 0; f.wcollar = !f.shawl && (h & 4);
        f.brooch = !f.wcollar && !f.shawl; f.buttons = !f.shawl;
        if (!f.shawl && (h & 2)) f.neck = mc;
        break;
    case DR_LADY:
        f.sk = SK_BELL; f.ft = FT_SHOE; f.lw = LW_SKIRTED; f.sl = SL_PUFF; f.front = true; f.neck = mc;
        f.hand = (h & 2) ? hc(0xddd5c4) : colscale(tc, 0.9f); f.brooch = true; f.sash = true; f.belt_c = tc;
        break;
    case DR_MOURNING:
        f.sk = SK_BELL; f.ft = FT_SHOE; f.lw = LW_SKIRTED; f.neck = mc; f.shawl = (h & 1) != 0;
        f.shawl_c = colscale(mc, 1.3f); f.hand = hc(0x141416); f.buttons = !f.shawl;
        break;
    case DR_NIGHTGOWN:
        f.sk = SK_GOWN; f.ft = FT_BARE; f.lw = LW_SKIRTED; f.sash = true; f.belt_c = colscale(mc, 0.92f);
        break;
    case DR_APRON:
        if (!f.woman) {
            /* shirt sleeves, a waistcoat, a long apron over his trousers */
            f.ct = CT_APRON; f.apron = true; f.sleeve = f.shirt; f.shirtv = true; f.kerchief = (h & 1) != 0;
            f.boot = hc(0x3a2a1c); f.coat_hem = -0.36f * s;
            break;
        }
        f.sk = SK_BELL; f.apron = true; f.shawl = (h & 2) != 0; f.shawl_c = lc;
        f.ft = FT_SHOE; f.lw = LW_SKIRTED; f.wcollar = !f.shawl;
        break;
    }
    /* a woman in a man's clothes keeps his coat and waistcoat over a skirt */
    if (f.woman && !f.child && f.sk == SK_NONE && f.dress != DR_KNIGHT) {
        f.narrow = true;
        if (f.ct == CT_CLOAK) { f.sk = SK_ROBE; f.skirt = f.torso; f.brooch = true; }
        else { f.sk = SK_BELL; f.skirt = (f.ct == CT_FROCK || f.ct == CT_TAILS) ? mc : lc; }
        if (f.ct == CT_FROCK || f.ct == CT_TAILS || f.ct == CT_JACKET || f.ct == CT_APRON) f.ct = CT_NONE;
        f.hem = f.waist_l; f.lw = LW_SKIRTED; f.cravat = false; f.bow = false;
        if (f.ft == FT_TALL || f.ft == FT_GAITER) f.ft = FT_BOOT;
    }
    if (f.lw == LW_SKIRTED) f.leg = f.skirt;
    if (f.sk != SK_NONE && !f.belt && !f.rope) f.sash = true;
    if (f.sash && !f.belt && !f.rope && f.dress != DR_LADY && f.dress != DR_NIGHTGOWN && f.dress != DR_CASSOCK)
        f.belt_c = colscale(f.skirt, 0.72f);
    if (f.ft == FT_BARE) f.boot = f.skin;
    if (f.ft == FT_METAL) f.boot = f.metal;
    if (!f.cuff.a) f.cuff = (f.ct == CT_FROCK || f.ct == CT_TAILS || f.ct == CT_CLOAK || f.ct == CT_JACKET) ? f.shirt
                            : colscale(f.sleeve, 0.55f);

    /* hats */
    f.hat_c = hc(0x161618);
    f.hat2_c = colscale(f.hat_c, 0.6f);
    switch (f.hat) {
    case HAT_TOP: f.hat_c = is_light(lk.main_col) ? hc(0x5a5650) : hc(0x161618); break;
    case HAT_BOWLER: f.hat_c = (h & 4) ? hc(0x3a2a1e) : hc(0x1a1a1c); break;
    case HAT_CAP:
        if (f.dress == DR_SAILOR) f.hat_c = (h & 8) ? hc(0x1a2236) : hc(0xdedad0);
        else if (f.woman) f.hat_c = hc(0xe8e4da);
        else f.hat_c = colmix(lc, hc(0x5a5040), 0.6f);
        break;
    case HAT_BONNET:
        if (f.dress == DR_MOURNING) f.hat_c = hc(0x161618);
        else {
            /* straw, with a ribbon, unless it would vanish against fair hair */
            f.straw = (h & 32) != 0 && !is_light(lk.hair_col);
            f.hat_c = f.straw ? hc(0xc4aa70) : colscale(mc, 1.1f);
        }
        f.hat2_c = f.dress == DR_MOURNING ? hc(0x26262a) : tc;
        break;
    case HAT_VEIL:
        f.hat_c = f.dress == DR_NIGHTGOWN ? hc(0xe0ddd5) : hc(0x131315);
        f.hat2_c = colscale(f.hat_c, 0.55f);
        break;
    case HAT_WITCH: f.hat_c = colscale(mc, 0.75f); break;
    case HAT_HOOD: f.hat_c = mc; f.hat2_c = colscale(mc, 0.3f); break;
    case HAT_SOUWESTER:
        f.hat_c = f.dress == DR_FISHER ? tc : hc(0xb0903a);
        f.hat2_c = colscale(f.hat_c, 0.6f);
        break;
    case HAT_HELM: f.hat_c = f.metal; break;
    case HAT_TRICORN: f.hat_c = hc(0x1a1816); f.hat2_c = hc(0xa8884a); break;
    case HAT_WIMPLE: f.hat_c = f.dress == DR_NUN_HABIT ? mc : hc(0x141416); f.hat2_c = hc(0xebe8e2); break;
    default: break;
    }
    /* what falls from a hood, a veil or a wimple onto the shoulders is
     * part of the body, so that it stays put when the head turns */
    f.mantle = f.hat == HAT_HOOD || f.hat == HAT_VEIL || f.hat == HAT_WIMPLE;
}


/* ------------------------------------------------------------- the body */

/* the seat of the trousers, wide and deep enough to hold the tops of the
 * legs however they swing */
void seat_rings(Fig &f)
{
    float s = f.s, w = f.ws, ck = corner_k(f.tsg), t = f.thigh_r;
    f.pr[0] = rg(-0.085f * s, (f.hip_x + t * 0.86f) * ck, t * 1.1f * ck, t * 1.25f * ck);
    f.pr[1] = rg(0, (f.hip_x + t + 0.008f * w) * ck, rv_max(f.h_zf, (t + 0.012f * w) * ck),
                 rv_max(f.h_zb, (t + 0.02f * w) * ck));
    f.pr[2] = rg(f.waist_l + 0.03f * s, f.w_rx * 0.94f, f.w_zf * 0.94f, f.w_zb * 0.94f);
    f.npr = 3;
}

/* the torso, from its hem to the neck; the shoulders end inside the caps
 * of the sleeves */
void torso_rings(Fig &f, int detail)
{
    float s = f.s, w = f.ws, rc = f.rc;
    Ring *r = f.tr;
    int n = 0;
    if (f.sk == SK_GOWN) {
        /* a nightgown's bodice ends under the bust */
        r[n++] = rg(f.chest_l - 0.06f * s, f.c_rx * 0.95f, f.c_zf * 0.84f, f.c_zb * 0.95f);
    } else if (f.hem < f.waist_l - 0.03f * s) {
        /* a jacket or a jersey, down over the seat */
        Ring hp = f.npr ? grow(f.pr[1], 0.014f * w) : rg(0, f.h_rx, f.h_zf, f.h_zb);
        if (f.hem < -0.02f * s) {
            Ring hm = hp;
            hm.y = f.hem; hm.rx += 0.016f * w; hm.zf += 0.035f * w; hm.zb += 0.03f * w;
            r[n++] = hm;
        } else hp.y = f.hem;
        r[n++] = hp;
        if (f.dress != DR_FISHER && f.dress != DR_SAILOR && f.dress != DR_RAGS)
            r[n++] = rmax(rg(f.waist_l, f.w_rx, f.w_zf, f.w_zb), grow(ring_at(f.pr, f.npr, f.waist_l), 0.01f * w));
    } else {
        /* a bodice, a waistcoat or a coat: a little past the waist, over
         * the top of the skirt or the trousers */
        Ring bt = rg(f.waist_l - 0.03f * s, f.w_rx, f.w_zf, f.w_zb);
        if (f.npr) bt = rmax(bt, grow(ring_at(f.pr, f.npr, bt.y), 0.006f * w));
        r[n++] = bt;
    }
    /* the chest (a woman's bust, at any but the coarsest detail) */
    if (detail > 1 || (detail > 0 && f.woman && !f.child)) r[n++] = rg(f.chest_l, f.c_rx, f.c_zf, f.c_zb);
    r[n++] = rg(f.sh_l, f.sh_x + 0.3f * rc, f.s_zf, f.s_zb);
    r[n++] = rg(f.sh_l + 0.7f * rc, f.sh_x - 0.28f * rc, f.s_zf * 0.8f, f.s_zb * 0.86f);
    r[n++] = rg(f.neck_l + 0.012f * s, f.n_rx * 1.12f, f.n_rx * 1.05f, f.n_rx * 1.12f);
    f.ntr = n;
}

/* The skirt hangs from inside the bodice; a waistband hides where they
 * meet. Its rings are in the body's space; it turns about its top. */
void skirt_rings(Fig &f, int detail)
{
    f.nskr = 0;
    if (f.sk == SK_NONE) return;
    float s = f.s, w = f.ws;
    Ring bt = f.tr[0];
    Ring *r = f.skr;
    int m = 0;
    float hem = -f.hip_y + 0.025f * s;
    Ring top = rscale(bt, 0.86f);
    top.y = bt.y + 0.01f * s;
    f.band0 = bt.y - 0.012f * s;
    f.band1 = bt.y + 0.022f * s;
    switch (f.sk) {
    case SK_BELL: {
        float k = f.dress == DR_LADY ? 1.08f : (f.narrow || f.dress == DR_SERVANT || f.dress == DR_APRON || f.dress == DR_RAGS) ? 0.92f : 1.0f;
        float bu = f.dress == DR_LADY ? 1.0f : 0.0f;
        r[m++] = rg(hem, 0.33f * w * k, 0.31f * w * k, (0.33f + 0.05f * bu) * w * k);
        if (detail > 0) r[m++] = rg(hem * 0.5f, 0.255f * w * k, 0.235f * w * k, (0.255f + 0.075f * bu) * w * k);
        r[m++] = rg(-0.03f * s, 0.19f * w, 0.165f * w, (0.18f + 0.085f * bu) * w);
        break;
    }
    case SK_ROBE: {
        float k = f.dress == DR_MONK_ROBE ? 1.12f : f.dress == DR_CASSOCK ? 0.95f : 1.0f;
        r[m++] = rg(hem, 0.25f * w * k, 0.245f * w * k, 0.25f * w * k);
        if (detail > 0) r[m++] = rg(hem * 0.5f, 0.215f * w * k, 0.2f * w * k, 0.205f * w * k);
        r[m++] = rg(-0.03f * s, f.h_rx + 0.035f * w, f.h_zf + 0.04f * w, f.h_zb + 0.035f * w);
        break;
    }
    case SK_GOWN:
        r[m++] = rg(hem, 0.25f * w, 0.24f * w, 0.25f * w);
        r[m++] = rg(-0.03f * s, 0.19f * w, 0.165f * w, 0.175f * w);
        if (detail > 0) r[m++] = rg(f.waist_l, 0.155f * w, 0.15f * w, 0.135f * w);
        break;
    default:   /* a girl's frock, to the knee */
        hem = -f.hip_y * 0.5f;
        r[m++] = rg(hem, 0.235f * w, 0.215f * w, 0.225f * w);
        r[m++] = rg(-0.03f * s, 0.18f * w, 0.15f * w, 0.16f * w);
        break;
    }
    r[m++] = top;
    f.nskr = m;
    f.sk_y = top.y;
}

/* The skirts of a coat, or a tabard's panels: they hang from under the
 * waistband, which also hides where they meet the coat, and turn about
 * its lower edge, where they move least. */
void flap_rings(Fig &f)
{
    f.nfr = 0;
    if (f.ct != CT_FROCK && f.ct != CT_TAILS && f.ct != CT_JACKET && f.ct != CT_TABARD && f.ct != CT_APRON) return;
    float s = f.s, w = f.ws;
    Ring bt = f.tr[0];
    f.band0 = bt.y - 0.012f * s;
    f.band1 = bt.y + 0.025f * s;
    f.fl_y = f.band0;
    Ring top = rscale(bt, 0.86f);
    top.y = bt.y + 0.006f * s;
    Ring hip = grow(f.pr[1], 0.03f * w), hem = hip;
    hip.zb += 0.025f * w;
    hem.y = f.coat_hem;
    float pi2 = RV_PI * 0.5f;
    switch (f.ct) {
    case CT_FROCK:
        hip.zf += 0.02f * w;
        hem = grow(hip, 0.03f * w); hem.y = f.coat_hem; hem.zb += 0.035f * w; hem.zf += 0.015f * w;
        f.fu0 = -pi2 - 0.12f; f.fu1 = pi2 - 0.3f;
        break;
    case CT_TAILS:
        hip = grow(f.pr[1], 0.022f * w); hip.zb += 0.03f * w;
        hem = hip; hem.y = f.coat_hem; hem.rx *= 0.62f; hem.zb += 0.03f * w;
        f.fu0 = -pi2 - 0.1f; f.fu1 = -0.32f;
        break;
    case CT_JACKET:
        hip = grow(f.pr[1], 0.024f * w); hip.zb += 0.01f * w;
        hem = grow(hip, 0.018f * w); hem.y = f.coat_hem; hem.zf += 0.03f * w; hem.zb += 0.02f * w;
        f.fu0 = -pi2 - 0.1f; f.fu1 = pi2 - 0.1f;
        break;
    case CT_TABARD:
        hip = grow(f.pr[1], 0.02f * w);
        hem = grow(hip, 0.012f * w); hem.y = f.coat_hem; hem.zf += 0.035f * w; hem.zb += 0.035f * w;
        f.fu0 = pi2 - RV_PI / 3.0f; f.fu1 = pi2 + RV_PI / 3.0f;
        break;
    default:   /* his apron, from the waist to the knee */
        hip = grow(f.pr[1], 0.014f * w); hip.zf += 0.02f * w;
        hem = hip; hem.y = f.coat_hem; hem.zf += 0.045f * w; hem.rx += 0.01f * w;
        f.fu0 = pi2 - 0.78f; f.fu1 = pi2 + 0.78f;
        break;
    }
    f.fr[0] = hem;
    f.fr[1] = hip;
    f.fr[2] = top;
    f.nfr = 3;
}

/* the cloak hangs from the shoulders behind the arms, over the caps of the
 * sleeves, open wide at the front so that the arms swing free of it */
void cloak_rings(Fig &f)
{
    float s = f.s, w = f.ws, rc = f.rc;
    f.cr[0] = rg(f.coat_hem, f.sh_x + rc + 0.1f * w, f.c_zf + 0.08f * w, 0.3f * w);
    f.cr[1] = rg(f.sh_l, f.sh_x + rc + 0.018f * w, f.s_zf + 0.045f * w, f.s_zb + 0.045f * w);
    f.cr[2] = rg(f.sh_l + 0.82f * rc, f.sh_x + 0.62f * rc + 0.012f * w, f.s_zf * 0.8f + 0.03f * w, f.s_zb * 0.86f + 0.03f * w);
    f.cr[3] = rg(f.neck_l + 0.05f * s, f.n_rx + 0.03f * w, f.n_rx + 0.022f * w, f.n_rx + 0.035f * w);
}

void build_cloak(MB &b, Fig &f)
{
    /* lined, for its inside shows at the open front, and under the cape
     * over the shoulders, which stands clear of the arms' turning caps */
    int sg = b.segs(7);
    b.color(f.coat);
    loft(b, f.cr, 4, sg, 0, RV_PI - 0.3f, RV_TAU + 0.3f, 0, &f.lining);
}

/* a hood, a veil or a wimple falls onto the shoulders as a cowl round a
 * high collar, inside which the part on the head turns */
void build_mantle(MB &b, Fig &f, const Surf &ts)
{
    float s = f.s, w = f.ws, rc = f.rc;
    float hx = f.head_rx * 1.2f, hzf = f.head_rz * 0.85f, hzb = f.head_rz * 1.08f;
    float ck = corner_k(f.tsg);
    Ring r[3];
    r[0] = grow(ring_at(ts.r, ts.n, f.chest_l + 0.02f * s), 0.016f * w);
    r[0].y = f.chest_l + 0.02f * s;
    r[0].rx = rv_min(r[0].rx, f.sh_x - 0.2f * rc);
    r[1] = grow(ring_at(ts.r, ts.n, f.sh_l + 0.7f * rc), 0.02f * w);
    r[2] = rg(f.neck_l + 0.06f * s, hx * ck + 0.012f * w, hzf * ck + 0.014f * w, (hzb + 0.012f * s) * ck + 0.012f * w,
              0, -0.012f * s, -0.035f * s);
    b.color(f.hat_c);
    float rag = f.dress == DR_WITCH_ROBE || f.dress == DR_RAGS ? 0.05f * s : 0;
    loft(b, r, 3, f.tsg, rag > 0 ? L_FLAT : 0, f.tph, f.tph + RV_TAU, rag);
    /* its dark inside, round the neck */
    ring_cap(b, r[2], f.tsg, f.tph, true, colscale(f.hat_c, 0.35f));
    if (f.bib) {
        /* a nun's white bib, over the cowl in front, up to the wimple */
        Surf ms = surf(r, 3, f.tsg, f.tph);
        b.color(f.hat == HAT_WIMPLE ? f.hat2_c : f.apron_c);
        panel(b, ms, -0.11f * w, 0.11f * w, r[0].y + 0.012f * s, -0.07f * w, 0.07f * w, r[2].y - 0.04f * s, false,
              0.003f * s);
    }
    if (f.hat == HAT_VEIL || f.hat == HAT_WIMPLE) {
        /* the veil hangs on down the back */
        float yb = f.chest_l - 0.1f * s, yt = r[0].y + 0.01f * s;
        b.color(f.hat_c);
        panel(b, ts, -0.12f * w, 0.12f * w, yb, -0.15f * w, 0.15f * w, yt, true, 0.02f * w);
    }
}

/* a polygon on the left of the front (x > 0) and its mirror on the right */
void decal2(MB &b, const Surf &s, const float *xy, int np, bool back, float off)
{
    float q[16];
    decal(b, s, xy, np, back, off);
    for (int i = 0; i < np && i < 8; ++i) {
        q[i * 2] = -xy[(np - 1 - i) * 2];
        q[i * 2 + 1] = xy[(np - 1 - i) * 2 + 1];
    }
    decal(b, s, q, np, back, off);
}

void build_body(MB &b, Fig &f)
{
    float s = f.s, w = f.ws, off = 0.0025f * s;
    int tsg = f.tsg;
    float tph = f.tph;

    /* the neck */
    int nsg = esegs(b, 4);
    float nph = face_ph(nsg);
    f.nk[0] = rgr(f.neck_l - 0.02f * s, f.neck_r * 1.06f);
    f.nk[1] = rgr(f.neck_l + f.neck_len + 0.025f * s, f.neck_r);
    Surf ns = surf(f.nk, 2, nsg, nph);
    b.color(f.neck);
    lofts(b, f.nk, 2, nsg, nph);
    if (f.collar || (f.neck.r == f.torso.r && f.neck.g == f.torso.g && f.neck.b == f.torso.b && f.dress == DR_FISHER)) {
        /* a stiff white collar; a jersey's rolled neck */
        b.color(f.dress == DR_FISHER ? colscale(f.torso, 0.88f) : f.shirt);
        band(b, ns, f.neck_l - 0.004f * s, f.neck_l + (f.dress == DR_FISHER ? 0.04f : 0.034f) * s,
             (f.dress == DR_FISHER ? 0.012f : 0.006f) * w, (f.dress == DR_FISHER ? 0.009f : 0.005f) * w);
    }
    if (f.tab) {
        b.color(f.shirt);
        panel(b, ns, -0.011f * s, 0.011f * s, f.neck_l + 0.012f * s, -0.011f * s, 0.011f * s, f.neck_l + 0.036f * s,
              false, 0.002f * s);
    }

    /* the torso */
    Surf ts = surf(f.tr, f.ntr, tsg, tph);
    b.color(f.torso);
    float trag = f.hem < f.waist_l - 0.03f * s ? f.rag : 0;
    int tfl = L_CAPTOP | (trag > 0 ? L_FLAT : 0) | ((f.nskr || f.nfr) && !f.npr ? L_CAPBOT : 0);
    lofts(b, f.tr, f.ntr, tsg, tph, tfl, trag);
    if (f.dress == DR_FISHER) {
        /* the ribbing at the jersey's hem */
        b.color(colscale(f.torso, 0.86f));
        band(b, ts, f.hem, f.hem + 0.035f * s, 0.004f * w, 0.003f * w);
    }

    /* the seat of the trousers */
    if (f.npr) {
        b.color(f.pelvis);
        lofts(b, f.pr, f.npr, tsg, tph, L_CAPBOT);
    }

    /* the waistband over the join of bodice and skirt, or coat and skirts */
    bool open_front = f.ct == CT_TAILS;
    if ((f.nskr || f.nfr) && !f.rope) {
        Col bc = f.belt || f.rope || f.sash ? f.belt_c : f.ct == CT_APRON ? f.apron_c
                 : f.ct == CT_TABARD ? f.belt_c : colscale(f.coat, 0.82f);
        b.color(bc);
        if (open_front) {
            Ring q[2] = { grow(ring_at(f.tr, f.ntr, f.band0), 0.009f * w), grow(ring_at(f.tr, f.ntr, f.band1), 0.004f * w) };
            q[0].y = f.band0; q[1].y = f.band1;
            Col in = colscale(f.coat, 0.4f);
            loft(b, q, 2, tsg, 0, RV_PI * 0.5f + 0.55f, RV_PI * 2.5f - 0.55f, 0, &in);
        } else band(b, ts, f.band0, f.band1, 0.009f * w, 0.003f * w);
    } else if (f.belt) {
        b.color(f.belt_c);
        band(b, ts, f.waist_l - 0.028f * s, f.waist_l + 0.004f * s, 0.008f * w, 0.006f * w);
    }
    if (f.rope) {
        /* a cord round the waist over the join of bodice and skirt, its
         * ends hanging (on the skirt) */
        b.color(f.belt_c);
        float y = f.nskr ? (f.band0 + f.band1) * 0.5f : f.waist_l;
        band(b, ts, y - 0.011f * s, y + 0.01f * s, 0.016f * w, 0.014f * w);
    }

    /* things laid on the front */
    float yn = f.neck_l + 0.004f * s;
    float yv = f.chest_l - 0.05f * s;           /* where a coat's lapels close */
    if (f.ct == CT_TAILS) yv = f.tr[0].y + 0.004f * s;
    if (f.ct == CT_CLOAK) yv = f.chest_l - 0.09f * s;
    if (f.ct == CT_JACKET) yv = f.chest_l - 0.02f * s;
    if (f.sailor) {
        /* the square collar behind, its V in front, the undershirt in it */
        b.color(f.vest_c);
        panel(b, ts, -0.13f * w, 0.13f * w, f.chest_l - 0.01f * s, -0.15f * w, 0.15f * w, f.sh_l + 0.7f * f.rc, true, off);
        vee(b, ts, 0.11f * w, f.sh_l + 0.7f * f.rc, f.chest_l - 0.04f * s, false, off);
    }
    if (f.ct == CT_TABARD) {
        b.color(f.coat);
        for (int k = 0; k < 2; ++k)
            panel(b, ts, -0.14f * w, 0.14f * w, f.band0, -0.115f * w, 0.115f * w, f.sh_l + 0.66f * f.rc, k == 1, off);
    }
    if (f.vest) {
        b.color(f.vest_c);
        vee(b, ts, (f.ct == CT_TAILS ? 0.075f : 0.07f) * w, yn, yv, false, off);
        if (f.ct == CT_TAILS && f.npr) {
            /* the points of his waistcoat below the cut-away front of the coat */
            float p[10] = { -0.1f * w, f.band0 + 0.01f * s, -0.05f * w, f.band0 - 0.045f * s, 0, f.band0 - 0.03f * s,
                            0.05f * w, f.band0 - 0.045f * s, 0.1f * w, f.band0 + 0.01f * s };
            Surf ps = surf(f.pr, f.npr, tsg, tph);
            float q[8] = { p[0], p[1], p[2], p[3], p[4], p[5], p[8], p[9] };
            float q2[8] = { p[4], p[5], p[6], p[7], p[8], p[9], p[0], p[1] };
            decal(b, ps, q, 4, false, off);
            decal(b, ps, q2, 4, false, off);
        }
    }
    if (f.front) {
        b.color(f.vest_c);
        vee(b, ts, 0.075f * w, yn, f.band1 + 0.004f * s, false, off);
    }
    if (f.lapels) {
        /* lapels either side of the opening, broadest at the top */
        b.color(f.lapel_c);
        float hw = (f.ct == CT_TAILS ? 0.075f : 0.07f) * w, lw = (f.ct == CT_JACKET ? 0.03f : 0.038f) * w;
        float x0 = 0.004f * w, x1 = hw + 0.004f * w;
        float p[6] = { x0, yv, x1 + lw, yn - 0.03f * s, x1, yn };
        decal2(b, ts, p, 3, false, off * 1.6f);
    }
    if (f.shirtv) {
        b.color(f.shirt);
        float ybot = f.ct == CT_TAILS ? f.chest_l - 0.03f * s : f.dress == DR_WORKMAN || f.dress == DR_APRON ? f.chest_l - 0.01f * s
                     : f.chest_l + 0.025f * s;
        vee(b, ts, (f.ct == CT_TAILS ? 0.05f : 0.04f) * w, yn + 0.003f * s, ybot, false, off * 2.2f);
    }
    if (f.cravat || f.bow || f.kerchief) {
        float y = f.neck_l - 0.02f * s, hw = 0.021f * w, hh = 0.017f * s, o = off * 3.2f;
        if (f.bow) {
            b.color(f.tie);
            y = f.neck_l - 0.008f * s;
            float l[6] = { 0, y, -hw * 1.4f, y + hh * 0.7f, -hw * 1.4f, y - hh * 0.7f };
            float r[6] = { 0, y, hw * 1.4f, y - hh * 0.7f, hw * 1.4f, y + hh * 0.7f };
            decal(b, ts, l, 3, false, o);
            decal(b, ts, r, 3, false, o);
        } else if (f.kerchief) {
            b.color(f.kerchief_c);
            if (f.sailor) {
                float yk = f.chest_l - 0.03f * s;
                float p[8] = { 0, yk + 0.03f * s, -0.03f * w, yk, 0, yk - 0.07f * s, 0.03f * w, yk };
                decal(b, ts, p, 4, false, off * 2.6f);
            } else vee(b, ts, 0.048f * w, yn + 0.004f * s, f.neck_l - 0.075f * s, false, o);
        } else {
            /* the knot, and its ends falling into the waistcoat */
            b.color(f.tie);
            float p[8] = { 0, y + hh, -hw, y, 0, y - hh, hw, y };
            decal(b, ts, p, 4, false, o);
            if (b.detail > 0) {
                float e[8] = { 0, y - hh * 0.6f, -hw * 0.75f, y - hh * 2.4f, 0, y - hh * 3.6f, hw * 0.75f, y - hh * 2.4f };
                decal(b, ts, e, 4, false, o * 0.9f);
            }
        }
    }
    if (f.wcollar) {
        /* a round white collar, its wings parted at the throat */
        b.color(f.shirt);
        float k = f.child ? 1.25f : 1.0f;
        float p[8] = { 0.004f * w, f.neck_l - 0.002f * s, 0.004f * w, f.neck_l - 0.03f * s * k,
                       0.07f * w * k, f.neck_l - 0.032f * s * k, 0.06f * w, f.neck_l + 0.006f * s };
        decal2(b, ts, p, 4, false, off * 2.0f);
    }
    if (f.bib && !f.mantle) {
        b.color(f.apron_c);
        panel(b, ts, -0.12f * w, 0.12f * w, f.chest_l - 0.05f * s, -0.07f * w, 0.07f * w, yn, false, off);
    }
    if (f.cross) {
        b.color(f.vest_c);
        panel(b, ts, -0.022f * w, 0.022f * w, f.band1, -0.022f * w, 0.022f * w, f.sh_l + 0.3f * f.rc, false, off * 2.0f);
        panel(b, ts, -0.1f * w, 0.1f * w, f.chest_l - 0.022f * s, -0.1f * w, 0.1f * w, f.chest_l + 0.022f * s, false, off * 2.6f);
    }
    if (f.apron) {
        /* the bib of an apron; the rest hangs from the waist */
        b.color(f.apron_c);
        float y0 = f.nskr || f.nfr ? f.band1 - 0.004f * s : f.waist_l - 0.004f * s;
        panel(b, ts, -0.075f * w, 0.075f * w, y0, -0.065f * w, 0.065f * w, f.chest_l + 0.03f * s, false, off);
        if (f.child) {
            /* a pinafore's straps */
            for (int k = 0; k < 2; ++k)
                for (int i = -1; i <= 1; i += 2) {
                    float x = (float)i * 0.055f * w, yb = k ? f.band1 : f.chest_l + 0.03f * s;
                    panel(b, ts, x - 0.012f * w, x + 0.012f * w, yb - 0.002f * s, x - 0.012f * w, x + 0.012f * w,
                          f.sh_l + 0.68f * f.rc, k == 1, off);
                }
        }
    }
    if (f.buttons && b.detail >= 2) {
        float r = 0.006f * s;
        if (f.ct == CT_FROCK) {
            /* double-breasted, two pairs below the lapels */
            b.color(colmix(f.coat, hc(0x9a9080), 0.3f));
            for (int i = -1; i <= 1; i += 2)
                for (int j = 0; j < 2; ++j)
                    stud(b, ts, (float)i * 0.045f * w, rv_lerp(yv - 0.02f * s, f.band1 + 0.02f * s, (float)j), r, false, off * 2.0f);
        } else if (f.vest || f.dress == DR_WORKMAN || f.dress == DR_APRON) {
            b.color(colscale(f.torso, 0.55f));
            float y0 = f.chest_l - 0.02f * s, y1 = (f.nfr || f.nskr ? f.band1 : f.waist_l) + 0.02f * s;
            for (int j = 0; j < 3; ++j) stud(b, ts, 0, rv_lerp(y0, y1, (float)j * 0.5f), r * 0.8f, false, off * 2.0f);
        } else {
            b.color(f.child ? colmix(f.torso, hc(0xc8c0a8), 0.4f) : colmix(f.torso, hc(0x8a8478), 0.35f));
            float y0 = f.neck_l - 0.035f * s, y1 = (f.nskr ? f.band1 : f.waist_l) + 0.02f * s;
            for (int j = 0; j < 4; ++j) stud(b, ts, 0, rv_lerp(y0, y1, (float)j / 3.0f), r * 0.75f, false, off * 2.0f);
        }
    }
    if (f.brooch) {
        b.color(hc(0xc8b070));
        float y = f.neck_l - 0.03f * s, q = 0.012f * s;
        float p[8] = { 0, y - q, q, y, 0, y + q, -q, y };
        decal(b, ts, p, 4, false, off * 3.0f);
    }

    /* a shawl about the shoulders, under the caps of the sleeves, its
     * point down the back and its ends crossed in front */
    if (f.shawl) {
        float yb = f.chest_l - 0.015f * s, rc = f.rc;
        Ring r[4];
        r[0] = grow(ring_at(f.tr, f.ntr, yb), 0.012f * w);
        r[0].y = yb;
        r[1] = grow(ring_at(f.tr, f.ntr, f.sh_l), 0.014f * w);
        r[1].rx = rv_min(r[1].rx, f.sh_x + 0.12f * rc);
        r[2] = grow(ring_at(f.tr, f.ntr, f.sh_l + 0.7f * rc), 0.014f * w);
        r[3] = grow(ring_at(f.tr, f.ntr, f.neck_l + 0.012f * s), 0.012f * w);
        r[3].y = f.neck_l + 0.02f * s;
        b.color(f.shawl_c);
        float rag = f.rag * 0.5f;
        lofts(b, r, 4, tsg, tph, L_CAPTOP | (rag > 0 ? L_FLAT : 0), rag);
        /* (over an apron's bib or straps) */
        vee(b, ts, 0.13f * w, yb + 0.002f * s, f.waist_l + 0.02f * s, true, off * 2.0f);
        vee(b, ts, 0.07f * w, yb + 0.002f * s, yb - 0.07f * s, false, off * 2.0f);
    }
    if (f.ct == CT_CLOAK) build_cloak(b, f);
    if (f.mantle) build_mantle(b, f, ts);
}

/* the long skirt, about its top */
void build_skirt(MB &b, Fig &f)
{
    if (!f.nskr) return;
    float s = f.s, w = f.ws, off = 0.003f * s;
    b.push();
    b.translate(0, -f.sk_y, 0);
    Surf ss = surf(f.skr, f.nskr, f.ssg, f.sph);
    b.color(f.skirt);
    lofts(b, f.skr, f.nskr, f.ssg, f.sph, f.rag > 0 ? L_FLAT : 0, f.rag);
    /* its dark inside, seen from low down or when its wearer lies dead */
    Ring hem = f.skr[0];
    hem.y += 0.004f * s;
    ring_cap(b, hem, f.ssg, f.sph, false, colscale(f.skirt, 0.4f));
    if (f.apron) {
        b.color(f.apron_c);
        float y0 = f.skr[0].y + (f.child ? 0.05f : 0.12f) * s;
        panel(b, ss, -0.2f * w, 0.2f * w, y0, -0.115f * w, 0.115f * w, f.band0 + 0.004f * s, false, off);
    }
    if (f.buttons && b.detail >= 2 && f.dress == DR_CASSOCK) {
        b.color(colscale(f.skirt, 1.9f));
        for (int j = 0; j < 4; ++j)
            stud(b, ss, 0, rv_lerp(f.band0 - 0.05f * s, f.skr[0].y + 0.25f * s, (float)j / 3.0f), 0.005f * s, false, off);
    }
    if (f.rope) {
        /* the ends of the cord */
        b.color(f.belt_c);
        float y = (f.band0 + f.band1) * 0.5f, len = (f.dress == DR_MONK_ROBE ? 0.45f : 0.3f) * s;
        for (int k = 0; k < 2; ++k) {
            float x = (0.04f + 0.025f * (float)k) * w;
            V3 a = v3(x, y, surf_z(ss, x, y, false) + 0.012f * w);
            float yb = y - len * (1.0f - 0.25f * (float)k);
            V3 e = v3(x * 1.3f, yb, surf_z(ss, x * 1.3f, yb, false) + 0.01f * w);
            b.tube(a, e, 0.009f * s, 0.007f * s, 3);
        }
    }
    b.pop();
}

/* one skirt of a coat (side 1 left, -1 right), or a tabard's front (1) or back (-1) panel */
void build_flap(MB &b, Fig &f, int side)
{
    if (!f.nfr) return;
    if (f.ct == CT_APRON && side < 0) return;
    float s = f.s;
    b.push();
    b.translate(0, -f.fl_y, 0);
    float u0 = f.fu0, u1 = f.fu1;
    Ring r[3] = { f.fr[0], f.fr[1], f.fr[2] };
    if (f.ct == CT_TABARD) {
        if (side < 0) { u0 += RV_PI; u1 += RV_PI; }
    } else if (side < 0) {
        /* the right one mirrors the left, a little inside it where they overlap at the back */
        float a = RV_PI - u1, c = RV_PI - u0;
        u0 = a; u1 = c;
        for (int i = 0; i < 3; ++i) r[i] = grow(r[i], -0.003f * s);
    }
    int sg = f.ct == CT_TAILS || f.ct == CT_TABARD || f.ct == CT_APRON ? b.segs(3) : b.segs(4);
    b.color(f.ct == CT_APRON ? f.apron_c : f.coat);
    Col in = f.ct == CT_APRON ? colscale(f.apron_c, 0.7f) : f.ct == CT_TABARD ? colscale(f.coat, 0.5f) : f.lining;
    /* lined where the inside shows, below the hips */
    loft(b, r, 2, sg, 0, u0, u1, f.ct == CT_TABARD ? 0 : f.rag, &in);
    loft(b, r + 1, 2, sg, 0, u0, u1);
    if (f.cross && side > 0) {
        b.color(f.vest_c);
        Surf fs = surf(r, 3, sg * 3, u0);
        panel(b, fs, -0.022f * f.ws, 0.022f * f.ws, r[0].y + 0.03f * s, -0.022f * f.ws, 0.022f * f.ws, f.band0,
              false, 0.003f * s);
    }
    b.pop();
}


/* ------------------------------------------------------------- the head */

/* the depth of the faceted head at (x, y) from its centre, scaled to 0..1 */
float face_depth(const Fig &f, int sg, int rings, float xn, float yn)
{
    if (f.creature) return 1.0f;
    float rl = 1.0f;
    for (int j = 0; j < rings; ++j) {
        float v0 = RV_PI * (float)j / (float)rings, v1 = RV_PI * (float)(j + 1) / (float)rings;
        float y0 = rv_cos(v0), y1 = rv_cos(v1);
        if (yn <= y0 && yn >= y1) { rl = rv_lerp(rv_sin(v0), rv_sin(v1), (y0 - yn) / (y0 - y1)); break; }
    }
    float x = rv_clampf(xn / (rl > 0.05f ? rl : 0.05f), -0.99f, 0.99f);
    float phi = rv_atan2(x, rv_sqrt(1.0f - x * x));
    if (phi < 0) phi = -phi;
    float seg = RV_TAU / (float)sg, a = rv_fmod(phi, seg);
    return rl * rv_cos(phi) * rv_cos(seg * 0.5f) / rv_cos(a - seg * 0.5f);
}

void build_face(MB &b, Fig &f, int sg, int rings)
{
    float s = f.s, rx = f.head_rx, ry = f.head_ry, rz = f.head_rz, cy = f.head_cy;
    /* the nose */
    b.color(colscale(f.skin, 0.96f));
    float zt = rz * face_depth(f, sg, rings, 0, 0.1f), zb = rz * face_depth(f, sg, rings, 0, -0.25f);
    float nw = 0.017f * s * (f.creature ? 1.4f : 1.0f);
    V3 T = v3(0, cy + 0.1f * ry, zt - 0.003f * s);
    V3 P = v3(0, cy - 0.18f * ry, zb + 0.022f * s);
    V3 L = v3(-nw, cy - 0.26f * ry, zb - 0.004f * s);
    V3 R = v3(nw, cy - 0.26f * ry, zb - 0.004f * s);
    b.ftri(T, L, P);
    b.ftri(T, P, R);
    b.ftri(L, R, P);
    /* the eyes */
    b.color(f.eye);
    float yn = 0.12f, ey = cy + yn * ry, ex = 0.36f, ew = 0.011f * s, eh = 0.0075f * s;
    if (f.child) { ew *= 1.15f; eh *= 1.15f; }
    for (int k = -1; k <= 1; k += 2) {
        float x = (float)k * ex * rx;
        float z = rz * face_depth(f, sg, rings, (float)k * ex, yn) + 0.002f * s;
        b.fquad(v3(x - ew, ey - eh, z), v3(x + ew, ey - eh, z), v3(x + ew, ey + eh, z), v3(x - ew, ey + eh, z));
    }
    if (f.creature) {
        /* a heavy brow and a grim mouth */
        b.color(colscale(f.skin, 0.8f));
        b.box(-rx * 1.03f, cy + 0.2f * ry, rz * 0.8f, rx * 1.03f, cy + 0.38f * ry, rz * 1.1f);
        b.color(colscale(f.skin, 0.35f));
        float mz = rz + 0.001f, my = cy - 0.55f * ry;
        b.fquad(v3(-0.035f * s, my, mz), v3(0.035f * s, my, mz), v3(0.035f * s, my + 0.008f * s, mz),
                v3(-0.035f * s, my + 0.008f * s, mz));
    }
}

/* a hat with a crown the hair must stay inside */
bool crowned(const Fig &f)
{
    return f.hat == HAT_TOP || f.hat == HAT_BOWLER || f.hat == HAT_TRICORN || f.hat == HAT_SOUWESTER ||
           f.hat == HAT_WITCH || (f.hat == HAT_CAP && !f.woman);
}

void build_hair(MB &b, Fig &f)
{
    float s = f.s, rx = f.head_rx, ry = f.head_ry, rz = f.head_rz, cy = f.head_cy;
    int sg = b.segs(7), hr = b.detail >= 2 ? 4 : 3;   /* the head's meridians and rings */
    int st = f.hair;
    bool crown = crowned(f);
    b.color(f.hair_c);
    if (f.creature) {
        /* flat on top, cut straight across the brow */
        float ht = f.hat != HAT_NONE ? 0.74f : 1.02f;   /* lower under a hat */
        b.box(-rx * 1.04f, cy + 0.5f * ry, -rz * 1.04f, rx * 1.04f, cy + ry * ht, rz * 1.04f);
        f.top = cy + ry * ht;
        return;
    }
    if (st == HAIR_BALD) {
        /* a fringe round the back, its corners on the head's meridians */
        Ring r[2] = { rg(cy - 0.3f * ry, rx * 1.04f, rz * 1.03f, rz * 1.04f), rg(cy + 0.15f * ry, rx * 1.03f, rz * 1.02f, rz * 1.03f) };
        float step = RV_TAU / (float)sg;
        int i0 = (int)((RV_PI * 0.5f - 0.6f) / step + 0.5f);
        loft(b, r, 2, sg - 2 * i0, 0, RV_PI * 0.5f + step * (float)i0, RV_PI * 0.5f + step * (float)(sg - i0));
        return;
    }
    bool longish = f.woman || st == HAIR_LONG || st == HAIR_BUN || st == HAIR_RINGLETS || st == HAIR_BRAID;
    float sc = 1.075f, fr = 0.3f, sd = 0.5f, bk = 0.7f, rough = 0;
    if (st == HAIR_PARTED) { sc = 1.085f; fr = 0.28f; }
    if (longish) { sc = 1.09f; fr = 0.28f; sd = 0.58f; bk = 0.74f; }
    if (st == HAIR_WILD) { sc = 1.16f; fr = 0.26f; sd = 0.62f; bk = 0.8f; rough = 0.1f; }
    if (crown) {
        /* pressed flat under the hat, showing below its brim */
        sc = rv_min(sc, 1.07f);
        rough = rv_min(rough, 0.025f);
    }
    /* under a hat, flat on the crown, where it would poke through */
    float sy = crown ? 1.0f : sc;
    b.push();
    b.translate(0, cy, 0);
    hair_cap(b, rx * sc, ry * sy, rz * sc, sg, hr, fr * RV_PI, sd * RV_PI, bk * RV_PI, rough);
    b.pop();
    f.top = cy + ry * sy;
    bool hidden_back = f.hat == HAT_BONNET || (f.hat == HAT_CAP && f.woman);
    Col in = colscale(f.hair_c, 0.6f);
    switch (st) {
    case HAIR_LONG:
    case HAIR_WILD:
        if (st == HAIR_WILD && !f.woman) break;
        {
            /* falling down the back, clear of the shoulders */
            float yb = f.woman ? -0.12f * s : -0.01f * s;
            if (f.child) yb = -0.06f * s;
            Ring r[2] = { rg(yb, rx * 0.98f, rz * 0.3f, rz * 0.95f, 0, -0.035f * s),
                          rg(cy + 0.05f * ry, rx * sc * 1.0f, rz * 0.5f, rz * sc * 1.02f, 0, -0.01f * s) };
            loft(b, r, 2, b.segs(6), st == HAIR_WILD ? L_FLAT : 0, RV_PI - 0.3f, RV_TAU + 0.3f,
                 st == HAIR_WILD ? 0.05f * s : 0, &in);
        }
        break;
    case HAIR_BUN:
        if (hidden_back) break;
        b.push();
        b.translate(0, cy + 0.22f * ry, -rz * 1.0f);
        blob(b, 0.046f * s, 0.04f * s, 0.04f * s, b.segs(6), 3);
        b.pop();
        break;
    case HAIR_RINGLETS:
        for (int k = -1; k <= 1; k += 2)
            for (int j = 0; j < (b.detail >= 2 ? 2 : 1); ++j) {
                b.push();
                b.translate((float)k * rx * (0.98f - 0.1f * (float)j), cy - 0.05f * ry, -0.012f * s - 0.035f * s * (float)j);
                b.rotate_x(RV_PI);
                b.cyl(0.024f * s, 0, 0.13f * s, b.segs(4), 0);
                b.pop();
            }
        break;
    case HAIR_BRAID:
        if (f.child) {
            for (int k = -1; k <= 1; k += 2)
                b.tube(v3((float)k * rx * 0.95f, cy - 0.15f * ry, -0.02f * s),
                       v3((float)k * rx * 1.2f, cy - 1.15f * ry, -0.03f * s), 0.02f * s, 0.012f * s, b.segs(4));
        } else if (!hidden_back) {
            b.tube(v3(0, cy - 0.25f * ry, -rz * 0.9f), v3(0, -0.2f * s, -rz * 0.9f - 0.05f * s),
                   0.026f * s, 0.015f * s, b.segs(4));
        }
        break;
    default:
        break;
    }
}

void build_beard(MB &b, Fig &f)
{
    if (f.beard == BEARD_NONE || f.beard >= BEARD_COUNT) return;
    float s = f.s, rx = f.head_rx, ry = f.head_ry, rz = f.head_rz, cy = f.head_cy;
    b.color(colscale(f.hair_c, 1.05f));
    /* shells about the jaw: under the chin, along the jaw, up the cheeks
     * (lower at the front, clear of the mouth); the chin is kept above the
     * collar so the head can nod */
    Ring r[3] = { rg(cy - 1.06f * ry, rx * 0.5f, rz * 0.62f, rz * 0.3f, 0, rz * 0.2f),
                  rg(cy - 0.62f * ry, rx * 0.86f, rz * 0.97f, rz * 0.8f),
                  rg(cy - 0.02f * ry, rx * 1.05f, rz * 1.0f, rz * 1.0f, 0, 0, -0.3f * ry) };
    switch (f.beard) {
    case BEARD_FULL: {
        loft(b, r, 3, b.segs(6), 0, -0.2f, RV_PI + 0.2f);
        /* its front, where the mouth is */
        float y1 = r[1].y, y2 = r[2].y + r[2].ty, t = rv_clampf((f.mouth.y - y1) / (y2 - y1), 0, 1);
        f.mouth.z = rv_max(f.mouth.z, rv_lerp(r[1].zf, r[2].zf, t) + 0.0025f);
        break;
    }
    case BEARD_MUTTONCHOPS:
        loft(b, r + 1, 2, b.segs(3), 0, -0.25f, 1.0f);
        loft(b, r + 1, 2, b.segs(3), 0, RV_PI - 1.0f, RV_PI + 0.25f);
        break;
    case BEARD_GOATEE:
        b.push();
        b.translate(0, cy - 0.86f * ry, rz * 0.68f);
        blob(b, 0.026f * s, 0.042f * s, 0.028f * s, b.segs(5), 3);
        b.pop();
        {
            float d = (f.mouth.y - (cy - 0.86f * ry)) / (0.042f * s);
            if (d < 1.0f) f.mouth.z = rv_max(f.mouth.z, rz * 0.68f + 0.028f * s * rv_sqrt(1.0f - d * d) + 0.0025f);
        }
        break;
    default:
        break;
    }
    /* the moustache, drooping a little at its ends */
    float my = cy - 0.36f * ry, mz = rz * face_depth(f, b.segs(7), b.detail >= 2 ? 4 : 3, 0, -0.36f) + 0.006f * s;
    float mw = 0.036f * s, mh = 0.011f * s;
    V3 c = v3(0, my + mh, mz + 0.004f * s), l = v3(-mw, my - mh, mz - 0.012f * s), rr = v3(mw, my - mh, mz - 0.012f * s);
    V3 lo = v3(0, my - mh * 0.2f, mz + 0.006f * s);
    b.ftri(c, l, lo);
    b.ftri(c, lo, rr);
}

void build_specs(MB &b, Fig &f)
{
    float s = f.s, rx = f.head_rx, ry = f.head_ry, rz = f.head_rz, cy = f.head_cy;
    float ey = cy + 0.12f * ry, ex = 0.36f * rx, lw = 0.017f * s, lh = 0.013f * s;
    float z = rz * face_depth(f, b.segs(7), b.detail >= 2 ? 4 : 3, 0.36f, 0.12f) + 0.012f * s;
    b.color(hc(0xc4ccd4));
    for (int k = -1; k <= 1; k += 2) {
        float x = (float)k * ex;
        b.fquad(v3(x - lw, ey - lh, z), v3(x + lw, ey - lh, z), v3(x + lw, ey + lh, z), v3(x - lw, ey + lh, z));
    }
    b.color(hc(0x1a1a1a));
    b.fquad(v3(-ex + lw, ey + 0.001f * s, z), v3(ex - lw, ey + 0.001f * s, z), v3(ex - lw, ey + 0.006f * s, z),
            v3(-ex + lw, ey + 0.006f * s, z));
}

/* a brim: flat, its top in the hat's colour, its underside darker */
void brim(MB &b, const Fig &f, float y, float rx, float rz, int sg)
{
    b.color(f.hat_c);
    oval(b, y + 0.004f * f.s, rx, rz, sg, true);
    b.color(colscale(f.hat_c, 0.7f));
    oval(b, y, rx, rz, sg, false);
    b.color(f.hat_c);
}

/* A hood, a veil or the veil over a wimple: it rises from inside the
 * mantle on the shoulders, round the head, open for the face. Its lowest
 * ring is round, so the head can turn inside the mantle. */
void head_drape(MB &b, Fig &f, float wide, float peak, float open)
{
    float s = f.s, rx = f.head_rx, ry = f.head_ry, rz = f.head_rz, cy = f.head_cy;
    float rm = f.head_rz * 1.2f - 0.012f * s;
    Ring r[4] = { rgr(0.015f * s, rm),
                  rg(cy - 0.1f * ry, rx * wide, rz * (wide - 0.12f), rz * (wide + 0.02f), 0, -0.006f * s),
                  rg(cy + ry * 1.04f, rx * 0.74f * wide / 1.3f, rz * 0.6f, rz * 0.96f, 0, -0.02f * s),
                  rg(cy + ry * peak, rx * 0.14f, rz * 0.1f, rz * 0.2f, 0, peak > 1.2f ? -rz * 0.7f : -rz * 0.1f) };
    /* lined above the chin, where its inside shows about the face */
    int sg = b.segs(7);
    loft(b, r, 2, sg, 0, RV_PI * 0.5f + open, RV_PI * 2.5f - open);
    loft(b, r + 1, 3, sg, 0, RV_PI * 0.5f + open, RV_PI * 2.5f - open, 0, &f.hat2_c);
    f.top = cy + ry * peak;
}

void build_hat(MB &b, Fig &f)
{
    float s = f.s, rx = f.head_rx, ry = f.head_ry, rz = f.head_rz, cy = f.head_cy;
    int hs = esegs(b, 8);
    float hph = face_ph(hs);
    if (f.creature) { rx *= 1.3f; rz *= 1.28f; ry *= 1.05f; }   /* its head is square */
    b.color(f.hat_c);
    switch (f.hat) {
    case HAT_TOP: {
        float y0 = cy + ry * 0.42f, h = 0.17f * s;
        Ring r[2] = { rg(y0, rx * 1.12f, rz * 1.08f, rz * 1.08f), rg(y0 + h, rx * 1.19f, rz * 1.14f, rz * 1.14f) };
        loft(b, r, 2, hs, L_FLAT | L_CAPTOP, hph, hph + RV_TAU);
        /* its band */
        if (b.detail >= 3) {
            Ring q[2] = { grow(r[0], 0.002f * s), grow(rlerp(r[0], r[1], 0.22f), 0.002f * s) };
            q[0].y += 0.004f * s;
            b.color(colscale(f.hat_c, 0.55f));
            lofts(b, q, 2, hs, hph, L_FLAT);
        }
        brim(b, f, y0, rx * 1.65f, rz * 1.5f, hs);
        f.top = y0 + h;
        break;
    }
    case HAT_BOWLER: {
        float y0 = cy + ry * 0.45f;
        b.push();
        b.translate(0, y0, 0);
        blob(b, rx * 1.15f, 0.12f * s, rz * 1.12f, hs, b.detail >= 2 ? 3 : 2, RV_PI * 0.5f);
        b.pop();
        brim(b, f, y0, rx * 1.48f, rz * 1.38f, hs);
        f.top = y0 + 0.12f * s;
        break;
    }
    case HAT_CAP:
        if (f.woman) {
            float y0 = cy + ry * 0.3f;
            b.push();
            b.translate(0, y0, -rz * 0.1f);
            blob(b, rx * 1.24f, ry * 0.8f, rz * 1.22f, hs, 3, RV_PI * 0.56f, RV_PI / 2, 0.05f);
            b.pop();
            f.top = y0 + ry * 0.8f;
        } else if (f.dress == DR_SAILOR) {
            float y0 = cy + ry * 0.5f;
            b.push();
            b.translate(0, y0, 0);
            b.cyl(rx * 1.14f, rx * 1.32f, 0.066f * s, hs, 2);
            b.pop();
            f.top = y0 + 0.066f * s;
        } else {
            float y0 = cy + ry * 0.48f;
            b.push();
            b.translate(0, y0, 0.012f * s);
            b.rotate_x(0.14f);
            blob(b, rx * 1.2f, 0.065f * s, rz * 1.24f, hs, 2, RV_PI * 0.5f);
            V3 BL = v3(-rx * 0.85f, 0.004f * s, rz * 0.98f), BR = v3(rx * 0.85f, 0.004f * s, rz * 0.98f);
            V3 FR = v3(rx * 0.75f, -0.014f * s, rz * 0.98f + 0.065f * s), FL = v3(-rx * 0.75f, -0.014f * s, rz * 0.98f + 0.065f * s);
            b.fquad(BL, FL, FR, BR);
            b.color(colscale(f.hat_c, 0.6f));
            b.fquad(BR, FR, FL, BL);
            b.pop();
            f.top = y0 + 0.065f * s;
        }
        break;
    case HAT_BONNET: {
        b.push();
        b.translate(0, cy + 0.12f * ry, -0.02f * s);
        b.rotate_x(RV_PI * 0.5f - 0.35f);
        Ring r[3] = { rg(-rz * 1.12f, rx * 0.3f, ry * 0.25f, ry * 0.4f),
                      rg(-rz * 0.15f, rx * 1.16f, ry * 0.9f, ry * 1.12f),
                      rg(rz * 0.78f, rx * 1.38f, ry * 0.95f, ry * 1.32f) };
        Col lin = colscale(f.hat_c, 0.6f);
        loft(b, r, 3, hs, 0, RV_PI * 0.5f + 1.0f, RV_PI * 2.5f - 1.0f, 0, &lin);
        if (f.straw) {
            /* a straw bonnet wears a ribbon over its crown */
            Ring q[2] = { grow(ring_at(r, 3, rz * 0.18f), 0.005f * s), grow(ring_at(r, 3, rz * 0.4f), 0.005f * s) };
            b.color(f.hat2_c);
            loft(b, q, 2, hs, 0, RV_PI * 0.5f + 1.0f, RV_PI * 2.5f - 1.0f);
        }
        b.pop();
        /* the ribbon, tied under the chin */
        b.color(f.hat2_c);
        float y = cy - ry * 0.98f, z = rz * 0.45f, q = 0.022f * s;
        b.ftri(v3(0, y, z), v3(-q * 1.4f, y + q * 0.6f, z), v3(-q * 1.4f, y - q * 0.6f, z));
        b.ftri(v3(0, y, z), v3(q * 1.4f, y - q * 0.6f, z), v3(q * 1.4f, y + q * 0.6f, z));
        f.top = cy + ry * 1.3f;
        break;
    }
    case HAT_VEIL:
        head_drape(b, f, 1.2f, 1.12f, 0.62f);
        break;
    case HAT_HOOD:
        head_drape(b, f, 1.36f, 1.3f, 0.58f);
        break;
    case HAT_WIMPLE: {
        /* the white wimple close about the throat and under the chin, the veil over it */
        b.color(f.hat2_c);
        Ring g[2] = { rgr(0.0f, f.head_rz * 1.2f - 0.018f * s),
                      rg(cy - ry * 0.62f, rx * 1.0f, rz * 1.0f, rz * 0.9f) };
        lofts(b, g, 2, b.segs(8), 0);
        b.color(f.hat_c);
        head_drape(b, f, 1.28f, 1.22f, 0.5f);
        break;
    }
    case HAT_WITCH: {
        float y0 = cy + ry * 0.48f;
        brim(b, f, y0, 0.21f * s, 0.21f * s, hs);
        /* the cone bends back towards its tip, all one surface */
        Ring r[3] = { rg(y0, rx * 1.14f, rz * 1.12f, rz * 1.12f),
                      rg(y0 + 0.2f * s, 0.05f * s, 0.05f * s, 0.05f * s, 0.006f * s, -0.02f * s),
                      rg(y0 + 0.31f * s, 0.006f * s, 0.006f * s, 0.006f * s, 0.03f * s, -0.1f * s) };
        lofts(b, r, 3, hs, hph, L_CAPTOP);
        f.top = y0 + 0.31f * s;
        break;
    }
    case HAT_SOUWESTER: {
        float y0 = cy + ry * 0.36f;
        b.push();
        b.translate(0, y0, -0.004f * s);
        blob(b, rx * 1.16f, 0.1f * s, rz * 1.13f, hs, 2, RV_PI * 0.5f);
        b.pop();
        /* the brim short and turned up in front, clear of the eyes, and
         * long behind, down over the neck */
        Ring r[2] = { rg(y0 - 0.055f * s, rx * 1.9f, rz * 1.5f, rz * 2.2f, 0, -0.01f * s, 0.04f * s),
                      rg(y0 + 0.004f * s, rx * 1.14f, rz * 1.11f, rz * 1.11f, 0, -0.004f * s) };
        loft(b, r, 2, hs, L_FLAT, 0, RV_TAU, 0, &f.hat2_c);
        f.top = y0 + 0.1f * s;
        break;
    }
    case HAT_HELM: {
        Ring r[2] = { rg(-0.015f * s, rx * 1.42f, rz * 1.3f, rz * 1.22f), rg(cy + ry * 1.04f, rx * 1.36f, rz * 1.24f, rz * 1.18f) };
        lofts(b, r, 2, hs, hph, L_FLAT | L_CAPTOP);
        Surf hsf = surf(r, 2, hs, hph);
        b.color(hc(0x101012));
        float ey = cy + 0.12f * ry;
        panel(b, hsf, -rx * 0.95f, rx * 0.95f, ey - 0.009f * s, -rx * 0.95f, rx * 0.95f, ey + 0.009f * s, false, 0.003f * s);
        b.color(colscale(f.hat_c, 0.8f));
        panel(b, hsf, -0.007f * s, 0.007f * s, cy - 0.7f * ry, -0.007f * s, 0.007f * s, ey - 0.012f * s, false, 0.003f * s);
        f.top = cy + ry * 1.04f;
        break;
    }
    case HAT_TRICORN: {
        float y0 = cy + ry * 0.48f, yh = y0 + 0.075f * s, ri = rx * 1.05f, ro = 0.2f * s;
        b.push();
        b.translate(0, y0, 0);
        blob(b, rx * 1.12f, 0.075f * s, rz * 1.1f, hs, 2, RV_PI * 0.5f);
        b.pop();
        for (int k = 0; k < 3; ++k) {
            float a0 = RV_PI * 0.5f + RV_TAU * (float)k / 3.0f, a1 = a0 + RV_TAU / 3.0f;
            V3 I0 = v3(ri * rv_cos(a0), y0, ri * rv_sin(a0) * rz / rx), I1 = v3(ri * rv_cos(a1), y0, ri * rv_sin(a1) * rz / rx);
            V3 O0 = v3(ro * rv_cos(a0), yh, ro * rv_sin(a0)), O1 = v3(ro * rv_cos(a1), yh, ro * rv_sin(a1));
            b.color(f.hat_c);
            b.fquad2(I0, I1, O1, O0);
            if (b.detail >= 2) {
                b.color(f.hat2_c);
                b.fquad2(O0, O1, O1 + v3(0, 0.008f * s, 0), O0 + v3(0, 0.008f * s, 0));
            }
        }
        f.top = yh + 0.008f * s;
        break;
    }
    default:
        break;
    }
}

void build_head(MB &b, Fig &f)
{
    float s = f.s, rx = f.head_rx, ry = f.head_ry, rz = f.head_rz, cy = f.head_cy;
    int sg = b.segs(7), rings = b.detail >= 2 ? 4 : 3;
    f.top = cy + ry;
    bool helm = f.hat == HAT_HELM;
    bool covered = helm || f.hat == HAT_HOOD || f.hat == HAT_WIMPLE || f.hat == HAT_VEIL;
    if (!helm) {
        b.color(f.skin);
        b.push();
        b.translate(0, cy, 0);
        if (f.creature) {
            b.box(-rx, -ry, -rz, rx, ry * (covered ? 0.6f : f.hat != HAT_NONE ? 0.72f : 0.95f), rz);
            /* the bolts in its neck */
            b.color(hc(0x5a5c60));
            b.box(-rx * 1.25f, -ry - 0.03f * s, -0.012f * s, rx * 1.25f, -ry - 0.008f * s, 0.012f * s, 63 & ~(4 | 8));
            b.color(f.skin);
        } else blob(b, rx, ry, rz, sg, rings);
        b.pop();
        build_face(b, f, sg, rings);
    }
    /* where a mouth would be drawn on the face, clear of what is painted
     * there; a beard brings it out to its own surface */
    float my = f.creature ? cy - 0.55f * ry + 0.004f * s : cy - 0.5f * ry;
    f.mouth = v3(0, my, (f.creature ? rz * 1.0f : rz * face_depth(f, sg, rings, 0, -0.5f)) + 0.0025f);
    if (!covered) build_hair(b, f);
    if (!helm) {
        build_beard(b, f);
        if (f.specs) build_specs(b, f);
    }
    build_hat(b, f);
}


/* ------------------------------------------------------- arms and legs */

/* The arm is two parts. The sleeve hangs from a round cap about the
 * shoulder joint, which turns in place inside the torso's shoulder however
 * the arm swings; the upper arm and the forearm end in caps about the
 * elbow, so that it closes whichever way it bends. The forearm's end is
 * closed by the cuff, out of which comes the hand. */
struct ArmDims { float ox, ey, wx, wy, wz; };

ArmDims arm_dims(const Fig &f, int side)
{
    ArmDims d;
    d.ox = (float)side * 0.009f * f.s;              /* the elbow, from the shoulder */
    d.ey = -f.ua;
    d.wx = (float)side * 0.011f * f.s;              /* the wrist, from the elbow */
    d.wy = -f.fa * rv_cos(f.bend);
    d.wz = f.fa * rv_sin(f.bend);
    return d;
}

/* the faces of a sleeve: odd, so the right arm's start half a turn round */
int arm_segs(const MB &b) { return b.segs(5); }
float arm_ph(int sg, int side) { return side > 0 ? 0.0f : ((sg & 1) ? RV_PI : 0.0f); }

/* the radius of the sleeve at the elbow */
float elbow_r(const Fig &f)
{
    return f.arm_r * (f.sl == SL_WIDE ? 1.18f : f.sl == SL_PUFF ? 0.8f : f.sl == SL_RAGGED ? 0.95f : 0.9f);
}

void build_arm(MB &b, const Fig &f, int side)
{
    float s = f.s, ar = f.arm_r, rc = f.rc;
    int sg = arm_segs(b);
    float ph = arm_ph(sg, side);
    ArmDims d = arm_dims(f, side);
    float re = elbow_r(f);
    Ring r[4];
    int n = 0;
    r[n++] = rgr(d.ey, re, d.ox, 0);
    if (f.sl == SL_PUFF) {
        r[n++] = rgr(-f.ua * 0.5f, ar * 1.42f, d.ox * 0.5f, 0);
        r[n++] = rgr(-0.15f * rc, rc * 1.18f);
    } else r[n++] = rgr(-0.1f * rc, rc);
    b.color(f.sleeve);
    lofts(b, r, n, sg, ph, L_CAPTOP | L_CAPBOT, 0, rc * 0.78f);
    if (f.pauldron) {
        b.color(f.metal);
        b.push();
        b.translate(0, 0.005f * s, 0);
        blob(b, rc * 1.42f, rc * 1.12f, rc * 1.32f, b.segs(6), 2, RV_PI * 0.6f);
        b.pop();
    }
}

void build_forearm(MB &b, const Fig &f, int side)
{
    float s = f.s, ar = f.arm_r;
    int sg = arm_segs(b);
    float ph = arm_ph(sg, side);
    ArmDims d = arm_dims(f, side);
    float re = elbow_r(f), dome = re * 0.8f;
    Ring top = rgr(0, re);
    Ring wrist = rgr(d.wy, ar * (f.sl == SL_PUFF ? 0.7f : 0.78f), d.wx, d.wz);
    b.color(f.sleeve);
    if (f.sl == SL_WIDE) {
        /* a wide sleeve, dark inside */
        wrist = rgr(d.wy + 0.02f * s, ar * 1.8f, d.wx, d.wz);
        Ring q[2] = { wrist, top };
        lofts(b, q, 2, sg, ph, L_CAPTOP, 0, dome);
        ring_cap(b, wrist, sg, ph, false, colscale(f.sleeve, 0.35f));
    } else if (f.sl == SL_RAGGED) {
        /* torn off half way down the forearm, the arm bare below */
        float t = 0.55f;
        Ring q[2] = { rgr(d.wy * t, ar * 1.0f, d.wx * t, d.wz * t), top };
        Col in = colscale(f.sleeve, 0.4f);
        loft(b, q, 2, sg, L_CAPTOP | L_FLAT, ph, ph + RV_TAU, 0.045f * s, &in, 0, dome);
        Ring fa[2] = { rgr(d.wy, ar * 0.62f, d.wx, d.wz), rgr(d.wy * (t - 0.2f), ar * 0.74f, d.wx * (t - 0.2f), d.wz * (t - 0.2f)) };
        b.color(f.skin);
        lofts(b, fa, 2, sg, ph);
    } else {
        Ring q[2] = { wrist, top };
        lofts(b, q, 2, sg, ph, L_CAPTOP, 0, dome);
        if (b.detail >= 3) {
            /* a cuff, the shirt's under a coat's sleeve */
            V3 u = norm(v3(d.wx, d.wy, d.wz));
            float cl = 0.016f * s;
            Ring c[2] = { rgr(d.wy + u.y * cl, wrist.rx * 0.93f, d.wx + u.x * cl, d.wz + u.z * cl), wrist };
            b.color(f.cuff);
            lofts(b, c, 2, sg, ph, L_CAPBOT);
        } else ring_cap(b, wrist, sg, ph, false, f.cuff);
    }
    /* the hand: flat, its palm to the thigh */
    b.color(f.hand);
    b.push();
    b.translate(d.wx, d.wy, d.wz);
    b.rotate_x(-f.bend);
    float k = f.huge ? 1.3f : 1.0f;
    float hw = 0.03f * s * k, ht = 0.015f * s * k, hl = 0.085f * s * k;
    b.box(-ht, -hl, -hw, ht, 0.012f * s, hw, 63 & ~8);
    b.pop();
}

/* A shoe or a foot: heel at z0, toe at z1, its heel rising to yh (up into
 * the trouser or the stocking, which is closed at the bottom) and sloping
 * down to the toe. */
void foot(MB &b, float fw, float y0, float yh, float yt, float z0, float z1, bool sole)
{
    V3 b0 = v3(-fw, y0, z0), b1 = v3(fw, y0, z0), b2 = v3(fw * 0.9f, y0, z1), b3 = v3(-fw * 0.9f, y0, z1);
    V3 t0 = v3(-fw * 0.92f, yh, z0 * 0.8f), t1 = v3(fw * 0.92f, yh, z0 * 0.8f), t2 = v3(fw * 0.8f, yt, z1), t3 = v3(-fw * 0.8f, yt, z1);
    if (sole) b.fquad(b0, b1, b2, b3);
    b.fquad(t0, t3, t2, t1);
    b.fquad(b3, b2, t2, t3);
    b.fquad(b1, b0, t0, t1);
    b.fquad(b0, b3, t3, t0);
    b.fquad(b2, b1, t1, t2);
}

void build_leg(MB &b, const Fig &f, int side)
{
    float s = f.s, hy = f.hip_y;
    /* a face at the front of each leg, so that the two mirror each other */
    int sg = b.detail >= 1 ? 5 : 3;
    float ph = face_ph(sg);
    float top = 0.02f * s, ky = f.knee_l, ay = -hy + f.foot_h * 1.05f;
    float hem = ay - 0.012f * s;
    Ring r[3];
    bool boots = f.ft == FT_TALL || f.ft == FT_GAITER;
    switch (f.lw) {
    case LW_SKIRTED:
        /* stockings, under the skirt */
        r[0] = rgr(hem, f.ankle_r * 0.95f);
        r[1] = rgr(top, f.thigh_r * 0.9f);
        b.color(f.leg);
        lofts(b, r, 2, 4, face_ph(4), L_CAPBOT);
        break;
    case LW_BREECHES:
    case LW_SHORTS: {
        float kb = ky + (f.lw == LW_SHORTS ? 0.05f : -0.03f) * s;
        r[0] = rgr(kb, f.knee_r * (f.lw == LW_SHORTS ? 1.12f : 1.04f));
        r[1] = rgr(top, f.thigh_r);
        b.color(f.leg);
        lofts(b, r, 2, sg, ph, boots ? 0 : L_CAPBOT);
        if (!boots) {
            r[0] = rgr(hem, f.ankle_r * 0.8f);
            r[1] = rgr(kb + 0.02f * s, f.knee_r * 0.92f);
            b.color(f.stock);
            lofts(b, r, 2, sg, ph, L_CAPBOT);
        }
        break;
    }
    default: {
        float fl = f.lw == LW_FLARED ? 1.4f : 1.12f, y0 = hem;
        if (f.rag > 0) {
            /* torn off above the ankle, the shin bare below */
            y0 = ay + 0.09f * s;
            Ring sh[2] = { rgr(hem, f.ankle_r * 0.72f), rgr(y0 + 0.05f * s, f.ankle_r * 0.86f) };
            b.color(f.skin);
            lofts(b, sh, 2, sg, ph, L_CAPBOT);
        }
        int nr = 0;
        r[nr++] = rgr(y0, f.ankle_r * fl);
        if (f.lw == LW_FLARED) r[nr++] = rgr(ky, f.knee_r);
        r[nr++] = rgr(top, f.thigh_r);
        b.color(f.leg);
        if (f.rag > 0) {
            Col in = colscale(f.leg, 0.4f);
            loft(b, r, nr, sg, L_FLAT, ph, ph + RV_TAU, f.rag * 0.6f, &in);
        } else lofts(b, r, nr, sg, ph, boots ? 0 : L_CAPBOT);
        break;
    }
    }
    if (boots) {
        /* the shaft of a riding boot or a gaiter, closed at its top about the leg */
        float tb = ky + (f.ft == FT_TALL ? 0.03f : -0.02f) * s;
        r[0] = rgr(hem, f.ankle_r * 1.2f);
        r[1] = rgr(tb, f.knee_r * 1.2f);
        b.color(f.shaft);
        lofts(b, r, 2, sg, ph, L_CAPBOT);
        ring_cap(b, r[1], sg, ph, true, colscale(f.shaft, 0.6f));
    }
    b.color(f.boot);
    float fw = f.foot_w * 0.5f, fh = f.foot_h, fl = f.foot_l;
    if (f.ft == FT_BARE) { fw *= 0.85f; fh *= 0.6f; fl *= 0.92f; }
    if (f.ft == FT_SHOE) fh *= 0.8f;
    foot(b, fw, -hy, hem + 0.025f * s, -hy + fh * 0.55f, -0.055f * s, fl - 0.055f * s, b.detail >= 3);
    (void)side;
}


/* --------------------------------------- how far the clothes let it move */

/* the depth of a ring in front of (or behind) its centre at x; the middles
 * of its faces when sg is given, else its corners */
float ring_depth(const Ring &r, float x, int sg, bool back)
{
    float t = x / rv_max(r.rx, 1e-4f);
    float d = (back ? r.zb : r.zf) * rv_sqrt(rv_max(0.0f, 1.0f - t * t));
    return sg > 0 ? d * rv_cos(RV_PI / (float)sg) : d;
}

/* the radius of a leg at height y below the hip */
float leg_r(const Fig &f, float y)
{
    return rv_lerp(f.thigh_r, f.ankle_r * 1.12f, rv_clampf(-y / f.hip_y, 0, 1));
}

enum { F_FRONT = 1, F_BACK = 2, F_LEGBACK = 4, F_SEAT = 8 };

/* The shears lo..hi (z moved forward by c for each unit below the pivot
 * at py) under which a garment's rings, squashed by sy about the pivot,
 * hold a leg swung forward by th: F_FRONT covers the leg's front, F_BACK
 * covers its back when it and the garment swing back as far, F_LEGBACK
 * keeps the garment behind the leg's back near the hip (when sitting) and
 * F_SEAT keeps it outside the seat of the trousers. */
void shear_range(const Fig &f, const Ring *r, int n, int sg, float py, float sy, float th, int what,
                 float &lo, float &hi)
{
    float m = 0.01f * f.s, t = rv_tan(th), ct = rv_cos(th);
    lo = 0;
    hi = 1e6f;
    float ylo = py + sy * (r[0].y - py), yhi = rv_min(0.0f, py + sy * (r[n - 1].y - py));
    for (int i = 0; i <= 10; ++i) {
        float y = rv_lerp(ylo, yhi, (float)i / 10.0f);
        float d = py - y;
        if (d < 0.02f * f.s) continue;
        Ring q = ring_at(r, n, py + (y - py) / sy);
        float zf = q.cz + ring_depth(q, f.hip_x, sg, false), zb = q.cz - ring_depth(q, f.hip_x, sg, true);
        float lc = -y * t, rl = leg_r(f, y) / ct;
        if (what & F_FRONT) lo = rv_max(lo, (lc + rl + m - zf) / d);
        if (what & F_BACK) lo = rv_max(lo, (zb + lc + rl + m) / d);
        if (what & F_LEGBACK) hi = rv_min(hi, (lc - rl - m - zb) / d);
        if ((what & F_SEAT) && f.npr && y >= f.pr[0].y) {
            Ring p = ring_at(f.pr, f.npr, y);
            hi = rv_min(hi, (-ring_depth(p, f.hip_x, 0, true) - m - zb) / d);
            if (what & F_BACK) hi = rv_min(hi, (zf - ring_depth(p, f.hip_x, 0, false) - m) / d);
        }
    }
}

/* how the legs, the arms and the clothes may move, worked out once */
void motion_limits(CharModel *cm, const Fig &f)
{
    float L = f.hip_y;
    cm->stride = 0.62f;
    cm->flap_k = 0;
    cm->arm_back = 3.2f;
    cm->arm_out_max = 2.0f;
    cm->sit_leg = rv_acos(0.55f);
    cm->sit_k = 0;
    cm->arm_rest = f.nskr ? 0.13f : f.nfr ? 0.1f : 0.06f;
    if (f.nskr) {
        float py = f.sk_y;
        cm->skirt_len = py - f.skr[0].y;
        float lo, hi, th = 0.62f;
        for (; th > 0.1f; th -= 0.02f) {
            shear_range(f, f.skr, f.nskr, f.ssg, py, 1.0f, th, F_FRONT | F_BACK, lo, hi);
            if (lo <= 0.001f) break;
        }
        cm->stride = th;
        /* sitting: the legs as far forward as the skirt, drawn forward over
         * them, can hold, the hem resting on the ground */
        for (th = 0.99f; th > 0.4f; th -= 0.03f) {
            float sy = (cm->skirt_len - L * (1.0f - rv_cos(th))) / cm->skirt_len;
            shear_range(f, f.skr, f.nskr, f.ssg, py, sy, th, F_FRONT | F_LEGBACK, lo, hi);
            if (lo <= hi) break;
        }
        cm->sit_leg = th;
        cm->sit_k = lo + rv_min(0.08f, (hi - lo) * 0.3f);
    }
    if (f.ct == CT_CLOAK) {
        /* the legs stride out of its open front but must not push out its back */
        float lo, hi, th = cm->stride;
        for (; th > 0.1f; th -= 0.02f) {
            shear_range(f, f.cr, 2, 12, 0, 1.0f, th, F_BACK, lo, hi);
            if (lo <= 0.001f) break;
        }
        cm->stride = th;
        cm->arm_back = 0.2f;
        cm->arm_out_max = 0.14f;
        cm->arm_rest = 0.08f;
    }
    if (f.nfr) {
        int what = 0, sit = 0;
        switch (f.ct) {
        case CT_FROCK:
        case CT_JACKET: what = F_FRONT | F_BACK | F_SEAT; sit = F_FRONT | F_SEAT; break;
        case CT_TAILS: what = F_BACK; break;
        case CT_TABARD: what = F_FRONT; sit = F_FRONT; break;
        default: what = F_FRONT; sit = F_FRONT; break;
        }
        float lo = 0, hi = 0, th = cm->stride;
        for (; th > 0.12f; th -= 0.02f) {
            shear_range(f, f.fr, f.nfr, 0, f.fl_y, 1.0f, th, what, lo, hi);
            if (lo <= hi) break;
        }
        cm->stride = th;
        cm->flap_k = lo / rv_tan(th);
        if (sit) {
            for (th = 0.99f; th > 0.4f; th -= 0.03f) {
                shear_range(f, f.fr, f.nfr, 0, f.fl_y, 1.0f, th, sit, lo, hi);
                if (lo <= hi) break;
            }
            cm->sit_leg = th;
            cm->sit_k = lo + rv_min(0.05f, (hi - lo) * 0.3f);
        }
    }
}

/* -------------------------------------------------------- random looks */

struct WPick { u8 v, w; };

int wpick(Rng &r, const WPick *p, int n)
{
    int tot = 0;
    for (int i = 0; i < n; ++i) tot += p[i].w;
    int k = r.below(tot);
    for (int i = 0; i < n; ++i) {
        if (k < p[i].w) return p[i].v;
        k -= p[i].w;
    }
    return p[0].v;
}

const WPick MEN_DRESS[] = {
    { DR_FROCK_COAT, 14 }, { DR_GENTLEMAN, 8 }, { DR_FISHER, 12 }, { DR_SAILOR, 7 }, { DR_WORKMAN, 14 },
    { DR_DOCTOR, 4 }, { DR_KEEPER, 7 }, { DR_SERVANT, 7 }, { DR_CASSOCK, 4 }, { DR_CLOAK, 2 }
};
const WPick WOMEN_DRESS[] = {
    { DR_DRESS, 16 }, { DR_LADY, 8 }, { DR_MOURNING, 7 }, { DR_APRON, 12 }, { DR_SERVANT, 8 }, { DR_NIGHTGOWN, 2 }
};

/* 0 for men, 1 for women, -1 for either */
int dress_sex(int d)
{
    switch (d) {
    case DR_FROCK_COAT: case DR_CASSOCK: case DR_FISHER: case DR_SAILOR: case DR_GENTLEMAN: case DR_MONK_ROBE:
    case DR_KNIGHT: case DR_DOCTOR: case DR_KEEPER: case DR_WORKMAN:
        return 0;
    case DR_DRESS: case DR_MOURNING: case DR_NIGHTGOWN: case DR_APRON: case DR_LADY: case DR_NUN_HABIT:
        return 1;
    default:
        return -1;
    }
}

int pick_hat(Rng &r, int dress, int sex)
{
    float f = r.f();
    if (!sex && (dress == DR_DRESS || dress == DR_LADY || dress == DR_MOURNING))
        return f < 0.6f ? HAT_TOP : f < 0.75f ? HAT_BOWLER : HAT_NONE;
    if (!sex && dress == DR_APRON) return f < 0.4f ? HAT_CAP : HAT_NONE;
    if (sex && dress_sex(dress) == 0 && dress != DR_FISHER)
        return f < 0.4f ? HAT_BONNET : f < 0.55f ? HAT_TOP : HAT_NONE;
    if (sex && dress == DR_CLOAK) return f < 0.35f ? HAT_HOOD : f < 0.7f ? HAT_BONNET : f < 0.8f ? HAT_TRICORN : HAT_NONE;
    switch (dress) {
    case DR_FROCK_COAT: return f < 0.5f ? HAT_TOP : f < 0.8f ? HAT_BOWLER : HAT_NONE;
    case DR_GENTLEMAN: return f < 0.7f ? HAT_TOP : f < 0.9f ? HAT_BOWLER : HAT_NONE;
    case DR_DOCTOR: return f < 0.55f ? HAT_TOP : f < 0.85f ? HAT_BOWLER : HAT_NONE;
    case DR_FISHER: return f < 0.45f ? HAT_SOUWESTER : f < 0.9f ? HAT_CAP : HAT_NONE;
    case DR_SAILOR: return f < 0.8f ? HAT_CAP : HAT_NONE;
    case DR_WORKMAN: return f < 0.6f ? HAT_CAP : f < 0.8f ? HAT_BOWLER : HAT_NONE;
    case DR_KEEPER: return f < 0.6f ? HAT_CAP : f < 0.85f ? HAT_BOWLER : HAT_NONE;
    case DR_SERVANT: return sex ? (f < 0.8f ? HAT_CAP : HAT_NONE) : (f < 0.2f ? HAT_BOWLER : HAT_NONE);
    case DR_CASSOCK: return f < 0.3f ? HAT_TOP : HAT_NONE;
    case DR_DRESS: return f < 0.5f ? HAT_BONNET : HAT_NONE;
    case DR_LADY: return f < 0.7f ? HAT_BONNET : HAT_NONE;
    case DR_MOURNING: return f < 0.7f ? HAT_VEIL : HAT_BONNET;
    case DR_APRON: return f < 0.5f ? HAT_CAP : f < 0.7f ? HAT_BONNET : HAT_NONE;
    case DR_WITCH_ROBE: return f < 0.6f ? HAT_WITCH : HAT_HOOD;
    case DR_MONK_ROBE: return f < 0.8f ? HAT_HOOD : HAT_NONE;
    case DR_NUN_HABIT: return HAT_WIMPLE;
    case DR_KNIGHT: return f < 0.7f ? HAT_HELM : HAT_NONE;
    case DR_CHILD: return sex ? (f < 0.3f ? HAT_BONNET : HAT_NONE) : (f < 0.4f ? HAT_CAP : HAT_NONE);
    case DR_RAGS: return f < 0.7f ? HAT_NONE : f < 0.9f ? HAT_CAP : HAT_HOOD;
    case DR_CLOAK: return f < 0.5f ? HAT_TRICORN : f < 0.7f ? HAT_TOP : f < 0.85f ? HAT_HOOD : HAT_NONE;
    default: return HAT_NONE;
    }
}

int pick_hair(Rng &r, int sex, int age, int dress)
{
    float f = r.f();
    if (dress == DR_MONK_ROBE) return f < 0.7f ? HAIR_BALD : HAIR_SHORT;
    if (dress == DR_WITCH_ROBE) return f < 0.6f ? HAIR_WILD : HAIR_LONG;
    if (dress == DR_RAGS) return f < 0.6f ? HAIR_WILD : sex ? HAIR_LONG : HAIR_SHORT;
    if (dress == DR_NIGHTGOWN) return sex ? (f < 0.75f ? HAIR_LONG : HAIR_BRAID) : HAIR_SHORT;
    if (sex) {
        if (age < 14) return f < 0.35f ? HAIR_BRAID : f < 0.65f ? HAIR_LONG : f < 0.85f ? HAIR_RINGLETS : HAIR_BUN;
        return f < 0.45f ? HAIR_BUN : f < 0.6f ? HAIR_RINGLETS : f < 0.75f ? HAIR_BRAID : f < 0.96f ? HAIR_LONG : HAIR_WILD;
    }
    if (dress == DR_KNIGHT) return f < 0.5f ? HAIR_LONG : HAIR_SHORT;
    if (dress == DR_CLOAK && f < 0.4f) return HAIR_LONG;
    float bald = age > 45 ? 0.3f : age > 30 ? 0.1f : 0.0f;
    if (r.chance(bald)) return HAIR_BALD;
    return f < 0.5f ? HAIR_SHORT : f < 0.92f ? HAIR_PARTED : f < 0.96f ? HAIR_LONG : HAIR_WILD;
}

int pick_beard(Rng &r, int sex, int age, int dress)
{
    if (sex || age < 17) return BEARD_NONE;
    float f = r.f();
    if (age < 22 && r.chance(0.6f)) return BEARD_NONE;
    switch (dress) {
    case DR_CASSOCK: return f < 0.85f ? BEARD_NONE : BEARD_FULL;
    case DR_MONK_ROBE: return f < 0.7f ? BEARD_NONE : BEARD_FULL;
    case DR_KNIGHT: return f < 0.5f ? BEARD_NONE : BEARD_FULL;
    case DR_SERVANT: return f < 0.6f ? BEARD_NONE : f < 0.8f ? BEARD_MUTTONCHOPS : BEARD_MOUSTACHE;
    case DR_FISHER:
    case DR_SAILOR:
        return f < 0.35f ? BEARD_NONE : f < 0.75f ? BEARD_FULL : f < 0.9f ? BEARD_MUTTONCHOPS : BEARD_MOUSTACHE;
    case DR_FROCK_COAT:
    case DR_GENTLEMAN:
    case DR_DOCTOR:
        return f < 0.25f ? BEARD_NONE : f < 0.5f ? BEARD_MUTTONCHOPS : f < 0.75f ? BEARD_MOUSTACHE : f < 0.95f ? BEARD_FULL : BEARD_GOATEE;
    default:
        return f < 0.4f ? BEARD_NONE : f < 0.6f ? BEARD_MOUSTACHE : f < 0.8f ? BEARD_FULL : f < 0.95f ? BEARD_MUTTONCHOPS : BEARD_GOATEE;
    }
}

u32 pc(Rng &r, const u32 *a, int n) { return a[r.below(n)]; }
#define PICK(r, a) pc(r, a, RV_COUNT(a))

u32 cmix(u32 a, u32 b, float t)
{
    u32 o = 0;
    for (int sh = 0; sh <= 16; sh += 8) {
        float x = (float)((a >> sh) & 255), y = (float)((b >> sh) & 255);
        int v = (int)(rv_lerp(x, y, rv_clampf(t, 0, 1)) + 0.5f);
        o |= (u32)rv_clamp(v, 0, 255) << sh;
    }
    return o;
}

/* a little lighter or darker */
u32 vary(Rng &r, u32 c, float k)
{
    float m = 1.0f + k * (r.f() * 2.0f - 1.0f);
    return m >= 1.0f ? cmix(c, 0xffffff, (m - 1.0f) * 0.5f) : cmix(c, 0, 1.0f - m);
}

const u32 COAT_COLS[] = { 0x18181c, 0x222226, 0x2c2c31, 0x3a3a3e, 0x1d2537, 0x1f3328, 0x3e2c20, 0x4a1e22, 0x4a4234, 0x55524c };
const u32 VEST_COLS[] = { 0x7a5e26, 0x5e1a20, 0x1f3a2a, 0x6e6a62, 0xb8ab88, 0x1c1c1e, 0x8a6e48, 0x3a2a4a, 0x6a2e1a };
const u32 TROUSER_COLS[] = { 0x4a4844, 0x1e1e20, 0x5e5446, 0x3a3026, 0x6a665e, 0x2a2e38 };
const u32 BLACK_COLS[] = { 0x141416, 0x1a1a1e, 0x222226, 0x1a2032 };
const u32 DRESS_COLS[] = { 0x4e2440, 0x8a8686, 0x1e2e5a, 0x1f3a2a, 0x5e1a26, 0x1a1a1c, 0x5a3e2a, 0x6e4e6e, 0x3e4a5e, 0x7a2a4a, 0x6a5a3a, 0x2a4a4a };
const u32 LADY_COLS[] = { 0x4e2440, 0x8e8a8a, 0x1e2e5a, 0x1e5a3e, 0x7a1e2a, 0x7a5a8a, 0xcfc4a8, 0x1e4a5a, 0x8a6a2a, 0x5a2a5a };
const u32 SHAWL_COLS[] = { 0x8a2a20, 0xc8bc9c, 0x5a5a5a, 0x2e4a2e, 0x6a3a5a, 0x3a3a5a, 0x7a5a3a, 0x6a2a2a };
const u32 WORK_COLS[] = { 0x3a3026, 0x4a4a44, 0x2e2e30, 0x5a4a34, 0x3a3a2e, 0x2e3440 };
const u32 SHIRT_COLS[] = { 0xd8d0bc, 0xc8c0aa, 0x9aa4b4, 0xb8b0a0, 0xa89a88 };
const u32 TWEED_COLS[] = { 0x5a5236, 0x4a4a30, 0x6a5a40, 0x55503c, 0x3e4430 };
const u32 NAVY_COLS[] = { 0x1a2238, 0x1e2a40, 0x232a36, 0x2a2e3a };
const u32 ROBE_COLS[] = { 0x4a3626, 0x1a1818, 0x5a5650, 0x3a2e24 };
const u32 WITCH_COLS[] = { 0x1a1a1a, 0x2a2a2a, 0x1e2a1e, 0x2e1e3a, 0x3a2a1e };
const u32 RAG_COLS[] = { 0x6a5e4e, 0x5a5a50, 0x7a6a50, 0x4a4438, 0x5e5040, 0x6e6a5e };
const u32 TABARD_COLS[] = { 0x8a1e1e, 0x1e3a7a, 0xd8d4c8, 0x1e5a2e, 0x1a1a1a, 0x8a6a1e };
const u32 CROSS_COLS[] = { 0xd8d4c8, 0x8a1e1e, 0xc8a038, 0x1a1a1a };
const u32 CLOAK_COLS[] = { 0x1a1a1a, 0x1e2a1e, 0x1e2438, 0x3a2a1e, 0x4a1e1e };
const u32 LINING_COLS[] = { 0x6a1a1a, 0x8a7a50, 0x3a3a3e, 0x2a3a2a, 0x5a1a3a };
const u32 CHILD_COLS[] = { 0x1e2e5a, 0x5a1e26, 0x3a3a3e, 0x4a3a2a, 0x2e4a3a, 0x6a2a2a, 0x2a4a8a, 0x6a6a8a };
const u32 WORKDRESS_COLS[] = { 0x3a4a5e, 0x5a3e2a, 0x4a4a4e, 0x2e3a4e, 0x6a5a4a, 0x5a2a2a, 0x4a3a4a };
const u32 HAIR_COLS[] = { 0x1a1512, 0x2e2118, 0x4a3322, 0x6a4428, 0x7a3a1e, 0x9a5a2a, 0xa88a5e, 0xc8ac72 };
const WPick HAIR_PICK[] = { { 0, 10 }, { 1, 28 }, { 2, 24 }, { 3, 10 }, { 4, 7 }, { 5, 5 }, { 6, 9 }, { 7, 7 } };
const u32 EYE_COLS[] = { 0x3a5a7a, 0x5a6a6e, 0x4a5a3a, 0x5a3a22, 0x6a4a2a };

void look_colours(Look *lk, Rng &r)
{
    u32 m = 0, t = 0, l = 0;
    bool w = lk->sex == 1;
    switch (lk->dress) {
    case DR_FROCK_COAT: m = PICK(r, COAT_COLS); t = PICK(r, VEST_COLS); l = PICK(r, TROUSER_COLS); break;
    case DR_GENTLEMAN: m = PICK(r, BLACK_COLS); t = PICK(r, VEST_COLS); l = r.chance(0.5f) ? 0x4a4844 : 0x1e1e20; break;
    case DR_DOCTOR: m = PICK(r, BLACK_COLS); t = r.chance(0.5f) ? 0x2e2e30 : 0x5a5a5a; l = r.chance(0.5f) ? 0x3e3e40 : 0x55524e; break;
    case DR_SERVANT:
        if (w) { m = r.chance(0.6f) ? 0x1e1e22 : r.chance(0.5f) ? 0x2a2a3a : 0x3a3a40; t = 0xe8e4da; l = 0x1e1e20; }
        else { m = 0x161618; t = r.chance(0.5f) ? 0x8a7a4a : r.chance(0.5f) ? 0x5a5a5e : 0x1e1e22; l = 0x1e1e20; }
        break;
    case DR_FISHER:
        if (r.chance(0.3f)) { m = 0xa8862e; t = m; }
        else { m = r.chance(0.6f) ? PICK(r, NAVY_COLS) : r.chance(0.5f) ? 0x3a3a3e : 0x4a4234; t = r.chance(0.6f) ? 0xb08f34 : 0x1c1c1c; }
        l = r.chance(0.5f) ? 0x2e2e30 : r.chance(0.5f) ? 0x3a3428 : 0x4a4438;
        break;
    case DR_SAILOR: m = PICK(r, NAVY_COLS); t = r.chance(0.5f) ? 0x1a2238 : 0xd8d4c8; l = r.chance(0.6f) ? m : 0xd8d4c8; break;
    case DR_WORKMAN: m = PICK(r, WORK_COLS); t = PICK(r, SHIRT_COLS); l = r.chance(0.4f) ? 0x4a4034 : r.chance(0.5f) ? 0x3a3a38 : 0x55504a; break;
    case DR_KEEPER: m = PICK(r, TWEED_COLS); t = r.chance(0.5f) ? 0x4a3220 : 0x5a3e26; l = r.chance(0.5f) ? 0x6a5a40 : 0x5a5238; break;
    case DR_CASSOCK: m = 0x141416; t = 0xe8e6e0; l = m; break;
    case DR_MONK_ROBE: m = PICK(r, ROBE_COLS); t = r.chance(0.6f) ? 0xa8946a : 0xd8d0b8; l = m; break;
    case DR_NUN_HABIT: m = r.chance(0.8f) ? 0x141416 : 0x3a2a20; t = 0xe8e6e0; l = m; break;
    case DR_WITCH_ROBE: {
        static const u32 S[] = { 0x4a3a2a, 0x3a3a30, 0x5a2a2a, 0x2a3a2a, 0x4a4a4a };
        m = PICK(r, WITCH_COLS); t = PICK(r, S); l = 0x1e1a18;
        break;
    }
    case DR_KNIGHT:
        m = PICK(r, TABARD_COLS);
        do t = PICK(r, CROSS_COLS); while (t == m || (is_light(t) && is_light(m)));
        l = r.chance(0.5f) ? 0x4e5256 : 0x585a5e;
        break;
    case DR_CHILD:
        m = PICK(r, CHILD_COLS);
        if (w) { t = 0xe6e2d8; l = r.chance(0.6f) ? 0x1e1e20 : 0xd8d4c8; }
        else { t = 0xe6e2d8; l = r.chance(0.5f) ? 0x3a3a3e : r.chance(0.5f) ? 0x4a3e30 : 0x2e2e32; }
        break;
    case DR_RAGS: m = PICK(r, RAG_COLS); t = PICK(r, RAG_COLS); l = cmix(PICK(r, RAG_COLS), 0, 0.3f); break;
    case DR_CLOAK: m = PICK(r, CLOAK_COLS); t = PICK(r, LINING_COLS); l = r.chance(0.5f) ? 0xa89a78 : r.chance(0.5f) ? 0x3a3026 : 0x1e1e20; break;
    case DR_DRESS: m = PICK(r, DRESS_COLS); t = PICK(r, SHAWL_COLS); l = 0x2a2a2e; break;
    case DR_LADY: {
        static const u32 T[] = { 0xd8ccb0, 0x1a1a1a, 0xe0d8c8, 0x5a4a3a };
        m = PICK(r, LADY_COLS); t = PICK(r, T); if (t == m) t = 0xd8ccb0; l = 0x1e1e20;
        break;
    }
    case DR_MOURNING: m = r.chance(0.5f) ? 0x141416 : 0x1a1a1e; t = 0x1e1e22; l = m; break;
    case DR_NIGHTGOWN: m = r.chance(0.6f) ? 0xe4e0d6 : 0xd6cfbf; t = 0xf0ece4; l = m; break;
    case DR_APRON:
        m = PICK(r, WORKDRESS_COLS); t = r.chance(0.6f) ? 0xe6e2d8 : 0xd8d0bc;
        l = w ? PICK(r, SHAWL_COLS) : PICK(r, TROUSER_COLS);
        break;
    default: m = PICK(r, COAT_COLS); t = PICK(r, VEST_COLS); l = PICK(r, TROUSER_COLS); break;
    }
    if (lk->dress != DR_CASSOCK && lk->dress != DR_MOURNING && lk->dress != DR_NUN_HABIT) m = vary(r, m, 0.1f);
    lk->main_col = m;
    lk->trim_col = t;
    lk->lower_col = l;
}

} /* namespace */

/* ------------------------------------------------------------- public */

const char *dress_name(int d) { return d >= 0 && d < DR_COUNT ? DRESS_NAMES[d] : ""; }
const char *hat_name(int h) { return h >= 0 && h < HAT_COUNT ? HAT_NAMES[h] : ""; }
const char *hair_name(int h) { return h >= 0 && h < HAIR_COUNT ? HAIR_NAMES[h] : ""; }
const char *beard_name(int b) { return b >= 0 && b < BEARD_COUNT ? BEARD_NAMES[b] : ""; }

int dress_by_name(const char *s)
{
    if (!s) return -1;
    for (int i = 0; i < DR_COUNT; ++i) if (rv_stricmp(s, DRESS_NAMES[i]) == 0) return i;
    return -1;
}

int hat_by_name(const char *s)
{
    if (!s) return -1;
    for (int i = 0; i < HAT_COUNT; ++i) if (rv_stricmp(s, HAT_NAMES[i]) == 0) return i;
    return -1;
}

int skin_tone_count() { return RV_COUNT(SKIN_TONES); }
u32 skin_tone(int i) { return SKIN_TONES[rv_clamp(i, 0, RV_COUNT(SKIN_TONES) - 1)]; }

/* the level of detail people are built at, 0 (coarse) to 3 */
void char_set_detail(int d) { cb_detail = rv_clamp(d, 0, 3); }

const char *hair_word(u32 col)
{
    float r = (float)((col >> 16) & 255) / 255.0f, g = (float)((col >> 8) & 255) / 255.0f, b = (float)(col & 255) / 255.0f;
    float mx = rv_max(r, rv_max(g, b)), mn = rv_min(r, rv_min(g, b));
    float lum = r * 0.3f + g * 0.59f + b * 0.11f, sat = mx > 0.0f ? (mx - mn) / mx : 0.0f;
    if (sat < 0.2f && lum > 0.55f) return lum > 0.78f ? "white" : "grey";
    if (sat < 0.3f && lum > 0.45f) return "greying";
    if (lum < 0.09f) return "black";
    if (lum < 0.15f) return "dark";
    if (r > g * 1.6f) return lum > 0.3f ? "red" : "auburn";
    if (lum < 0.3f) return "brown";
    return lum < 0.6f ? "fair" : "golden";
}

void look_random(Look *lk, Rng &r, int sex, int age, int dress, int hat)
{
    rv_memset(lk, 0, sizeof *lk);
    if (dress >= DR_COUNT) dress = -1;
    if (hat >= HAT_COUNT) hat = -1;
    if (sex > 1) sex = 1;
    if (sex < 0 && dress >= 0) {
        sex = dress_sex(dress);
        if (sex < 0 && dress == DR_WITCH_ROBE) sex = r.chance(0.8f) ? 1 : 0;
    }
    if (sex < 0) sex = r.below(2);
    if (age < 0) {
        int lo = 17, hi = 72;
        switch (dress) {
        case DR_CHILD: lo = 5; hi = 13; break;
        case DR_KNIGHT: lo = 20; hi = 50; break;
        case DR_LADY: lo = 18; hi = 55; break;
        case DR_NIGHTGOWN: lo = 9; hi = 40; break;
        case DR_SAILOR: lo = 16; hi = 50; break;
        case DR_WITCH_ROBE: lo = 35; hi = 85; break;
        default: break;
        }
        age = (r.range(lo, hi) + r.range(lo, hi)) / 2;
    }
    age = rv_clamp(age, 1, 120);
    if (dress < 0) {
        if (age < 14) dress = DR_CHILD;
        else dress = sex ? wpick(r, WOMEN_DRESS, RV_COUNT(WOMEN_DRESS)) : wpick(r, MEN_DRESS, RV_COUNT(MEN_DRESS));
    }
    if (hat < 0) hat = pick_hat(r, dress, sex);
    lk->sex = (u8)sex;
    lk->age = (u8)age;
    lk->dress = (u8)dress;
    lk->hat = (u8)hat;

    /* stature */
    float h;
    if (age < 14) h = 1.0f + (float)(age - 5) * 0.055f + r.f(-0.04f, 0.04f);
    else if (age < 17) h = sex ? r.f(1.46f, 1.64f) : r.f(1.5f, 1.74f);
    else if (sex) h = (r.f(1.52f, 1.72f) + r.f(1.52f, 1.72f)) * 0.5f;
    else h = (r.f(1.62f, 1.88f) + r.f(1.62f, 1.88f)) * 0.5f;
    if (age > 65) h -= 0.03f;
    if (age < 14) h = rv_clampf(h, 1.0f, 1.45f);
    lk->height = h;
    if (age < 14) lk->build = (u8)(r.chance(0.4f) ? 0 : 1);
    else {
        float f = r.f(), stout = 0.18f + (age > 45 ? 0.15f : 0.0f);
        lk->build = (u8)(f < 0.25f ? 0 : f < 1.0f - stout ? 1 : 2);
    }

    /* colouring */
    int tone = r.chance(0.85f) ? (r.below(FAIR_TONES) + r.below(FAIR_TONES)) / 2 : FAIR_TONES + r.below(RV_COUNT(SKIN_TONES) - FAIR_TONES);
    lk->skin = SKIN_TONES[tone];
    bool dark = tone >= FAIR_TONES;
    u32 hair = dark ? HAIR_COLS[r.below(2)] : HAIR_COLS[wpick(r, HAIR_PICK, RV_COUNT(HAIR_PICK))];
    if (age > 32) {
        float g = rv_clampf((float)(age - 32) / 40.0f + r.f(-0.15f, 0.15f), 0, 1);
        hair = cmix(hair, 0xaeaca6, g);
        if (age > 68) hair = cmix(hair, 0xdcdad4, (float)(age - 68) / 15.0f);
    }
    lk->hair_col = hair;
    lk->eye_col = dark ? EYE_COLS[3] : PICK(r, EYE_COLS);
    lk->hair = (u8)pick_hair(r, sex, age, dress);
    lk->beard = (u8)pick_beard(r, sex, age, dress);
    float sp = age < 14 ? 0.02f : 0.07f + (age > 50 ? 0.15f : 0.0f);
    if (dress == DR_DOCTOR) sp += 0.4f;
    if (dress == DR_CASSOCK || dress == DR_GENTLEMAN) sp += 0.1f;
    if (dress == DR_KNIGHT || dress == DR_MONK_ROBE || dress == DR_NUN_HABIT || dress == DR_WITCH_ROBE || dress == DR_RAGS) sp = 0;
    lk->spectacles = (u8)(r.chance(sp) ? 1 : 0);
    look_colours(lk, r);
}

void char_build(CharModel *cm, const Look &lk)
{
    MB &b = builder();
    b.detail = cb_detail;
    b.jitter = 0;
    b.color(col(1, 1, 1, 1));
    Fig f;
    fig_setup(f, lk);
    f.tsg = esegs(b, 8);
    f.tph = face_ph(f.tsg);
    f.ssg = esegs(b, 10);
    f.sph = face_ph(f.ssg);
    if (f.sk == SK_NONE) seat_rings(f);
    torso_rings(f, b.detail);
    skirt_rings(f, b.detail);
    flap_rings(f);
    if (f.ct == CT_CLOAK) cloak_rings(f);
    rv_memset(cm, 0, sizeof *cm);
    cm->pivot[PART_BODY] = v3(0, f.hip_y, 0);
    cm->pivot[PART_HEAD] = v3(0, f.neck_y, 0);
    cm->pivot[PART_ARM_L] = v3(f.sh_x, f.sh_y, 0);
    cm->pivot[PART_ARM_R] = v3(-f.sh_x, f.sh_y, 0);
    cm->pivot[PART_LEG_L] = v3(f.hip_x, f.hip_y, 0);
    cm->pivot[PART_LEG_R] = v3(-f.hip_x, f.hip_y, 0);
    cm->pivot[PART_SKIRT] = v3(0, f.hip_y + f.sk_y, 0);
    cm->pivot[PART_FLAP_L] = v3(0, f.hip_y + f.fl_y, 0);
    cm->pivot[PART_FLAP_R] = cm->pivot[PART_FLAP_L];
    for (int i = 0; i < 2; ++i) {
        ArmDims d = arm_dims(f, i ? -1 : 1);
        cm->pivot[PART_FOREARM_L + i] = cm->pivot[PART_ARM_L + i] + v3(d.ox, d.ey, 0);
    }
    cm->skirt = f.nskr > 0 && f.sk != SK_SHORT;
    cm->flaps_fb = f.ct == CT_TABARD || f.ct == CT_APRON;
    cm->tails = f.ct == CT_TAILS;
    motion_limits(cm, f);
    /* hair down the back, or a hood or a veil, would swing into the
     * shoulders: the head turns less and the shoulders turn with it */
    bool drape = f.hat == HAT_HOOD || f.hat == HAT_VEIL || f.hat == HAT_WIMPLE;
    bool curtain = !drape && !f.creature && (f.hair == HAIR_LONG || (f.hair == HAIR_WILD && f.woman));
    cm->turn_max = curtain ? 0.55f : drape ? 0.65f : 1.2f;
    b.reset(); build_body(b, f); b.finish(&cm->part[PART_BODY]);
    b.reset(); build_head(b, f); b.finish(&cm->part[PART_HEAD]);
    cm->mouth = f.mouth;
    b.reset(); build_arm(b, f, 1); b.finish(&cm->part[PART_ARM_L]);
    b.reset(); build_arm(b, f, -1); b.finish(&cm->part[PART_ARM_R]);
    b.reset(); build_forearm(b, f, 1); b.finish(&cm->part[PART_FOREARM_L]);
    b.reset(); build_forearm(b, f, -1); b.finish(&cm->part[PART_FOREARM_R]);
    b.reset(); build_leg(b, f, 1); b.finish(&cm->part[PART_LEG_L]);
    b.reset(); build_leg(b, f, -1); b.finish(&cm->part[PART_LEG_R]);
    b.reset(); build_skirt(b, f); b.finish(&cm->part[PART_SKIRT]);
    b.reset(); build_flap(b, f, 1); b.finish(&cm->part[PART_FLAP_L]);
    b.reset(); build_flap(b, f, -1); b.finish(&cm->part[PART_FLAP_R]);
    b.reset();
    cm->height = f.neck_y + f.top;
}

void char_free(CharModel *cm)
{
    if (!cm) return;
    for (int i = 0; i < PART_COUNT; ++i) cm->part[i].free();
}

/* ------------------------------------------------------------- posing */

namespace {

/* Angles for each joint. Swings are forward-positive; out turns a limb
 * away from the body, in turns a raised arm toward the middle, and the
 * elbow bends the forearm forward from where it hangs. */
struct Joints {
    float root_y, root_pitch;
    float lean, twist, roll;          /* the body about the hips */
    float nod, turn, tilt;            /* the head */
    float arm_swing[2], arm_out[2], arm_in[2], elbow[2];
    float leg_swing[2], leg_out[2];
    float skirt_k, skirt_sy;          /* the skirt drawn forward and squashed (sitting, kneeling) */
    float flap_k;                     /* the coat's skirts drawn forward over the thighs (sitting) */
    bool plant;                       /* lower the body until a foot is on the ground */
    bool free_legs;                   /* the legs are not walking (kneeling, sitting, lying) */
};

float ease(float t) { return rv_smooth(t); }

M4 limb(float swing, float out, float in, int side)
{
    float sd = side ? -1.0f : 1.0f;
    return M4::rot_y(-sd * in) * M4::rot_z(sd * out) * M4::rot_x(-swing);
}

/* Below its pivot, a garment hung from the body: it hangs straight down
 * whichever way the body leans (lean), then is drawn forward by c for each
 * unit down and squashed by sy. */
M4 hang(float lean, float c, float sy)
{
    M4 a = M4::identity();
    a.m[5] = rv_cos(lean);
    a.m[6] = -rv_sin(lean);
    M4 e = M4::identity();
    e.m[5] = sy;
    e.m[6] = -c;
    return a * e;
}

/* an arm held in a pose: swing, out, in, elbow, eased in from hanging */
void hold_arm(Joints &j, int i, float e, float rest, float swing, float out, float in, float elbow)
{
    j.arm_swing[i] = swing * e;
    j.arm_out[i] = rv_lerp(rest, out, e);
    j.arm_in[i] = in * e;
    j.elbow[i] = rv_lerp(0.04f, elbow, e);
}

/* -1 .. 1 and back over a period, resting at each end: a slow look about */
float sweep(float u)
{
    u -= rv_floor(u);
    if (u < 0.2f) return -1.0f;
    if (u < 0.45f) return -1.0f + 2.0f * ease((u - 0.2f) / 0.25f);
    if (u < 0.7f) return 1.0f;
    if (u < 0.95f) return 1.0f - 2.0f * ease((u - 0.7f) / 0.25f);
    return -1.0f;
}

/* the joints of a pose, as char_draw and char_mouth both see them */
void pose_joints(const CharModel *cm, const Pose &p, Joints &j)
{
    float t = p.t > 0 ? p.t : 0.0f, ph = p.phase - rv_floor(p.phase);
    float L = cm->pivot[PART_LEG_L].y;
    if (L < 0.2f) L = 0.2f;
    float k = L / 0.875f;          /* size against a man of average height */
    float cyc = RV_TAU * ph, sw = rv_sin(cyc);
    float st = cm->stride > 0.05f ? cm->stride : 0.62f;
    float ein = ease(rv_min(t / 0.4f, 1.0f));   /* easing in from standing */
    rv_memset(&j, 0, sizeof j);
    float rest = cm->arm_rest > 0 ? cm->arm_rest : 0.06f;
    j.arm_out[0] = j.arm_out[1] = rest;
    j.elbow[0] = j.elbow[1] = 0.04f;
    j.skirt_sy = 1.0f;
    j.plant = true;

    switch (p.act) {
    default:
    case ACT_IDLE: {
        float br = rv_sin(t * 1.9f);
        j.lean = 0.012f * br;
        j.arm_swing[0] = j.arm_swing[1] = 0.03f * rv_sin(t * 1.9f + 0.6f);
        j.turn = 0.3f * rv_sin(t * 0.31f) * rv_sin(t * 0.17f + 1.0f);
        j.roll = 0.012f * rv_sin(t * 0.45f);
        j.nod = 0.03f * rv_sin(t * 0.23f);
        break;
    }
    case ACT_WALK: {
        float a = rv_min(0.38f, st), b = cm->skirt ? 0.16f : 0.32f;
        j.leg_swing[0] = a * sw;
        j.leg_swing[1] = -a * sw;
        j.arm_swing[0] = -b * sw;
        j.arm_swing[1] = b * sw;
        j.elbow[0] = 0.12f + 0.3f * rv_max(j.arm_swing[0], 0.0f);
        j.elbow[1] = 0.12f + 0.3f * rv_max(j.arm_swing[1], 0.0f);
        j.lean = 0.04f;
        j.twist = 0.07f * sw;
        j.turn = -0.07f * sw;
        j.roll = 0.015f * rv_cos(cyc);
        break;
    }
    case ACT_RUN: {
        float a = rv_min(0.6f, st), b = cm->skirt ? 0.5f : 0.75f;
        j.leg_swing[0] = a * sw;
        j.leg_swing[1] = -a * sw;
        j.arm_swing[0] = 0.15f - b * sw;
        j.arm_swing[1] = 0.15f + b * sw;
        j.elbow[0] = j.elbow[1] = 1.15f;
        j.arm_out[0] = j.arm_out[1] = rest + 0.08f;
        j.lean = cm->skirt ? 0.12f : 0.22f;
        j.nod = -0.12f;
        j.twist = 0.12f * sw;
        j.turn = -0.1f * sw;
        break;
    }
    case ACT_SNEAK: {
        float a = rv_min(0.24f, st);
        j.leg_swing[0] = 0.05f + a * sw;
        j.leg_swing[1] = 0.05f - a * sw;
        j.leg_out[0] = j.leg_out[1] = 0.1f;
        j.arm_swing[0] = 0.4f - 0.1f * sw;
        j.arm_swing[1] = 0.4f + 0.1f * sw;
        j.elbow[0] = j.elbow[1] = 0.8f;
        j.arm_out[0] = j.arm_out[1] = rest + 0.12f;
        j.lean = 0.42f;
        j.nod = -0.34f;
        j.root_y = -0.05f * k;
        break;
    }
    case ACT_TALK: {
        /* talking with the hands, now one, now the other, handing over
         * smoothly, the hands coming up before the chest; the head nods,
         * turns and tilts a little, as to someone in front */
        float h = rv_sin(RV_TAU * t / 6.4f);
        for (int i = 0; i < 2; ++i) {
            float g = ease(rv_clampf(0.5f + (i ? h : -h) * 1.6f, 0, 1)) * ein, q = i ? 1.7f : 0.0f;
            hold_arm(j, i, g, rest, 0.5f + 0.1f * rv_sin(t * 2.9f + q) + 0.04f * rv_sin(t * 5.3f + q), rest + 0.1f,
                     0.2f, 1.2f + 0.25f * rv_sin(t * 2.3f + 1.0f + q));
        }
        j.nod = (0.04f * rv_sin(t * 3.7f) + 0.02f * rv_sin(t * 1.3f)) * ein;
        j.turn = 0.1f * rv_sin(t * 0.8f) * ein;
        j.tilt = 0.035f * rv_sin(t * 0.6f + 0.5f) * ein;
        j.twist = 0.03f * h * ein;
        j.lean = 0.02f * ein;
        break;
    }
    case ACT_PUNCH: {
        float per = 0.55f, u = rv_fmod(t, per) / per;
        float e = u < 0.3f ? ease(u / 0.3f) : 1.0f - ease((u - 0.3f) / 0.7f);
        j.arm_swing[1] = 0.5f + 1.05f * e;
        j.arm_in[1] = 0.18f;
        j.arm_out[1] = 0.05f;
        j.elbow[1] = rv_lerp(1.3f, -0.2f, e);
        j.arm_swing[0] = 0.7f;
        j.arm_in[0] = 0.4f;
        j.arm_out[0] = 0.1f;
        j.elbow[0] = 1.6f;
        j.twist = 0.3f * e;
        j.turn = -0.25f * e;
        j.lean = 0.1f + 0.08f * e;
        j.leg_swing[0] = 0.22f;
        j.leg_swing[1] = -0.18f;
        break;
    }
    case ACT_SWING: {
        float per = 1.1f, u = rv_fmod(t, per) / per, a, lean;
        if (u < 0.45f) { float q = ease(u / 0.45f); a = rv_lerp(0.3f, 3.0f, q); lean = -0.12f * q; }
        else if (u < 0.62f) { float q = (u - 0.45f) / 0.17f; q *= q; a = rv_lerp(3.0f, 0.4f, q); lean = rv_lerp(-0.12f, 0.3f, q); }
        else { float q = ease((u - 0.62f) / 0.38f); a = rv_lerp(0.4f, 0.3f, q); lean = rv_lerp(0.3f, 0.0f, q); }
        j.arm_swing[0] = j.arm_swing[1] = a;
        j.arm_in[0] = j.arm_in[1] = 0.32f;
        j.arm_out[0] = j.arm_out[1] = 0;
        j.elbow[0] = j.elbow[1] = 0.25f;
        j.lean = lean;
        j.nod = -0.3f * lean;
        j.leg_swing[0] = 0.2f;
        j.leg_swing[1] = -0.15f;
        j.leg_out[0] = j.leg_out[1] = 0.06f;
        break;
    }
    case ACT_REACH: {
        float e = ease(t / 0.45f);
        j.arm_swing[1] = 2.0f * e;
        j.arm_in[1] = 0.1f * e;
        j.arm_out[1] = rest * (1.0f - e);
        j.elbow[1] = rv_lerp(0.04f, -0.2f, e);
        j.lean = 0.06f * e;
        j.nod = -0.2f * e;
        break;
    }
    case ACT_KNEEL:
    case ACT_PRAY: {
        float e = ease(t / 0.6f);
        float drop = (L * 0.5f - 0.06f * k) * e;
        j.plant = false;
        j.free_legs = true;
        j.root_y = -drop;
        j.leg_swing[0] = j.leg_swing[1] = -0.1f * e;
        j.lean = 0.05f * e;
        j.arm_swing[0] = j.arm_swing[1] = 0.15f * e;
        j.elbow[0] = j.elbow[1] = 0.04f + 0.25f * e;
        if (cm->skirt_len > 0) j.skirt_sy = rv_max(0.3f, (cm->skirt_len - drop) / cm->skirt_len);
        if (p.act == ACT_PRAY) {
            /* hands together before the breast */
            for (int i = 0; i < 2; ++i) hold_arm(j, i, e, rest, 0.4f, 0.25f, 0.8f, 1.85f);
            j.nod = 0.35f * e;
            j.lean = 0.08f * e;
        }
        break;
    }
    case ACT_SIT: {
        float e = ease(t / 0.5f), th = cm->sit_leg > 0.1f ? cm->sit_leg : rv_acos(0.55f), hs = rv_cos(th);
        float drop = L * (1.0f - hs) * e;
        j.plant = false;
        j.free_legs = true;
        j.root_y = -drop;
        j.leg_swing[0] = j.leg_swing[1] = th * e;
        j.leg_out[0] = j.leg_out[1] = 0.06f * e;
        j.lean = -0.05f * e;
        j.arm_swing[0] = j.arm_swing[1] = 0.4f * e;
        j.elbow[0] = j.elbow[1] = 0.04f + 0.5f * e;
        j.arm_out[0] = j.arm_out[1] = rest * (1.0f - e) + 0.04f;
        if (cm->skirt_len > 0) {
            j.skirt_sy = (cm->skirt_len - drop) / cm->skirt_len;
            j.skirt_k = cm->sit_k * e;
        } else j.flap_k = cm->sit_k * e;
        break;
    }
    case ACT_DEAD: {
        float e = ease(t / 0.7f);
        j.plant = false;
        j.free_legs = true;
        j.root_pitch = -RV_PI * 0.5f * e;
        j.root_y = 0.11f * k * e;
        j.arm_out[0] = j.arm_out[1] = rest + 0.45f * e;
        j.elbow[0] = j.elbow[1] = 0.04f + 0.1f * e;
        j.leg_out[0] = j.leg_out[1] = 0.07f * e;
        j.turn = 0.5f * e;
        break;
    }
    case ACT_FLOAT: {
        j.plant = false;
        j.root_y = 0.28f * k + 0.06f * k * rv_sin(t * 1.6f);
        j.leg_swing[0] = j.leg_swing[1] = -0.12f;
        j.leg_out[0] = j.leg_out[1] = 0.03f;
        j.arm_out[0] = j.arm_out[1] = 0.38f + 0.05f * rv_sin(t * 1.1f);
        j.arm_swing[0] = j.arm_swing[1] = 0.25f;
        j.elbow[0] = j.elbow[1] = 0.3f;
        j.lean = 0.05f;
        j.roll = 0.04f * rv_sin(t * 0.9f);
        j.nod = 0.1f;
        break;
    }
    case ACT_LOOK: {
        /* the head goes slowly round to one side, rests, and round to the other */
        float a = 0.9f * sweep(t / 9.0f + 0.325f) * ein;
        j.turn = a;
        j.twist = 0.18f * a;
        j.nod = -0.04f * ein + 0.02f * rv_sin(t * 0.7f);
        j.lean = 0.01f * rv_sin(t * 1.9f);
        j.arm_swing[0] = j.arm_swing[1] = 0.03f * rv_sin(t * 1.9f + 0.6f);
        break;
    }
    case ACT_WAVE: {
        /* the right hand raised high, waving from the elbow */
        hold_arm(j, 1, ein, rest, 1.5f, -0.1f, -1.0f, 1.55f + 0.32f * rv_sin(t * RV_TAU * 2.0f) * ein);
        j.arm_swing[0] = 0.03f * rv_sin(t * 1.9f);
        j.roll = 0.03f * ein;
        j.lean = -0.02f * ein;
        j.nod = -0.05f * ein;
        j.turn = 0.08f * rv_sin(t * 0.6f);
        break;
    }
    case ACT_POINT: {
        /* the right arm straight out ahead, the right shoulder brought round */
        float d = 0.02f * rv_sin(t * 0.9f);
        hold_arm(j, 1, ein, rest, 1.5f + d, 0, 0.1f, -0.2f);
        j.twist = 0.12f * ein;
        j.turn = -0.12f * ein;
        j.nod = -0.03f * ein;
        j.lean = 0.03f * ein;
        j.leg_swing[1] = 0.1f * ein;
        j.leg_swing[0] = -0.05f * ein;
        break;
    }
    case ACT_FOLD: {
        /* arms folded, the right forearm over the left, weight on the left leg */
        float br = rv_sin(t * 1.7f);
        hold_arm(j, 0, ein, rest, 0.15f + 0.01f * br, 0.5f, 1.35f, 1.4f);
        hold_arm(j, 1, ein, rest, 0.2f + 0.01f * br, 0.6f, 1.3f, 1.45f);
        j.roll = (0.035f + 0.008f * rv_sin(t * 0.5f)) * ein;
        j.leg_out[1] = 0.07f * ein;
        j.leg_swing[1] = 0.06f * ein;
        j.turn = 0.25f * rv_sin(t * 0.21f) * ein;
        j.nod = 0.03f * ein;
        j.lean = -0.015f * ein;
        break;
    }
    case ACT_SCOLD: {
        /* leaning in, the right forearm up, the finger shaking */
        hold_arm(j, 1, ein, rest, 0.5f, 0.2f, 0.15f, 1.85f + 0.12f * rv_sin(t * RV_TAU * 3.0f) * ein);
        hold_arm(j, 0, ein, rest, -0.12f, 0.3f, 0, 0.3f);
        j.lean = 0.14f * ein;
        j.nod = (0.08f + 0.04f * rv_sin(t * RV_TAU * 1.5f)) * ein;
        j.twist = 0.1f * ein;
        j.turn = -0.1f * ein;
        j.leg_swing[1] = 0.12f * ein;
        j.leg_swing[0] = -0.08f * ein;
        break;
    }
    case ACT_WORK: {
        /* bent over the work, the hands going in turn */
        float c = rv_sin(t * RV_TAU * 0.6f) * ein;
        hold_arm(j, 0, ein, rest, 0.25f + 0.08f * c, 0.2f, 0.6f, 0.85f + 0.15f * c);
        hold_arm(j, 1, ein, rest, 0.25f - 0.08f * c, 0.2f, 0.6f, 0.85f - 0.15f * c);
        j.lean = (0.26f + 0.02f * rv_sin(t * RV_TAU * 0.3f)) * ein;
        j.nod = 0.3f * ein;
        j.leg_out[0] = j.leg_out[1] = 0.04f * ein;
        break;
    }
    case ACT_MOURN: {
        /* head bowed, the hands clasped low before the body, swaying a little */
        for (int i = 0; i < 2; ++i) hold_arm(j, i, ein, rest, 0.05f, 0.35f, 1.25f, 0.65f);
        j.nod = 0.42f * ein;
        j.lean = (0.06f + 0.01f * rv_sin(t * 0.3f)) * ein;
        j.roll = 0.02f * rv_sin(t * 0.45f) * ein;
        break;
    }
    }

    /* what the clothes allow: a long skirt or a cloak shortens the stride,
     * and a cloak keeps hanging arms from swinging back or out through it;
     * a head that may not turn so far takes the shoulders round with it */
    {
        float tm = cm->turn_max, ex = j.turn - rv_clampf(j.turn, -tm, tm);
        float cap = rv_max(rv_fabs(j.twist), 0.32f);
        j.turn -= ex;
        j.twist = rv_clampf(j.twist + ex, -cap, cap);
    }
    for (int i = 0; i < 2; ++i) {
        if (!j.free_legs) j.leg_swing[i] = rv_clampf(j.leg_swing[i], -st, st);
        if (j.arm_swing[i] < -cm->arm_back) j.arm_swing[i] = -cm->arm_back;
        if (j.arm_swing[i] < 0.6f && j.elbow[i] < 0.6f && j.arm_out[i] > cm->arm_out_max) j.arm_out[i] = cm->arm_out_max;
        j.elbow[i] = rv_clampf(j.elbow[i], -0.22f, 2.4f);
    }

    /* keep the lower foot (heel or toe) on the ground */
    if (j.plant) {
        float lo = 1e9f;
        for (int i = 0; i < 2; ++i) {
            M4 m = M4::translate(cm->pivot[PART_LEG_L + i]) * limb(j.leg_swing[i], j.leg_out[i], 0, i);
            V3 heel = m.point(v3(0, -L, -0.05f * k)), toe = m.point(v3(0, -L, 0.19f * k));
            lo = rv_min(lo, rv_min(heel.y, toe.y));
        }
        j.root_y -= lo;
    }
}

M4 root_matrix(const M4 &world, const Joints &j)
{
    return world * M4::translate(0, j.root_y, 0) * M4::rot_x(j.root_pitch);
}

M4 body_matrix(const CharModel *cm, const M4 &root, const Joints &j)
{
    return root * M4::translate(cm->pivot[PART_BODY]) * M4::rot_y(j.twist) * M4::rot_x(j.lean) * M4::rot_z(j.roll);
}

M4 head_matrix(const CharModel *cm, const M4 &body, const Joints &j)
{
    return body * M4::translate(cm->pivot[PART_HEAD] - cm->pivot[PART_BODY]) * M4::rot_y(j.turn) * M4::rot_x(j.nod) *
           M4::rot_z(j.tilt);
}

} /* namespace */

void char_draw(const CharModel *cm, const M4 &world, const Pose &p, int flags, const float *tint)
{
    if (!cm) return;
    Joints j;
    pose_joints(cm, p, j);
    M4 root = root_matrix(world, j);
    V3 bp = cm->pivot[PART_BODY];
    M4 body = body_matrix(cm, root, j);
    M4 m = body;
    cm->part[PART_BODY].draw(&m, flags, tint);
    m = head_matrix(cm, body, j);
    cm->part[PART_HEAD].draw(&m, flags, tint);
    for (int i = 0; i < 2; ++i) {
        M4 ua = body * M4::translate(cm->pivot[PART_ARM_L + i] - bp) * limb(j.arm_swing[i], j.arm_out[i], j.arm_in[i], i);
        cm->part[PART_ARM_L + i].draw(&ua, flags, tint);
        m = ua * M4::translate(cm->pivot[PART_FOREARM_L + i] - cm->pivot[PART_ARM_L + i]) * M4::rot_x(-j.elbow[i]);
        cm->part[PART_FOREARM_L + i].draw(&m, flags, tint);
        m = root * M4::translate(cm->pivot[PART_LEG_L + i]) * limb(j.leg_swing[i], j.leg_out[i], 0, i);
        cm->part[PART_LEG_L + i].draw(&m, flags, tint);
    }
    if (cm->part[PART_SKIRT].n) {
        m = body * M4::translate(cm->pivot[PART_SKIRT] - bp) * hang(j.lean, j.skirt_k, j.skirt_sy);
        cm->part[PART_SKIRT].draw(&m, flags, tint);
    }
    if (cm->part[PART_FLAP_L].n || cm->part[PART_FLAP_R].n) {
        /* a coat's skirts follow the legs, a tabard's front the leg that is
         * ahead and its back the one behind, tails only the leg behind */
        float s0 = j.leg_swing[0], s1 = j.leg_swing[1];
        float c[2];
        if (cm->flaps_fb) {
            c[0] = rv_tan(rv_max(rv_max(s0, s1), 0.0f));
            c[1] = rv_tan(rv_min(rv_min(s0, s1), 0.0f));
        } else {
            c[0] = rv_tan(cm->tails ? rv_min(s0, 0.0f) : s0);
            c[1] = rv_tan(cm->tails ? rv_min(s1, 0.0f) : s1);
        }
        for (int i = 0; i < 2; ++i) {
            float sk = cm->flap_k * c[i];
            if (j.flap_k > 0 && !cm->tails && !(cm->flaps_fb && i == 1)) sk = j.flap_k;
            m = body * M4::translate(cm->pivot[PART_FLAP_L + i] - bp) * hang(j.lean, sk, 1.0f);
            cm->part[PART_FLAP_L + i].draw(&m, flags, tint);
        }
    }
}

M4 char_mouth(const CharModel *cm, const M4 &world, const Pose &p)
{
    if (!cm) return world;
    Joints j;
    pose_joints(cm, p, j);
    return head_matrix(cm, body_matrix(cm, root_matrix(world, j), j), j) * M4::translate(cm->mouth);
}
