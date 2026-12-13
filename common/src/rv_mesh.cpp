/* Revenant Risen: mesh building from basic shapes.
 * Every model in the game -- terrain, buildings, trees, people, the items in
 * the inventory -- is made of these shapes with a color at each corner.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_mesh.h"

Col hexcol(u32 rgb, float a)
{
    return col((float)((rgb >> 16) & 255) / 255.0f, (float)((rgb >> 8) & 255) / 255.0f, (float)(rgb & 255) / 255.0f, a);
}

Col colscale(Col k, float s) { return col(rv_clampf(k.r * s, 0, 1), rv_clampf(k.g * s, 0, 1), rv_clampf(k.b * s, 0, 1), k.a); }
Col colmix(Col x, Col y, float t) { return col(rv_lerp(x.r, y.r, t), rv_lerp(x.g, y.g, t), rv_lerp(x.b, y.b, t), rv_lerp(x.a, y.a, t)); }

void Group::draw(const M4 *model, int flags, const float *tint) const
{
    for (int i = 0; i < n; ++i) plat_draw(h[i], model ? model->m : 0, flags, tint);
}

void Group::free()
{
    for (int i = 0; i < n; ++i) plat_mesh_free(h[i]);
    n = 0;
}

void MB::init(Arena *ar, int cv, int ci)
{
    rv_memset(this, 0, sizeof *this);
    a = ar;
    capv = cv > MAXV ? (int)MAXV : cv;
    capi = ci;
    v = ar->make<RvVert>(capv);
    idx = ar->make<u16>(capi);
    m = M4::identity();
    c = col(1, 1, 1, 1);
    expo = 255;
    detail = 2;
}

void MB::reset()
{
    nv = ni = 0;
    sp = 0;
    nh = 0;
    m = M4::identity();
}

void MB::push()
{
    if (sp >= STACK) rv_fatal("mesh stack overflow");
    stack[sp++] = m;
}

void MB::pop()
{
    if (sp <= 0) rv_fatal("mesh stack underflow");
    m = stack[--sp];
}

int MB::segs(int base) const
{
    static const float k[5] = {0.5f, 0.75f, 1.0f, 1.5f, 2.0f};
    int s = (int)((float)base * k[rv_clamp(detail, 0, 4)] + 0.5f);
    return s < 3 ? 3 : s;
}

void MB::flush()
{
    if (!ni) { nv = 0; return; }
    if (dyn) {
        plat_draw_dyn(v, nv, idx, ni, dyn_flags);
    } else {
        int h = plat_mesh_create(v, nv, idx, ni);
        if (nh < RV_COUNT(handles)) handles[nh++] = (short)h;
    }
    nv = ni = 0;
}

void MB::reserve(int nverts, int nidx)
{
    if (nverts > capv || nidx > capi) rv_fatal("mesh piece too large: %d corners", nverts);
    if (nv + nverts > capv || ni + nidx > capi) flush();
}

static s8 pack_n(float f) { int k = (int)(f * 127.0f + (f < 0 ? -0.5f : 0.5f)); return (s8)rv_clamp(k, -127, 127); }
static u8 pack_c(float f) { int k = (int)(f * 255.0f + 0.5f); return (u8)rv_clamp(k, 0, 255); }

int MB::vert(V3 p, V3 n, Col k)
{
    if (nv >= capv) reserve(1, 0);
    /* normals go by the cofactor matrix, so they stay true under a scale
     * that differs between axes */
    V3 c0 = m.dir(v3(1, 0, 0)), c1 = m.dir(v3(0, 1, 0)), c2 = m.dir(v3(0, 0, 1));
    V3 k0 = cross(c1, c2), k1 = cross(c2, c0), k2 = cross(c0, c1);
    V3 cn = k0 * n.x + k1 * n.y + k2 * n.z;
    if (dot(k0, c0) < 0) cn = cn * -1.0f;   /* a mirroring matrix */
    V3 wp = m.point(p), wn = norm(cn);
    if (snow > 0 && wn.y > 0.3f && k.a > 0.99f) {
        /* snow or hoar frost lies on what faces the sky, the more the flatter */
        float t = snow * rv_smooth((wn.y - 0.3f) / 0.45f);
        k = colmix(k, col(0.86f, 0.89f, 0.93f, k.a), t);
    }
    RvVert *o = &v[nv];
    o->x = wp.x; o->y = wp.y; o->z = wp.z;
    o->r = pack_c(k.r); o->g = pack_c(k.g); o->b = pack_c(k.b); o->a = pack_c(k.a);
    o->nx = pack_n(wn.x); o->ny = pack_n(wn.y); o->nz = pack_n(wn.z);
    o->e = expo;
    return nv++;
}

