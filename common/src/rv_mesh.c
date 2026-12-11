/* Revenant: mesh building from basic shapes.
 * Every model in the game -- terrain, buildings, trees, people, the items
 * in the inventory -- is made of these shapes with a color at each corner.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_mesh.h"

void mb_init(RvMB *b, RvArena *a, int capv, int capi)
{
    rv_memset(b, 0, sizeof *b);
    b->a = a;
    if (capv > MB_MAXV) capv = MB_MAXV;
    b->capv = capv;
    b->capi = capi;
    b->v = (RvVert *)rv_alloc(a, sizeof(RvVert) * (u32)capv);
    b->idx = (u16 *)rv_alloc(a, sizeof(u16) * (u32)capi);
    m4_identity(b->m);
    b->col[0] = b->col[1] = b->col[2] = b->col[3] = 1.0f;
    b->expo = 255;
    b->detail = 2;
}

void mb_reset(RvMB *b)
{
    b->nv = b->ni = 0;
    b->sp = 0;
    b->nh = 0;
    m4_identity(b->m);
}

void mb_color(RvMB *b, float r, float g, float bl) { b->col[0] = r; b->col[1] = g; b->col[2] = bl; }

void mb_hex(RvMB *b, u32 c)
{
    mb_color(b, (float)((c >> 16) & 255) / 255.0f, (float)((c >> 8) & 255) / 255.0f, (float)(c & 255) / 255.0f);
}

void mb_alpha(RvMB *b, float a) { b->col[3] = a; }
void mb_expo(RvMB *b, float e) { b->expo = (u8)(rv_clampf(e, 0, 1) * 255.0f); }

u32 mb_hex_scale(u32 c, float s)
{
    int r = (int)((float)((c >> 16) & 255) * s), g = (int)((float)((c >> 8) & 255) * s), bl = (int)((float)(c & 255) * s);
    r = RV_CLAMP(r, 0, 255); g = RV_CLAMP(g, 0, 255); bl = RV_CLAMP(bl, 0, 255);
    return ((u32)r << 16) | ((u32)g << 8) | (u32)bl;
}

u32 mb_hex_mix(u32 a, u32 c, float t)
{
    int r = (int)rv_lerp((float)((a >> 16) & 255), (float)((c >> 16) & 255), t);
    int g = (int)rv_lerp((float)((a >> 8) & 255), (float)((c >> 8) & 255), t);
    int bl = (int)rv_lerp((float)(a & 255), (float)(c & 255), t);
    return ((u32)r << 16) | ((u32)g << 8) | (u32)bl;
}

void mb_push(RvMB *b)
{
    if (b->sp >= MB_STACK) rv_fatal("mesh stack overflow");
    m4_copy(b->stack[b->sp++], b->m);
}

void mb_pop(RvMB *b)
{
    if (b->sp <= 0) rv_fatal("mesh stack underflow");
    m4_copy(b->m, b->stack[--b->sp]);
}

void mb_identity(RvMB *b) { m4_identity(b->m); }
void mb_mul(RvMB *b, const float *m) { m4_mul(b->m, b->m, m); }
void mb_translate(RvMB *b, float x, float y, float z) { float t[16]; m4_translate(t, x, y, z); mb_mul(b, t); }
void mb_rotate_x(RvMB *b, float a) { float t[16]; m4_rot_x(t, a); mb_mul(b, t); }
void mb_rotate_y(RvMB *b, float a) { float t[16]; m4_rot_y(t, a); mb_mul(b, t); }
void mb_rotate_z(RvMB *b, float a) { float t[16]; m4_rot_z(t, a); mb_mul(b, t); }
void mb_scale(RvMB *b, float x, float y, float z) { float t[16]; m4_scale(t, x, y, z); mb_mul(b, t); }

int mb_segs(RvMB *b, int base)
{
    static const float k[4] = {0.5f, 0.75f, 1.0f, 1.5f};
    int d = RV_CLAMP(b->detail, 0, 3);
    int s = (int)((float)base * k[d] + 0.5f);
    return s < 3 ? 3 : s;
}

static void mb_flush(RvMB *b)
{
    int h;
    if (!b->ni) { b->nv = 0; return; }
    if (b->dyn) {
        plat_draw_dyn(b->v, b->nv, b->idx, b->ni, b->dyn_flags);
        b->nv = b->ni = 0;
        return;
    }
    h = plat_mesh_create(b->v, b->nv, b->idx, b->ni);
    if (b->nh < RV_COUNT(b->handles)) b->handles[b->nh++] = h;
    b->nv = b->ni = 0;
}

void mb_reserve(RvMB *b, int nv, int ni)
{
    if (nv > b->capv || ni > b->capi) rv_fatal("mesh piece too large: %d verts", nv);
    if (b->nv + nv > b->capv || b->ni + ni > b->capi) mb_flush(b);
}

static s8 pack_n(float f) { int v = (int)(f * 127.0f + (f < 0 ? -0.5f : 0.5f)); return (s8)RV_CLAMP(v, -127, 127); }
static u8 pack_c(float f) { int v = (int)(f * 255.0f + 0.5f); return (u8)RV_CLAMP(v, 0, 255); }

int mb_vert_c(RvMB *b, V3 p, V3 n, const float *col)
{
    RvVert *v;
    V3 wp, wn;
    if (b->nv >= b->capv) mb_reserve(b, 1, 0);
    wp = m4_point(b->m, p);
    wn = v3_norm(m4_dir(b->m, n));
    v = &b->v[b->nv];
    v->x = wp.x; v->y = wp.y; v->z = wp.z;
    v->r = pack_c(col[0]); v->g = pack_c(col[1]); v->b = pack_c(col[2]); v->a = pack_c(col[3]);
    v->nx = pack_n(wn.x); v->ny = pack_n(wn.y); v->nz = pack_n(wn.z);
    v->e = b->expo;
    return b->nv++;
}

int mb_vert(RvMB *b, V3 p, V3 n) { return mb_vert_c(b, p, n, b->col); }

void mb_tri(RvMB *b, int i0, int i1, int i2)
{
    if (b->ni + 3 > b->capi) return;
    b->idx[b->ni++] = (u16)i0;
    b->idx[b->ni++] = (u16)i1;
    b->idx[b->ni++] = (u16)i2;
}

static void jitter_col(RvMB *b, V3 p, float *out)
{
    float j;
    out[0] = b->col[0]; out[1] = b->col[1]; out[2] = b->col[2]; out[3] = b->col[3];
    if (b->jitter <= 0) return;
    j = 1.0f + b->jitter * (rv_hashf(rv_hash3((u32)(int)(p.x * 7.0f), (u32)(int)(p.y * 7.0f) ^ b->jseed,
                                              (u32)(int)(p.z * 7.0f))) * 2.0f - 1.0f);
    out[0] = rv_clampf(out[0] * j, 0, 1);
    out[1] = rv_clampf(out[1] * j, 0, 1);
    out[2] = rv_clampf(out[2] * j, 0, 1);
}

void mb_ftri(RvMB *b, V3 p0, V3 p1, V3 p2)
{
    V3 n = v3_norm(v3_cross(v3_sub(p1, p0), v3_sub(p2, p0)));
    float c[4];
    int i;
    mb_reserve(b, 3, 3);
    jitter_col(b, v3_scale(v3_add(v3_add(p0, p1), p2), 1.0f / 3.0f), c);
    i = mb_vert_c(b, p0, n, c);
    mb_vert_c(b, p1, n, c);
    mb_vert_c(b, p2, n, c);
    mb_tri(b, i, i + 1, i + 2);
}

void mb_fquad(RvMB *b, V3 p0, V3 p1, V3 p2, V3 p3)
{
    V3 n = v3_norm(v3_cross(v3_sub(p1, p0), v3_sub(p3, p0)));
    float c[4];
    int i;
    mb_reserve(b, 4, 6);
    jitter_col(b, v3_scale(v3_add(p0, p2), 0.5f), c);
    i = mb_vert_c(b, p0, n, c);
    mb_vert_c(b, p1, n, c);
    mb_vert_c(b, p2, n, c);
    mb_vert_c(b, p3, n, c);
    mb_tri(b, i, i + 1, i + 2);
    mb_tri(b, i, i + 2, i + 3);
}

/* faces: bit 0 -x, 1 +x, 2 -y, 3 +y, 4 -z, 5 +z */
void mb_box_open(RvMB *b, float x0, float y0, float z0, float x1, float y1, float z1, int faces)
{
    V3 p[8];
    p[0] = v3(x0, y0, z0); p[1] = v3(x1, y0, z0); p[2] = v3(x1, y1, z0); p[3] = v3(x0, y1, z0);
    p[4] = v3(x0, y0, z1); p[5] = v3(x1, y0, z1); p[6] = v3(x1, y1, z1); p[7] = v3(x0, y1, z1);
    if (faces & 1) mb_fquad(b, p[0], p[4], p[7], p[3]);
    if (faces & 2) mb_fquad(b, p[5], p[1], p[2], p[6]);
    if (faces & 4) mb_fquad(b, p[0], p[1], p[5], p[4]);
    if (faces & 8) mb_fquad(b, p[3], p[7], p[6], p[2]);
    if (faces & 16) mb_fquad(b, p[1], p[0], p[3], p[2]);
    if (faces & 32) mb_fquad(b, p[4], p[5], p[6], p[7]);
}

