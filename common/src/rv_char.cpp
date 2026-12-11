/* Revenant Arisen: people. A Look becomes a jointed figure of six parts
 * (body, head, two arms, two legs), each built around its own joint, and
 * char_draw poses them with a little procedural animation.
 *
 * The model stands with its feet at the origin, facing +z, its left hand
 * at +x. The body turns about the middle of the hips, the head about the
 * base of the neck, the arms about the shoulder joints (hanging down -y)
 * and the legs about the hip joints (reaching down to the ground).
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

enum { L_CAPBOT = 1, L_CAPTOP = 2, L_FLAT = 4 };

/* A surface through rings, bottom to top, over angles u0..u1 (a whole turn
 * unless given). rag tears the lowest edge; inner adds the inside in that
 * colour (for open coats, hoods, brims); rc colours each ring. */
void loft(MB &b, const Ring *r, int n, int sg, int flags, float u0 = 0, float u1 = RV_TAU,
          float rag = 0, const Col *inner = 0, const Col *rc = 0)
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
        int cn = b.vert(v3(r[j].cx, r[j].y, r[j].cz), up, k);
        for (int i = 0; i < sg; ++i) b.vert(P[j][i], up, k);
        for (int i = 0; i < sg; ++i) {
            if (e) b.tri(cn, cn + 1 + (i + 1) % sg, cn + 1 + i);
            else b.tri(cn, cn + 1 + i, cn + 1 + (i + 1) % sg);
        }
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

/* Hair: the head's shape a little larger, on the head's own meridians (the
 * first at the front), its edge at latitude front over the brow, side over
 * the ears and back at the nape (radians down from the crown). */
