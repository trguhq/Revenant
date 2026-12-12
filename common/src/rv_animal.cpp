/* Revenant Arisen: the island's animals as models.
 *
 * Each kind is a small jointed figure, built once a game: a body, a head,
 * legs, wings and tail as fits, each part made around its own joint (as
 * people are in rv_char), so that animal_draw can turn every part about its
 * joint with a matrix. Parts overlap past their joints, and every end that
 * can come into view is closed, so that no pose opens a gap.
 *
 * The models stand facing +z with their left at +x, built in the pose the
 * animal rests in: beasts standing on all fours, birds and the bat as in
 * level flight with the wings spread (they are folded by the pose). Angles
 * in a pose are, for every part: pitch (raising the front, or swinging a
 * leg forward), yaw (turning to the animal's left) and roll (lifting its
 * left side), each about the part's own joint and relative to its parent.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_animal.h"

namespace {

/* ------------------------------------------------------------ the parts */

enum Part {
    PT_BODY,      /* the body, or a cat's chest and forequarters */
    PT_HIPS,      /* a cat's hindquarters, about the middle of its back */
    PT_NECK, PT_NECK2,
    PT_HEAD, PT_JAW, PT_EARS,
    PT_EYES,      /* eyes that glow: drawn unlit, after the rest */
    PT_TAIL, PT_TAIL2,
    PT_LEG_FL, PT_LEG_FR, PT_LEG_BL, PT_LEG_BR,      /* shoulders and hips (a bird's legs are BL, BR) */
    PT_LOW_FL, PT_LOW_FR, PT_LOW_BL, PT_LOW_BR,      /* the lower legs, from the elbow or hock */
    PT_WING_L, PT_WING_R, PT_HAND_L, PT_HAND_R,      /* the inner wing from the shoulder, the outer from the wrist */
    PT_COUNT
};

/* every part's parent comes before it */
const s8 PARENT[PT_COUNT] = {
    -1, PT_BODY, PT_BODY, PT_NECK, PT_NECK2, PT_HEAD, PT_HEAD, PT_HEAD, PT_HIPS, PT_TAIL,
    PT_BODY, PT_BODY, PT_HIPS, PT_HIPS, PT_LEG_FL, PT_LEG_FR, PT_LEG_BL, PT_LEG_BR,
    PT_BODY, PT_BODY, PT_WING_L, PT_WING_R
};

struct Contact {
    s8 part;
    V3 p;         /* in the part's own space */
};

enum { MAXVAR = 3, MAXCT = 14 };

struct Model {
    Group g[PT_COUNT];
    V3 piv[PT_COUNT];       /* each part's joint, in the model's space at rest */
    u8 pf[PT_COUNT];        /* draw flags each part adds (thin wings are two-sided) */
    Contact ct[MAXCT];      /* what touches the ground: feet, belly, rump */
    int nct;
    V3 mouth;               /* between the jaws, in the head's space */
    V3 hang;                /* the bat's feet, in the body's space */
    float swim_y;           /* the body's joint above the water when afloat */
    bool glow;              /* the eyes are drawn unlit and added */
    bool ok;
};

struct KindInfo {
    const char *name;
    float len, hgt;
    int nvar;
};

/* the length is beak or nose to tail tip or rump, and the height the top of
 * the head (or a hare's ears) as it stands */
const KindInfo KINDS[AN_COUNT] = {
    { "crow", 0.40f, 0.22f, 1 },
    { "cat", 0.50f, 0.40f, 1 },       /* the body; the tail is as long again */
    { "bat", 0.07f, 0.03f, 1 },
    { "rat", 0.25f, 0.08f, 1 },       /* the body; the tail is as long again */
    { "owl", 0.22f, 0.29f, 2 },
    { "gull", 0.50f, 0.26f, 1 },
    { "sheep", 0.92f, 0.73f, 2 },
    { "dog", 1.02f, 0.64f, 3 },       /* the lurcher is a little longer and taller */
    { "hare", 0.45f, 0.43f, 2 },
    { "toad", 0.11f, 0.05f, 1 },
    { "swan", 0.90f, 0.85f, 1 },
    { "grim", 1.42f, 0.88f, 1 },
};

Model g_mod[AN_COUNT][MAXVAR];
MB ab;
bool ab_ok;
int g_detail = 2;
Model *CUR;
u32 g_seed;

Col hc(u32 rgb) { return hexcol(rgb, 1.0f); }

/* segments around, for a part made of base segments at detail 2 */
int sgk(int base)
{
    static const int add[4] = { -2, -1, 0, 1 };
    int s = base + add[rv_clamp(g_detail, 0, 3)];
    return s < 3 ? 3 : s;
}

/* ------------------------------------------------------ building shapes */

/* A section of a swept surface: centre, half width, and half height above
 * and below the path. A section of no size is a point (a closed end). */
struct Sec {
    V3 p;
    float rx, ry, rb;
    Col c;
    bool hc;
};

Sec S(float x, float y, float z, float rx, float ry = -1, float rb = -1)
{
    Sec s;
    s.p = v3(x, y, z);
    s.rx = rx;
    s.ry = ry < 0 ? rx : ry;
    s.rb = rb < 0 ? s.ry : rb;
    s.c = col(1, 1, 1);
    s.hc = false;
    return s;
}
Sec ST(float x, float y, float z) { return S(x, y, z, 0, 0, 0); }
Sec SC(Sec s, u32 c) { s.c = hc(c); s.hc = true; return s; }

enum { SW_FLAT = 1, SW_CAP0 = 2, SW_CAP1 = 4 };

/* A surface swept through sections (their rings square to the path, the
 * first corner at angle u0 from the side, counter-clockwise looking along
 * the path), smooth unless SW_FLAT. A section with its own colour colours
 * its ring; belly colours whatever faces downward; rough wobbles the rings;
 * capc colours the flat caps of open ends. */
void sweep(MB &b, const Sec *s, int n, int sg, int fl = 0, float u0 = 0, const Col *belly = 0,
           float rough = 0, const Col *capc = 0)
{
    enum { MN = 10, MS = 17 };
    if (n < 2) return;
    if (n > MN) n = MN;
    if (sg < 3) sg = 3;
    if (sg > MS - 1) sg = MS - 1;
    V3 P[MN][MS], T[MN];
    float SN[MN][MS];
    bool tip[MN];
    Col RC[MN];
    Col base = b.c;
    for (int i = 0; i < n; ++i) {
        V3 d = i == 0 ? s[1].p - s[0].p : i == n - 1 ? s[n - 1].p - s[n - 2].p : s[i + 1].p - s[i - 1].p;
        V3 t = norm(d);
        T[i] = t;
        /* up is as near the world's up as the path allows (forward for a
         * path going down), so ry is always the upper or forward half */
        V3 up0 = rv_fabs(t.y) < 0.9f ? v3(0, 1, 0) : v3(0, 0, 1);
        V3 side = norm(cross(up0, t));
        V3 up = cross(t, side);
        tip[i] = s[i].rx <= 0 && s[i].ry <= 0 && s[i].rb <= 0;
        RC[i] = s[i].hc ? s[i].c : base;
        for (int k = 0; k <= sg; ++k) {
            float u = u0 + RV_TAU * (float)k / (float)sg, c = rv_cos(u), sn = rv_sin(u);
            float f = 1.0f;
            if (rough > 0 && !tip[i]) f += rough * (rv_hashf(rv_hash3((u32)(k % sg), (u32)i, g_seed)) * 2.0f - 1.0f);
            P[i][k] = s[i].p + side * (c * s[i].rx * f) + up * (sn * (sn >= 0 ? s[i].ry : s[i].rb) * f);
            SN[i][k] = sn;
        }
    }
    if (fl & SW_FLAT) {
        for (int i = 0; i < n - 1; ++i)
            for (int k = 0; k < sg; ++k) {
                Col fc = s[i + 1].hc ? RC[i + 1] : RC[i];
                float m = (SN[i][k] + SN[i][k + 1] + SN[i + 1][k] + SN[i + 1][k + 1]) * 0.25f;
                b.c = belly && m < -0.4f ? *belly : fc;
                if (tip[i] && tip[i + 1]) continue;
                if (tip[i]) b.ftri(s[i].p, P[i + 1][k + 1], P[i + 1][k]);
                else if (tip[i + 1]) b.ftri(P[i][k], P[i][k + 1], s[i + 1].p);
                else b.fquad(P[i][k], P[i][k + 1], P[i + 1][k + 1], P[i + 1][k]);
            }
    } else {
        int cnt = 0;
        for (int i = 0; i < n; ++i) cnt += tip[i] ? 1 : sg + 1;
        b.reserve(cnt, (n - 1) * sg * 6);
        int idx[MN];
        for (int i = 0; i < n; ++i) {
            if (tip[i]) {
                idx[i] = b.vert(s[i].p, i == 0 ? -T[i] : T[i], RC[i]);
                continue;
            }
            idx[i] = b.nv;
            for (int k = 0; k <= sg; ++k) {
                int kk = k % sg;
                V3 pu = P[i][(kk + 1) % sg] - P[i][(kk + sg - 1) % sg];
                V3 nx = i < n - 1 ? (tip[i + 1] ? s[i + 1].p : P[i + 1][k]) : P[i][k];
                V3 pv = i > 0 ? (tip[i - 1] ? s[i - 1].p : P[i - 1][k]) : P[i][k];
                V3 nn = cross(pu, nx - pv);
                if (len(nn) < 1e-9f) nn = P[i][k] - s[i].p;
                Col vc = belly && SN[i][k] < -0.4f ? *belly : RC[i];
                if (b.jitter > 0) {
                    float j = rv_hashf(rv_hash3((u32)(kk + 31 * i), (u32)(int)(P[i][k].y * 997.0f), g_seed ^ (u32)b.nv));
                    vc = colscale(vc, 1.0f + b.jitter * (j * 2.0f - 1.0f));
                }
                b.vert(P[i][k], norm(nn), vc);
            }
        }
        for (int i = 0; i < n - 1; ++i)
            for (int k = 0; k < sg; ++k) {
                if (tip[i] && tip[i + 1]) continue;
                if (tip[i]) b.tri(idx[i], idx[i + 1] + k + 1, idx[i + 1] + k);
                else if (tip[i + 1]) b.tri(idx[i] + k, idx[i] + k + 1, idx[i + 1]);
                else {
                    int a = idx[i] + k, c = idx[i + 1] + k;
                    b.tri(a, a + 1, c + 1);
                    b.tri(a, c + 1, c);
                }
            }
    }
    if ((fl & SW_CAP0) && !tip[0]) {
        b.c = capc ? *capc : RC[0];
        for (int k = 1; k < sg - 1; ++k) b.ftri(P[0][0], P[0][k + 1], P[0][k]);
    }
    if ((fl & SW_CAP1) && !tip[n - 1]) {
        b.c = capc ? *capc : RC[n - 1];
        for (int k = 1; k < sg - 1; ++k) b.ftri(P[n - 1][0], P[n - 1][k], P[n - 1][k + 1]);
    }
    b.c = base;
}

/* a flat triangle or quad, turned so its face points away from inside */
void tri_out(MB &b, V3 p0, V3 p1, V3 p2, V3 inside)
{
    V3 n = cross(p1 - p0, p2 - p0);
    if (dot(n, (p0 + p1 + p2) * (1.0f / 3.0f) - inside) < 0) b.ftri(p0, p2, p1);
    else b.ftri(p0, p1, p2);
}

/* a flat polygon (convex, corners in order) facing toward dir */
void poly(MB &b, const V3 *p, int n, V3 dir)
{
    for (int i = 1; i < n - 1; ++i) {
        V3 nn = cross(p[i] - p[0], p[i + 1] - p[0]);
        if (dot(nn, dir) < 0) b.ftri(p[0], p[i + 1], p[i]);
        else b.ftri(p[0], p[i], p[i + 1]);
    }
}

/* an eye: a small diamond at c facing n */
void eye(MB &b, V3 c, V3 n, float w, float h)
{
    n = norm(n);
    V3 up0 = rv_fabs(n.y) < 0.9f ? v3(0, 1, 0) : v3(0, 0, 1);
    V3 sd = norm(cross(up0, n)), up = cross(n, sd);
    b.fquad(c + sd * w, c + up * h, c - sd * w, c - up * h);
}

/* a smaller eye: one triangle, its point down */
void eye3(MB &b, V3 c, V3 n, float w, float h)
{
    n = norm(n);
    V3 up0 = rv_fabs(n.y) < 0.9f ? v3(0, 1, 0) : v3(0, 0, 1);
    V3 sd = norm(cross(up0, n)), up = cross(n, sd);
    b.ftri(c + sd * w + up * (h * 0.5f), c - sd * w + up * (h * 0.5f), c - up * h);
}

/* a thin stick (a bird's leg): two crossed strips, drawn two-sided */
void stick(MB &b, V3 top, V3 bot, float wt, float wb)
{
    b.fquad(top + v3(-wt, 0, 0), bot + v3(-wb, 0, 0), bot + v3(wb, 0, 0), top + v3(wt, 0, 0));
    b.fquad(top + v3(0, 0, -wt), bot + v3(0, 0, -wb), bot + v3(0, 0, wb), top + v3(0, 0, wt));
}

/* mirror a point to the animal's right */
V3 mx(V3 p) { return v3(-p.x, p.y, p.z); }

/* ------------------------------------------------- the model being built */

void begin(int part)
{
    ab.reset();
    ab.translate(-CUR->piv[part]);
}

void end(int part) { ab.finish(&CUR->g[part]); }

void contact(int part, V3 p)
{
    if (CUR->nct >= MAXCT) return;
    CUR->ct[CUR->nct].part = (s8)part;
    CUR->ct[CUR->nct].p = p - CUR->piv[part];
    ++CUR->nct;
}

/* every joint not given sits on its parent's */
void pivots_default(Model &M)
{
    for (int i = 1; i < PT_COUNT; ++i) M.piv[i] = M.piv[PARENT[i]];
}

/* set a pair of joints, left and right */
void piv2(Model &M, int left, V3 p)
{
    M.piv[left] = p;
    M.piv[left + 1] = mx(p);
}

/* ---------------------------------------------------------------- poses */

enum { M_GROUND, M_AIR, M_WATER, M_HANG };

struct Rig {
    V3 a[PT_COUNT];         /* pitch, yaw, roll of each part about its joint */
    V3 s[PT_COUNT];         /* scale of each part in its own axes (not passed to children) */
    float lift;             /* raised after the feet are put down (a hop, a leap) */
    int mode;               /* M_GROUND: the lowest contact on the ground; M_AIR: the body's
                               joint at the origin; M_WATER: at swim_y; M_HANG: the feet */
};

void rig_rest(Rig &r)
{
    for (int i = 0; i < PT_COUNT; ++i) { r.a[i] = v3(0, 0, 0); r.s[i] = v3(1, 1, 1); }
    r.lift = 0;
    r.mode = M_GROUND;
}

void rig_mix(Rig &o, const Rig &x, const Rig &y, float t)
{
    for (int i = 0; i < PT_COUNT; ++i) { o.a[i] = lerp(x.a[i], y.a[i], t); o.s[i] = lerp(x.s[i], y.s[i], t); }
    o.lift = rv_lerp(x.lift, y.lift, t);
    o.mode = y.mode;
}

M4 rot3(V3 a) { return M4::rot_y(a.y) * M4::rot_x(-a.x) * M4::rot_z(a.z); }