void mb_box(RvMB *b, float x0, float y0, float z0, float x1, float y1, float z1)
{
    mb_box_open(b, x0, y0, z0, x1, y1, z1, 63);
}

/* A cylinder or cone along +y from 0 to h, radius r0 at the bottom, r1 at
 * the top. caps: 1 bottom, 2 top. */
void mb_cyl(RvMB *b, float r0, float r1, float h, int segs, int caps, int smooth)
{
    int i;
    float slope = (r0 - r1) / (h != 0 ? h : 1.0f);
    if (segs < 3) segs = 3;
    if (smooth) {
        int base;
        mb_reserve(b, segs * 2 + 2, segs * 6);
        base = b->nv;
        for (i = 0; i <= segs; ++i) {
            float a = RV_TAU * (float)i / (float)segs, c = rv_cos(a), s = rv_sin(a);
            V3 n = v3_norm(v3(c, slope, s));
            mb_vert(b, v3(c * r0, 0, s * r0), n);
            mb_vert(b, v3(c * r1, h, s * r1), n);
        }
        for (i = 0; i < segs; ++i) {
            int k = base + i * 2;
            mb_tri(b, k, k + 1, k + 3);
            mb_tri(b, k, k + 3, k + 2);
        }
    } else {
        for (i = 0; i < segs; ++i) {
            float a0 = RV_TAU * (float)i / (float)segs, a1 = RV_TAU * (float)(i + 1) / (float)segs;
            float c0 = rv_cos(a0), s0 = rv_sin(a0), c1 = rv_cos(a1), s1 = rv_sin(a1);
            if (r1 > 0.0001f)
                mb_fquad(b, v3(c0 * r0, 0, s0 * r0), v3(c0 * r1, h, s0 * r1), v3(c1 * r1, h, s1 * r1), v3(c1 * r0, 0, s1 * r0));
            else
                mb_ftri(b, v3(c0 * r0, 0, s0 * r0), v3(0, h, 0), v3(c1 * r0, 0, s1 * r0));
        }
    }
    if ((caps & 1) && r0 > 0.0001f) {
        int c, k;
        mb_reserve(b, segs + 1, segs * 3);
        c = mb_vert(b, v3(0, 0, 0), v3(0, -1, 0));
        for (i = 0; i < segs; ++i) {
            float a = RV_TAU * (float)i / (float)segs;
            mb_vert(b, v3(rv_cos(a) * r0, 0, rv_sin(a) * r0), v3(0, -1, 0));
        }
        for (i = 0; i < segs; ++i) { k = c + 1 + i; mb_tri(b, c, k, c + 1 + (i + 1) % segs); }
    }
    if ((caps & 2) && r1 > 0.0001f) {
        int c, k;
        mb_reserve(b, segs + 1, segs * 3);
        c = mb_vert(b, v3(0, h, 0), v3(0, 1, 0));
        for (i = 0; i < segs; ++i) {
            float a = RV_TAU * (float)i / (float)segs;
            mb_vert(b, v3(rv_cos(a) * r1, h, rv_sin(a) * r1), v3(0, 1, 0));
        }
        for (i = 0; i < segs; ++i) { k = c + 1 + i; mb_tri(b, c, c + 1 + (i + 1) % segs, k); }
    }
}