void hair_cap(MB &b, float rx, float ry, float rz, int sg, int nr, float front, float side, float back, float rough)
{
    if (sg < 3) sg = 3;
    if (nr < 1) nr = 1;
    if (sg > 24) sg = 24;
    if (nr > 4) nr = 4;
    V3 P[24 * 4];
    b.reserve(1 + nr * sg, (sg + 2 * sg * (nr - 1)) * 3);
    int top = b.vert(v3(0, ry, 0), v3(0, 1, 0));
    for (int j = 1; j <= nr; ++j)
        for (int i = 0; i < sg; ++i) {
            float u = RV_PI * 0.5f + RV_TAU * (float)i / (float)sg, fz = rv_sin(u);
            float rim = fz >= 0 ? rv_lerp(side, front, fz) : rv_lerp(side, back, -fz);
            float v = rim * (float)j / (float)nr, sv = rv_sin(v), cv = rv_cos(v);
            V3 d = v3(rv_cos(u) * sv, cv, fz * sv);
            float k = 1.0f;
            if (rough > 0) k += rough * (rv_hashf(rv_hash3((u32)i, (u32)j, rag_seed)) * 2.0f - 1.0f);
            P[(j - 1) * sg + i] = v3(d.x * rx * k, d.y * ry * k, d.z * rz * k);
            b.vert(P[(j - 1) * sg + i], norm(v3(d.x / rx, d.y / ry, d.z / rz)));
        }
    for (int i = 0; i < sg; ++i) b.tri(top, top + 1 + (i + 1) % sg, top + 1 + i);
    /* the rim slants, so the quads are skewed: split each along its shorter
     * diagonal, which keeps the shell convex enough not to let the scalp
     * show through */
    for (int j = 0; j < nr - 1; ++j) {
        int A = top + 1 + j * sg, B = A + sg;
        const V3 *pa = P + j * sg, *pb = pa + sg;
        for (int i = 0; i < sg; ++i) {
            int i1 = (i + 1) % sg;
            V3 d0 = pb[i] - pa[i1], d1 = pa[i] - pb[i1];
            if (dot(d0, d0) <= dot(d1, d1)) {
                b.tri(B + i, A + i, A + i1);
                b.tri(B + i, A + i1, B + i1);
            } else {
                b.tri(A + i, A + i1, B + i1);
                b.tri(A + i, B + i1, B + i);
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

/* the point of the front (or back) of a ring stack at (x, y), lifted off it */
V3 on_surf(const Ring *r, int n, float x, float y, bool back, float off, V3 *nrm)
{
    Ring q = ring_at(r, n, y);
    float d = back ? q.zb : q.zf, rx = q.rx > 1e-4f ? q.rx : 1e-4f;
    float a = rv_clampf((x - q.cx) / rx, -0.97f, 0.97f), c = rv_sqrt(1.0f - a * a);
    float sg = back ? -1.0f : 1.0f;
    V3 nn = norm(v3(a / rx, 0, sg * c / (d > 1e-4f ? d : 1e-4f)));
    *nrm = nn;
    return v3(x, y, q.cz + sg * d * c) + nn * off;
}

/* a polygon (x, y pairs, counter-clockwise seen from outside) laid on the surface */
void decal(MB &b, const Ring *r, int n, const float *xy, int np, bool back, float off)
{
    b.reserve(np, (np - 2) * 3);
    int base = b.nv;
    for (int i = 0; i < np; ++i) {
        V3 nn;
        V3 p = on_surf(r, n, back ? -xy[i * 2] : xy[i * 2], xy[i * 2 + 1], back, off, &nn);
        b.vert(p, nn);
    }
    for (int i = 1; i < np - 1; ++i) b.tri(base, base + i, base + i + 1);
}

/* a V from the top edge (half width hw at ytop) down to a point at ybot */
void vee(MB &b, const Ring *r, int n, float hw, float ytop, float ybot, bool back, float off)
{
    float p[8] = { 0, ytop, -hw, ytop, 0, ybot, hw, ytop };
    decal(b, r, n, p, 4, back, off);
}

/* a trapezoid from the bottom edge (xb0..xb1 at y0) to the top (xt0..xt1 at y1) */
void panel(MB &b, const Ring *r, int n, float xb0, float xb1, float y0, float xt0, float xt1, float y1,
           int nx, int ny, bool back, float off)
{
    nx = rv_clamp(nx, 1, 6);
    ny = rv_clamp(ny, 1, 6);
    b.reserve((nx + 1) * (ny + 1), nx * ny * 6);
    int base = b.nv;
    for (int j = 0; j <= ny; ++j) {
        float t = (float)j / (float)ny, y = rv_lerp(y0, y1, t);
        float xa = rv_lerp(xb0, xt0, t), xc = rv_lerp(xb1, xt1, t);
        for (int i = 0; i <= nx; ++i) {
            float x = rv_lerp(xa, xc, (float)i / (float)nx);
            V3 nn;
            V3 p = on_surf(r, n, back ? -x : x, y, back, off, &nn);
            b.vert(p, nn);
        }
    }
    for (int j = 0; j < ny; ++j)
        for (int i = 0; i < nx; ++i) {
            int k = base + j * (nx + 1) + i;
            b.tri(k, k + 1, k + nx + 2);
            b.tri(k, k + nx + 2, k + nx + 1);
        }
}

/* a band around a ring stack (a belt, a collar) */
void band(MB &b, const Ring *r, int n, float y0, float y1, float out, int sg)
{
    Ring q[2] = { grow(ring_at(r, n, y0), out), grow(ring_at(r, n, y1), out) };
    loft(b, q, 2, sg, 0);
}

/* ------------------------------------------------------------- figures */

enum { SK_NONE, SK_BELL, SK_ROBE, SK_GOWN, SK_SHORT };
enum { CT_NONE, CT_FROCK, CT_TAILS, CT_CLOAK, CT_TABARD };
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
    float arm_r, ua, fa, bend;
    float thigh_r, knee_r, ankle_r, foot_l, foot_w, foot_h;
    int sk, ct, sl, ft, lw;
    float hem, rag, coat_hem;
    bool vest, shirtv, cravat, bow, collar, wcollar, shawl, apron, belt, rope, cross, bib, sailor, kerchief,
         front, pauldron, tab, brooch;
    Col skin, hair_c, eye, torso, pelvis, skirt, coat, lining, vest_c, shirt, tie, sleeve, hand, leg, stock,
        boot, shaft, neck, shawl_c, apron_c, belt_c, hat_c, hat2_c, kerchief_c, metal;
    Ring tr[8];      /* the torso, for things laid on it */
    int ntr;
    Ring skr[8];     /* the skirt */
    int nskr;
    Ring pr[4];      /* the seat of the trousers */
    int npr;
    Ring tb[2];      /* a tabard's skirt */
    Ring nk[2];      /* the neck */
    float top;       /* the highest point, in the head's space */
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
    f.sh_y = f.neck_y - 0.035f * s;
    f.knee_l = -0.44f * f.hip_y;
    f.waist_l = (f.woman && !f.child ? 0.2f : 0.16f) * s;
    f.sh_l = f.sh_y - f.hip_y;
    f.neck_l = f.neck_y - f.hip_y;
    f.chest_l = f.sh_l - 0.14f * s;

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
    float al = f.sh_y - (f.child ? 0.5f : 0.485f) * f.H;
    f.bend = 0.24f;
    f.ua = al * 0.54f;
    f.fa = al * 0.46f / rv_cos(f.bend);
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

    /* colours */
    f.skin = hc(lk.skin);
    f.hair_c = hc(lk.hair_col);
    f.eye = colmix(hc(lk.eye_col), col(0.05f, 0.04f, 0.04f), 0.65f);
    Col mc = hc(lk.main_col), tc = hc(lk.trim_col), lc = hc(lk.lower_col);
    f.torso = mc; f.coat = mc; f.skirt = mc; f.sleeve = mc;
    f.lining = colscale(mc, 0.45f);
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
        f.ct = CT_FROCK; f.vest = true; f.shirtv = true; f.cravat = true; f.collar = true;
        if (f.dress == DR_FROCK_COAT && (h & 8)) f.tie = colscale(tc, 0.6f);
        break;
    case DR_GENTLEMAN:
        f.ct = CT_TAILS; f.vest = true; f.shirtv = true; f.collar = true; f.bow = true;
        f.tie = (h & 2) ? hc(0xe8e4da) : hc(0x141416);
        f.coat_hem = -0.46f * s;
        break;
    case DR_SERVANT:
        if (f.woman) {
            f.sk = SK_BELL; f.apron = true; f.wcollar = true; f.neck = mc; f.ft = FT_SHOE; f.lw = LW_SKIRTED;
        } else {
            f.ct = CT_TAILS; f.vest = true; f.shirtv = true; f.collar = true; f.bow = true;
            f.coat_hem = -0.4f * s;
        }
        break;
    case DR_FISHER:
        f.hem = -0.13f * s; f.neck = mc; f.ft = FT_TALL;
        f.shaft = (h & 1) ? hc(0x1c1a18) : hc(0x3a2c20);
        break;
    case DR_SAILOR:
        f.hem = -0.09f * s; f.sailor = true; f.shirtv = true; f.kerchief = true; f.kerchief_c = hc(0x141416);
        f.lw = LW_FLARED; f.ft = FT_SHOE;
        break;
    case DR_WORKMAN:
        f.sleeve = tc; f.shirtv = true; f.kerchief = (h & 3) != 0;
        f.kerchief_c = (h & 4) ? hc(0x7a2420) : hc(0x2a3a6a);
        f.boot = hc(0x3a2a1c); f.belt = (h & 16) != 0;
        break;
    case DR_KEEPER:
        f.hem = -0.2f * s; f.belt = true; f.belt_c = colscale(mc, 0.7f); f.shirtv = true; f.cravat = true;
        f.tie = hc(0x3a2a20); f.lw = LW_BREECHES; f.ft = FT_GAITER; f.shaft = tc; f.boot = hc(0x2e2218);
        break;
    case DR_CASSOCK:
        f.sk = SK_ROBE; f.neck = mc; f.tab = true; f.lw = LW_SKIRTED; f.ft = FT_SHOE;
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
        f.ft = (h & 1) ? FT_BARE : FT_SHOE;
        break;
    case DR_KNIGHT:
        f.ct = CT_TABARD; f.cross = true; f.belt = true; f.belt_c = hc(0x3a2818);
        f.sleeve = lc; f.pauldron = true; f.hand = f.metal; f.ft = FT_METAL;
        break;
    case DR_CHILD:
        if (f.woman) {
            f.sk = SK_SHORT; f.apron = true; f.wcollar = true; f.ft = FT_SHOE;
            f.lw = LW_SHORTS; f.stock = lc; f.leg = lc;
        } else {
            f.hem = -0.04f * s; f.lw = LW_SHORTS; f.ft = FT_SHOE; f.wcollar = true;
            f.stock = (h & 2) ? hc(0x2a2a2e) : hc(0x5a5650);
        }
        break;
    case DR_RAGS:
        f.rag = 0.09f * s; f.sl = SL_RAGGED; f.ft = (h & 1) ? FT_BARE : FT_BOOT; f.boot = hc(0x3a2c20);
        if (f.woman) { f.sk = SK_BELL; f.shawl = true; f.lw = LW_SKIRTED; }
        else f.hem = -0.12f * s;
        break;
    case DR_CLOAK:
        f.ct = CT_CLOAK; f.lining = tc; f.torso = colscale(tc, 0.8f); f.shirtv = true; f.cravat = true;
        f.tie = hc(0xe6e1d4); f.collar = true; f.lw = LW_BREECHES; f.ft = FT_TALL;
        f.shaft = (h & 1) ? hc(0x1c1814) : hc(0x3e2a1a); f.coat_hem = -0.5f * s;
        break;
    case DR_DRESS:
        f.sk = SK_BELL; f.ft = FT_SHOE; f.lw = LW_SKIRTED; f.shawl = (h & 1) != 0; f.wcollar = !f.shawl && (h & 4);
        f.brooch = !f.wcollar && !f.shawl;
        if (!f.shawl && (h & 2)) f.neck = mc;
        break;
    case DR_LADY:
        f.sk = SK_BELL; f.ft = FT_SHOE; f.lw = LW_SKIRTED; f.sl = SL_PUFF; f.front = true; f.neck = mc;
        f.hand = (h & 2) ? hc(0xddd5c4) : colscale(tc, 0.9f); f.brooch = true;
        break;
    case DR_MOURNING:
        f.sk = SK_BELL; f.ft = FT_SHOE; f.lw = LW_SKIRTED; f.neck = mc; f.shawl = (h & 1) != 0;
        f.shawl_c = colscale(mc, 1.3f); f.hand = hc(0x141416);
        break;
    case DR_NIGHTGOWN:
        f.sk = SK_GOWN; f.ft = FT_BARE; f.lw = LW_SKIRTED;
        break;
    case DR_APRON:
        if (!f.woman) {
            /* shirt sleeves, a waistcoat, a long apron over his trousers */
            f.apron = true; f.sleeve = f.shirt; f.shirtv = true; f.kerchief = (h & 1) != 0;
            f.boot = hc(0x3a2a1c);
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
        if (f.ct == CT_FROCK || f.ct == CT_TAILS) f.ct = CT_NONE;
        f.hem = f.waist_l; f.lw = LW_SKIRTED; f.cravat = false; f.bow = false;
        if (f.ft == FT_TALL || f.ft == FT_GAITER) f.ft = FT_BOOT;
    }
    if (f.lw == LW_SKIRTED) f.leg = f.skirt;
    if (f.ft == FT_BARE) f.boot = f.skin;
    if (f.ft == FT_METAL) f.boot = f.metal;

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
}

/* ------------------------------------------------------------- the body */

void build_body(MB &b, Fig &f)
{
    float s = f.s, w = f.ws, off = 0.008f * s;
    int tsg = b.segs(7);

    /* the neck */
    f.nk[0] = rgr(f.neck_l - 0.03f * s, f.neck_r * 1.08f);
    f.nk[1] = rgr(f.neck_l + f.neck_len + 0.025f * s, f.neck_r);
    b.color(f.neck);
    loft(b, f.nk, 2, b.segs(5), 0);
    if (f.collar) {
        b.color(f.shirt);
        band(b, f.nk, 2, f.neck_l - 0.005f * s, f.neck_l + 0.03f * s, 0.006f * s, b.segs(5));
    }

    /* the torso, from its hem (the waist, or lower for a jacket) to the neck */
    int n = 0;
    bool jacket = f.hem < f.waist_l - 0.03f * s;
    if (jacket) {
        f.tr[n++] = rg(f.hem, f.h_rx + 0.018f * w, f.h_zf + 0.016f * w, f.h_zb + 0.018f * w);
        if (f.hem < -0.06f * s) f.tr[n++] = rg(0.0f, f.h_rx + 0.008f * w, f.h_zf + 0.006f * w, f.h_zb + 0.008f * w);
    }
    f.tr[n++] = rg(f.waist_l, f.w_rx, f.w_zf, f.w_zb);
    if (b.detail > 0) f.tr[n++] = rg(f.chest_l, f.c_rx, f.c_zf, f.c_zb);
    f.tr[n++] = rg(f.sh_l, f.s_rx, f.s_zf, f.s_zb);
    f.tr[n++] = rg(f.neck_l + 0.008f * s, f.n_rx, f.n_rx * 0.95f, f.n_rx);
    f.ntr = n;
    b.color(f.torso);
    float trag = jacket ? f.rag : 0;
    loft(b, f.tr, n, tsg, L_CAPTOP | (trag > 0 ? L_FLAT : 0), 0, RV_TAU, trag);

    /* the seat of the trousers */
    if (f.sk == SK_NONE && !(jacket && f.hem < -0.06f * s)) {
        f.pr[0] = rg(-0.1f * s, f.h_rx * 0.9f, f.h_zf * 0.88f, f.h_zb * 0.95f);
        f.pr[1] = rg(f.waist_l + 0.01f * s, f.w_rx * 0.98f, f.w_zf * 0.98f, f.w_zb * 0.98f);
        f.npr = 2;
        b.color(f.pelvis);
        loft(b, f.pr, 2, tsg, L_CAPBOT);
    }

    /* skirts and robes */
    if (f.sk != SK_NONE) {
        Ring *r = f.skr;
        int m = 0;
        float hem = -f.hip_y + 0.03f * s;
        Ring wst = rg(f.waist_l - 0.004f * s, f.w_rx + 0.014f * w, f.w_zf + 0.014f * w, f.w_zb + 0.014f * w);
        switch (f.sk) {
        case SK_BELL: {
            float k = f.dress == DR_LADY ? 1.1f : (f.narrow || f.dress == DR_SERVANT || f.dress == DR_APRON || f.dress == DR_RAGS) ? 0.88f : 1.0f;
            float bu = f.dress == DR_LADY ? 1.0f : 0.0f;
            r[m++] = rg(hem, 0.3f * w * k, 0.27f * w * k, (0.29f + 0.07f * bu) * w * k);
            if (b.detail > 0) r[m++] = rg(hem * 0.5f, 0.24f * w * k, 0.215f * w * k, (0.235f + 0.08f * bu) * w * k);
            r[m++] = rg(-0.02f * s, 0.185f * w, 0.16f * w, (0.175f + 0.09f * bu) * w);
            r[m++] = wst;
            break;
        }
        case SK_ROBE: {
            float k = f.dress == DR_MONK_ROBE ? 1.15f : f.dress == DR_CASSOCK ? 0.86f : 1.0f;
            r[m++] = rg(hem, 0.235f * w * k, 0.2f * w * k, 0.22f * w * k);
            if (b.detail > 0) r[m++] = rg(hem * 0.5f, 0.205f * w * k, 0.165f * w * k, 0.18f * w * k);
            r[m++] = rg(-0.02f * s, f.h_rx + 0.03f * w, f.h_zf + 0.03f * w, f.h_zb + 0.03f * w);
            r[m++] = wst;
            break;
        }
        case SK_GOWN:
            r[m++] = rg(hem, 0.235f * w, 0.21f * w, 0.23f * w);
            r[m++] = rg(-0.02f * s, 0.185f * w, 0.15f * w, 0.165f * w);
            r[m++] = rg(f.chest_l - 0.05f * s, f.c_rx + 0.005f * w, f.c_zf + 0.004f * w, f.c_zb + 0.008f * w);
            break;
        default:   /* a girl's frock, to the knee */
            hem = -f.hip_y * 0.5f;
            r[m++] = rg(hem, 0.22f * w, 0.195f * w, 0.205f * w);
            r[m++] = rg(-0.02f * s, 0.17f * w, 0.14f * w, 0.15f * w);
            r[m++] = wst;
            break;
        }
        f.nskr = m;
        b.color(f.skirt);
        loft(b, r, m, b.segs(10), f.rag > 0 ? L_FLAT : 0, 0, RV_TAU, f.rag);
    }

    /* coats over it all */
    if (f.ct == CT_FROCK || f.ct == CT_TAILS) {
        Ring r[2] = { rg(f.coat_hem, f.h_rx + 0.07f * w, f.h_zf + 0.07f * w, f.h_zb + 0.085f * w),
                      rg(f.waist_l + 0.004f * s, f.w_rx + 0.012f * w, f.w_zf + 0.012f * w, f.w_zb + 0.012f * w) };
        b.color(f.coat);
        if (f.ct == CT_FROCK) loft(b, r, 2, b.segs(8), 0, RV_PI * 0.5f + 0.34f, RV_PI * 2.5f - 0.34f, 0, &f.lining);
        else loft(b, r, 2, b.segs(4), 0, RV_PI + 0.3f, RV_TAU - 0.3f, 0, &f.lining);
    } else if (f.ct == CT_CLOAK) {
        Ring r[3] = { rg(f.coat_hem, 0.29f * w, 0.2f * w, 0.27f * w),
                      rg(f.chest_l, f.sh_x + f.arm_r * 1.45f, f.c_zf + 0.045f * w, f.c_zb + 0.06f * w),
                      rg(f.neck_l + 0.012f * s, f.n_rx + 0.03f * w, f.n_rx + 0.025f * w, f.n_rx + 0.03f * w) };
        b.color(f.coat);
        loft(b, r, 3, b.segs(8), 0, RV_PI * 0.5f + 0.3f, RV_PI * 2.5f - 0.3f, 0, &f.lining);
    } else if (f.ct == CT_TABARD) {
        f.tb[0] = rg(-0.3f * s, f.h_rx + 0.03f * w, f.h_zf + 0.03f * w, f.h_zb + 0.03f * w);
        f.tb[1] = rg(f.waist_l + 0.004f * s, f.w_rx + 0.012f * w, f.w_zf + 0.012f * w, f.w_zb + 0.012f * w);
        b.color(f.coat);
        loft(b, f.tb, 2, tsg, 0);
    }

    /* belts */
    if (f.belt || f.rope) {
        b.color(f.belt_c);
        if (f.ct == CT_TABARD) band(b, f.tb, 2, -0.04f * s, 0.01f * s, 0.008f * s, tsg);
        else {
            float out = (f.sk != SK_NONE ? 0.02f * w : 0.008f * s);
            float hw = f.rope ? 0.012f * s : 0.025f * s;
            band(b, f.tr, f.ntr, f.waist_l - hw, f.waist_l + hw, out, tsg);
            if (f.rope) {
                V3 nn;
                V3 a = on_surf(f.tr, f.ntr, 0.05f * w, f.waist_l, false, out + 0.004f * s, &nn);
                V3 e = f.nskr ? on_surf(f.skr, f.nskr, 0.07f * w, f.waist_l - 0.42f * s, false, 0.012f * s, &nn)
                              : a + v3(0.02f * s, -0.42f * s, 0.03f * s);
                b.tube(a, e, 0.01f * s, 0.008f * s, 3);
            }
        }
    }

    /* things laid on the front */
    if (f.sailor) {
        b.color(f.vest_c);
        panel(b, f.tr, f.ntr, -0.13f * w, 0.13f * w, f.chest_l, -0.14f * w, 0.14f * w, f.sh_l, 2, 1, true, off);
        vee(b, f.tr, f.ntr, 0.1f * w, f.sh_l - 0.004f * s, f.chest_l - 0.03f * s, false, off);
    }
    if (f.vest) {
        b.color(f.vest_c);
        if (f.ct == CT_TAILS) {
            vee(b, f.tr, f.ntr, 0.085f * w, f.sh_l - 0.005f * s, f.waist_l - 0.01f * s, false, off);
            if (f.npr) panel(b, f.pr, f.npr, -0.11f * w, 0.11f * w, f.waist_l - 0.075f * s, -0.12f * w, 0.12f * w,
                             f.waist_l + 0.03f * s, 2, 1, false, off);
        } else vee(b, f.tr, f.ntr, 0.075f * w, f.sh_l - 0.005f * s, f.chest_l - 0.07f * s, false, off);
    }
    if (f.front) {
        b.color(f.vest_c);
        vee(b, f.tr, f.ntr, 0.07f * w, f.sh_l - 0.01f * s, f.waist_l - 0.025f * s, false, off);
    }
    if (f.shirtv) {
        b.color(f.shirt);
        vee(b, f.tr, f.ntr, 0.045f * w, f.neck_l, f.chest_l + 0.04f * s, false, off * 1.6f);
    }
    if (f.cravat || f.bow || f.kerchief) {
        float y = f.neck_l - 0.03f * s, hw = 0.022f * w, hh = 0.034f * s;
        if (f.bow) {
            b.color(f.tie);
            y = f.neck_l - 0.012f * s;
            float l[6] = { 0, y, -hw * 1.4f, y + hh * 0.5f, -hw * 1.4f, y - hh * 0.5f };
            float r[6] = { 0, y, hw * 1.4f, y - hh * 0.5f, hw * 1.4f, y + hh * 0.5f };
            decal(b, f.tr, f.ntr, l, 3, false, off * 2.2f);
            decal(b, f.tr, f.ntr, r, 3, false, off * 2.2f);
        } else if (f.kerchief) {
            b.color(f.kerchief_c);
            vee(b, f.tr, f.ntr, 0.05f * w, f.neck_l + 0.004f * s, f.neck_l - 0.08f * s, false, off * 2.2f);
        } else {
            b.color(f.tie);
            float p[8] = { 0, y + hh, -hw, y, 0, y - hh * 1.4f, hw, y };
            decal(b, f.tr, f.ntr, p, 4, false, off * 2.2f);
        }
    }
    if (f.wcollar) {
        b.color(f.shirt);
        float k = f.child ? 1.25f : 1.0f;
        panel(b, f.tr, f.ntr, -0.075f * w * k, 0.075f * w * k, f.neck_l - 0.035f * s * k, -0.05f * w, 0.05f * w,
              f.neck_l + 0.002f * s, 2, 1, false, off);
    }
    if (f.brooch) {
        b.color(hc(0xc8b070));
        float y = f.neck_l - 0.03f * s, q = 0.012f * s;
        float p[8] = { 0, y + q, -q, y, 0, y - q, q, y };
        decal(b, f.tr, f.ntr, p, 4, false, off * 1.5f);
    }
    if (f.tab) {
        b.color(f.shirt);
        panel(b, f.nk, 2, -0.013f * s, 0.013f * s, f.neck_l + 0.005f * s, -0.013f * s, 0.013f * s,
              f.neck_l + 0.032f * s, 1, 1, false, 0.004f * s);
    }
    if (f.bib) {
        b.color(f.apron_c);
        panel(b, f.tr, f.ntr, -0.12f * w, 0.12f * w, f.chest_l - 0.05f * s, -0.07f * w, 0.07f * w, f.neck_l,
              2, 1, false, off);
    }
    if (f.cross) {
        b.color(f.vest_c);
        panel(b, f.tr, f.ntr, -0.022f * w, 0.022f * w, f.waist_l - 0.01f * s, -0.022f * w, 0.022f * w,
              f.sh_l - 0.04f * s, 1, 2, false, off);
        panel(b, f.tr, f.ntr, -0.12f * w, 0.12f * w, f.chest_l - 0.022f * s, -0.12f * w, 0.12f * w,
              f.chest_l + 0.022f * s, 3, 1, false, off * 1.3f);
        panel(b, f.tb, 2, -0.022f * w, 0.022f * w, -0.28f * s, -0.022f * w, 0.022f * w, f.waist_l, 1, 1, false, off);
    }
    if (f.apron) {
        b.color(f.apron_c);
        if (f.nskr) {
            float y0 = f.skr[0].y + (f.child ? 0.05f : 0.12f) * s;
            panel(b, f.skr, f.nskr, -0.2f * w, 0.2f * w, y0, -0.115f * w, 0.115f * w, f.waist_l - 0.012f * s,
                  b.detail >= 2 ? 3 : 2, 2, false, off);
        } else {
            /* his hangs free from the waist to the knee, clear of his thighs */
            float hw = 0.12f * w, yt = f.waist_l - 0.004f * s, yb = -0.36f * s;
            V3 tp[3], tn[3];
            for (int i = 0; i < 3; ++i) tp[i] = on_surf(f.tr, f.ntr, hw * (float)(i - 1), yt, false, off * 1.5f, &tn[i]);
            b.reserve(12, 24);
            int base = b.nv;
            for (int side = 0; side < 2; ++side)
                for (int i = 0; i < 3; ++i) {
                    float dz = 0.05f * s + (tp[1].z - tp[i].z) * 0.6f;
                    V3 bp = v3(tp[i].x * 1.12f, yb, tp[i].z + dz), nn = norm(tn[i] + v3(0, 0.15f, 0));
                    if (side) nn = -nn;
                    b.vert(tp[i], nn);
                    b.vert(bp, nn);
                }
            for (int i = 0; i < 2; ++i) {
                int k = base + i * 2;   /* top, bottom of column i; the next column at k + 2 */
                b.tri(k, k + 1, k + 3); b.tri(k, k + 3, k + 2);
                k += 6;
                b.tri(k, k + 3, k + 1); b.tri(k, k + 2, k + 3);
            }
        }
        panel(b, f.tr, f.ntr, -0.075f * w, 0.075f * w, f.waist_l + 0.004f * s, -0.065f * w, 0.065f * w,
              f.chest_l + 0.03f * s, 2, 1, false, off);
    }

    /* a shawl about the shoulders, its point down the back */
    if (f.shawl) {
        float yb = f.chest_l - 0.02f * s;
        Ring r[3] = { rg(yb, f.sh_x + f.arm_r * 1.3f, f.c_zf + 0.03f * w, f.c_zb + 0.035f * w, 0, 0, 0.05f * s),
                      rg(f.sh_l + 0.02f * s, f.sh_x + f.arm_r * 1.08f, f.s_zf + 0.03f * w, f.s_zb + 0.035f * w),
                      rg(f.neck_l + 0.006f * s, f.n_rx + 0.03f * w, f.n_rx + 0.025f * w, f.n_rx + 0.03f * w) };
        b.color(f.shawl_c);
        loft(b, r, 3, tsg, f.rag > 0 ? L_FLAT : 0, 0, RV_TAU, f.rag * 0.6f);
        vee(b, f.tr, f.ntr, 0.12f * w, yb - 0.04f * s, f.waist_l + 0.01f * s, true, off);
    }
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
        float mz = rz + 0.002f * s, my = cy - 0.55f * ry;
        b.fquad(v3(-0.035f * s, my, mz), v3(0.035f * s, my, mz), v3(0.035f * s, my + 0.008f * s, mz),
                v3(-0.035f * s, my + 0.008f * s, mz));
    }
}

void build_hair(MB &b, Fig &f)
{
    float s = f.s, rx = f.head_rx, ry = f.head_ry, rz = f.head_rz, cy = f.head_cy;
    int sg = b.segs(7), nr = b.detail >= 2 ? 3 : 2;
    int st = f.hair;
    b.color(f.hair_c);
    if (f.creature) {
        /* flat on top, cut straight across the brow */
        float ht = f.hat != HAT_NONE ? 0.74f : 1.02f;   /* lower under a hat */
        b.box(-rx * 1.04f, cy + 0.5f * ry, -rz * 1.04f, rx * 1.04f, cy + ry * ht, rz * 1.04f);
        f.top = cy + ry * ht;
        return;
    }
    if (st == HAIR_BALD) {
        Ring r[2] = { rg(cy - 0.3f * ry, rx * 1.03f, rz * 0.92f, rz * 1.02f), rg(cy + 0.15f * ry, rx * 1.02f, rz * 0.9f, rz * 1.0f) };
        loft(b, r, 2, b.segs(6), 0, RV_PI - 0.6f, RV_TAU + 0.6f);
        return;
    }
    bool longish = f.woman || st == HAIR_LONG || st == HAIR_BUN || st == HAIR_RINGLETS || st == HAIR_BRAID;
    float sc = 1.075f, fr = 0.3f, sd = 0.5f, bk = 0.7f, rough = 0;
    if (st == HAIR_PARTED) { sc = 1.085f; fr = 0.28f; }
    if (longish) { sc = 1.09f; fr = 0.28f; sd = 0.58f; bk = 0.74f; }
    if (st == HAIR_WILD) { sc = 1.16f; fr = 0.26f; sd = 0.62f; bk = 0.8f; rough = 0.1f; }
    b.push();
    b.translate(0, cy, 0);
    hair_cap(b, rx * sc, ry * sc, rz * sc, sg, nr, fr * RV_PI, sd * RV_PI, bk * RV_PI, rough);
    b.pop();
    f.top = cy + ry * sc;
    bool hidden_back = f.hat == HAT_BONNET || (f.hat == HAT_CAP && f.woman);
    Col in = colscale(f.hair_c, 0.6f);
    switch (st) {
    case HAIR_LONG:
    case HAIR_WILD:
        if (st == HAIR_WILD && !f.woman) break;
        {
            float yb = f.woman ? -0.13f * s : 0.0f;
            if (f.child) yb = -0.05f * s;
            Ring r[2] = { rg(yb, rx * 1.1f, rz * 0.5f, rz * 1.0f, 0, -0.03f * s),
                          rg(cy + 0.05f * ry, rx * 1.1f, rz * 0.6f, rz * 1.12f) };
            loft(b, r, 2, b.segs(6), st == HAIR_WILD ? L_FLAT : 0, RV_PI - 0.45f, RV_TAU + 0.45f,
                 st == HAIR_WILD ? 0.06f * s : 0, &in);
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
     * (lower at the front, clear of the mouth) */
    Ring r[3] = { rg(cy - 1.1f * ry, rx * 0.5f, rz * 0.66f, rz * 0.3f, 0, rz * 0.18f),
                  rg(cy - 0.62f * ry, rx * 0.86f, rz * 0.97f, rz * 0.8f),
                  rg(cy - 0.02f * ry, rx * 1.05f, rz * 1.0f, rz * 1.0f, 0, 0, -0.3f * ry) };
    switch (f.beard) {
    case BEARD_FULL:
        loft(b, r, 3, b.segs(6), 0, -0.2f, RV_PI + 0.2f);
        break;
    case BEARD_MUTTONCHOPS:
        loft(b, r + 1, 2, b.segs(3), 0, -0.25f, 1.0f);
        loft(b, r + 1, 2, b.segs(3), 0, RV_PI - 1.0f, RV_PI + 0.25f);
        break;
    case BEARD_GOATEE:
        b.push();
        b.translate(0, cy - 0.86f * ry, rz * 0.68f);
        blob(b, 0.026f * s, 0.042f * s, 0.028f * s, b.segs(5), 3);
        b.pop();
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

void build_hat(MB &b, Fig &f)
{
    float s = f.s, w = f.ws, rx = f.head_rx, ry = f.head_ry, rz = f.head_rz, cy = f.head_cy;
    int hs = b.segs(8);
    if (f.creature) { rx *= 1.3f; rz *= 1.28f; ry *= 1.05f; }   /* its head is square */
    b.color(f.hat_c);
    switch (f.hat) {
    case HAT_TOP: {
        float y0 = cy + ry * 0.42f, h = 0.17f * s;
        Ring r[2] = { rg(y0, rx * 1.1f, rz * 1.06f, rz * 1.06f), rg(y0 + h, rx * 1.17f, rz * 1.12f, rz * 1.12f) };
        loft(b, r, 2, hs, L_FLAT | L_CAPTOP);
        oval(b, y0 + 0.004f * s, rx * 1.65f, rz * 1.5f, hs, true);
        b.color(colscale(f.hat_c, 0.7f));
        oval(b, y0, rx * 1.65f, rz * 1.5f, hs, false);
        f.top = y0 + h;
        break;
    }
    case HAT_BOWLER: {
        float y0 = cy + ry * 0.45f;
        b.push();
        b.translate(0, y0, 0);
        blob(b, rx * 1.13f, 0.12f * s, rz * 1.1f, hs, b.detail >= 2 ? 3 : 2, RV_PI * 0.5f);
        b.pop();
        oval(b, y0 + 0.004f * s, rx * 1.48f, rz * 1.38f, hs, true);
        b.color(colscale(f.hat_c, 0.7f));
        oval(b, y0, rx * 1.48f, rz * 1.38f, hs, false);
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
            b.cyl(rx * 1.14f, rx * 1.32f, 0.055f * s, hs, 2);
            b.pop();
            f.top = y0 + 0.055f * s;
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
    case HAT_VEIL: {
        Ring r[4] = { rg(-0.1f * s, 0.155f * w, 0.08f * w, 0.15f * w, 0, -0.02f * s, 0.1f * s),
                      rg(cy - 0.1f * ry, rx * 1.2f, rz * 1.12f, rz * 1.22f),
                      rg(cy + ry * 0.95f, rx * 0.8f, rz * 0.75f, rz * 0.9f),
                      rg(cy + ry * 1.12f, rx * 0.2f, rz * 0.2f, rz * 0.25f) };
        loft(b, r, 4, hs, 0, RV_PI * 0.5f + 0.62f, RV_PI * 2.5f - 0.62f, 0, &f.hat2_c);
        f.top = cy + ry * 1.12f;
        break;
    }
    case HAT_WITCH: {
        float y0 = cy + ry * 0.48f;
        oval(b, y0 + 0.004f * s, 0.21f * s, 0.21f * s, hs, true);
        b.color(colscale(f.hat_c, 0.6f));
        oval(b, y0, 0.21f * s, 0.21f * s, hs, false);
        b.color(f.hat_c);
        b.push();
        b.translate(0, y0, 0);
        b.cyl(rx * 1.12f, 0.05f * s, 0.2f * s, hs, 0);
        b.translate(0, 0.2f * s, 0);
        b.rotate_x(-0.5f);
        b.rotate_z(0.2f);
        b.cyl(0.05f * s, 0, 0.17f * s, hs, 0);
        b.pop();
        f.top = y0 + 0.35f * s;
        break;
    }
    case HAT_HOOD: {
        Ring r[4] = { rg(-0.03f * s, 0.17f * w, 0.12f * w, 0.155f * w, 0, -0.012f * s, 0.04f * s),
                      rg(cy - 0.1f * ry, rx * 1.42f, rz * 1.3f, rz * 1.42f),
                      rg(cy + ry * 1.12f, rx * 0.72f, rz * 0.6f, rz * 1.0f, 0, -0.02f * s),
                      rg(cy + ry * 1.3f, rx * 0.12f, rz * 0.1f, rz * 0.2f, 0, -rz * 0.75f) };
        loft(b, r, 4, b.segs(8), 0, RV_PI * 0.5f + 0.58f, RV_PI * 2.5f - 0.58f, 0, &f.hat2_c);
        f.top = cy + ry * 1.3f;
        break;
    }
    case HAT_SOUWESTER: {
        float y0 = cy + ry * 0.36f;
        b.push();
        b.translate(0, y0, -0.004f * s);
        blob(b, rx * 1.16f, 0.1f * s, rz * 1.13f, hs, 2, RV_PI * 0.5f);
        b.pop();
        Ring r[2] = { rg(y0 - 0.06f * s, rx * 1.9f, rz * 1.6f, rz * 2.2f, 0, -0.01f * s),
                      rg(y0 + 0.004f * s, rx * 1.14f, rz * 1.11f, rz * 1.11f, 0, -0.004f * s) };
        loft(b, r, 2, hs, L_FLAT, 0, RV_TAU, 0, &f.hat2_c);
        f.top = y0 + 0.1f * s;
        break;
    }
    case HAT_HELM: {
        Ring r[2] = { rg(-0.015f * s, rx * 1.42f, rz * 1.3f, rz * 1.22f), rg(cy + ry * 1.04f, rx * 1.36f, rz * 1.24f, rz * 1.18f) };
        loft(b, r, 2, b.segs(8), L_FLAT | L_CAPTOP);
        b.color(hc(0x101012));
        float ey = cy + 0.12f * ry;
        panel(b, r, 2, -rx * 0.95f, rx * 0.95f, ey - 0.009f * s, -rx * 0.95f, rx * 0.95f, ey + 0.009f * s, 2, 1, false, 0.004f * s);
        panel(b, r, 2, -0.006f * s, 0.006f * s, cy - 0.7f * ry, -0.006f * s, 0.006f * s, ey - 0.04f * s, 1, 1, false, 0.004f * s);
        f.top = cy + ry * 1.04f;
        break;
    }
    case HAT_TRICORN: {
        float y0 = cy + ry * 0.48f, yh = y0 + 0.075f * s, ri = rx * 1.05f, ro = 0.2f * s;
        b.push();
        b.translate(0, y0, 0);
        blob(b, rx * 1.1f, 0.075f * s, rz * 1.08f, hs, 2, RV_PI * 0.5f);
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
    case HAT_WIMPLE: {
        b.color(f.hat2_c);
        Ring g[2] = { rgr(-0.02f * s, f.neck_r * 1.7f), rg(cy - ry * 0.62f, rx * 0.9f, rz * 0.88f, rz * 0.8f) };
        loft(b, g, 2, hs, 0);
        b.color(f.hat_c);
        Ring r[4] = { rg(-0.06f * s, 0.16f * w, 0.09f * w, 0.15f * w, 0, -0.02f * s, 0.06f * s),
                      rg(cy - 0.05f * ry, rx * 1.26f, rz * 1.12f, rz * 1.3f),
                      rg(cy + ry * 1.1f, rx * 0.78f, rz * 0.72f, rz * 0.95f),
                      rg(cy + ry * 1.24f, rx * 0.2f, rz * 0.2f, rz * 0.3f) };
        loft(b, r, 4, hs, 0, RV_PI * 0.5f + 0.5f, RV_PI * 2.5f - 0.5f, 0, &f.hat2_c);
        f.top = cy + ry * 1.24f;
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
    if (!covered) build_hair(b, f);
    if (!helm) {
        build_beard(b, f);
        if (f.specs) build_specs(b, f);
    }
    build_hat(b, f);
    (void)s;
}

/* ------------------------------------------------------- arms and legs */

void build_arm(MB &b, const Fig &f, int side)
{
    float s = f.s, ar = f.arm_r;
    int sg = b.segs(6);
    float ox = (float)side * 0.02f * s;
    float ey = -f.ua, wy = -f.ua - f.fa * rv_cos(f.bend), wz = f.fa * rv_sin(f.bend);
    float top = 0.008f * s;
    Ring r[5];
    int n = 0;
    float rag = 0;
    switch (f.sl) {
    case SL_PUFF:
        r[n++] = rgr(wy, ar * 0.7f, ox, wz);
        if (b.detail > 0) r[n++] = rgr(ey, ar * 0.82f, ox * 0.45f, 0);
        r[n++] = rgr(-f.ua * 0.42f, ar * 1.55f, ox * 0.2f, 0);
        r[n++] = rgr(top, ar * 1.15f);
        break;
    case SL_WIDE:
        r[n++] = rgr(wy + 0.02f * s, ar * 1.85f, ox, wz);
        if (b.detail > 0) r[n++] = rgr(ey, ar * 1.3f, ox * 0.45f, 0);
        r[n++] = rgr(top, ar * 1.02f);
        break;
    case SL_RAGGED: {
        float t = 0.55f;
        r[n++] = rgr(rv_lerp(ey, wy, t), ar * 1.05f, ox * rv_lerp(0.45f, 1.0f, t), wz * t);
        if (b.detail > 0) r[n++] = rgr(ey, ar * 0.95f, ox * 0.45f, 0);
        r[n++] = rgr(top, ar);
        rag = 0.05f * s;
        Ring fa[2] = { rgr(wy, ar * 0.62f, ox, wz), rgr(rv_lerp(ey, wy, t - 0.15f), ar * 0.72f, ox * rv_lerp(0.45f, 1.0f, t - 0.15f), wz * (t - 0.15f)) };
        b.color(f.skin);
        loft(b, fa, 2, sg, 0);
        break;
    }
    default:
        r[n++] = rgr(wy, ar * 0.78f, ox, wz);
        if (b.detail > 0) r[n++] = rgr(ey, ar * 0.9f, ox * 0.45f, 0);
        r[n++] = rgr(top, ar * 0.95f);
        break;
    }
    b.color(f.sleeve);
    loft(b, r, n, sg, L_CAPTOP | (rag > 0 ? L_FLAT : 0), 0, RV_TAU, rag);
    if (f.pauldron) {
        b.color(f.metal);
        b.push();
        b.translate(0, 0.005f * s, 0);
        blob(b, ar * 1.55f, ar * 1.25f, ar * 1.45f, b.segs(6), 2, RV_PI * 0.6f);
        b.pop();
    }
    /* the hand: flat, its palm to the thigh */
    b.color(f.hand);
    b.push();
    b.translate(ox, wy, wz);
    b.rotate_x(-f.bend);
    float k = f.huge ? 1.3f : 1.0f;
    float hw = 0.03f * s * k, ht = 0.015f * s * k, hl = 0.085f * s * k;
    b.box(-ht, -hl, -hw, ht, 0.012f * s, hw, 63 & ~8);
    b.pop();
}

/* a boot or a foot: heel at z0, toe at z1, lower at the toe */
void foot(MB &b, float fw, float y0, float yh, float yt, float z0, float z1, bool sole)
{
    V3 b0 = v3(-fw, y0, z0), b1 = v3(fw, y0, z0), b2 = v3(fw, y0, z1), b3 = v3(-fw, y0, z1);
    V3 t0 = v3(-fw, yh, z0), t1 = v3(fw, yh, z0), t2 = v3(fw * 0.85f, yt, z1), t3 = v3(-fw * 0.85f, yt, z1);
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
    int sg = b.segs(6);
    float top = 0.06f * s, ky = f.knee_l, ay = -hy + f.foot_h * 1.05f;
    Ring r[3];
    switch (f.lw) {
    case LW_SKIRTED:
        r[0] = rgr(ay, f.ankle_r * 0.95f);
        r[1] = rgr(top, f.thigh_r * 0.9f);
        b.color(f.leg);
        loft(b, r, 2, sg, 0);
        break;
    case LW_BREECHES:
    case LW_SHORTS: {
        float kb = ky + (f.lw == LW_SHORTS ? 0.05f : -0.03f) * s;
        r[0] = rgr(kb, f.knee_r * 1.12f);
        r[1] = rgr(top, f.thigh_r);
        b.color(f.leg);
        loft(b, r, 2, sg, 0);
        if (f.ft != FT_TALL && f.ft != FT_GAITER) {
            r[0] = rgr(ay, f.ankle_r * 0.8f);
            r[1] = rgr(kb + 0.02f * s, f.knee_r * 0.92f);
            b.color(f.stock);
            loft(b, r, 2, sg, 0);
        }
        break;
    }
    default: {
        float fl = f.lw == LW_FLARED ? 1.4f : 1.0f, y0 = ay - 0.01f * s;
        if (f.rag > 0) {
            y0 = ay + 0.09f * s;
            Ring sh[2] = { rgr(ay - 0.01f * s, f.ankle_r * 0.72f), rgr(y0 + 0.04f * s, f.ankle_r * 0.85f) };
            b.color(f.skin);
            loft(b, sh, 2, sg, 0);
        }
        int nr = 0;
        r[nr++] = rgr(y0, f.ankle_r * fl);
        if (fl > 1.0f) r[nr++] = rgr(ky, f.knee_r);
        r[nr++] = rgr(top, f.thigh_r);
        b.color(f.leg);
        loft(b, r, nr, sg, f.rag > 0 ? L_FLAT : 0, 0, RV_TAU, f.rag * 0.6f);
        break;
    }
    }
    if (f.ft == FT_TALL || f.ft == FT_GAITER) {
        float tb = ky + (f.ft == FT_TALL ? 0.03f : -0.02f) * s;
        r[0] = rgr(ay - 0.01f * s, f.ankle_r * 1.12f);
        r[1] = rgr(tb, f.knee_r * 1.12f);
        b.color(f.shaft);
        loft(b, r, 2, sg, 0);
    }
    b.color(f.boot);
    float fw = f.foot_w * 0.5f, fh = f.foot_h, fl = f.foot_l;
    if (f.ft == FT_BARE) { fw *= 0.85f; fh *= 0.6f; fl *= 0.92f; }
    if (f.ft == FT_SHOE) fh *= 0.8f;
    foot(b, fw, -hy, -hy + fh, -hy + fh * 0.55f, -0.055f * s, fl - 0.055f * s, b.detail >= 1);
    (void)side;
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
    rv_memset(cm, 0, sizeof *cm);
    cm->pivot[PART_BODY] = v3(0, f.hip_y, 0);
    cm->pivot[PART_HEAD] = v3(0, f.neck_y, 0);
    cm->pivot[PART_ARM_L] = v3(f.sh_x, f.sh_y, 0);
    cm->pivot[PART_ARM_R] = v3(-f.sh_x, f.sh_y, 0);
    cm->pivot[PART_LEG_L] = v3(f.hip_x, f.hip_y, 0);
    cm->pivot[PART_LEG_R] = v3(-f.hip_x, f.hip_y, 0);
    cm->skirt = f.sk == SK_BELL || f.sk == SK_ROBE || f.sk == SK_GOWN;
    b.reset(); build_body(b, f); b.finish(&cm->part[PART_BODY]);
    b.reset(); build_head(b, f); b.finish(&cm->part[PART_HEAD]);
    b.reset(); build_arm(b, f, 1); b.finish(&cm->part[PART_ARM_L]);
    b.reset(); build_arm(b, f, -1); b.finish(&cm->part[PART_ARM_R]);
    b.reset(); build_leg(b, f, 1); b.finish(&cm->part[PART_LEG_L]);
    b.reset(); build_leg(b, f, -1); b.finish(&cm->part[PART_LEG_R]);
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
 * away from the body, in turns a raised arm toward the middle. */
struct Joints {
    float root_y, root_pitch;
    float lean, twist, roll;          /* the body about the hips */
    float nod, turn, tilt;            /* the head */
    float arm_swing[2], arm_out[2], arm_in[2];
    float leg_swing[2], leg_out[2];
    bool plant;                       /* lower the body until a foot is on the ground */
};

float ease(float t) { return rv_smooth(t); }

M4 limb(float swing, float out, float in, int side)
{
    float sd = side ? -1.0f : 1.0f;
    return M4::rot_y(-sd * in) * M4::rot_z(sd * out) * M4::rot_x(-swing);
}

} /* namespace */

void char_draw(const CharModel *cm, const M4 &world, const Pose &p, int flags, const float *tint)
{
    if (!cm) return;
    float t = p.t > 0 ? p.t : 0.0f, ph = p.phase - rv_floor(p.phase);
    float L = cm->pivot[PART_LEG_L].y;
    if (L < 0.2f) L = 0.2f;
    float k = L / 0.875f;          /* size against a man of average height */
    float cyc = RV_TAU * ph, sw = rv_sin(cyc);
    Joints j;
    rv_memset(&j, 0, sizeof j);
    float rest = cm->skirt ? 0.13f : 0.06f;
    j.arm_out[0] = j.arm_out[1] = rest;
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
        float a = cm->skirt ? 0.2f : 0.38f, b = cm->skirt ? 0.16f : 0.32f;
        j.leg_swing[0] = a * sw;
        j.leg_swing[1] = -a * sw;
        j.arm_swing[0] = -b * sw;
        j.arm_swing[1] = b * sw;
        j.lean = 0.04f;
        j.twist = 0.07f * sw;
        j.turn = -0.07f * sw;
        j.roll = 0.015f * rv_cos(cyc);
        break;
    }
    case ACT_RUN: {
        float a = cm->skirt ? 0.32f : 0.6f, b = cm->skirt ? 0.5f : 0.75f;
        j.leg_swing[0] = a * sw;
        j.leg_swing[1] = -a * sw;
        j.arm_swing[0] = 0.3f - b * sw;
        j.arm_swing[1] = 0.3f + b * sw;
        j.arm_out[0] = j.arm_out[1] = rest + 0.08f;
        j.lean = cm->skirt ? 0.12f : 0.22f;
        j.nod = -0.12f;
        j.twist = 0.12f * sw;
        j.turn = -0.1f * sw;
        break;
    }
    case ACT_SNEAK: {
        float a = 0.24f;
        j.leg_swing[0] = 0.05f + a * sw;
        j.leg_swing[1] = 0.05f - a * sw;
        j.leg_out[0] = j.leg_out[1] = 0.1f;
        j.arm_swing[0] = 0.45f - 0.1f * sw;
        j.arm_swing[1] = 0.45f + 0.1f * sw;
        j.arm_out[0] = j.arm_out[1] = rest + 0.12f;
        j.lean = 0.42f;
        j.nod = -0.34f;
        j.root_y = -0.05f * k;
        break;
    }
    case ACT_TALK: {
        int a = ((int)(t / 2.7f)) & 1;
        j.arm_swing[a] = 0.55f + 0.22f * rv_sin(t * 2.9f) + 0.08f * rv_sin(t * 5.3f);
        j.arm_out[a] = rest + 0.1f;
        j.arm_in[a] = 0.15f;
        j.nod = 0.05f * rv_sin(t * 3.7f);
        j.turn = 0.12f * rv_sin(t * 0.8f);
        j.lean = 0.02f;
        break;
    }
    case ACT_PUNCH: {
        float per = 0.55f, u = rv_fmod(t, per) / per;
        float e = u < 0.3f ? ease(u / 0.3f) : 1.0f - ease((u - 0.3f) / 0.7f);
        j.arm_swing[1] = 0.5f + 1.05f * e;
        j.arm_in[1] = 0.18f;
        j.arm_out[1] = 0.05f;
        j.arm_swing[0] = 1.0f;
        j.arm_in[0] = 0.35f;
        j.arm_out[0] = 0.1f;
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
        j.lean = 0.06f * e;
        j.nod = -0.2f * e;
        break;
    }
    case ACT_KNEEL:
    case ACT_PRAY: {
        float e = ease(t / 0.6f);
        j.plant = false;
        j.root_y = -(L * 0.5f - 0.06f * k) * e;
        j.leg_swing[0] = j.leg_swing[1] = -0.1f * e;
        j.lean = 0.05f * e;
        j.arm_swing[0] = j.arm_swing[1] = 0.15f * e;
        if (p.act == ACT_PRAY) {
            j.arm_swing[0] = j.arm_swing[1] = 1.05f * e;
            j.arm_in[0] = j.arm_in[1] = 0.42f * e;
            j.arm_out[0] = j.arm_out[1] = rest * (1.0f - e);
            j.nod = 0.35f * e;
            j.lean = 0.08f * e;
        }
        break;
    }
    case ACT_SIT: {
        float e = ease(t / 0.5f), hs = 0.55f;
        j.plant = false;
        j.root_y = -L * (1.0f - hs) * e;
        j.leg_swing[0] = j.leg_swing[1] = rv_acos(hs) * e;
        j.leg_out[0] = j.leg_out[1] = 0.06f * e;
        j.lean = -0.05f * e;
        j.arm_swing[0] = j.arm_swing[1] = 0.45f * e;
        j.arm_out[0] = j.arm_out[1] = rest * (1.0f - e) + 0.04f;
        break;
    }
    case ACT_DEAD: {
        float e = ease(t / 0.7f);
        j.plant = false;
        j.root_pitch = -RV_PI * 0.5f * e;
        j.root_y = 0.11f * k * e;
        j.arm_out[0] = j.arm_out[1] = rest + 0.45f * e;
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
        j.lean = 0.05f;
        j.roll = 0.04f * rv_sin(t * 0.9f);
        j.nod = 0.1f;
        break;
    }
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

    M4 root = world * M4::translate(0, j.root_y, 0) * M4::rot_x(j.root_pitch);
    V3 bp = cm->pivot[PART_BODY];
    M4 body = root * M4::translate(bp) * M4::rot_y(j.twist) * M4::rot_x(j.lean) * M4::rot_z(j.roll);
    M4 m = body;
    cm->part[PART_BODY].draw(&m, flags, tint);
    m = body * M4::translate(cm->pivot[PART_HEAD] - bp) * M4::rot_y(j.turn) * M4::rot_x(j.nod) * M4::rot_z(j.tilt);
    cm->part[PART_HEAD].draw(&m, flags, tint);
    for (int i = 0; i < 2; ++i) {
        m = body * M4::translate(cm->pivot[PART_ARM_L + i] - bp) * limb(j.arm_swing[i], j.arm_out[i], j.arm_in[i], i);
        cm->part[PART_ARM_L + i].draw(&m, flags, tint);
        m = root * M4::translate(cm->pivot[PART_LEG_L + i]) * limb(j.leg_swing[i], j.leg_out[i], 0, i);
        cm->part[PART_LEG_L + i].draw(&m, flags, tint);
    }
}