/* every part's matrix in the model's space, placed as the rig's mode says */
void solve(const Model &M, const Rig &r, M4 *out)
{
    M4 nos[PT_COUNT];
    for (int i = 0; i < PT_COUNT; ++i) {
        int pa = PARENT[i];
        V3 off = pa < 0 ? M.piv[i] : M.piv[i] - M.piv[pa];
        if (pa >= 0) off = v3(off.x * r.s[pa].x, off.y * r.s[pa].y, off.z * r.s[pa].z);
        M4 m = (pa < 0 ? M4::translate(off) : nos[pa] * M4::translate(off)) * rot3(r.a[i]);
        nos[i] = m;
        out[i] = m * M4::scale(r.s[i].x, r.s[i].y, r.s[i].z);
    }
    V3 sh = v3(0, 0, 0);
    V3 bp = nos[PT_BODY].point(v3(0, 0, 0));
    switch (r.mode) {
    case M_GROUND: {
        float lo = 1e9f;
        for (int i = 0; i < M.nct; ++i) lo = rv_min(lo, out[M.ct[i].part].point(M.ct[i].p).y);
        if (M.nct == 0) lo = 0;
        sh = v3(0, -lo + r.lift, 0);
        break;
    }
    case M_AIR: sh = v3(-bp.x, -bp.y + r.lift, -bp.z); break;
    case M_WATER: sh = v3(0, M.swim_y - bp.y + r.lift, 0); break;
    case M_HANG: {
        V3 h = nos[PT_BODY].point(M.hang);
        sh = v3(-h.x, -h.y, -h.z);
        break;
    }
    }
    M4 t = M4::translate(sh);
    for (int i = 0; i < PT_COUNT; ++i) out[i] = t * out[i];
}

V3 mouth_at(const Model &M, const Rig &r)
{
    M4 m[PT_COUNT];
    solve(M, r, m);
    return m[PT_HEAD].point(M.mouth);
}

/* Lower the head (pa and pb pitched down by k * wa and k * wb) until the
 * mouth is at height y: grazing, pecking, sniffing. */
void reach_down(const Model &M, Rig &r, float y, int pa, float wa, int pb, float wb)
{
    if (pa == pb) { wa += wb; wb = 0; pb = PT_JAW; }
    float a0 = r.a[pa].x, b0 = r.a[pb].x, lo = 0, hi = 2.6f;
    for (int it = 0; it < 12; ++it) {
        float k = (lo + hi) * 0.5f;
        r.a[pa].x = a0 - k * wa;
        r.a[pb].x = b0 - k * wb;
        if (mouth_at(M, r).y > y) lo = k; else hi = k;
    }
    float k = (lo + hi) * 0.5f;
    r.a[pa].x = a0 - k * wa;
    r.a[pb].x = b0 - k * wb;
}

float frac(float x) { return x - rv_floor(x); }
float ease(float t) { return rv_smooth(t); }
/* a pulse: 0, up to 1 over rise, held, down to 0 over fall, in a cycle of per */
float pulse(float t, float per, float rise, float hold, float fall)
{
    float u = rv_fmod(t, per);
    if (u < rise) return ease(u / rise);
    u -= rise;
    if (u < hold) return 1.0f;
    u -= hold;
    if (u < fall) return 1.0f - ease(u / fall);
    return 0.0f;
}

/* ---------------------------------------------------------------- kinds */

/* a leg or a tail: sections down from inside the body, closed at the end */
void limb(MB &b, const Sec *s, int n, int sg) { sweep(b, s, n, sg, 0, RV_PI * 0.5f); }

/* Ears or a jaw as single triangles in a part drawn two-sided */
void ear_pair(MB &b, V3 base_in, V3 base_out, V3 tip)
{
    b.ftri(base_in, base_out, tip);
    b.ftri(mx(base_out), mx(base_in), mx(tip));
}

/* The black cat: forequarters and hindquarters jointed at the middle of the
 * back so that it can arch and curl; a neck from inside the chest to the
 * middle of the skull; a long tail in two. */
void build_cat(Model &M, int var)
{
    MB &b = ab;
    Col fur = hc(0x1c1c21);
    M.piv[PT_BODY] = v3(0, 0.205f, 0.0f);
    pivots_default(M);
    M.piv[PT_HIPS] = v3(0, 0.208f, -0.06f);
    M.piv[PT_NECK] = M.piv[PT_NECK2] = v3(0, 0.21f, 0.115f);
    M.piv[PT_HEAD] = M.piv[PT_EARS] = M.piv[PT_EYES] = v3(0, 0.282f, 0.19f);
    M.piv[PT_JAW] = v3(0, 0.262f, 0.218f);
    M.piv[PT_TAIL] = v3(0, 0.215f, -0.185f);
    M.piv[PT_TAIL2] = v3(0, 0.216f, -0.33f);
    piv2(M, PT_LEG_FL, v3(0.032f, 0.2f, 0.115f));
    piv2(M, PT_LEG_BL, v3(0.035f, 0.205f, -0.12f));
    int sg = sgk(5);

    b.color(fur);
    begin(PT_BODY);
    {
        Sec s[3] = { ST(0, 0.22f, 0.2f), S(0, 0.2f, 0.11f, 0.056f, 0.056f, 0.074f),
                     S(0, 0.206f, -0.075f, 0.04f, 0.04f, 0.044f) };
        sweep(b, s, 3, sg, 0, RV_PI * 0.5f);
    }
    end(PT_BODY);
    begin(PT_HIPS);
    {
        Sec s[3] = { ST(0, 0.207f, 0.055f), S(0, 0.21f, -0.125f, 0.06f, 0.058f, 0.063f), ST(0, 0.202f, -0.208f) };
        sweep(b, s, 3, sg, 0, RV_PI * 0.5f);
    }
    end(PT_HIPS);
    begin(PT_NECK);
    {
        Sec s[2] = { S(0, 0.21f, 0.115f, 0.034f), S(0, 0.282f, 0.19f, 0.028f) };
        sweep(b, s, 2, sgk(4), 0, RV_PI * 0.25f);
    }
    end(PT_NECK);

    begin(PT_HEAD);
    {
        Sec s[4] = { ST(0, 0.29f, 0.158f), S(0, 0.286f, 0.196f, 0.044f, 0.041f, 0.036f),
                     S(0, 0.27f, 0.24f, 0.024f, 0.018f, 0.02f), ST(0, 0.267f, 0.261f) };
        sweep(b, s, 4, sgk(5), 0, RV_PI * 0.5f);
        b.hex(0xc8d040);
        if (g_detail >= 1) {
            eye(b, v3(0.021f, 0.293f, 0.232f), v3(0.55f, 0.35f, 0.75f), 0.0095f, 0.0062f);
            eye(b, v3(-0.021f, 0.293f, 0.232f), v3(-0.55f, 0.35f, 0.75f), 0.0095f, 0.0062f);
        }
    }
    end(PT_HEAD);
    M.mouth = v3(0, 0.262f, 0.252f) - M.piv[PT_HEAD];
    begin(PT_EARS);
    b.color(fur);
    ear_pair(b, v3(0.01f, 0.318f, 0.204f), v3(0.042f, 0.296f, 0.198f), v3(0.034f, 0.362f, 0.194f));
    end(PT_EARS);
    M.pf[PT_EARS] = RV_TWOSIDED;
    if (g_detail >= 1) {
        begin(PT_JAW);
        b.hex(0x4a2c2e);
        b.ftri(v3(0.012f, 0.262f, 0.222f), v3(-0.012f, 0.262f, 0.222f), v3(0, 0.258f, 0.256f));
        end(PT_JAW);
        M.pf[PT_JAW] = RV_TWOSIDED;
    }

    b.color(fur);
    begin(PT_TAIL);
    { Sec s[2] = { S(0, 0.216f, -0.17f, 0.013f), S(0, 0.216f, -0.345f, 0.011f) }; limb(b, s, 2, 3); }
    end(PT_TAIL);
    begin(PT_TAIL2);
    { Sec s[2] = { S(0, 0.216f, -0.32f, 0.0125f), ST(0, 0.216f, -0.49f) }; limb(b, s, 2, 3); }
    end(PT_TAIL2);

    for (int sd = 0; sd < 2; ++sd) {
        float x = sd ? -1.0f : 1.0f;
        begin(PT_LEG_FL + sd);
        {
            Sec s[3] = { S(0.032f * x, 0.215f, 0.115f, 0.022f, 0.027f, 0.024f), S(0.032f * x, 0.028f, 0.122f, 0.0115f, 0.013f, 0.012f),
                         ST(0.032f * x, 0.003f, 0.14f) };
            limb(b, s, 3, 3);
        }
        end(PT_LEG_FL + sd);
        begin(PT_LEG_BL + sd);
        {
            Sec s[3] = { S(0.035f * x, 0.215f, -0.115f, 0.03f, 0.04f, 0.034f), S(0.034f * x, 0.058f, -0.172f, 0.0115f, 0.012f, 0.014f),
                         ST(0.034f * x, 0.003f, -0.148f) };
            limb(b, s, 3, 3);
        }
        end(PT_LEG_BL + sd);
        contact(PT_LEG_FL + sd, v3(0.032f * x, 0.003f, 0.14f));
        contact(PT_LEG_BL + sd, v3(0.034f * x, 0.003f, -0.148f));
    }
    contact(PT_HIPS, v3(0, 0.162f, -0.15f));      /* the rump, sitting */
    contact(PT_HIPS, v3(0, 0.16f, -0.1f));
    contact(PT_BODY, v3(0, 0.143f, 0.11f));       /* the chest, lying */
    M.swim_y = 0.0f;
    (void)var;
}

/* A dog, or the grim: a deep chest, a neck from inside it to the middle of
 * the skull, a muzzle with a jaw, single-part legs and a tail in two. */
struct DogSpec {
    float s, leg, girth, muzzle;
    int ears;           /* 0 semi-erect, tipped (a collie); 1 dropped (a retriever); 2 folded back (a lurcher) */
    float tail_r;       /* the tail's thickness: bushy, feathered or a whip */
    u32 coat, white, eye;
    float brindle;      /* stripes: brightness jittered between faces */
    bool pied;          /* white chest, collar, blaze, feet and tail tip */
    bool shaggy;        /* the grim: rough, ragged outlines and glowing eyes */
};

void build_dog(Model &M, const DogSpec &D)
{
    MB &b = ab;
    float s = D.s, L = D.leg, g = D.girth;
    float by = 0.075f + 0.31f * L;                /* the body's middle above the ground, for a scale of 1 */
    Col coat = hc(D.coat), white = hc(D.white);
    const Col *belly = D.pied ? &white : 0;
    float rough = D.shaggy ? 0.16f : 0.0f;
    int fl = D.shaggy ? SW_FLAT : 0;
    b.jitter = D.brindle;
    M.piv[PT_BODY] = v3(0, by, 0) * s;
    pivots_default(M);
    M.piv[PT_NECK] = M.piv[PT_NECK2] = v3(0, by + 0.01f, 0.2f) * s;
    V3 hp = v3(0, by + 0.17f, 0.37f);              /* the middle of the skull */
    float m = 0.1f * D.muzzle;
    M.piv[PT_HEAD] = M.piv[PT_EARS] = M.piv[PT_EYES] = hp * s;
    M.piv[PT_JAW] = (hp + v3(0, -0.045f, 0.0f)) * s;
    M.piv[PT_TAIL] = v3(0, by + 0.035f, -0.3f) * s;
    M.piv[PT_TAIL2] = v3(0, by + 0.035f, -0.47f) * s;
    piv2(M, PT_LEG_FL, v3(0.065f * g, by - 0.02f, 0.19f) * s);
    piv2(M, PT_LEG_BL, v3(0.07f * g, by, -0.2f) * s);

    b.color(coat);
    begin(PT_BODY);
    {
        Sec q[4] = { ST(0, by + 0.03f, 0.32f), S(0, by, 0.18f, 0.105f * g, 0.095f, 0.135f),
                     S(0, by + 0.012f, -0.2f, 0.094f * g, 0.088f, 0.09f), ST(0, by + 0.01f, -0.33f) };
        for (int i = 0; i < 4; ++i) { q[i].p = q[i].p * s; q[i].rx *= s; q[i].ry *= s; q[i].rb *= s; }
        sweep(b, q, 4, sgk(D.shaggy ? 7 : 6), fl, RV_PI * 0.5f, belly, rough);
    }
    end(PT_BODY);
    begin(PT_NECK);
    {
        Sec q[2] = { S(0, by + 0.01f, 0.2f, 0.07f * g, 0.075f), S(hp.x, hp.y, hp.z, 0.045f * g, 0.045f) };
        if (D.pied) q[1] = SC(q[1], D.white);
        if (D.pied) q[0] = SC(q[0], D.white);
        for (int i = 0; i < 2; ++i) { q[i].p = q[i].p * s; q[i].rx *= s; q[i].ry *= s; q[i].rb *= s; }
        sweep(b, q, 2, sgk(D.shaggy ? 6 : 5), fl, RV_PI * 0.5f, 0, rough * 1.4f);
    }
    end(PT_NECK);
    b.color(coat);
    begin(PT_HEAD);
    {
        /* the skull, the stop, the end of the muzzle and the nose */
        Sec q[5] = { ST(0, hp.y + 0.02f, hp.z - 0.07f), S(0, hp.y + 0.005f, hp.z - 0.005f, 0.06f * g, 0.055f, 0.05f),
                     S(0, hp.y - 0.022f, hp.z + 0.05f, 0.036f * g, 0.034f, 0.036f),
                     S(0, hp.y - 0.035f, hp.z + 0.05f + m, 0.025f * g, 0.022f, 0.024f),
                     SC(ST(0, hp.y - 0.036f, hp.z + 0.062f + m), 0x101010) };
        if (D.pied) { q[2] = SC(q[2], D.white); q[3] = SC(q[3], D.white); }
        for (int i = 0; i < 5; ++i) { q[i].p = q[i].p * s; q[i].rx *= s; q[i].ry *= s; q[i].rb *= s; }
        sweep(b, q, 5, sgk(5), fl, RV_PI * 0.5f, 0, rough * 0.6f);
        if (!D.shaggy && g_detail >= 1) {
            b.hex(D.eye);
            for (int sd = -1; sd <= 1; sd += 2)
                eye(b, v3(0.027f * (float)sd * g, hp.y + 0.013f, hp.z + 0.032f) * s, v3(0.5f * (float)sd, 0.6f, 0.6f), 0.01f * s, 0.007f * s);
        }
    }
    end(PT_HEAD);
    M.mouth = (v3(0, hp.y - 0.058f, hp.z + 0.04f + m)) * s - M.piv[PT_HEAD];
    if (D.shaggy) {
        /* eyes that glow faintly red, drawn apart */
        begin(PT_EYES);
        b.hex(0xff3a1c);
        for (int sd = -1; sd <= 1; sd += 2)
            eye(b, v3(0.029f * (float)sd * g, hp.y + 0.016f, hp.z + 0.034f) * s, v3(0.5f * (float)sd, 0.5f, 0.7f), 0.013f * s, 0.009f * s);
        end(PT_EYES);
        M.glow = true;
    }
    if (g_detail >= 1) {
        begin(PT_JAW);
        b.hex(0x6a2a2a);
        b.ftri(v3(0.028f * g, hp.y - 0.05f, hp.z + 0.01f) * s, v3(-0.028f * g, hp.y - 0.05f, hp.z + 0.01f) * s,
               v3(0, hp.y - 0.058f, hp.z + 0.045f + m) * s);
        end(PT_JAW);
        M.pf[PT_JAW] = RV_TWOSIDED;
    }
    begin(PT_EARS);
    b.color(coat);
    {
        float x0 = 0.022f * g, x1 = 0.055f * g, y = hp.y + 0.045f, z = hp.z - 0.02f;
        if (D.ears == 0) {
            ear_pair(b, v3(x0, y + 0.012f, z) * s, v3(x1, y - 0.008f, z - 0.004f) * s, v3(0.05f * g, y + 0.07f, z + 0.03f) * s);
        } else if (D.ears == 1) {
            V3 a0 = v3(0.04f * g, y - 0.005f, z + 0.015f), a1 = v3(0.058f * g, y - 0.02f, z - 0.03f);
            V3 t0 = v3(0.075f * g, y - 0.1f, z + 0.005f), t1 = v3(0.072f * g, y - 0.09f, z - 0.035f);
            b.fquad(a0 * s, t0 * s, t1 * s, a1 * s);
            b.fquad(mx(a1) * s, mx(t1) * s, mx(t0) * s, mx(a0) * s);
        } else {
            ear_pair(b, v3(x0, y + 0.005f, z - 0.01f) * s, v3(x1, y - 0.01f, z - 0.02f) * s, v3(0.06f * g, y + 0.02f, z - 0.07f) * s);
        }
    }
    end(PT_EARS);
    M.pf[PT_EARS] = RV_TWOSIDED;

    b.color(coat);
    begin(PT_TAIL);
    {
        float r = D.tail_r;
        Sec q[2] = { S(0, by + 0.035f, -0.28f, r), S(0, by + 0.035f, -0.49f, r * 0.95f) };
        for (int i = 0; i < 2; ++i) { q[i].p = q[i].p * s; q[i].rx *= s; q[i].ry *= s; q[i].rb *= s; }
        sweep(b, q, 2, 3, fl, RV_PI * 0.5f, 0, rough);
    }
    end(PT_TAIL);
    begin(PT_TAIL2);
    {
        float r = D.tail_r;
        Sec q[2] = { S(0, by + 0.035f, -0.46f, r * 1.02f), ST(0, by + 0.035f, -0.47f - (D.shaggy ? 0.2f : 0.17f)) };
        if (D.pied) q[1] = SC(q[1], D.white);
        for (int i = 0; i < 2; ++i) { q[i].p = q[i].p * s; q[i].rx *= s; q[i].ry *= s; q[i].rb *= s; }
        sweep(b, q, 2, 3, fl, RV_PI * 0.5f, 0, rough);
    }
    end(PT_TAIL2);

    int lsg = D.shaggy ? sgk(4) : 3;
    for (int sd = 0; sd < 2; ++sd) {
        float x = sd ? -1.0f : 1.0f;
        float fx = 0.065f * g * x, hx = 0.07f * g * x;
        begin(PT_LEG_FL + sd);
        {
            Sec q[3] = { S(fx, by + 0.0f, 0.19f, 0.045f * g, 0.055f, 0.05f), S(fx, 0.07f, 0.205f, 0.024f, 0.027f, 0.023f),
                         ST(fx, 0.004f, 0.24f) };
            if (D.pied) q[2] = SC(q[2], D.white);
            for (int i = 0; i < 3; ++i) { q[i].p = q[i].p * s; q[i].rx *= s; q[i].ry *= s; q[i].rb *= s; }
            sweep(b, q, 3, lsg, fl, RV_PI * 0.5f, 0, rough * 0.5f);
        }
        end(PT_LEG_FL + sd);
        begin(PT_LEG_BL + sd);
        {
            Sec q[3] = { S(hx, by + 0.01f, -0.2f, 0.055f * g, 0.08f, 0.065f), S(hx, 0.13f, -0.285f, 0.025f, 0.025f, 0.028f),
                         ST(hx, 0.004f, -0.245f) };
            if (D.pied) q[2] = SC(q[2], D.white);
            for (int i = 0; i < 3; ++i) { q[i].p = q[i].p * s; q[i].rx *= s; q[i].ry *= s; q[i].rb *= s; }
            sweep(b, q, 3, lsg, fl, RV_PI * 0.5f, 0, rough * 0.5f);
        }
        end(PT_LEG_BL + sd);
        contact(PT_LEG_FL + sd, v3(fx, 0.004f, 0.24f) * s);
        contact(PT_LEG_BL + sd, v3(hx, 0.004f, -0.245f) * s);
    }
    contact(PT_BODY, v3(0, by - 0.125f, 0.15f) * s);        /* the chest, lying */
    contact(PT_BODY, v3(0, by - 0.075f, -0.2f) * s);         /* the belly */
    contact(PT_BODY, v3(0, by - 0.05f, -0.29f) * s);        /* the rump, sitting */
    M.swim_y = -0.035f * s;     /* the back awash, the head up */
    b.jitter = 0;
}