void mb_ellipsoid(RvMB *b, float rx, float ry, float rz, int segs, int rings)
{
    int i, j, base;
    if (segs < 3) segs = 3;
    if (rings < 2) rings = 2;
    mb_reserve(b, (segs + 1) * (rings + 1), segs * rings * 6);
    base = b->nv;
    for (j = 0; j <= rings; ++j) {
        float v = RV_PI * (float)j / (float)rings, sy = rv_cos(v), sr = rv_sin(v);
        for (i = 0; i <= segs; ++i) {
            float u = RV_TAU * (float)i / (float)segs;
            V3 n = v3(rv_cos(u) * sr, sy, rv_sin(u) * sr);
            float c[4];
            jitter_col(b, v3(n.x * 3, n.y * 3, n.z * 3), c);
            mb_vert_c(b, v3(n.x * rx, n.y * ry, n.z * rz), v3_norm(v3(n.x / rx, n.y / ry, n.z / rz)), c);
        }
    }
    for (j = 0; j < rings; ++j)
        for (i = 0; i < segs; ++i) {
            int k = base + j * (segs + 1) + i;
            mb_tri(b, k, k + 1, k + segs + 2);
            mb_tri(b, k, k + segs + 2, k + segs + 1);
        }
}

void mb_sphere(RvMB *b, float r, int segs, int rings, int smooth)
{
    if (smooth) { mb_ellipsoid(b, r, r, r, segs, rings); return; }
    {
        int i, j;
        for (j = 0; j < rings; ++j) {
            float v0 = RV_PI * (float)j / (float)rings, v1 = RV_PI * (float)(j + 1) / (float)rings;
            for (i = 0; i < segs; ++i) {
                float u0 = RV_TAU * (float)i / (float)segs, u1 = RV_TAU * (float)(i + 1) / (float)segs;
                V3 a = v3(rv_cos(u0) * rv_sin(v0) * r, rv_cos(v0) * r, rv_sin(u0) * rv_sin(v0) * r);
                V3 c = v3(rv_cos(u1) * rv_sin(v0) * r, rv_cos(v0) * r, rv_sin(u1) * rv_sin(v0) * r);
                V3 d = v3(rv_cos(u1) * rv_sin(v1) * r, rv_cos(v1) * r, rv_sin(u1) * rv_sin(v1) * r);
                V3 e = v3(rv_cos(u0) * rv_sin(v1) * r, rv_cos(v1) * r, rv_sin(u0) * rv_sin(v1) * r);
                if (j == 0) mb_ftri(b, a, d, e);
                else if (j == rings - 1) mb_ftri(b, a, c, d);
                else mb_fquad(b, a, c, d, e);
            }
        }
    }
}