int MB::vert(V3 p, V3 n) { return vert(p, n, c); }

void MB::tri(int i0, int i1, int i2)
{
    if (ni + 3 > capi) return;
    idx[ni++] = (u16)i0;
    idx[ni++] = (u16)i1;
    idx[ni++] = (u16)i2;
}

static Col jittered(const MB &b, V3 p)
{
    if (b.jitter <= 0) return b.c;
    float j = 1.0f + b.jitter * (rv_hashf(rv_hash3((u32)(int)(p.x * 7.0f), (u32)(int)(p.y * 7.0f) ^ b.jseed,
                                                   (u32)(int)(p.z * 7.0f))) * 2.0f - 1.0f);
    return colscale(b.c, j);
}

void MB::ftri(V3 p0, V3 p1, V3 p2)
{
    V3 n = norm(cross(p1 - p0, p2 - p0));
    reserve(3, 3);
    Col k = jittered(*this, m.point((p0 + p1 + p2) * (1.0f / 3.0f)));
    int i = vert(p0, n, k);
    vert(p1, n, k);
    vert(p2, n, k);
    tri(i, i + 1, i + 2);
}

void MB::fquad(V3 p0, V3 p1, V3 p2, V3 p3)
{
    V3 n = norm(cross(p1 - p0, p3 - p0));
    reserve(4, 6);
    Col k = jittered(*this, m.point((p0 + p2) * 0.5f));
    int i = vert(p0, n, k);
    vert(p1, n, k);
    vert(p2, n, k);
    vert(p3, n, k);
    tri(i, i + 1, i + 2);
    tri(i, i + 2, i + 3);
}

/* ------------------------------------------------------------- shadows */

namespace {
int shade_vert(MB &b, const M4 &t, float x, float z, float a, GroundFn hf, void *u, float lift)
{
    V3 w = t.point(v3(x, 0, z));
    w.y = hf ? hf(w.x, w.z, u) + lift : w.y + lift;
    RvVert *o = &b.v[b.nv];
    o->x = w.x; o->y = w.y; o->z = w.z;
    o->r = o->g = o->b = 0;
    o->a = pack_c(a);
    o->nx = 0; o->ny = 127; o->nz = 0;
    o->e = 255;
    return b.nv++;
}
}  // namespace

void MB::blob(V3 c, float rx, float rz, float yaw, float alpha, int segs, GroundFn hf, void *u, float lift)
{
    if (segs < 4) segs = 4;
    if (segs > 16) segs = 16;
    bool soft = segs >= 8;      /* a ring part way out keeps the middle dark longer */
    reserve(1 + segs * (soft ? 2 : 1), segs * (soft ? 9 : 3));
    M4 t = m * M4::translate(c.x, c.y, c.z) * M4::rot_y(yaw);
    int i0 = shade_vert(*this, t, 0, 0, alpha, hf, u, lift);
    int ring = nv;
    for (int k = 0; k < segs; ++k) {
        float an = RV_PI * 2 * (float)k / (float)segs;
        float co = rv_cos(an), si = rv_sin(an);
        if (soft) shade_vert(*this, t, co * rx * 0.5f, si * rz * 0.5f, alpha * 0.8f, hf, u, lift);
        shade_vert(*this, t, co * rx, si * rz, 0, hf, u, lift);
    }
    for (int k = 0; k < segs; ++k) {
        int k2 = (k + 1) % segs;
        if (soft) {
            int a0 = ring + k * 2, o0 = a0 + 1, a1 = ring + k2 * 2, o1 = a1 + 1;
            tri(i0, a1, a0);
            tri(a0, a1, o1);
            tri(a0, o1, o0);
        } else {
            tri(i0, ring + k2, ring + k);
        }
    }
}