void build_dog_kind(Model &M, int var)
{
    DogSpec D;
    rv_memset(&D, 0, sizeof D);
    D.s = 1.0f; D.leg = 1.0f; D.girth = 1.0f; D.muzzle = 1.0f;
    D.eye = 0x9a6a28;
    switch (var) {
    default:
    case 0:   /* a black and white working collie */
        D.s = 0.95f; D.ears = 0; D.tail_r = 0.032f; D.coat = 0x1e1c1c; D.white = 0xe6e4de; D.pied = true;
        break;
    case 1:   /* a black retriever */
        D.s = 1.02f; D.girth = 1.1f; D.ears = 1; D.tail_r = 0.024f; D.coat = 0x161618; D.muzzle = 1.05f;
        break;
    case 2:   /* a brindle lurcher: long-legged, narrow, a thin whip tail */
        D.s = 1.0f; D.leg = 1.22f; D.girth = 0.78f; D.muzzle = 1.35f; D.ears = 2; D.tail_r = 0.014f;
        D.coat = 0x6e5a44; D.brindle = 0.28f;
        break;
    }
    build_dog(M, D);
}

/* The church grim: a great shaggy black hound with eyes that glow. */
void build_grim(Model &M)
{
    DogSpec D;
    rv_memset(&D, 0, sizeof D);
    D.s = 1.38f; D.leg = 1.05f; D.girth = 1.08f; D.muzzle = 1.15f; D.ears = 2; D.tail_r = 0.03f;
    D.coat = 0x111113; D.eye = 0xff3a1c; D.shaggy = true;
    build_dog(M, D);
}

/* A sheep: a blocky fleece on thin dark legs, a woolly neck, and a dark
 * face hung low. Variant 0 white with a black face, 1 black. */
void build_sheep(Model &M, int var)
{
    MB &b = ab;
    Col wool = hc(var ? 0x2e2824 : 0xddd6c4), face = hc(var ? 0x1c1814 : 0x2a2622);
    M.piv[PT_BODY] = v3(0, 0.46f, 0);
    pivots_default(M);
    M.piv[PT_NECK] = M.piv[PT_NECK2] = v3(0, 0.53f, 0.24f);
    V3 hp = v3(0, 0.66f, 0.44f);
    M.piv[PT_HEAD] = M.piv[PT_EARS] = M.piv[PT_EYES] = hp;
    M.piv[PT_JAW] = hp + v3(0, -0.06f, 0.04f);
    M.piv[PT_TAIL] = M.piv[PT_TAIL2] = v3(0, 0.55f, -0.3f);
    piv2(M, PT_LEG_FL, v3(0.085f, 0.4f, 0.2f));
    piv2(M, PT_LEG_BL, v3(0.09f, 0.4f, -0.2f));

    b.color(wool);
    begin(PT_BODY);
    {
        Sec q[3] = { S(0, 0.48f, 0.34f, 0.155f, 0.145f, 0.15f), S(0, 0.465f, 0.03f, 0.22f, 0.2f, 0.215f),
                     S(0, 0.48f, -0.32f, 0.18f, 0.165f, 0.18f) };
        sweep(b, q, 3, sgk(6), SW_FLAT | SW_CAP0 | SW_CAP1, 0, 0, 0.12f);
    }
    end(PT_BODY);
    begin(PT_NECK);
    {
        Sec q[2] = { S(0, 0.53f, 0.24f, 0.11f, 0.12f), S(0, hp.y + 0.01f, hp.z - 0.035f, 0.07f, 0.075f) };
        sweep(b, q, 2, sgk(5), SW_FLAT | SW_CAP1, RV_PI * 0.5f, 0, 0.12f);
    }
    end(PT_NECK);
    b.color(face);
    begin(PT_HEAD);
    {
        Sec q[4] = { ST(0, hp.y + 0.035f, hp.z - 0.06f), S(0, hp.y + 0.01f, hp.z, 0.052f, 0.058f, 0.052f),
                     S(0, hp.y - 0.055f, hp.z + 0.1f, 0.03f, 0.03f, 0.03f), ST(0, hp.y - 0.072f, hp.z + 0.125f) };
        sweep(b, q, 4, sgk(5), 0, RV_PI * 0.5f);
        if (g_detail >= 1) {
            b.hex(0xb8a058);
            for (int sd = -1; sd <= 1; sd += 2)
                eye3(b, v3(0.046f * (float)sd, hp.y + 0.005f, hp.z + 0.03f), v3(0.8f * (float)sd, 0.3f, 0.45f), 0.012f, 0.008f);
        }
    }
    end(PT_HEAD);
    M.mouth = hp + v3(0, -0.082f, 0.11f) - M.piv[PT_HEAD];
    begin(PT_EARS);
    b.color(face);
    ear_pair(b, v3(0.035f, hp.y + 0.03f, hp.z - 0.015f), v3(0.04f, hp.y + 0.005f, hp.z - 0.04f),
             v3(0.115f, hp.y - 0.0f, hp.z - 0.035f));
    end(PT_EARS);
    M.pf[PT_EARS] = RV_TWOSIDED;
    if (g_detail >= 1) {
        begin(PT_JAW);
        b.hex(0x3a2a26);
        b.ftri(v3(0.024f, hp.y - 0.065f, hp.z + 0.045f), v3(-0.024f, hp.y - 0.065f, hp.z + 0.045f),
               v3(0, hp.y - 0.083f, hp.z + 0.11f));
        end(PT_JAW);
        M.pf[PT_JAW] = RV_TWOSIDED;
    }
    b.color(wool);
    begin(PT_TAIL);
    { Sec q[2] = { S(0, 0.55f, -0.3f, 0.045f, 0.04f), ST(0, 0.53f, -0.43f) }; sweep(b, q, 2, 3, SW_FLAT, RV_PI * 0.5f); }
    end(PT_TAIL);
    b.color(face);
    for (int sd = 0; sd < 2; ++sd) {
        float x = sd ? -1.0f : 1.0f;
        begin(PT_LEG_FL + sd);
        {
            Sec q[3] = { S(0.085f * x, 0.4f, 0.2f, 0.038f, 0.042f, 0.038f), S(0.085f * x, 0.1f, 0.21f, 0.021f, 0.023f, 0.021f),
                         ST(0.085f * x, 0.003f, 0.23f) };
            limb(b, q, 3, 3);
        }
        end(PT_LEG_FL + sd);
        begin(PT_LEG_BL + sd);
        {
            Sec q[3] = { S(0.09f * x, 0.4f, -0.2f, 0.045f, 0.05f, 0.05f), S(0.09f * x, 0.13f, -0.25f, 0.021f, 0.023f, 0.023f),
                         ST(0.09f * x, 0.003f, -0.215f) };
            limb(b, q, 3, 3);
        }
        end(PT_LEG_BL + sd);
        contact(PT_LEG_FL + sd, v3(0.085f * x, 0.003f, 0.23f));
        contact(PT_LEG_BL + sd, v3(0.09f * x, 0.003f, -0.215f));
    }
    contact(PT_BODY, v3(0, 0.27f, 0.12f));
    contact(PT_BODY, v3(0, 0.27f, -0.12f));
    M.swim_y = 0.06f;
}

/* A hare: long ears, a short neck in one with the head, thin forelegs and
 * big hind legs with long feet. Variant 0 brown, 1 white (a mountain hare
 * in winter), both with black-tipped ears. */
void build_hare(Model &M, int var)
{
    MB &b = ab;
    Col fur = hc(var ? 0xe8e4dc : 0x8a6a48), belly = hc(var ? 0xf8f6f2 : 0xd8ccb8);
    M.piv[PT_BODY] = v3(0, 0.19f, 0);
    pivots_default(M);
    V3 hp = v3(0, 0.215f, 0.115f);       /* the head turns at the root of the neck */
    M.piv[PT_HEAD] = M.piv[PT_EARS] = M.piv[PT_EYES] = hp;
    M.piv[PT_JAW] = v3(0, 0.25f, 0.2f);
    M.piv[PT_TAIL] = M.piv[PT_TAIL2] = v3(0, 0.215f, -0.16f);
    piv2(M, PT_LEG_FL, v3(0.03f, 0.17f, 0.1f));
    piv2(M, PT_LEG_BL, v3(0.045f, 0.2f, -0.08f));

    b.color(fur);
    begin(PT_BODY);
    {
        Sec q[4] = { ST(0, 0.2f, 0.175f), S(0, 0.185f, 0.09f, 0.05f, 0.055f, 0.06f), S(0, 0.205f, -0.075f, 0.068f, 0.078f, 0.072f),
                     ST(0, 0.18f, -0.18f) };
        sweep(b, q, 4, sgk(5), 0, RV_PI * 0.5f, &belly);
    }
    end(PT_BODY);
    begin(PT_HEAD);
    {
        Sec q[4] = { S(0, 0.215f, 0.115f, 0.034f, 0.036f, 0.03f), S(0, 0.265f, 0.17f, 0.04f, 0.043f, 0.036f),
                     S(0, 0.252f, 0.218f, 0.025f, 0.024f, 0.022f), ST(0, 0.244f, 0.24f) };
        sweep(b, q, 4, sgk(4) + 1, 0, RV_PI * 0.5f);
        if (g_detail >= 1) {
            b.hex(0xc89032);
            for (int sd = -1; sd <= 1; sd += 2)
                eye(b, v3(0.036f * (float)sd, 0.272f, 0.183f), v3(0.85f * (float)sd, 0.25f, 0.35f), 0.011f, 0.009f);
        }
    }
    end(PT_HEAD);
    M.mouth = v3(0, 0.236f, 0.226f) - M.piv[PT_HEAD];
    begin(PT_EARS);
    for (int sd = -1; sd <= 1; sd += 2) {
        float x = (float)sd;
        V3 b0 = v3(0.008f * x, 0.295f, 0.165f), b1 = v3(0.03f * x, 0.29f, 0.152f);
        V3 u1 = v3(0.045f * x, 0.395f, 0.125f), u0 = v3(0.025f * x, 0.4f, 0.133f), tp = v3(0.04f * x, 0.43f, 0.12f);
        b.color(fur);
        if (sd > 0) b.fquad(b0, b1, u1, u0); else b.fquad(b1, b0, u0, u1);
        b.hex(0x141210);
        if (sd > 0) b.ftri(u0, u1, tp); else b.ftri(u1, u0, tp);
    }
    end(PT_EARS);
    M.pf[PT_EARS] = RV_TWOSIDED;
    if (g_detail >= 1) {
        begin(PT_JAW);
        b.hex(0x6a5040);
        b.ftri(v3(0.014f, 0.24f, 0.2f), v3(-0.014f, 0.24f, 0.2f), v3(0, 0.234f, 0.228f));
        end(PT_JAW);
        M.pf[PT_JAW] = RV_TWOSIDED;
    }
    begin(PT_TAIL);
    {
        Col top = hc(var ? 0xe8e4dc : 0x1c1814), wh = hc(0xf4f2ee);
        b.color(top);
        Sec q[2] = { S(0, 0.212f, -0.155f, 0.028f, 0.026f, 0.026f), ST(0, 0.222f, -0.198f) };
        sweep(b, q, 2, sgk(4), 0, RV_PI * 0.5f, &wh);
    }
    end(PT_TAIL);
    b.color(fur);
    for (int sd = 0; sd < 2; ++sd) {
        float x = sd ? -1.0f : 1.0f;
        begin(PT_LEG_FL + sd);
        {
            Sec q[2] = { S(0.03f * x, 0.17f, 0.1f, 0.019f, 0.022f, 0.02f), ST(0.03f * x, 0.003f, 0.125f) };
            limb(b, q, 2, 3);
        }
        end(PT_LEG_FL + sd);
        begin(PT_LEG_BL + sd);
        {
            Sec q[3] = { S(0.045f * x, 0.2f, -0.08f, 0.04f, 0.058f, 0.05f), S(0.05f * x, 0.028f, -0.15f, 0.016f, 0.02f, 0.02f),
                         ST(0.05f * x, 0.003f, -0.035f) };
            limb(b, q, 3, 3);
        }
        end(PT_LEG_BL + sd);
        contact(PT_LEG_FL + sd, v3(0.03f * x, 0.003f, 0.125f));
        contact(PT_LEG_BL + sd, v3(0.05f * x, 0.003f, -0.035f));
        contact(PT_LEG_BL + sd, v3(0.05f * x, 0.01f, -0.15f));      /* the hock, sitting */
    }
    contact(PT_BODY, v3(0, 0.12f, -0.1f));      /* the rump */
    contact(PT_BODY, v3(0, 0.13f, 0.08f));      /* the chest, lying */
    M.swim_y = 0.03f;
}