void mb_disk(RvMB *b, float r, int segs)
{
    int i, c;
    mb_reserve(b, segs + 1, segs * 3);
    c = mb_vert(b, v3(0, 0, 0), v3(0, 1, 0));
    for (i = 0; i < segs; ++i) {
        float a = RV_TAU * (float)i / (float)segs;
        mb_vert(b, v3(rv_cos(a) * r, 0, rv_sin(a) * r), v3(0, 1, 0));
    }
    for (i = 0; i < segs; ++i) mb_tri(b, c, c + 1 + (i + 1) % segs, c + 1 + i);
}

/* A surface of revolution: prof holds np (radius, y) pairs, bottom to top. */
void mb_lathe(RvMB *b, const float *prof, int np, int segs, int smooth)
{
    int i, j;
    if (smooth) {
        int base;
        mb_reserve(b, (segs + 1) * np, segs * (np - 1) * 6);
        base = b->nv;
        for (j = 0; j < np; ++j) {
            float r = prof[j * 2], dr, dy;
            int jp = j > 0 ? j - 1 : j, jn = j < np - 1 ? j + 1 : j;
            dr = prof[jn * 2] - prof[jp * 2];
            dy = prof[jn * 2 + 1] - prof[jp * 2 + 1];
            for (i = 0; i <= segs; ++i) {
                float a = RV_TAU * (float)i / (float)segs, c = rv_cos(a), s = rv_sin(a);
                V3 n = v3_norm(v3(c * dy, -dr, s * dy));
                mb_vert(b, v3(c * r, prof[j * 2 + 1], s * r), n);
            }
        }
        for (j = 0; j < np - 1; ++j)
            for (i = 0; i < segs; ++i) {
                int k = base + j * (segs + 1) + i;
                mb_tri(b, k, k + segs + 1, k + segs + 2);
                mb_tri(b, k, k + segs + 2, k + 1);
            }
    } else {
        for (j = 0; j < np - 1; ++j) {
            float r0 = prof[j * 2], y0 = prof[j * 2 + 1], r1 = prof[j * 2 + 2], y1 = prof[j * 2 + 3];
            for (i = 0; i < segs; ++i) {
                float a0 = RV_TAU * (float)i / (float)segs, a1 = RV_TAU * (float)(i + 1) / (float)segs;
                float c0 = rv_cos(a0), s0 = rv_sin(a0), c1 = rv_cos(a1), s1 = rv_sin(a1);
                if (r0 < 0.0001f) mb_ftri(b, v3(0, y0, 0), v3(c0 * r1, y1, s0 * r1), v3(c1 * r1, y1, s1 * r1));
                else if (r1 < 0.0001f) mb_ftri(b, v3(c0 * r0, y0, s0 * r0), v3(0, y1, 0), v3(c1 * r0, y0, s1 * r0));
                else mb_fquad(b, v3(c0 * r0, y0, s0 * r0), v3(c0 * r1, y1, s0 * r1), v3(c1 * r1, y1, s1 * r1), v3(c1 * r0, y0, s1 * r0));
            }
        }
    }
}