void MB::blob_rect(V3 c, float hx, float hz, float yaw, float margin, float alpha, bool fill, GroundFn hf, void *u,
                   float lift)
{
    reserve(16, 66);
    M4 t = m * M4::translate(c.x, c.y, c.z) * M4::rot_y(yaw);
    static const float SX[4] = {1, -1, -1, 1}, SZ[4] = {1, 1, -1, -1};
    int in[4], arc[4];
    for (int k = 0; k < 4; ++k) in[k] = shade_vert(*this, t, SX[k] * hx, SZ[k] * hz, alpha, hf, u, lift);
    for (int k = 0; k < 4; ++k) {
        arc[k] = nv;
        for (int j = 0; j < 3; ++j) {
            float an = RV_PI * 0.5f * (float)k + RV_PI * 0.25f * (float)j;
            shade_vert(*this, t, SX[k] * hx + rv_cos(an) * margin, SZ[k] * hz + rv_sin(an) * margin, 0, hf, u, lift);
        }
    }
    if (fill) {
        tri(in[0], in[2], in[1]);
        tri(in[0], in[3], in[2]);
    }
    for (int k = 0; k < 4; ++k) {
        int k2 = (k + 1) % 4;
        tri(in[k], arc[k] + 1, arc[k]);
        tri(in[k], arc[k] + 2, arc[k] + 1);
        tri(in[k], arc[k2], arc[k] + 2);
        tri(in[k], in[k2], arc[k2]);
    }
}

/* faces: bit 0 -x, 1 +x, 2 -y, 3 +y, 4 -z, 5 +z */
void MB::box(float x0, float y0, float z0, float x1, float y1, float z1, int faces)
{
    V3 p[8];
    p[0] = v3(x0, y0, z0); p[1] = v3(x1, y0, z0); p[2] = v3(x1, y1, z0); p[3] = v3(x0, y1, z0);
    p[4] = v3(x0, y0, z1); p[5] = v3(x1, y0, z1); p[6] = v3(x1, y1, z1); p[7] = v3(x0, y1, z1);
    if (faces & 1) fquad(p[0], p[4], p[7], p[3]);
    if (faces & 2) fquad(p[5], p[1], p[2], p[6]);
    if (faces & 4) fquad(p[0], p[1], p[5], p[4]);
    if (faces & 8) fquad(p[3], p[7], p[6], p[2]);
    if (faces & 16) fquad(p[1], p[0], p[3], p[2]);
    if (faces & 32) fquad(p[4], p[5], p[6], p[7]);
}

/* A cylinder or cone along +y from 0 to h, radius r0 at the bottom and r1
 * at the top. caps: 1 bottom, 2 top. */
void MB::cyl(float r0, float r1, float h, int sg, int caps, bool smooth)
{
    if (sg < 3) sg = 3;
    float slope = (r0 - r1) / (h != 0 ? h : 1.0f);
    if (smooth) {
        reserve(sg * 2 + 2, sg * 6);
        int base = nv;
        for (int i = 0; i <= sg; ++i) {
            float an = RV_TAU * (float)i / (float)sg, cs = rv_cos(an), sn = rv_sin(an);
            V3 n = norm(v3(cs, slope, sn));
            vert(v3(cs * r0, 0, sn * r0), n);
            vert(v3(cs * r1, h, sn * r1), n);
        }
        for (int i = 0; i < sg; ++i) {
            int k = base + i * 2;
            tri(k, k + 1, k + 3);
            tri(k, k + 3, k + 2);
        }
    } else {
        for (int i = 0; i < sg; ++i) {
            float a0 = RV_TAU * (float)i / (float)sg, a1 = RV_TAU * (float)(i + 1) / (float)sg;
            float c0 = rv_cos(a0), s0 = rv_sin(a0), c1 = rv_cos(a1), s1 = rv_sin(a1);
            if (r1 > 0.0001f)
                fquad(v3(c0 * r0, 0, s0 * r0), v3(c0 * r1, h, s0 * r1), v3(c1 * r1, h, s1 * r1), v3(c1 * r0, 0, s1 * r0));
            else
                ftri(v3(c0 * r0, 0, s0 * r0), v3(0, h, 0), v3(c1 * r0, 0, s1 * r0));
        }
    }
    if ((caps & 1) && r0 > 0.0001f) {
        reserve(sg + 1, sg * 3);
        int cn = vert(v3(0, 0, 0), v3(0, -1, 0));
        for (int i = 0; i < sg; ++i) {
            float an = RV_TAU * (float)i / (float)sg;
            vert(v3(rv_cos(an) * r0, 0, rv_sin(an) * r0), v3(0, -1, 0));
        }
        for (int i = 0; i < sg; ++i) tri(cn, cn + 1 + i, cn + 1 + (i + 1) % sg);
    }
    if ((caps & 2) && r1 > 0.0001f) {
        reserve(sg + 1, sg * 3);
        int cn = vert(v3(0, h, 0), v3(0, 1, 0));
        for (int i = 0; i < sg; ++i) {
            float an = RV_TAU * (float)i / (float)sg;
            vert(v3(rv_cos(an) * r1, h, rv_sin(an) * r1), v3(0, 1, 0));
        }
        for (int i = 0; i < sg; ++i) tri(cn, cn + 1 + (i + 1) % sg, cn + 1 + i);
    }
}