/* A rat: a low body, a pointed head, round ears, little legs, and a long
 * bare tail in two. */
void build_rat(Model &M, int var)
{
    MB &b = ab;
    Col fur = hc(0x5e5046), belly = hc(0x8a7e70), pink = hc(0xb09088);
    M.piv[PT_BODY] = v3(0, 0.045f, 0);
    pivots_default(M);
    M.piv[PT_HEAD] = M.piv[PT_EARS] = M.piv[PT_EYES] = v3(0, 0.052f, 0.05f);
    M.piv[PT_JAW] = v3(0, 0.042f, 0.09f);
    M.piv[PT_TAIL] = v3(0, 0.042f, -0.09f);
    M.piv[PT_TAIL2] = v3(0, 0.03f, -0.175f);
    piv2(M, PT_LEG_FL, v3(0.018f, 0.04f, 0.04f));
    piv2(M, PT_LEG_BL, v3(0.022f, 0.045f, -0.05f));

    b.color(fur);
    begin(PT_BODY);
    {
        Sec q[4] = { ST(0, 0.052f, 0.075f), S(0, 0.047f, 0.025f, 0.03f, 0.03f, 0.028f), S(0, 0.05f, -0.045f, 0.037f, 0.038f, 0.032f),
                     ST(0, 0.042f, -0.105f) };
        sweep(b, q, 4, sgk(4), 0, RV_PI * 0.25f, &belly);
    }
    end(PT_BODY);
    begin(PT_HEAD);
    {
        Sec q[3] = { S(0, 0.052f, 0.04f, 0.023f, 0.024f, 0.02f), S(0, 0.052f, 0.08f, 0.018f, 0.018f, 0.016f), ST(0, 0.04f, 0.125f) };
        Sec r2[2] = { q[0], q[2] };
        sweep(b, r2, 2, 4, 0, RV_PI * 0.25f);
        if (g_detail >= 3) {
            b.hex(0x080606);
            for (int sd = -1; sd <= 1; sd += 2)
                eye(b, v3(0.016f * (float)sd, 0.062f, 0.085f), v3(0.8f * (float)sd, 0.5f, 0.3f), 0.004f, 0.004f);
        }
    }
    end(PT_HEAD);
    M.mouth = v3(0, 0.036f, 0.115f) - M.piv[PT_HEAD];
    begin(PT_EARS);
    b.color(colscale(pink, 0.8f));
    ear_pair(b, v3(0.008f, 0.068f, 0.072f), v3(0.022f, 0.06f, 0.066f), v3(0.022f, 0.083f, 0.064f));
    end(PT_EARS);
    M.pf[PT_EARS] = RV_TWOSIDED;
    if (g_detail >= 1) {
        begin(PT_JAW);
        b.hex(0x4a3a34);
        b.ftri(v3(0.008f, 0.04f, 0.09f), v3(-0.008f, 0.04f, 0.09f), v3(0, 0.036f, 0.118f));
        end(PT_JAW);
        M.pf[PT_JAW] = RV_TWOSIDED;
    }
    b.color(pink);
    begin(PT_TAIL);
    { Sec q[2] = { S(0, 0.042f, -0.085f, 0.008f), S(0, 0.03f, -0.18f, 0.0055f) }; limb(b, q, 2, 3); }
    end(PT_TAIL);
    begin(PT_TAIL2);
    { Sec q[2] = { S(0, 0.03f, -0.172f, 0.0058f), ST(0, 0.022f, -0.28f) }; limb(b, q, 2, 3); }
    end(PT_TAIL2);
    b.color(colscale(pink, 0.85f));
    for (int sd = 0; sd < 2; ++sd) {
        float x = sd ? -1.0f : 1.0f;
        begin(PT_LEG_FL + sd);
        b.ftri(v3(0.018f * x, 0.042f, 0.03f), v3(0.018f * x, 0.042f, 0.05f), v3(0.02f * x, 0.002f, 0.052f));
        end(PT_LEG_FL + sd);
        begin(PT_LEG_BL + sd);
        b.ftri(v3(0.024f * x, 0.045f, -0.065f), v3(0.024f * x, 0.045f, -0.035f), v3(0.026f * x, 0.002f, -0.03f));
        end(PT_LEG_BL + sd);
        M.pf[PT_LEG_FL + sd] = M.pf[PT_LEG_BL + sd] = RV_TWOSIDED;
        contact(PT_LEG_FL + sd, v3(0.02f * x, 0.002f, 0.052f));
        contact(PT_LEG_BL + sd, v3(0.026f * x, 0.002f, -0.03f));
    }
    contact(PT_BODY, v3(0, 0.017f, -0.02f));
    contact(PT_BODY, v3(0, 0.02f, -0.07f));
    M.swim_y = 0.005f;
    (void)var;
}

/* ---------------------------------------------------------------- birds */

/* A wing, built spread to the left (and mirrored): a flat inner part from
 * the shoulder to the wrist and a hand beyond, both drawn two-sided. z is
 * from the shoulder; the hand's outline runs from the wrist's leading edge
 * round its tip to the trailing edge, and its last triangle can be tipped
 * in another colour. */
struct Wing {
    V3 sh;
    float rl, rt;           /* the root's leading and trailing edges */
    float wx, wl, wt;       /* the wrist: out, leading and trailing edges */
    int nh;
    float hx[4], hz[4];
    bool tip;
    u32 c, ch, ct;
};

void wings(Model &M, const Wing &W)
{
    MB &b = ab;
    for (int sd = 0; sd < 2; ++sd) {
        float x = sd ? -1.0f : 1.0f, y = W.sh.y, z = W.sh.z;
        int wp = PT_WING_L + sd, hp = PT_HAND_L + sd;
        M.piv[wp] = v3(W.sh.x * x, y, z);
        M.piv[hp] = v3(W.wx * x, y, z);
        V3 q0 = v3(W.sh.x * 0.5f * x, y, z + W.rl), q1 = v3(W.wx * x, y, z + W.wl);
        V3 q2 = v3(W.wx * x, y, z + W.wt), q3 = v3(W.sh.x * 0.5f * x, y, z + W.rt);
        begin(wp);
        b.hex(W.c);
        if (sd == 0) b.fquad(q0, q1, q2, q3); else b.fquad(q0, q3, q2, q1);
        end(wp);
        M.pf[wp] = RV_TWOSIDED;
        V3 P[6];
        int n = 0;
        P[n++] = q1;
        for (int i = 0; i < W.nh && i < 4; ++i) P[n++] = v3(W.hx[i] * x, y, z + W.hz[i]);
        P[n++] = q2;
        begin(hp);
        b.hex(W.ch);
        if (W.tip) {
            /* the wrist to the tip's base in grey, the tip black */
            V3 t0[3] = { P[0], P[1], P[n - 2] }, t1[3] = { P[0], P[n - 2], P[n - 1] };
            poly(b, t0, 3, v3(0, 1, 0));
            poly(b, t1, 3, v3(0, 1, 0));
            b.hex(W.ct);
            poly(b, P + 1, n - 2, v3(0, 1, 0));
        } else {
            poly(b, P, n, v3(0, 1, 0));
        }
        end(hp);
        M.pf[hp] = RV_TWOSIDED;
    }
}

/* a bird's legs: a stick from the hip down to the foot, and toes; drawn
 * two-sided, standing on the ground */
void bird_legs(Model &M, V3 hip, float foot_y, float wt, float wb, float toe, u32 c, u32 ct)
{
    MB &b = ab;
    for (int sd = 0; sd < 2; ++sd) {
        float x = sd ? -1.0f : 1.0f;
        int p = PT_LEG_BL + sd;
        V3 h = v3(hip.x * x, hip.y, hip.z), f = v3(hip.x * x * 1.1f, foot_y, hip.z + toe * 0.15f);
        M.piv[p] = h;
        begin(p);
        b.hex(c);
        stick(b, h, f + v3(0, 0.004f, 0), wt, wb);
        b.hex(ct);
        V3 t0 = f + v3(-toe * 0.4f * x, 0.004f, -toe * 0.3f), t1 = f + v3(toe * 0.4f * x, 0.004f, -toe * 0.3f), t2 = f + v3(0, 0.0f, toe);
        V3 tt[3] = { t0, t1, t2 };
        poly(b, tt, 3, v3(0, 1, 0));
        end(p);
        M.pf[p] = RV_TWOSIDED;
        contact(p, t2);
        contact(p, f + v3(0, 0, -toe * 0.3f));
    }
}

/* a beak: a point from a base of three corners (left, top, right) set in
 * the head; three faces */
void beak(MB &b, V3 l, V3 t, V3 a)
{
    V3 r = mx(l), in = (l + r + t + a) * 0.25f;
    tri_out(b, l, t, a, in);
    tri_out(b, t, r, a, in);
    tri_out(b, r, l, a, in);
}

/* the lower beak in the jaw part: left, bottom, tip */
void lower_beak(MB &b, V3 l, V3 bt, V3 a)
{
    V3 r = mx(l), in = (l + r + bt + a) * 0.25f;
    tri_out(b, l, r, a, in);
    tri_out(b, l, a, bt, in);
    tri_out(b, r, bt, a, in);
}

/* The crow: black, a wedge of a beak, a fanned tail and broad fingered
 * wings. */
void build_crow(Model &M)
{
    MB &b = ab;
    u32 blk = 0x1e1e24;
    M.piv[PT_BODY] = v3(0, 0.12f, 0);
    pivots_default(M);
    M.piv[PT_HEAD] = M.piv[PT_EARS] = M.piv[PT_EYES] = v3(0, 0.138f, 0.088f);
    M.piv[PT_JAW] = v3(0, 0.132f, 0.125f);
    M.piv[PT_TAIL] = M.piv[PT_TAIL2] = v3(0, 0.122f, -0.09f);
    b.hex(blk);
    begin(PT_BODY);
    {
        Sec q[4] = { ST(0, 0.128f, 0.1f), S(0, 0.118f, 0.05f, 0.042f, 0.042f, 0.05f), S(0, 0.12f, -0.04f, 0.042f, 0.036f, 0.04f),
                     ST(0, 0.123f, -0.11f) };
        sweep(b, q, 4, sgk(5), 0, RV_PI * 0.5f);
    }
    end(PT_BODY);
    begin(PT_HEAD);
    {
        Sec q[3] = { ST(0, 0.138f, 0.048f), S(0, 0.142f, 0.09f, 0.03f, 0.032f, 0.028f), ST(0, 0.138f, 0.135f) };
        sweep(b, q, 3, sgk(5), 0, RV_PI * 0.5f);
        b.hex(0x222226);
        beak(b, v3(0.01f, 0.137f, 0.124f), v3(0, 0.152f, 0.118f), v3(0, 0.132f, 0.186f));
        if (g_detail >= 3) {
            b.hex(0x4a4036);
            for (int sd = -1; sd <= 1; sd += 2)
                eye3(b, v3(0.021f * (float)sd, 0.15f, 0.104f), v3(0.8f * (float)sd, 0.3f, 0.4f), 0.005f, 0.004f);
        }
    }
    end(PT_HEAD);
    M.mouth = v3(0, 0.131f, 0.162f) - M.piv[PT_HEAD];
    begin(PT_JAW);
    b.hex(0x222226);
    lower_beak(b, v3(0.009f, 0.132f, 0.123f), v3(0, 0.125f, 0.126f), v3(0, 0.13f, 0.18f));
    end(PT_JAW);
    begin(PT_TAIL);
    {
        b.hex(blk);
        V3 P[6] = { v3(0.013f, 0.123f, -0.085f), v3(0.042f, 0.122f, -0.2f), v3(0.016f, 0.122f, -0.222f),
                    v3(-0.016f, 0.122f, -0.222f), v3(-0.042f, 0.122f, -0.2f), v3(-0.013f, 0.123f, -0.085f) };
        poly(b, P, 6, v3(0, 1, 0));
    }
    end(PT_TAIL);
    M.pf[PT_TAIL] = RV_TWOSIDED;
    Wing W = { v3(0.026f, 0.15f, 0.05f), 0.025f, -0.09f, 0.2f, 0.015f, -0.075f, 3,
               { 0.36f, 0.43f, 0.39f, 0 }, { -0.01f, -0.055f, -0.095f, 0 }, false, blk, blk, blk };
    wings(M, W);
    bird_legs(M, v3(0.016f, 0.1f, 0.0f), -0.014f, 0.0065f, 0.0045f, 0.034f, 0x202024, 0x202024);
    contact(PT_BODY, v3(0, 0.072f, 0.0f));
    M.swim_y = 0.03f;
}