/* A polygon in the x-z plane (counter-clockwise seen from above), extruded
 * from y0 to y1. Caps assume a convex polygon. */
void mb_prism(RvMB *b, const float *xz, int n, float y0, float y1, int caps)
{
    int i;
    for (i = 0; i < n; ++i) {
        int j = (i + 1) % n;
        mb_fquad(b, v3(xz[i * 2], y0, xz[i * 2 + 1]), v3(xz[j * 2], y0, xz[j * 2 + 1]),
                 v3(xz[j * 2], y1, xz[j * 2 + 1]), v3(xz[i * 2], y1, xz[i * 2 + 1]));
    }
    if (caps & 2) for (i = 1; i < n - 1; ++i)
        mb_ftri(b, v3(xz[0], y1, xz[1]), v3(xz[(i + 1) * 2], y1, xz[(i + 1) * 2 + 1]), v3(xz[i * 2], y1, xz[i * 2 + 1]));
    if (caps & 1) for (i = 1; i < n - 1; ++i)
        mb_ftri(b, v3(xz[0], y0, xz[1]), v3(xz[i * 2], y0, xz[i * 2 + 1]), v3(xz[(i + 1) * 2], y0, xz[(i + 1) * 2 + 1]));
}

void mb_torus(RvMB *b, float R, float r, int segs, int sides)
{
    int i, j, base;
    mb_reserve(b, (segs + 1) * (sides + 1), segs * sides * 6);
    base = b->nv;
    for (i = 0; i <= segs; ++i) {
        float u = RV_TAU * (float)i / (float)segs, cu = rv_cos(u), su = rv_sin(u);
        for (j = 0; j <= sides; ++j) {
            float v = RV_TAU * (float)j / (float)sides, cv = rv_cos(v), sv = rv_sin(v);
            mb_vert(b, v3((R + r * cv) * cu, r * sv, (R + r * cv) * su), v3(cv * cu, sv, cv * su));
        }
    }
    for (i = 0; i < segs; ++i)
        for (j = 0; j < sides; ++j) {
            int k = base + i * (sides + 1) + j;
            mb_tri(b, k, k + 1, k + sides + 2);
            mb_tri(b, k, k + sides + 2, k + sides + 1);
        }
}