void MB::ellipsoid(float rx, float ry, float rz, int sg, int rings, bool smooth)
{
    if (sg < 3) sg = 3;
    if (rings < 2) rings = 2;
    if (!smooth) {
        for (int j = 0; j < rings; ++j) {
            float v0 = RV_PI * (float)j / (float)rings, v1 = RV_PI * (float)(j + 1) / (float)rings;
            for (int i = 0; i < sg; ++i) {
                float u0 = RV_TAU * (float)i / (float)sg, u1 = RV_TAU * (float)(i + 1) / (float)sg;
                V3 p0 = v3(rv_cos(u0) * rv_sin(v0) * rx, rv_cos(v0) * ry, rv_sin(u0) * rv_sin(v0) * rz);
                V3 p1 = v3(rv_cos(u1) * rv_sin(v0) * rx, rv_cos(v0) * ry, rv_sin(u1) * rv_sin(v0) * rz);
                V3 p2 = v3(rv_cos(u1) * rv_sin(v1) * rx, rv_cos(v1) * ry, rv_sin(u1) * rv_sin(v1) * rz);
                V3 p3 = v3(rv_cos(u0) * rv_sin(v1) * rx, rv_cos(v1) * ry, rv_sin(u0) * rv_sin(v1) * rz);
                if (j == 0) ftri(p0, p2, p3);
                else if (j == rings - 1) ftri(p0, p1, p2);
                else fquad(p0, p1, p2, p3);
            }
        }
        return;
    }
    reserve((sg + 1) * (rings + 1), sg * rings * 6);
    int base = nv;
    for (int j = 0; j <= rings; ++j) {
        float vv = RV_PI * (float)j / (float)rings, sy = rv_cos(vv), sr = rv_sin(vv);
        for (int i = 0; i <= sg; ++i) {
            float u = RV_TAU * (float)i / (float)sg;
            V3 n = v3(rv_cos(u) * sr, sy, rv_sin(u) * sr);
            vert(v3(n.x * rx, n.y * ry, n.z * rz), norm(v3(n.x / rx, n.y / ry, n.z / rz)),
                 jittered(*this, m.point(n * 3.0f)));
        }
    }
    for (int j = 0; j < rings; ++j)
        for (int i = 0; i < sg; ++i) {
            int k = base + j * (sg + 1) + i;
            tri(k, k + 1, k + sg + 2);
            tri(k, k + sg + 2, k + sg + 1);
        }
}

void MB::disk(float r, int sg)
{
    reserve(sg + 1, sg * 3);
    int cn = vert(v3(0, 0, 0), v3(0, 1, 0));
    for (int i = 0; i < sg; ++i) {
        float an = RV_TAU * (float)i / (float)sg;
        vert(v3(rv_cos(an) * r, 0, rv_sin(an) * r), v3(0, 1, 0));
    }
    for (int i = 0; i < sg; ++i) tri(cn, cn + 1 + (i + 1) % sg, cn + 1 + i);
}