/* The gull: white, grey wings tipped black, a yellow beak and pink legs. */
void build_gull(Model &M)
{
    MB &b = ab;
    u32 wh = 0xf0f0ee;
    M.piv[PT_BODY] = v3(0, 0.165f, 0);
    pivots_default(M);
    M.piv[PT_HEAD] = M.piv[PT_EARS] = M.piv[PT_EYES] = v3(0, 0.19f, 0.12f);
    M.piv[PT_JAW] = v3(0, 0.183f, 0.155f);
    M.piv[PT_TAIL] = M.piv[PT_TAIL2] = v3(0, 0.17f, -0.14f);
    b.hex(wh);
    begin(PT_BODY);
    {
        Sec q[4] = { ST(0, 0.174f, 0.135f), S(0, 0.165f, 0.065f, 0.052f, 0.05f, 0.06f), S(0, 0.167f, -0.06f, 0.05f, 0.045f, 0.045f),
                     ST(0, 0.17f, -0.17f) };
        sweep(b, q, 4, sgk(5), 0, RV_PI * 0.5f);
    }
    end(PT_BODY);
    begin(PT_HEAD);
    {
        Sec q[3] = { ST(0, 0.188f, 0.08f), S(0, 0.192f, 0.12f, 0.03f, 0.032f, 0.029f), ST(0, 0.187f, 0.162f) };
        sweep(b, q, 3, sgk(5), 0, RV_PI * 0.5f);
        b.hex(0xe8c040);
        beak(b, v3(0.008f, 0.19f, 0.153f), v3(0, 0.199f, 0.15f), v3(0, 0.183f, 0.215f));
        if (g_detail >= 1) {
            b.hex(0x302820);
            for (int sd = -1; sd <= 1; sd += 2)
                eye3(b, v3(0.021f * (float)sd, 0.2f, 0.134f), v3(0.8f * (float)sd, 0.35f, 0.4f), 0.006f, 0.005f);
        }
    }
    end(PT_HEAD);
    M.mouth = v3(0, 0.182f, 0.19f) - M.piv[PT_HEAD];
    begin(PT_JAW);
    b.hex(0xe0b838);
    lower_beak(b, v3(0.007f, 0.184f, 0.152f), v3(0, 0.176f, 0.157f), v3(0, 0.181f, 0.206f));
    end(PT_JAW);
    begin(PT_TAIL);
    {
        b.hex(wh);
        V3 P[4] = { v3(0.03f, 0.17f, -0.13f), v3(0.04f, 0.169f, -0.235f), v3(-0.04f, 0.169f, -0.235f), v3(-0.03f, 0.17f, -0.13f) };
        poly(b, P, 4, v3(0, 1, 0));
    }
    end(PT_TAIL);
    M.pf[PT_TAIL] = RV_TWOSIDED;
    Wing W = { v3(0.03f, 0.19f, 0.06f), 0.025f, -0.11f, 0.26f, 0.01f, -0.07f, 3,
               { 0.46f, 0.6f, 0.46f, 0 }, { -0.03f, -0.085f, -0.1f, 0 }, true, 0x9aa6b2, 0x9aa6b2, 0x18181a };
    wings(M, W);
    bird_legs(M, v3(0.018f, 0.14f, 0.01f), 0.0f, 0.0065f, 0.0045f, 0.036f, 0xd8a090, 0xd09080);
    contact(PT_BODY, v3(0, 0.108f, 0.0f));
    M.swim_y = 0.045f;
}

/* An owl: a stout body, a big round head with a flat pale face and dark
 * eyes, broad rounded wings and feathered legs. Variant 0 a barn owl, 1 a
 * tawny owl. */
void build_owl(Model &M, int var)
{
    MB &b = ab;
    u32 back = var ? 0x7a5a3a : 0xc8964e, pale = var ? 0xb89470 : 0xf2ece2, face = var ? 0xa88458 : 0xf6f2ea;
    Col bel = hc(pale), fc = hc(face);
    M.piv[PT_BODY] = v3(0, 0.13f, 0);
    pivots_default(M);
    M.piv[PT_HEAD] = M.piv[PT_EARS] = M.piv[PT_EYES] = M.piv[PT_JAW] = v3(0, 0.155f, 0.1f);
    M.piv[PT_TAIL] = M.piv[PT_TAIL2] = v3(0, 0.13f, -0.115f);
    b.hex(back);
    begin(PT_BODY);
    {
        Sec q[4] = { ST(0, 0.135f, 0.11f), S(0, 0.13f, 0.045f, 0.068f, 0.065f, 0.072f), S(0, 0.13f, -0.055f, 0.06f, 0.055f, 0.055f),
                     ST(0, 0.13f, -0.135f) };
        sweep(b, q, 4, sgk(5), 0, RV_PI * 0.5f, &bel);
    }
    end(PT_BODY);
    begin(PT_HEAD);
    {
        b.hex(back);
        Sec q[3] = { ST(0, 0.155f, 0.04f), S(0, 0.157f, 0.09f, 0.066f, 0.064f, 0.06f), S(0, 0.153f, 0.128f, 0.062f, 0.06f, 0.056f) };
        sweep(b, q, 3, sgk(6), SW_CAP1, RV_PI * 0.5f, 0, 0, &fc);
        b.hex(0x0c0a0a);
        for (int sd = -1; sd <= 1; sd += 2)
            eye(b, v3(0.025f * (float)sd, 0.162f, 0.1295f), v3(0.15f * (float)sd, 0.05f, 1), 0.012f, 0.011f);
        b.hex(var ? 0xc8b890 : 0xd0b898);
        tri_out(b, v3(0.008f, 0.153f, 0.129f), v3(-0.008f, 0.153f, 0.129f), v3(0, 0.132f, 0.146f), v3(0, 0.15f, 0.11f));
    }
    end(PT_HEAD);
    M.mouth = v3(0, 0.134f, 0.15f) - M.piv[PT_HEAD];
    begin(PT_TAIL);
    {
        b.hex(back);
        V3 P[4] = { v3(0.028f, 0.132f, -0.105f), v3(0.038f, 0.13f, -0.18f), v3(-0.038f, 0.13f, -0.18f), v3(-0.028f, 0.132f, -0.105f) };
        poly(b, P, 4, v3(0, 1, 0));
    }
    end(PT_TAIL);
    M.pf[PT_TAIL] = RV_TWOSIDED;
    Wing W = { v3(0.045f, 0.16f, 0.055f), 0.03f, -0.09f, 0.2f, 0.025f, -0.075f, 3,
               { 0.34f, 0.4f, 0.37f, 0 }, { 0.0f, -0.04f, -0.08f, 0 }, false, back, back, back };
    wings(M, W);
    bird_legs(M, v3(0.025f, 0.1f, -0.01f), 0.002f, 0.013f, 0.009f, 0.025f, pale, 0x3a3634);
    contact(PT_BODY, v3(0, 0.065f, 0.0f));
    M.swim_y = 0.05f;
}

/* The swan: a long white body, an S of a neck in two, an orange beak with
 * a black knob, great wings and black legs. */
void build_swan(Model &M)
{
    MB &b = ab;
    u32 wh = 0xf2f2ee;
    M.piv[PT_BODY] = v3(0, 0.3f, 0);
    pivots_default(M);
    M.piv[PT_NECK] = v3(0, 0.36f, 0.26f);
    M.piv[PT_NECK2] = v3(0, 0.51f, 0.36f);
    M.piv[PT_HEAD] = M.piv[PT_EARS] = M.piv[PT_EYES] = v3(0, 0.8f, 0.32f);
    M.piv[PT_JAW] = v3(0, 0.79f, 0.36f);
    M.piv[PT_TAIL] = M.piv[PT_TAIL2] = v3(0, 0.35f, -0.36f);
    b.hex(wh);
    begin(PT_BODY);
    {
        Sec q[4] = { ST(0, 0.31f, 0.34f), S(0, 0.3f, 0.16f, 0.17f, 0.13f, 0.16f), S(0, 0.31f, -0.17f, 0.16f, 0.12f, 0.14f),
                     ST(0, 0.35f, -0.4f) };
        sweep(b, q, 4, sgk(5), 0, RV_PI * 0.5f);
    }
    end(PT_BODY);
    begin(PT_NECK);
    {
        Sec q[2] = { S(0, 0.36f, 0.26f, 0.07f), S(0, 0.53f, 0.365f, 0.05f) };
        sweep(b, q, 2, sgk(4), 0, RV_PI * 0.25f);
    }
    end(PT_NECK);
    begin(PT_NECK2);
    {
        Sec q[3] = { S(0, 0.49f, 0.355f, 0.051f), S(0, 0.7f, 0.29f, 0.038f), S(0, 0.8f, 0.32f, 0.033f) };
        sweep(b, q, 3, sgk(4), 0, RV_PI * 0.25f);
    }
    end(PT_NECK2);
    begin(PT_HEAD);
    {
        Sec q[4] = { ST(0, 0.815f, 0.29f), S(0, 0.81f, 0.34f, 0.035f, 0.033f, 0.03f), SC(S(0, 0.795f, 0.39f, 0.018f, 0.017f, 0.015f), 0xe07020),
                     SC(ST(0, 0.786f, 0.432f), 0xe07020) };
        sweep(b, q, 4, sgk(4), 0, RV_PI * 0.25f);
        b.hex(0x141414);
        V3 k[3] = { v3(0.013f, 0.818f, 0.357f), v3(0, 0.834f, 0.355f), v3(-0.013f, 0.818f, 0.357f) };
        tri_out(b, k[0], k[1], k[2], v3(0, 0.8f, 0.34f));
        if (g_detail >= 1)
            for (int sd = -1; sd <= 1; sd += 2)
                eye3(b, v3(0.03f * (float)sd, 0.818f, 0.347f), v3(0.85f * (float)sd, 0.3f, 0.4f), 0.008f, 0.006f);
    }
    end(PT_HEAD);
    M.mouth = v3(0, 0.785f, 0.415f) - M.piv[PT_HEAD];
    begin(PT_JAW);
    b.hex(0xc86018);
    b.ftri(v3(0.012f, 0.789f, 0.36f), v3(-0.012f, 0.789f, 0.36f), v3(0, 0.781f, 0.425f));
    end(PT_JAW);
    M.pf[PT_JAW] = RV_TWOSIDED;
    begin(PT_TAIL);
    b.hex(wh);
    b.ftri(v3(0.05f, 0.35f, -0.33f), v3(0, 0.37f, -0.47f), v3(-0.05f, 0.35f, -0.33f));
    end(PT_TAIL);
    M.pf[PT_TAIL] = RV_TWOSIDED;
    Wing W = { v3(0.09f, 0.385f, 0.14f), 0.05f, -0.24f, 0.46f, 0.04f, -0.12f, 3,
               { 0.72f, 0.92f, 0.74f, 0 }, { 0.02f, -0.06f, -0.14f, 0 }, false, wh, wh, wh };
    wings(M, W);
    bird_legs(M, v3(0.07f, 0.2f, -0.04f), 0.0f, 0.012f, 0.009f, 0.07f, 0x1a1a1a, 0x1a1a1a);
    contact(PT_BODY, v3(0, 0.14f, 0.0f));
    M.swim_y = 0.05f;
}

/* The bat: a furry body, a head with big ears, and wings of skin. Hangs by
 * the feet at the tail end. */
void build_bat(Model &M)
{
    MB &b = ab;
    u32 fur = 0x4a3a30, skin = 0x2a201e;
    M.piv[PT_BODY] = v3(0, 0.02f, 0);
    pivots_default(M);
    M.piv[PT_HEAD] = M.piv[PT_EARS] = M.piv[PT_EYES] = M.piv[PT_JAW] = v3(0, 0.023f, 0.026f);
    b.hex(fur);
    begin(PT_BODY);
    { Sec q[3] = { ST(0, 0.021f, 0.032f), S(0, 0.02f, 0.0f, 0.012f, 0.013f, 0.012f), ST(0, 0.019f, -0.037f) }; sweep(b, q, 3, 3, 0, RV_PI * 0.5f); }
    end(PT_BODY);
    begin(PT_HEAD);
    { Sec q[2] = { S(0, 0.024f, 0.024f, 0.009f, 0.009f, 0.008f), ST(0, 0.021f, 0.046f) }; sweep(b, q, 2, 3, 0, RV_PI * 0.5f); }
    end(PT_HEAD);
    M.mouth = v3(0, 0.02f, 0.045f) - M.piv[PT_HEAD];
    begin(PT_EARS);
    b.hex(skin);
    ear_pair(b, v3(0.002f, 0.031f, 0.031f), v3(0.009f, 0.028f, 0.027f), v3(0.009f, 0.045f, 0.022f));
    end(PT_EARS);
    M.pf[PT_EARS] = RV_TWOSIDED;
    /* the hand: the tip, then the trailing edge scalloped between the fingers */
    Wing W = { v3(0.007f, 0.024f, 0.008f), 0.008f, -0.042f, 0.065f, 0.01f, -0.035f, 4,
               { 0.15f, 0.112f, 0.105f, 0.082f }, { -0.002f, -0.024f, -0.058f, -0.036f }, false, skin, skin, skin };
    wings(M, W);
    M.hang = v3(0, 0, -0.037f);
    contact(PT_BODY, v3(0, 0.008f, 0));
}

/* The toad: squat and warty, gold eyes on top, front legs splayed and the
 * hind legs folded at the knee. */
void build_toad(Model &M)
{
    MB &b = ab;
    Col skin = hc(0x6a5a38), bel = hc(0xb8a878), leg = hc(0x5a4c30);
    b.jitter = 0.14f;
    M.piv[PT_BODY] = v3(0, 0.026f, 0);
    pivots_default(M);
    M.piv[PT_HEAD] = M.piv[PT_EARS] = M.piv[PT_EYES] = M.piv[PT_JAW] = v3(0, 0.029f, 0.012f);
    piv2(M, PT_LEG_FL, v3(0.02f, 0.024f, 0.026f));
    piv2(M, PT_LEG_BL, v3(0.022f, 0.024f, -0.026f));
    piv2(M, PT_LOW_BL, v3(0.04f, 0.01f, -0.012f));
    float u0 = -RV_PI * 0.5f;
    b.color(skin);
    begin(PT_BODY);
    {
        Sec q[3] = { ST(0, 0.024f, -0.05f), S(0, 0.03f, -0.013f, 0.035f, 0.022f, 0.016f), S(0, 0.03f, 0.016f, 0.03f, 0.019f, 0.014f) };
        sweep(b, q, 3, sgk(5), 0, u0, &bel);
    }
    end(PT_BODY);
    begin(PT_HEAD);
    {
        Sec q[2] = { S(0, 0.029f, 0.009f, 0.032f, 0.021f, 0.015f), ST(0, 0.02f, 0.05f) };
        sweep(b, q, 2, sgk(5), 0, u0, &bel);
        b.jitter = 0;
        b.hex(0xd8a830);
        for (int sd = -1; sd <= 1; sd += 2)
            eye3(b, v3(0.0155f * (float)sd, 0.0455f, 0.02f), v3(0.55f * (float)sd, 0.75f, 0.35f), 0.008f, 0.007f);
        b.jitter = 0.14f;
    }
    end(PT_HEAD);
    M.mouth = v3(0, 0.018f, 0.047f) - M.piv[PT_HEAD];
    b.color(leg);
    for (int sd = 0; sd < 2; ++sd) {
        float x = sd ? -1.0f : 1.0f;
        begin(PT_LEG_FL + sd);
        {
            V3 t[3] = { v3(0.018f * x, 0.024f, 0.02f), v3(0.018f * x, 0.024f, 0.034f), v3(0.032f * x, 0.0f, 0.038f) };
            poly(b, t, 3, v3(x, 0.3f, 0));
        }
        end(PT_LEG_FL + sd);
        M.pf[PT_LEG_FL + sd] = RV_TWOSIDED;
        begin(PT_LEG_BL + sd);
        { Sec q[2] = { S(0.02f * x, 0.022f, -0.028f, 0.014f, 0.013f, 0.01f), ST(0.042f * x, 0.009f, -0.01f) }; limb(b, q, 2, 3); }
        end(PT_LEG_BL + sd);
        begin(PT_LOW_BL + sd);
        {
            /* the foot, flat beside the body, toes forward */
            V3 t[3] = { v3(0.034f * x, 0.009f, -0.016f), v3(0.05f * x, 0.001f, -0.018f), v3(0.05f * x, 0.0f, 0.014f) };
            poly(b, t, 3, v3(0, 1, 0));
        }
        end(PT_LOW_BL + sd);
        M.pf[PT_LOW_BL + sd] = RV_TWOSIDED;
        contact(PT_LEG_FL + sd, v3(0.032f * x, 0.0f, 0.038f));
        contact(PT_LOW_BL + sd, v3(0.05f * x, 0.0f, 0.014f));
        contact(PT_LOW_BL + sd, v3(0.05f * x, 0.001f, -0.018f));
    }
    contact(PT_BODY, v3(0, 0.008f, -0.01f));
    M.swim_y = 0.01f;
    b.jitter = 0;
}

