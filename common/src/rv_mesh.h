/* Revenant Risen: building meshes from basic shapes.
 * GPL-3.0-or-later; see LICENSE.
 */
#ifndef RV_MESH_H
#define RV_MESH_H

#include "rv_base.h"
#include "rv_plat.h"

/* What one built model became: one or more uploaded meshes. */
struct Group {
    short h[6];
    short n;
    void draw(const M4 *model, int flags, const float *tint = 0) const;
    void free();
};

struct Col {
    float r, g, b, a;
};
inline Col col(float r, float g, float b, float a = 1.0f) { Col c; c.r = r; c.g = g; c.b = b; c.a = a; return c; }
Col hexcol(u32 rgb, float a = 1.0f);
Col colscale(Col c, float s);
Col colmix(Col a, Col b, float t);

/* The mesh builder. Shapes are added in the current transform; when the
 * builder fills it uploads what it has and goes on (or, when it is a
 * per-frame builder, draws what it has). */
/* the ground's height in the world at x, z (for laying shadows on it) */
typedef float (*GroundFn)(float x, float z, void *u);

struct MB {
    enum { MAXV = 65000, STACK = 16 };
    RvVert *v;
    u16 *idx;
    int nv, ni, capv, capi;
    Arena *a;
    M4 m;
    M4 stack[STACK];
    int sp;
    Col c;
    u8 expo;
    float jitter;          /* random brightness per face, 0..0.2 */
    u32 jseed;
    int detail;            /* 0 coarse .. 4 finest */
    float snow;            /* 0..1: how white upward faces are made (snow or frost lying on them) */
    short handles[32];
    int nh;
    bool dyn;
    int dyn_flags;

    void init(Arena *ar, int capv, int capi);
    void reset();
    void color(Col k) { c = k; }
    void color(float r, float g, float b) { c.r = r; c.g = g; c.b = b; }
    void hex(u32 rgb) { float al = c.a; c = hexcol(rgb, al); }
    void alpha(float al) { c.a = al; }
    void exposure(float e) { expo = (u8)(rv_clampf(e, 0, 1) * 255.0f); }

    void push();
    void pop();
    void identity() { m = M4::identity(); }
    void mul(const M4 &t) { m = m * t; }
    void translate(float x, float y, float z) { mul(M4::translate(x, y, z)); }
    void translate(V3 p) { mul(M4::translate(p.x, p.y, p.z)); }
    void rotate_x(float an) { mul(M4::rot_x(an)); }
    void rotate_y(float an) { mul(M4::rot_y(an)); }
    void rotate_z(float an) { mul(M4::rot_z(an)); }
    void scale(float x, float y, float z) { mul(M4::scale(x, y, z)); }
    void scale(float s) { mul(M4::scale(s, s, s)); }

    void reserve(int nverts, int nidx);
    int vert(V3 p, V3 n);
    int vert(V3 p, V3 n, Col k);
    void tri(int i0, int i1, int i2);
    /* flat triangle and quad, counter-clockwise seen from the front */
    void ftri(V3 p0, V3 p1, V3 p2);
    /* soft shadows: black, darkest at the middle and nothing at the rim,
     * at c (in this builder's space) turned by yaw. With hf the corners are
     * laid on the ground it gives, lift above it; else flat at c.y + lift */
    void blob(V3 c, float rx, float rz, float yaw, float alpha, int segs, GroundFn hf = 0, void *u = 0, float lift = 0.03f);
    /* a box's: alpha over hx by hz (when fill), fading out over margin */
    void blob_rect(V3 c, float hx, float hz, float yaw, float margin, float alpha, bool fill, GroundFn hf = 0, void *u = 0,
                   float lift = 0.03f);
    void fquad(V3 p0, V3 p1, V3 p2, V3 p3);
    /* two-sided flat quad */
    void fquad2(V3 p0, V3 p1, V3 p2, V3 p3) { fquad(p0, p1, p2, p3); fquad(p3, p2, p1, p0); }

    /* shapes */
    void box(float x0, float y0, float z0, float x1, float y1, float z1, int faces = 63);
    void boxc(float w, float h, float d) { box(-w / 2, 0, -d / 2, w / 2, h, d / 2); }  /* centred, on y=0 */
    void cyl(float r0, float r1, float h, int segs, int caps = 3, bool smooth = false);
    void sphere(float r, int segs, int rings, bool smooth = true) { ellipsoid(r, r, r, segs, rings, smooth); }
    void ellipsoid(float rx, float ry, float rz, int segs, int rings, bool smooth = true);
    void disk(float r, int segs);
    void lathe(const float *prof, int np, int segs, bool smooth = false);
    void prism(const float *xz, int n, float y0, float y1, int caps = 3);
    void torus(float R, float r, int segs, int sides);
    void gable(float w, float d, float h, float over);   /* ridge along x */
    void hip(float w, float d, float h, float over);
    void pyramid(float w, float d, float h);
    void wedge(float w, float d, float h);
    void tube(V3 a, V3 b, float r0, float r1, int segs);   /* a cylinder between two points */

    int segs(int base) const;

    void finish(Group *g);          /* upload */
    void dyn_begin(int flags);      /* a per-frame builder */
    void dyn_end();
    void flush();
};

#endif