/* A surface of revolution: prof holds np (radius, y) pairs, bottom to top. */
void MB::lathe(const float *prof, int np, int sg, bool smooth)
{
    if (smooth) {
        reserve((sg + 1) * np, sg * (np - 1) * 6);
        int base = nv;
        for (int j = 0; j < np; ++j) {
            int jp = j > 0 ? j - 1 : j, jn = j < np - 1 ? j + 1 : j;
            float r = prof[j * 2], dr = prof[jn * 2] - prof[jp * 2], dy = prof[jn * 2 + 1] - prof[jp * 2 + 1];
            for (int i = 0; i <= sg; ++i) {
                float an = RV_TAU * (float)i / (float)sg, cs = rv_cos(an), sn = rv_sin(an);
                vert(v3(cs * r, prof[j * 2 + 1], sn * r), norm(v3(cs * dy, -dr, sn * dy)));
            }
        }
        for (int j = 0; j < np - 1; ++j)
            for (int i = 0; i < sg; ++i) {
                int k = base + j * (sg + 1) + i;
                tri(k, k + sg + 1, k + sg + 2);
                tri(k, k + sg + 2, k + 1);
            }
        return;
    }
    for (int j = 0; j < np - 1; ++j) {
        float r0 = prof[j * 2], y0 = prof[j * 2 + 1], r1 = prof[j * 2 + 2], y1 = prof[j * 2 + 3];
        for (int i = 0; i < sg; ++i) {
            float a0 = RV_TAU * (float)i / (float)sg, a1 = RV_TAU * (float)(i + 1) / (float)sg;
            float c0 = rv_cos(a0), s0 = rv_sin(a0), c1 = rv_cos(a1), s1 = rv_sin(a1);
            if (r0 < 0.0001f) ftri(v3(0, y0, 0), v3(c0 * r1, y1, s0 * r1), v3(c1 * r1, y1, s1 * r1));
            else if (r1 < 0.0001f) ftri(v3(c0 * r0, y0, s0 * r0), v3(0, y1, 0), v3(c1 * r0, y0, s1 * r0));
            else fquad(v3(c0 * r0, y0, s0 * r0), v3(c0 * r1, y1, s0 * r1), v3(c1 * r1, y1, s1 * r1), v3(c1 * r0, y0, s1 * r0));
        }
    }
}

/* A polygon in the x-z plane, its corners in order of increasing angle
 * (x = cos a, z = sin a), extruded from y0 to y1. The caps assume it is
 * convex. */
void MB::prism(const float *xz, int n, float y0, float y1, int caps)
{
    for (int i = 0; i < n; ++i) {
        int j = (i + 1) % n;
        fquad(v3(xz[j * 2], y0, xz[j * 2 + 1]), v3(xz[i * 2], y0, xz[i * 2 + 1]),
              v3(xz[i * 2], y1, xz[i * 2 + 1]), v3(xz[j * 2], y1, xz[j * 2 + 1]));
    }
    if (caps & 2) for (int i = 1; i < n - 1; ++i)
        ftri(v3(xz[0], y1, xz[1]), v3(xz[(i + 1) * 2], y1, xz[(i + 1) * 2 + 1]), v3(xz[i * 2], y1, xz[i * 2 + 1]));
    if (caps & 1) for (int i = 1; i < n - 1; ++i)
        ftri(v3(xz[0], y0, xz[1]), v3(xz[i * 2], y0, xz[i * 2 + 1]), v3(xz[(i + 1) * 2], y0, xz[(i + 1) * 2 + 1]));
}

void MB::torus(float R, float r, int sg, int sides)
{
    reserve((sg + 1) * (sides + 1), sg * sides * 6);
    int base = nv;
    for (int i = 0; i <= sg; ++i) {
        float u = RV_TAU * (float)i / (float)sg, cu = rv_cos(u), su = rv_sin(u);
        for (int j = 0; j <= sides; ++j) {
            float vv = RV_TAU * (float)j / (float)sides, cv = rv_cos(vv), sv = rv_sin(vv);
            vert(v3((R + r * cv) * cu, r * sv, (R + r * cv) * su), v3(cv * cu, sv, cv * su));
        }
    }
    for (int i = 0; i < sg; ++i)
        for (int j = 0; j < sides; ++j) {
            int k = base + i * (sides + 1) + j;
            tri(k, k + 1, k + sides + 2);
            tri(k, k + sides + 2, k + sides + 1);
        }
}