/* ------------------------------------------------------- beasts' poses */

bool has(const Model &M, int part) { return M.g[part].n > 0; }

/* the head (and neck, if it has one) to these pitches in the world, the
 * body pitched at bp */
void head_to(Rig &r, const Model &M, float bp, float neck, float head)
{
    if (has(M, PT_NECK)) {
        r.a[PT_NECK].x = neck - bp;
        r.a[PT_HEAD].x = head - neck;
    } else {
        r.a[PT_HEAD].x = head - bp;
    }
}

/* legs in a gait: off is each leg's place in the stride (FL FR BL BR),
 * duty the share of it on the ground; fore and hind legs are kept upright
 * in the world as the body pitches by pf (and the hips by ph) */
void gait(Rig &r, float phase, const float *off, float amp, float bf, float bh, float duty, float pf, float ph, float e)
{
    for (int i = 0; i < 4; ++i) {
        float q = frac(phase + off[i]), sw, bd;
        if (q < duty) { sw = rv_lerp(amp, -amp, q / duty); bd = 0; }
        else { float u = (q - duty) / (1.0f - duty); sw = rv_lerp(-amp, amp, ease(u)); bd = rv_sin(u * RV_PI); }
        float par = i < 2 ? pf : ph;
        r.a[PT_LEG_FL + i].x = sw * e - par;
        r.s[PT_LEG_FL + i].y = 1.0f - (i < 2 ? bf : bh) * bd * e;
    }
}

/* fold a leg under the body: to a pitch in the world, shortened */
void fold_leg(Rig &r, int i, float pitch, float squash, float par)
{
    r.a[PT_LEG_FL + i].x = pitch - par;
    r.s[PT_LEG_FL + i] = v3(1.0f + (1.0f - squash) * 0.3f, squash, 1.0f + (1.0f - squash) * 0.3f);
}

/* a beast sitting: pitch the body up until its forepaws and its rump are
 * both on the ground (the hind legs folded, the forelegs upright) */
void sit_fit(const Model &M, Rig &r, float hips_rel, float fold, float lo, float hi)
{
    bool spine = has(M, PT_HIPS);
    for (int it = 0; it < 12; ++it) {
        float bp = (lo + hi) * 0.5f;
        r.a[PT_BODY].x = bp;
        if (spine) r.a[PT_HIPS].x = hips_rel;
        float hp = bp + (spine ? hips_rel : 0);
        for (int i = 2; i < 4; ++i) fold_leg(r, i, fold, 0.5f, hp);
        for (int i = 0; i < 2; ++i) { r.a[PT_LEG_FL + i].x = -bp; r.s[PT_LEG_FL + i] = v3(1, 1, 1); }
        M4 m[PT_COUNT];
        Rig q = r;
        q.mode = M_GROUND;
        q.lift = 0;
        solve(M, q, m);
        float paw = 1e9f, rest = 1e9f;
        for (int c = 0; c < M.nct; ++c) {
            float y = m[M.ct[c].part].point(M.ct[c].p).y;
            if (M.ct[c].part == PT_LEG_FL || M.ct[c].part == PT_LEG_FR) paw = rv_min(paw, y);
            else if (M.ct[c].part != PT_BODY) rest = rv_min(rest, y);
        }
        if (paw > rest) hi = bp; else lo = bp;
    }
}

/* A beast's pose for an act at t seconds into it, phase ph of its stride.
 * Legs are single parts: a stride shortens the leg being carried forward,
 * and a folded leg is turned under the body and shortened. */
void pose_quad(int kind, const Model &M, int act, float t, float ph, Rig &r)
{
    bool cat = kind == AN_CAT, sheep = kind == AN_SHEEP, hare = kind == AN_HARE, rat = kind == AN_RAT;
    bool dog = kind == AN_DOG || kind == AN_GRIM, grim = kind == AN_GRIM, spine = has(M, PT_HIPS);
    if (act == AA_HANG) act = AA_STAND;
    if (act == AA_FLY || act == AA_GLIDE) act = AA_RUN;
    if (sheep && act == AA_SIT) act = AA_LIE;
    if (sheep && act == AA_WASH) act = AA_STAND;
    if (act == AA_GRAZE && !(sheep || hare || rat)) act = AA_PECK;
    if (act == AA_PECK && (sheep || hare)) act = AA_GRAZE;
    float e = ease(t / 0.3f), cyc = RV_TAU * ph;
    float bp = 0, hp = 0;            /* the body's and hindquarters' pitch in the world */
    /* the tail: its droop below straight back, its tip's further droop, and sway */
    float td = 0, td2 = 0, tw = 0, tw2 = 0;
    if (cat) { td = -0.45f; td2 = -0.75f; }
    else if (dog) { td = grim ? 1.15f : 0.95f; td2 = -0.3f; }
    else if (sheep) td = 1.3f;
    else if (hare) td = -0.35f;
    else if (rat) { td = 0.3f; td2 = -0.15f; }
    float nw = 0, hw = 0, hy = 0, hr = 0;   /* neck and head pitch in the world, head yaw and roll */
    float jaw = 0, ears = 0;
    bool fit_sit = false, reach = false;

    switch (act) {
    default:
    case AA_STAND:
        bp = 0.012f * rv_sin(t * 2.0f);
        hy = 0.3f * rv_sin(t * 0.35f) * rv_sin(t * 0.19f + 1.1f);
        hw = 0.06f * rv_sin(t * 0.27f) + (sheep ? -0.1f : 0.0f);
        tw = 0.12f * rv_sin(t * 0.8f);
        tw2 = 0.35f * rv_sin(t * 0.8f - 1.0f);
        if (dog) tw = 0.2f * rv_sin(t * 2.2f);
        ears = 0.12f * rv_sin(t * 0.6f) * rv_sin(t * 1.7f);
        break;
    case AA_WALK: {
        static const float lat[4] = { 0.25f, 0.75f, 0.0f, 0.5f };
        static const float hop[4] = { 0.45f, 0.6f, 0.0f, 0.03f };
        float amp = cat ? 0.36f : dog ? 0.36f : sheep ? 0.3f : rat ? 0.45f : 0.3f;
        bp = 0.015f * rv_sin(2.0f * cyc);
        gait(r, ph, hare ? hop : lat, amp, 0.2f, 0.22f, hare ? 0.55f : 0.62f, bp, bp, e);
        hw = 0.04f * rv_sin(2.0f * cyc + 1.0f) + (sheep ? -0.15f : 0.0f);
        if (cat) { td = -0.55f; td2 = -0.6f; }
        tw = 0.14f * rv_sin(cyc);
        tw2 = 0.2f * rv_sin(cyc - 1.0f);
        if (hare) r.lift = 0.015f * rv_fabs(rv_sin(cyc)) * e;
        break;
    }
    case AA_RUN: {
        static const float gal[4] = { 0.5f, 0.6f, 0.0f, 0.08f };
        static const float bound[4] = { 0.42f, 0.5f, 0.0f, 0.03f };
        static const float trot[4] = { 0.0f, 0.5f, 0.5f, 0.0f };
        float amp = cat ? 0.8f : dog ? 0.72f : sheep ? 0.45f : hare ? 0.95f : 0.5f;
        const float *off = hare || cat ? bound : rat || sheep ? trot : gal;
        bool low = rat || sheep;
        float duty = low ? 0.5f : 0.38f;
        bp = (low ? 0.03f : 0.13f) * rv_sin(cyc + 1.2f) * e;
        hp = spine ? bp - 0.3f * rv_sin(cyc + 0.6f) * e : bp;
        gait(r, ph, off, amp, 0.3f, 0.25f, duty, bp, hp, e);
        r.lift = (low ? 0.02f : 0.1f) * animal_height(kind) * rv_max(0.0f, rv_sin(cyc - 0.6f)) * e;
        hw = -0.12f;
        nw = -0.15f;
        if (cat) { td = 0.05f; td2 = -0.15f; }
        if (dog) td = 0.25f;
        tw = 0.08f * rv_sin(cyc);
        if (hare) ears = -1.1f;
        break;
    }
    case AA_PECK:
    case AA_GRAZE:
        bp = cat || dog ? -0.08f : -0.03f;
        for (int i = 0; i < 2; ++i) r.s[PT_LEG_FL + i].y = cat ? 0.85f : 0.95f;
        if (dog) { tw = 0.35f * rv_sin(t * 9.0f); td -= 0.35f; }
        if (cat) { td = 0.3f; td2 = -0.6f; }
        if (act == AA_GRAZE) jaw = 0.18f * rv_max(0.0f, rv_sin(t * 7.0f));
        reach = true;
        break;
    case AA_SIT:
        hy = 0.25f * rv_sin(t * 0.3f) * rv_sin(t * 0.17f + 1.1f);
        if (hare || rat) {
            bp = rat ? 1.15f : 1.0f;
            for (int i = 2; i < 4; ++i) fold_leg(r, i, 1.05f, 0.55f, bp);
            for (int i = 0; i < 2; ++i) {
                r.a[PT_LEG_FL + i].x = (rat ? 1.2f : 0.15f) - bp;
                r.s[PT_LEG_FL + i].y = rat ? 0.6f : 1.0f;
            }
            td = hare ? -1.2f : 1.3f;
            ears = 0.15f;
            nw = 0.2f;
            if (rat) hw = 0.25f + 0.08f * rv_sin(t * 9.0f);
        } else {
            fit_sit = true;
            nw = 0.3f;
            if (cat) { td = 0.35f; td2 = -0.25f; tw = 0.5f; tw2 = 1.5f; }
            if (dog) { td = 0.45f; td2 = -0.2f; tw = 0.3f + 0.15f * rv_sin(t * 2.0f); }
        }
        break;
    case AA_LIE:
        hy = 0.15f * rv_sin(t * 0.25f);
        if (cat) {
            /* curled asleep: forequarters and hindquarters bent round, the head
             * laid back along the flank and the tail round the front */
            r.a[PT_BODY].y = 0.25f;
            r.a[PT_HIPS].y = -0.45f;
            r.a[PT_NECK].y = 0.8f;
            for (int i = 0; i < 4; ++i) fold_leg(r, i, i < 2 ? -1.45f : 1.45f, 0.28f, 0);
            nw = -0.55f; hw = -0.8f; hy = 0.55f; hr = 0.35f;
            td = 0.4f; td2 = -0.35f; tw = -1.0f; tw2 = -1.7f;
            ears = 0.0f;
        } else if (dog) {
            for (int i = 0; i < 4; ++i) fold_leg(r, i, i < 2 ? 1.45f : 1.4f, i < 2 ? 0.95f : 0.4f, 0);
            nw = 0.1f;
            td = 0.5f; td2 = 0.3f; tw = 0.55f; tw2 = 0.35f;
        } else {
            for (int i = 0; i < 4; ++i) fold_leg(r, i, i < 2 ? -1.35f : 1.4f, 0.45f, 0);
            if (sheep) jaw = 0.12f * rv_max(0.0f, rv_sin(t * 4.0f));
            if (hare) { ears = -1.25f; hw = -0.1f; nw = -0.2f; }
            if (rat) { tw = 0.9f; tw2 = 1.1f; }
        }
        break;
    case AA_WASH:
        if (cat || dog) {
            fit_sit = true;
            nw = 0.2f;
            td = 0.35f; td2 = -0.25f; tw = 0.5f; tw2 = 1.5f;
        } else {
            /* sitting up, both forepaws to the face */
            bp = 1.1f;
            for (int i = 2; i < 4; ++i) fold_leg(r, i, 1.05f, 0.55f, bp);
            for (int i = 0; i < 2; ++i) {
                float k = rv_sin(t * 6.0f + (float)i * 1.5f);
                r.a[PT_LEG_FL + i].x = 1.9f + 0.2f * k - bp;
                r.s[PT_LEG_FL + i].y = 0.6f;
            }
            nw = 0.0f;
            hw = -0.4f + 0.1f * rv_sin(t * 6.0f);
            td = hare ? -1.2f : 1.3f;
        }
        break;
    case AA_HISS:
        if (cat) {
            /* the arched back, on stiff legs, the tail up and bristling */
            bp = -0.3f;
            hp = 0.38f;
            for (int i = 0; i < 4; ++i) {
                r.a[PT_LEG_FL + i].x = -(i < 2 ? bp : hp);
                r.s[PT_LEG_FL + i] = v3(1, 1.08f, 1);
            }
            td = -1.45f; td2 = 0.5f;
            r.s[PT_TAIL] = r.s[PT_TAIL2] = v3(1.9f, 1.9f, 1.0f);
            nw = -0.15f; hw = -0.1f; hy = 0.55f;
            ears = -0.6f;
            jaw = 0.5f + 0.08f * rv_sin(t * 17.0f);
        } else if (dog) {
            /* a growl: the head low, the forelegs braced apart */
            bp = -0.1f;
            for (int i = 0; i < 2; ++i) {
                r.a[PT_LEG_FL + i].x = 0.15f - bp;
                r.a[PT_LEG_FL + i].z = i ? -0.12f : 0.12f;
                r.s[PT_LEG_FL + i].y = 0.92f;
            }
            for (int i = 2; i < 4; ++i) r.a[PT_LEG_FL + i].x = -0.12f - bp;
            nw = -0.45f; hw = -0.3f;
            jaw = 0.22f + 0.05f * rv_sin(t * 23.0f);
            td = 0.15f; td2 = 0.05f;
        } else if (sheep) {
            nw = -0.6f; hw = -0.5f;
            r.a[PT_LEG_FL].x = 0.35f * pulse(t, 1.1f, 0.15f, 0.1f, 0.12f);
            r.s[PT_LEG_FL].y = 1.0f - 0.15f * pulse(t, 1.1f, 0.15f, 0.1f, 0.12f);
        } else if (hare) {
            /* boxing, up on the hind legs */
            bp = 1.2f;
            for (int i = 2; i < 4; ++i) fold_leg(r, i, 0.6f, 0.75f, bp);
            for (int i = 0; i < 2; ++i) {
                r.a[PT_LEG_FL + i].x = 1.0f + 0.7f * rv_max(0.0f, rv_sin(t * 9.0f + (float)i * RV_PI)) - bp;
                r.s[PT_LEG_FL + i].y = 0.75f;
            }
            ears = -0.5f;
            td = -1.3f;
        } else {
            bp = 0.5f;
            for (int i = 2; i < 4; ++i) fold_leg(r, i, 0.6f, 0.8f, bp);
            for (int i = 0; i < 2; ++i) { r.a[PT_LEG_FL + i].x = 0.9f - bp; r.s[PT_LEG_FL + i].y = 0.7f; }
            jaw = 0.4f;
            hw = 0.15f;
        }
        break;
    case AA_CALL:
        if (grim) {
            /* a howl, the head thrown back */
            nw = 0.8f; hw = 0.95f;
            jaw = 0.4f * pulse(t, 4.5f, 0.6f, 2.6f, 0.8f);
        } else if (dog) {
            float k = pulse(t, 0.55f, 0.06f, 0.08f, 0.12f);
            nw = 0.15f; hw = 0.15f + 0.12f * k;
            jaw = 0.5f * k;
            bp = -0.03f * k;
            tw = 0.25f * rv_sin(t * 8.0f);
        } else {
            float k = pulse(t, sheep ? 1.8f : 1.6f, 0.12f, sheep ? 0.5f : 0.35f, 0.2f);
            nw = 0.25f; hw = 0.3f + 0.06f * k;
            jaw = (rat ? 0.3f : 0.45f) * k;
        }
        break;
    case AA_SWIM: {
        static const float pad[4] = { 0.0f, 0.5f, 0.5f, 0.0f };
        r.mode = M_WATER;
        bp = 0.12f;
        gait(r, ph, pad, 0.55f, 0.25f, 0.25f, 0.5f, bp, bp, 1.0f);
        nw = 0.35f; hw = 0.2f;
        td = -0.1f; td2 = 0.0f;
        tw = 0.15f * rv_sin(cyc);
        break;
    }
    }

    if (!spine) hp = bp;
    if (act != AA_LIE || !cat) {
        r.a[PT_BODY].x += bp;
        if (spine) r.a[PT_HIPS].x += hp - bp;
    }
    if (fit_sit) {
        sit_fit(M, r, spine ? -0.45f : 0.0f, 1.1f, 0.2f, 1.4f);
        bp = r.a[PT_BODY].x;
        hp = bp + (spine ? r.a[PT_HIPS].x : 0);
    }
    r.a[PT_TAIL].x = td - hp;
    r.a[PT_TAIL].y += tw;
    r.a[PT_TAIL2].x = td2;
    r.a[PT_TAIL2].y += tw2;
    r.a[PT_JAW].x = -jaw;
    r.a[PT_EARS].x = ears;
    head_to(r, M, bp, nw, hw);
    r.a[PT_HEAD].y += hy;
    r.a[PT_HEAD].z += hr;

    if (reach) {
        if (has(M, PT_NECK)) reach_down(M, r, 0.025f, PT_NECK, 0.6f, PT_HEAD, 0.4f);
        else reach_down(M, r, 0.025f, PT_HEAD, 1.0f, PT_HEAD, 0.0f);
        r.a[PT_HEAD].x += 0.05f * rv_sin(t * (act == AA_PECK ? 13.0f : 3.0f));
    }
    if (act == AA_WASH && cat) {
        /* licking a raised forepaw, and now and then passing it over an ear */
        float wipe = pulse(t, 3.2f, 0.35f, 0.5f, 0.35f);
        float lick = 0.1f * rv_sin(t * 9.0f) * (1.0f - wipe);
        r.a[PT_LEG_FL].x = 1.3f + 0.75f * wipe - bp;
        r.a[PT_LEG_FL].y = -0.3f;
        r.s[PT_LEG_FL].y = 0.62f;
        head_to(r, M, bp, -0.1f + 0.15f * wipe, -0.85f + lick + 0.35f * wipe);
        r.a[PT_HEAD].y = 0.2f + 0.25f * wipe;
        r.a[PT_HEAD].z = 0.55f * wipe;
    }
    if (act == AA_WASH && dog) {
        /* scratching behind an ear with a hind foot */
        r.a[PT_LEG_BL].x = 1.45f + 0.18f * rv_sin(t * 24.0f) - hp;
        r.s[PT_LEG_BL] = v3(1, 0.7f, 1);
        head_to(r, M, bp, 0.1f, -0.1f);
        r.a[PT_HEAD].y = 0.45f;
        r.a[PT_HEAD].z = 0.35f;
    }
}