/* A gable roof: ridge along x, eaves at y=0, ridge at y=h. */
void mb_gable(RvMB *b, float w, float d, float h, float o)
{
    float x0 = -w * 0.5f - o, x1 = w * 0.5f + o, z0 = -d * 0.5f - o, z1 = d * 0.5f + o;
    float dropz = o * h / (d * 0.5f);
    mb_fquad(b, v3(x0, -dropz, z1), v3(x1, -dropz, z1), v3(x1, h, 0), v3(x0, h, 0));
    mb_fquad(b, v3(x1, -dropz, z0), v3(x0, -dropz, z0), v3(x0, h, 0), v3(x1, h, 0));
    /* the gable ends, set in from the overhang */
    mb_ftri(b, v3(-w * 0.5f, 0, d * 0.5f), v3(-w * 0.5f, h, 0), v3(-w * 0.5f, 0, -d * 0.5f));
    mb_ftri(b, v3(w * 0.5f, 0, -d * 0.5f), v3(w * 0.5f, h, 0), v3(w * 0.5f, 0, d * 0.5f));
    /* undersides of the eaves */
    mb_fquad(b, v3(x0, -dropz, z1), v3(x0, h, 0), v3(x1, h, 0), v3(x1, -dropz, z1));
    mb_fquad(b, v3(x1, -dropz, z0), v3(x1, h, 0), v3(x0, h, 0), v3(x0, -dropz, z0));
}

void mb_hip(RvMB *b, float w, float d, float h, float o)
{
    float x0 = -w * 0.5f - o, x1 = w * 0.5f + o, z0 = -d * 0.5f - o, z1 = d * 0.5f + o;
    float inset = (d < w ? d : w) * 0.5f;
    float rx = w * 0.5f - inset, rz = d * 0.5f - inset;
    V3 r0 = v3(-rx, h, -rz), r1 = v3(rx, h, -rz), r2 = v3(rx, h, rz), r3 = v3(-rx, h, rz);
    V3 e0 = v3(x0, 0, z0), e1 = v3(x1, 0, z0), e2 = v3(x1, 0, z1), e3 = v3(x0, 0, z1);
    if (rx > 0.001f) { mb_fquad(b, e3, e2, r2, r3); mb_fquad(b, e1, e0, r0, r1); }
    else { mb_ftri(b, e3, e2, r2); mb_ftri(b, e1, e0, r0); }
    if (rz > 0.001f) { mb_fquad(b, e2, e1, r1, r2); mb_fquad(b, e0, e3, r3, r0); }
    else { mb_ftri(b, e2, e1, r1); mb_ftri(b, e0, e3, r3); }
    mb_fquad(b, e0, e1, e2, e3);   /* underside */
}

void mb_pyramid(RvMB *b, float w, float d, float h)
{
    V3 t = v3(0, h, 0);
    V3 e0 = v3(-w / 2, 0, -d / 2), e1 = v3(w / 2, 0, -d / 2), e2 = v3(w / 2, 0, d / 2), e3 = v3(-w / 2, 0, d / 2);
    mb_ftri(b, e3, e2, t); mb_ftri(b, e2, e1, t); mb_ftri(b, e1, e0, t); mb_ftri(b, e0, e3, t);
}

/* A wedge: a box whose top slopes from y=h at z=-d/2 to 0 at z=+d/2. */
void mb_wedge(RvMB *b, float w, float d, float h)
{
    V3 a0 = v3(-w / 2, 0, -d / 2), a1 = v3(w / 2, 0, -d / 2), a2 = v3(w / 2, 0, d / 2), a3 = v3(-w / 2, 0, d / 2);
    V3 t0 = v3(-w / 2, h, -d / 2), t1 = v3(w / 2, h, -d / 2);
    mb_fquad(b, a1, a0, t0, t1);
    mb_fquad(b, a3, a2, t1, t0);
    mb_ftri(b, a0, a3, t0);
    mb_ftri(b, a2, a1, t1);
    mb_fquad(b, a0, a1, a2, a3);
}

void mb_finish(RvMB *b, RvGroup *g)
{
    int i;
    mb_flush(b);
    g->n = 0;
    for (i = 0; i < b->nh && i < RV_COUNT(g->h); ++i) g->h[g->n++] = (short)b->handles[i];
    b->nh = 0;
}

void mb_dyn_begin(RvMB *b, int flags)
{
    b->dyn = 1;
    b->dyn_flags = flags;
    b->nv = b->ni = 0;
    b->sp = 0;
    m4_identity(b->m);
}

void mb_dyn_end(RvMB *b) { mb_flush(b); }

void rv_group_draw(const RvGroup *g, const float *model, int flags, const float *tint)
{
    int i;
    for (i = 0; i < g->n; ++i) plat_draw(g->h[i], model, flags, tint);
}

void rv_group_free(RvGroup *g)
{
    int i;
    for (i = 0; i < g->n; ++i) plat_mesh_free(g->h[i]);
    g->n = 0;
}