/* A gable roof: ridge along x, eaves at y=0 over the walls, ridge at y=h. */
void MB::gable(float w, float d, float h, float o)
{
    float x0 = -w * 0.5f - o, x1 = w * 0.5f + o, z0 = -d * 0.5f - o, z1 = d * 0.5f + o;
    float drop = o * h / (d * 0.5f);
    fquad(v3(x0, -drop, z1), v3(x1, -drop, z1), v3(x1, h, 0), v3(x0, h, 0));
    fquad(v3(x1, -drop, z0), v3(x0, -drop, z0), v3(x0, h, 0), v3(x1, h, 0));
    fquad(v3(x0, -drop, z1), v3(x0, h, 0), v3(x1, h, 0), v3(x1, -drop, z1));
    fquad(v3(x1, -drop, z0), v3(x1, h, 0), v3(x0, h, 0), v3(x0, -drop, z0));
}

void MB::hip(float w, float d, float h, float o)
{
    float x0 = -w * 0.5f - o, x1 = w * 0.5f + o, z0 = -d * 0.5f - o, z1 = d * 0.5f + o;
    float inset = (d < w ? d : w) * 0.5f;
    float rx = w * 0.5f - inset, rz = d * 0.5f - inset;
    V3 r0 = v3(-rx, h, -rz), r1 = v3(rx, h, -rz), r2 = v3(rx, h, rz), r3 = v3(-rx, h, rz);
    V3 e0 = v3(x0, 0, z0), e1 = v3(x1, 0, z0), e2 = v3(x1, 0, z1), e3 = v3(x0, 0, z1);
    if (rx > 0.001f) { fquad(e3, e2, r2, r3); fquad(e1, e0, r0, r1); }
    else { ftri(e3, e2, r2); ftri(e1, e0, r0); }
    if (rz > 0.001f) { fquad(e2, e1, r1, r2); fquad(e0, e3, r3, r0); }
    else { ftri(e2, e1, r1); ftri(e0, e3, r3); }
    fquad(e0, e1, e2, e3);
}

void MB::pyramid(float w, float d, float h)
{
    V3 t = v3(0, h, 0);
    V3 e0 = v3(-w / 2, 0, -d / 2), e1 = v3(w / 2, 0, -d / 2), e2 = v3(w / 2, 0, d / 2), e3 = v3(-w / 2, 0, d / 2);
    ftri(e3, e2, t); ftri(e2, e1, t); ftri(e1, e0, t); ftri(e0, e3, t);
}

/* A wedge: its top slopes from y=h at z=-d/2 down to 0 at z=+d/2. */
void MB::wedge(float w, float d, float h)
{
    V3 a0 = v3(-w / 2, 0, -d / 2), a1 = v3(w / 2, 0, -d / 2), a2 = v3(w / 2, 0, d / 2), a3 = v3(-w / 2, 0, d / 2);
    V3 t0 = v3(-w / 2, h, -d / 2), t1 = v3(w / 2, h, -d / 2);
    fquad(a1, a0, t0, t1);
    fquad(a3, a2, t1, t0);
    ftri(a0, a3, t0);
    ftri(a2, a1, t1);
    fquad(a0, a1, a2, a3);
}

void MB::tube(V3 p, V3 q, float r0, float r1, int sg)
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
    push();
    mul(t);
    cyl(r0, r1, l, sg, 3, false);
    pop();
}

void MB::finish(Group *g)
{
    flush();
    g->n = 0;
    for (int i = 0; i < nh && i < RV_COUNT(g->h); ++i) g->h[g->n++] = handles[i];
    nh = 0;
}

void MB::dyn_begin(int flags)
{
    dyn = true;
    dyn_flags = flags;
    nv = ni = 0;
    sp = 0;
    m = M4::identity();
}

void MB::dyn_end() { flush(); }