/* -------------------------------------------------------- birds' poses */

/* both wings: the inner parts' and hands' pitch, yaw and roll for the left
 * (the right mirrored), and their lengths along the span */
void wings_to(Rig &r, V3 in, V3 hand, float sin_, float shand)
{
    for (int sd = 0; sd < 2; ++sd) {
        float m = sd ? -1.0f : 1.0f;
        r.a[PT_WING_L + sd] = v3(in.x, in.y * m, in.z * m);
        r.a[PT_HAND_L + sd] = v3(hand.x, hand.y * m, hand.z * m);
        r.s[PT_WING_L + sd].x = sin_;
        r.s[PT_HAND_L + sd].x = shand;
    }
}

struct BirdFold {
    V3 in, hand;
    float sin_, shand;      /* their lengths along the span, folded */
    float chord;            /* and across it */
};

/* the wings folded at the sides (a swan's laid over its back) */
BirdFold bird_fold(int kind)
{
    BirdFold f;
    switch (kind) {
    case AN_SWAN: f.in = v3(-0.3f, RV_PI * 0.5f, -0.1f); f.hand = v3(0, 0.12f, 0.15f); f.sin_ = 0.55f; f.shand = 0.6f; f.chord = 0.8f; break;
    case AN_OWL: f.in = v3(1.95f, RV_PI * 0.5f, 0); f.hand = v3(0, 0, 0.1f); f.sin_ = 0.45f; f.shand = 0.55f; f.chord = 0.7f; break;
    case AN_BAT: f.in = v3(1.75f, RV_PI * 0.5f, 0); f.hand = v3(0, 0, 0.2f); f.sin_ = 0.45f; f.shand = 0.4f; f.chord = 0.7f; break;
    default: f.in = v3(1.92f, RV_PI * 0.5f, 0); f.hand = v3(0, -0.22f, 0.1f); f.sin_ = 0.5f; f.shand = 0.72f; f.chord = 0.6f; break;
    }
    return f;
}

/* the wings k of the way from folded to spread, spread at a flap (raised),
 * sweep (back) and the hands' own flap and sweep */
void bird_wings(Rig &r, int kind, float k, float flap, float sweep, float hflap, float hsweep)
{
    BirdFold f = bird_fold(kind);
    V3 in = lerp(f.in, v3(0, sweep, flap), k), hand = lerp(f.hand, v3(0, hsweep, hflap), k);
    wings_to(r, in, hand, rv_lerp(f.sin_, 1.0f, k), rv_lerp(f.shand, 1.0f, k));
    for (int i = PT_WING_L; i <= PT_HAND_R; ++i) r.s[i].z = rv_lerp(f.chord, 1.0f, k);
}

/* lower the beak to height y: the body tips forward (the legs kept
 * upright), the neck and the head bend down */
void bird_reach(const Model &M, Rig &r, float y, float wb, float wn, float wh)
{
    float b0 = r.a[PT_BODY].x, n0 = r.a[PT_NECK].x, h0 = r.a[PT_HEAD].x;
    float l0 = r.a[PT_LEG_BL].x, l1 = r.a[PT_LEG_BR].x, lo = 0, hi = 2.5f, k = 0;
    for (int it = 0; it < 13; ++it) {
        k = (lo + hi) * 0.5f;
        r.a[PT_BODY].x = b0 - k * wb;
        r.a[PT_LEG_BL].x = l0 + k * wb;
        r.a[PT_LEG_BR].x = l1 + k * wb;
        r.a[PT_NECK].x = n0 - k * wn;
        r.a[PT_HEAD].x = h0 - k * wh;
        if (it == 12) break;
        if (mouth_at(M, r).y > y) lo = k; else hi = k;
    }
}

/* A bird's pose. It is built as in flight; standing, its body is pitched
 * up and its legs kept upright. */
void pose_bird(int kind, const Model &M, int act, float t, float ph, Rig &r)
{
    bool crow = kind == AN_CROW, gull = kind == AN_GULL, owl = kind == AN_OWL, swan = kind == AN_SWAN;
    float H = animal_height(kind);
    float cyc = RV_TAU * ph, e = ease(t / 0.3f);
    float sp = crow ? 0.36f : gull ? 0.3f : owl ? 1.0f : 0.06f;   /* the body's pitch, standing */
    float bp = sp, broll = 0;
    float wk = 0, flap = 0, sweep = 0, hflap = 0, hsweep = 0;     /* wings: 0 folded .. 1 spread */
    float lp[2] = { 0, 0 }, ls[2] = { 1, 1 };                     /* legs: pitch in the world, length */
    bool tuck = false;                                            /* legs tucked back in flight */
    float tp = crow ? -0.1f : owl ? -0.75f : 0.0f, tf = 1.0f;     /* the tail's pitch (droop) and fan */
    float nw = 0, n2 = 0, hw = 0, hy = 0, hr = 0, jaw = 0;        /* the neck's world pitch (swan), the head's */
    bool reach = false;
    float reach_y = 0.004f;
    if (act == AA_HANG) act = AA_STAND;
    if (act == AA_GRAZE) act = AA_PECK;
    if (act == AA_SWIM && !(swan || gull)) act = AA_SIT;
    r.mode = M_GROUND;

    switch (act) {
    default:
    case AA_STAND:
        bp = sp + 0.015f * rv_sin(t * 1.9f);
        if (crow || gull) {
            /* quick looks about, held between */
            float u = rv_floor(t / 1.3f);
            float a = rv_hashf(rv_hash2((u32)(int)u, 7u)) * 2.0f - 1.0f, b0 = rv_hashf(rv_hash2((u32)(int)u - 1u, 7u)) * 2.0f - 1.0f;
            hy = 0.7f * rv_lerp(b0, a, ease(rv_min(1.0f, (t / 1.3f - u) * 5.0f)));
        } else {
            hy = 0.4f * rv_sin(t * 0.4f) * rv_sin(t * 0.23f + 1.0f);
        }
        tp += 0.05f * rv_sin(t * 1.3f);
        break;
    case AA_WALK: {
        float q = rv_sin(cyc), c = rv_cos(cyc);
        float amp = swan ? 0.4f : 0.5f;
        lp[0] = amp * q * e;
        lp[1] = -amp * q * e;
        ls[0] = 1.0f - 0.25f * rv_max(0.0f, c) * e;
        ls[1] = 1.0f - 0.25f * rv_max(0.0f, -c) * e;
        bp = sp + 0.03f * rv_sin(2.0f * cyc);
        broll = (swan || owl ? 0.1f : gull ? 0.05f : 0.03f) * q;
        hw = 0.1f * rv_sin(2.0f * cyc + 0.6f);
        tp += 0.08f * rv_sin(2.0f * cyc);
        break;
    }
    case AA_RUN: {
        /* hops, the wings flicked open */
        float hop = rv_max(0.0f, rv_sin(cyc));
        r.lift = 0.35f * H * hop * e;
        lp[0] = lp[1] = -0.6f * hop;
        ls[0] = ls[1] = 1.0f - 0.25f * hop;
        bp = sp - 0.2f * hop;
        wk = 0.35f * hop;
        flap = 0.5f;
        sweep = 0.4f;
        tf = 1.0f + 0.3f * hop;
        tp -= 0.2f * hop;
        break;
    }
    case AA_FLY: {
        r.mode = M_AIR;
        float c = rv_cos(cyc), sn = rv_sin(cyc);
        float amp = owl ? 0.6f : swan ? 0.55f : 0.72f;
        wk = 1;
        flap = 0.12f + amp * c;
        hflap = 0.4f * rv_cos(cyc - 0.8f);
        sweep = 0.08f + 0.12f * sn;
        hsweep = 0.3f * rv_max(0.0f, sn);
        bp = 0.06f + 0.04f * sn;
        r.lift = -0.06f * H * c;
        tuck = true;
        tf = 1.15f;
        nw = -0.95f;
        n2 = -0.25f;
        break;
    }
    case AA_GLIDE:
        r.mode = M_AIR;
        wk = 1;
        flap = gull ? 0.14f : 0.1f;
        hflap = gull ? -0.16f : 0.02f;
        sweep = gull ? 0.15f : 0.06f;
        hsweep = gull ? 0.15f : 0.05f;
        bp = 0.03f;
        broll = 0.18f * rv_sin(t * 0.7f);
        hy = -0.15f * rv_sin(t * 0.7f);
        tuck = true;
        tf = 1.4f;
        nw = -0.95f;
        n2 = -0.25f;
        break;
    case AA_PECK: {
        reach = true;
        float k = pulse(t, crow ? 0.75f : 0.9f, 0.09f, 0.06f, 0.2f);
        reach_y = rv_lerp(0.35f * H, 0.004f, k);
        ls[0] = ls[1] = 1.0f - (swan ? 0.1f : 0.28f) * k;     /* a crouch into each peck */
        tp -= 0.15f;
        break;
    }
    case AA_SIT:
    case AA_LIE:
        lp[0] = lp[1] = 1.3f;
        ls[0] = ls[1] = 0.32f;
        bp = owl ? 0.85f : swan ? 0.0f : sp * 0.45f;
        hy = 0.3f * rv_sin(t * 0.3f);
        if (act == AA_LIE) {
            /* asleep, the head turned back onto the back */
            if (swan) { nw = 1.25f; n2 = 1.0f; hw = -0.2f; hy = 0.5f; }
            else { hy = 2.6f; hw = -0.35f; hr = 0.3f; }
        }
        if (swan) { nw = act == AA_LIE ? nw : 0.1f; }
        break;
    case AA_WASH: {
        /* preening: the head round to one side, nibbling */
        float side = rv_clamp(2.0f * rv_sin(t * 0.6f), -1.0f, 1.0f);
        hy = 1.9f * side;
        hw = -0.75f + 0.08f * rv_sin(t * 13.0f);
        hr = 0.35f * side;
        bp = sp * 0.8f;
        if (swan) { nw = 0.7f; n2 = 0.6f; hw = -1.1f + 0.08f * rv_sin(t * 13.0f); }
        jaw = 0.15f * rv_max(0.0f, rv_sin(t * 13.0f));
        break;
    }
    case AA_HISS:
        if (swan) {
            /* afloat, busking: the wings raised over the back, the neck drawn back */
            r.mode = M_WATER;
            bp = -0.05f;
            nw = -0.45f; n2 = -0.25f; hw = -0.35f;
            jaw = 0.35f + 0.05f * rv_sin(t * 20.0f);
            for (int sd = 0; sd < 2; ++sd) {
                float m = sd ? -1.0f : 1.0f;
                r.a[PT_WING_L + sd] = v3(0.5f, 1.25f * m, 0.85f * m);
                r.a[PT_HAND_L + sd] = v3(0, 0.6f * m, -0.5f * m);
                r.s[PT_WING_L + sd].x = 0.8f;
                r.s[PT_HAND_L + sd].x = 0.8f;
            }
            ls[0] = ls[1] = 0.8f;
            lp[0] = lp[1] = -0.3f;
        } else if (owl) {
            /* mantling: the wings spread forward and down round it, the head low */
            bp = 0.55f;
            wk = 0.7f;
            flap = -0.45f; sweep = -0.6f; hflap = -0.5f; hsweep = -0.2f;
            hw = -0.3f + 0.12f * rv_max(0.0f, rv_sin(t * 9.0f));
            r.s[PT_BODY] = v3(1.12f, 1.12f, 1.05f);
        } else {
            /* the wings drooped half open, the head thrust out, the beak open */
            bp = sp - 0.35f;
            wk = 0.45f;
            flap = -0.5f; sweep = 0.45f; hflap = -0.3f; hsweep = 0.2f;
            hw = -0.25f;
            jaw = 0.5f + 0.1f * rv_sin(t * 15.0f);
            tf = 1.35f;
            tp -= 0.3f;
        }
        break;
    case AA_CALL: {
        float k = crow ? pulse(t, 0.55f, 0.07f, 0.1f, 0.12f) : pulse(t, 1.6f, 0.15f, 0.5f, 0.25f);
        if (crow) {
            /* a bow and a caw, the tail fanned */
            bp = sp - 0.3f * k;
            hw = -0.1f + 0.25f * k;
            jaw = 0.55f * k;
            tf = 1.0f + 0.35f * k;
            tp -= 0.25f * k;
            wk = 0.12f * k; flap = 0.2f; sweep = 0.5f;
        } else if (gull) {
            bp = sp + 0.15f * k;
            hw = 0.85f * k;
            jaw = 0.65f * k;
        } else if (owl) {
            /* a hoot: the head dipped, the throat swelled */
            hw = -0.2f * k;
            r.s[PT_BODY] = v3(1.0f + 0.06f * k, 1.0f + 0.06f * k, 1.0f);
        } else {
            nw = 0.2f * k; hw = 0.4f * k;
            jaw = 0.4f * k;
        }
        break;
    }
    case AA_SWIM: {
        r.mode = M_WATER;
        float q = rv_sin(cyc);
        bp = gull ? 0.1f : 0.0f;
        lp[0] = -0.3f + 0.6f * q;
        lp[1] = -0.3f - 0.6f * q;
        ls[0] = ls[1] = 0.8f;
        broll = 0.02f * q;
        break;
    }
    }

    r.a[PT_BODY].x = bp;
    r.a[PT_BODY].z = broll;
    if (act != AA_HISS || !swan) bird_wings(r, kind, wk, flap, sweep, hflap, hsweep);
    for (int i = 0; i < 2; ++i) {
        if (tuck) {
            r.a[PT_LEG_BL + i].x = -1.45f;
            r.s[PT_LEG_BL + i].y = 0.75f;
        } else {
            r.a[PT_LEG_BL + i].x = lp[i] - bp;
            r.s[PT_LEG_BL + i].y = ls[i];
        }
    }
    r.a[PT_TAIL].x = tp;
    r.s[PT_TAIL].x = tf;
    r.a[PT_JAW].x = -jaw;
    if (swan) {
        r.a[PT_NECK].x = nw - bp;
        r.a[PT_NECK2].x = n2;
        r.a[PT_HEAD].x = hw - nw - n2;
    } else {
        r.a[PT_HEAD].x = hw - bp;
    }
    r.a[PT_HEAD].y += hy;
    r.a[PT_HEAD].z += hr;
    if (reach) {
        if (swan) bird_reach(M, r, reach_y, 0.15f, 0.55f, 0.3f);
        else bird_reach(M, r, reach_y, owl ? 0.5f : 0.42f, 0.0f, owl ? 0.5f : 0.58f);
    }
}

/* The bat flits, or hangs head down by its feet, wrapped in its wings. */
void pose_bat(const Model &M, int act, float t, float ph, Rig &r)
{
    float cyc = RV_TAU * ph;
    (void)M;
    bool air = act == AA_FLY || act == AA_GLIDE || act == AA_WALK || act == AA_RUN || act == AA_SWIM;
    if (air) {
        r.mode = M_AIR;
        if (act == AA_GLIDE) bird_wings(r, AN_BAT, 1, 0.12f, 0.05f, 0.1f, 0.0f);
        else bird_wings(r, AN_BAT, 1, 0.1f + 0.85f * rv_cos(cyc), 0.1f * rv_sin(cyc), 0.6f * rv_cos(cyc - 0.9f), 0.35f * rv_max(0.0f, rv_sin(cyc)));
        r.a[PT_BODY].x = 0.12f + 0.1f * rv_sin(cyc);
        r.lift = -0.012f * rv_cos(cyc);
        r.a[PT_HEAD].x = -0.1f;
        return;
    }
    r.mode = M_HANG;
    r.a[PT_BODY].x = -RV_PI * 0.5f;
    r.a[PT_BODY].z = 0.08f * rv_sin(t * 0.7f);
    float open = 0;
    if (act == AA_CALL || act == AA_HISS) open = pulse(t, 1.4f, 0.2f, 0.5f, 0.3f);
    if (act == AA_WASH) open = 0.4f * rv_max(0.0f, rv_sin(t * 2.0f));
    bird_wings(r, AN_BAT, 0.4f * open, 0.3f, 0.6f, 0.2f, 0.3f);
    r.a[PT_HEAD].x = 0.35f + 0.3f * open;
    r.a[PT_HEAD].y = 0.4f * rv_sin(t * 0.5f) * rv_sin(t * 0.31f);
}

/* The toad squats, crawls, hops, puffs itself up and swims. */
void pose_toad(const Model &M, int act, float t, float ph, Rig &r)
{
    float cyc = RV_TAU * ph;
    (void)M;
    if (act == AA_FLY || act == AA_GLIDE) act = AA_RUN;
    float breathe = 0.04f * rv_sin(t * 3.0f);
    r.s[PT_BODY] = v3(1.0f + breathe, 1.0f + breathe, 1.0f);
    switch (act) {
    default:
        r.a[PT_HEAD].y = 0.1f * rv_sin(t * 0.3f);
        break;
    case AA_WALK: {
        /* a crawl: corners in turn */
        float q = rv_sin(cyc);
        r.a[PT_LEG_FL].x = 0.35f * q;  r.a[PT_LEG_FR].x = -0.35f * q;
        r.a[PT_LEG_BL].y = 0.3f * q;   r.a[PT_LEG_BR].y = 0.3f * q;
        r.a[PT_LOW_BL].y = -0.3f * q;  r.a[PT_LOW_BR].y = -0.3f * q;
        r.a[PT_BODY].y = 0.08f * q;
        r.lift = 0.003f * rv_fabs(q);
        break;
    }
    case AA_RUN: {
        /* hops: the hind legs thrust out behind, the body up */
        float hop = rv_max(0.0f, rv_sin(cyc));
        r.lift = 0.05f * hop;
        r.a[PT_BODY].x = 0.35f * hop;
        for (int sd = 0; sd < 2; ++sd) {
            r.a[PT_LEG_BL + sd].x = -0.9f * hop;
            r.a[PT_LOW_BL + sd].x = 0.6f * hop;
            r.a[PT_LEG_FL + sd].x = 0.5f * hop - 0.35f * hop;
        }
        break;
    }
    case AA_PECK:
    case AA_GRAZE: {
        /* a snap at a fly: a lunge and the head down */
        float k = pulse(t, 1.6f, 0.06f, 0.05f, 0.25f);
        r.a[PT_BODY].x = -0.2f * k;
        r.a[PT_HEAD].x = -0.15f * k;
        r.a[PT_LEG_FL].x = r.a[PT_LEG_FR].x = 0.2f * k;
        break;
    }
    case AA_LIE:
        r.s[PT_BODY] = v3(1.08f, 0.82f, 1.0f);
        for (int sd = 0; sd < 2; ++sd) r.a[PT_LEG_FL + sd].y = (sd ? -0.4f : 0.4f);
        break;
    case AA_HISS: {
        /* puffed up, raised on its legs, tipped toward the threat */
        float k = ease(rv_min(1.0f, t / 0.6f));
        r.s[PT_BODY] = v3(1.0f + 0.3f * k, 1.0f + 0.4f * k, 1.0f + 0.15f * k);
        r.s[PT_HEAD] = v3(1.0f + 0.2f * k, 1.0f + 0.3f * k, 1.0f + 0.1f * k);
        r.a[PT_BODY].x = -0.15f * k;
        for (int sd = 0; sd < 2; ++sd) {
            r.s[PT_LEG_FL + sd] = v3(1, 1.0f + 0.35f * k, 1);
            r.a[PT_LOW_BL + sd].x = -0.3f * k;
        }
        break;
    }
    case AA_CALL: {
        float k = pulse(t, 1.2f, 0.25f, 0.3f, 0.25f);
        r.s[PT_BODY] = v3(1.0f + 0.12f * k, 1.0f + 0.15f * k, 1.0f);
        r.s[PT_HEAD] = v3(1.0f + 0.1f * k, 1.0f + 0.12f * k, 1.0f);
        r.a[PT_HEAD].x = 0.2f * k;
        break;
    }
    case AA_SWIM: {
        r.mode = M_WATER;
        float kick = rv_max(0.0f, rv_sin(cyc));
        r.a[PT_BODY].x = 0.05f;
        for (int sd = 0; sd < 2; ++sd) {
            r.a[PT_LEG_BL + sd].x = -0.9f * kick;
            r.a[PT_LOW_BL + sd].x = 0.7f * kick;
            r.a[PT_LEG_FL + sd].x = -0.6f;
        }
        break;
    }
    }
}

/* ------------------------------------------------------------ dispatch */

enum { F_BEAST, F_BIRD, F_BAT, F_TOAD };

int family(int kind)
{
    switch (kind) {
    case AN_CROW: case AN_OWL: case AN_GULL: case AN_SWAN: return F_BIRD;
    case AN_BAT: return F_BAT;
    case AN_TOAD: return F_TOAD;
    default: return F_BEAST;
    }
}

void build_stub(Model &M, int kind)
{
    const KindInfo &K = KINDS[kind];
    M.piv[PT_BODY] = v3(0, K.hgt * 0.5f, 0);
    pivots_default(M);
    begin(PT_BODY);
    ab.hex(0x808080);
    ab.box(-K.len * 0.2f, -K.hgt * 0.4f, -K.len * 0.5f, K.len * 0.2f, K.hgt * 0.4f, K.len * 0.5f);
    end(PT_BODY);
    contact(PT_BODY, v3(0, K.hgt * 0.1f, 0));
}

void build_kind(Model &M, int kind, int var)
{
    switch (kind) {
    case AN_CAT: build_cat(M, var); break;
    case AN_DOG: build_dog_kind(M, var); break;
    case AN_GRIM: build_grim(M); break;
    case AN_SHEEP: build_sheep(M, var); break;
    case AN_HARE: build_hare(M, var); break;
    case AN_RAT: build_rat(M, var); break;
    case AN_CROW: build_crow(M); break;
    case AN_GULL: build_gull(M); break;
    case AN_OWL: build_owl(M, var); break;
    case AN_SWAN: build_swan(M); break;
    case AN_BAT: build_bat(M); break;
    case AN_TOAD: build_toad(M); break;
    default: build_stub(M, kind); break;
    }
}

void pose_kind(int kind, const Model &M, const AnimalPose &p, M4 *out)
{
    Rig r;
    rig_rest(r);
    float t = p.t > 0 ? p.t : 0.0f, ph = frac(p.phase);
    int act = p.act >= 0 && p.act < AA_COUNT ? p.act : AA_STAND;
    switch (family(kind)) {
    case F_BEAST: {
        /* settle into an act from standing */
        float dur = act == AA_LIE ? 0.8f : act == AA_SIT || act == AA_WASH ? 0.5f : 0.3f;
        bool gaitish = act == AA_WALK || act == AA_RUN || act == AA_FLY || act == AA_GLIDE || act == AA_SWIM;
        pose_quad(kind, M, act, t, ph, r);
        if (!gaitish && act != AA_STAND && t < dur) {
            Rig st;
            rig_rest(st);
            pose_quad(kind, M, AA_STAND, t, ph, st);
            rig_mix(r, st, r, ease(t / dur));
        }
        break;
    }
    case F_BIRD:
    case F_BAT:
    case F_TOAD: {
        bool air = act == AA_FLY || act == AA_GLIDE;
        bool gaitish = air || act == AA_WALK || act == AA_RUN || act == AA_SWIM;
        if (family(kind) == F_BIRD) pose_bird(kind, M, act, t, ph, r);
        else if (family(kind) == F_BAT) pose_bat(M, act, t, ph, r);
        else pose_toad(M, act, t, ph, r);
        float dur = act == AA_SIT || act == AA_LIE ? 0.6f : 0.3f;
        if (family(kind) == F_BIRD && !gaitish && act != AA_STAND && t < dur) {
            Rig st;
            rig_rest(st);
            pose_bird(kind, M, AA_STAND, t, ph, st);
            rig_mix(r, st, r, ease(t / dur));
        } else if (family(kind) == F_BIRD && air && t < 0.3f) {
            /* the wings opening on taking off */
            Rig st;
            rig_rest(st);
            pose_bird(kind, M, AA_STAND, t, ph, st);
            st.mode = r.mode;
            rig_mix(r, st, r, ease(t / 0.3f));
        }
        break;
    }
    }
    /* where it looks */
    if (has(M, PT_NECK) && kind != AN_SWAN) {
        r.a[PT_NECK].y += p.look * 0.35f;
        r.a[PT_HEAD].y += p.look * 0.65f;
    } else {
        r.a[PT_HEAD].y += p.look;
    }
    r.a[PT_HEAD].x += p.look_up;
    solve(M, r, out);
}

Model *model_for(int kind, int variant)
{
    if (kind < 0 || kind >= AN_COUNT) return 0;
    int nv = KINDS[kind].nvar;
    int v = variant < 0 ? 0 : variant % nv;
    Model *M = &g_mod[kind][v];
    return M->ok ? M : 0;
}

}  // namespace

/* ------------------------------------------------------------- public */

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
    if (!ab_ok) { ab.init(&g_perm, 3000, 9000); ab_ok = true; }
    animals_free();
    g_detail = rv_clamp(detail, 0, 3);
    ab.detail = g_detail;
    for (int k = 0; k < AN_COUNT; ++k)
        for (int v = 0; v < KINDS[k].nvar; ++v) {
            Model &M = g_mod[k][v];
            rv_memset(&M, 0, sizeof M);
            CUR = &M;
            g_seed = rv_hash2((u32)k, (u32)v);
            ab.jitter = 0;
            ab.color(col(1, 1, 1, 1));
            build_kind(M, k, v);
            ab.reset();
            M.ok = true;
        }
    CUR = 0;
}

void animals_free()
{
    for (int k = 0; k < AN_COUNT; ++k)
        for (int v = 0; v < MAXVAR; ++v) {
            Model &M = g_mod[k][v];
            if (!M.ok) continue;
            for (int i = 0; i < PT_COUNT; ++i) M.g[i].free();
            M.ok = false;
        }
}

M4 animal_mouth(int kind, const M4 &world, const AnimalPose &p)
{
    Model *M = model_for(kind, 0);
    if (!M) return world;
    M4 m[PT_COUNT];
    pose_kind(kind, *M, p, m);
    return world * m[PT_HEAD] * M4::translate(M->mouth);
}

void animal_draw(int kind, int variant, const M4 &world, const AnimalPose &p, int flags, const float *tint)
{
    Model *M = model_for(kind, variant);
    if (!M) return;
    M4 m[PT_COUNT];
    pose_kind(kind, *M, p, m);
    for (int i = 0; i < PT_COUNT; ++i) {
        if (!M->g[i].n || (i == PT_EYES && M->glow)) continue;
        M4 w = world * m[i];
        M->g[i].draw(&w, flags | M->pf[i], tint);
    }
    if (M->glow && M->g[PT_EYES].n) {
        /* eyes that glow: unlit, and added to what is behind when the rest is
         * translucent, at the strength the rest is drawn at */
        float et[4] = { 1, 1, 1, tint ? tint[3] : 1.0f };
        int ef = RV_UNLIT | (flags & RV_NOFOG);
        if (flags & RV_BLEND) ef |= RV_BLEND | RV_ADDITIVE;
        M4 w = world * m[PT_EYES];
        M->g[PT_EYES].draw(&w, ef, et);
    }
}
