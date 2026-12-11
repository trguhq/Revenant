/* Revenant Arisen: models described in models.txt.
 * GPL-3.0-or-later; see LICENSE.
 *
 * A model is a list of lines, run in order:
 *   c: RRGGBB [alpha]           colour for what follows
 *   at: x y z                    move the origin
 *   rot: x y z                   turn, in degrees, about x then y then z
 *   scale: s | sx sy sz
 *   push: / pop:                 save and restore the transform
 *   box: x0 y0 z0 x1 y1 z1
 *   cube: w h d                  centred on x and z, standing on y = 0
 *   cyl: r0 r1 h [segs]          upright, base at the origin
 *   cone: r h [segs]
 *   sph: r [segs]
 *   ell: rx ry rz [segs]
 *   disk: r [segs]               facing up
 *   torus: R r [segs]            lying flat
 *   ring: R r [segs]             standing up, facing z (a ring or wheel)
 *   lathe: segs r0 y0 r1 y1 ...  a turned profile
 *   tube: x0 y0 z0 x1 y1 z1 r0 [r1] [segs]
 *   prism: n r h                 an n-sided upright prism
 *   wedge: w d h | pyr: w d h | gable: w d h
 *   plate: w d                   a thin flat card (paper, a playing card)
 *   use: <model id>              another model, at the current transform
 * Sizes are metres.
 */
#include "rv_model.h"
#include "rv_data.h"

namespace {

enum { MAXMODELS = 512 };
Model models[MAXMODELS];
int nmodels;
MB mb;
bool mb_ok;

int nums(const char *s, float *out, int cap)
{
    int n = 0;
    while (*s && n < cap) {
        while (*s && rv_isspace(*s)) ++s;
        if (!*s) break;
        out[n++] = rv_atof(s);
        while (*s && !rv_isspace(*s)) ++s;
    }
    return n;
}

u32 hexval(const char *s)
{
    u32 v = 0;
    while (*s == ' ' || *s == '#') ++s;
    for (int i = 0; i < 6 && s[i]; ++i) {
        int c = s[i], d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        else break;
        v = v * 16 + (u32)d;
    }
    return v;
}

const float DEG = 0.01745329f;

bool emit(MB &b, const Rec *r, int depth)
{
    if (!r || depth > 4) return false;
    int sp0 = b.sp;
    for (int i = 0; i < r->nf; ++i) {
        const char *k = r->f[i].key, *v = r->f[i].val;
        float a[24];
        int n = nums(v, a, 24);
        if (rv_streq(k, "c")) {
            Col c = hexcol(hexval(v), 1.0f);
            /* the alpha, if any, is the second word */
            const char *p = v;
            while (*p == ' ') ++p;
            while (*p && *p != ' ') ++p;
            if (*p) c.a = rv_clampf(rv_atof(p), 0, 1);
            b.color(c);
        } else if (rv_streq(k, "at")) { if (n >= 3) b.translate(a[0], a[1], a[2]); }
        else if (rv_streq(k, "rot")) {
            if (n >= 1 && a[0] != 0) b.rotate_x(a[0] * DEG);
            if (n >= 2 && a[1] != 0) b.rotate_y(a[1] * DEG);
            if (n >= 3 && a[2] != 0) b.rotate_z(a[2] * DEG);
        } else if (rv_streq(k, "scale")) {
            if (n >= 3) b.scale(a[0], a[1], a[2]);
            else if (n >= 1) b.scale(a[0]);
        } else if (rv_streq(k, "push")) b.push();
        else if (rv_streq(k, "pop")) { if (b.sp > sp0) b.pop(); }
        else if (rv_streq(k, "box")) { if (n >= 6) b.box(a[0], a[1], a[2], a[3], a[4], a[5]); }
        else if (rv_streq(k, "cube")) { if (n >= 3) b.boxc(a[0], a[1], a[2]); }
        else if (rv_streq(k, "cyl")) { if (n >= 3) b.cyl(a[0], a[1], a[2], b.segs(n >= 4 ? (int)a[3] : 10), 3, true); }
        else if (rv_streq(k, "cone")) { if (n >= 2) b.cyl(a[0], 0.0f, a[1], b.segs(n >= 3 ? (int)a[2] : 10), 1, true); }
        else if (rv_streq(k, "sph")) { if (n >= 1) { int s = b.segs(n >= 2 ? (int)a[1] : 10); b.sphere(a[0], s, rv_max(3, s / 2)); } }
        else if (rv_streq(k, "ell")) { if (n >= 3) { int s = b.segs(n >= 4 ? (int)a[3] : 10); b.ellipsoid(a[0], a[1], a[2], s, rv_max(3, s / 2)); } }
        else if (rv_streq(k, "disk")) { if (n >= 1) b.disk(a[0], b.segs(n >= 2 ? (int)a[1] : 12)); }
        else if (rv_streq(k, "torus")) { if (n >= 2) b.torus(a[0], a[1], b.segs(n >= 3 ? (int)a[2] : 12), 6); }
        else if (rv_streq(k, "ring")) {
            if (n >= 2) { b.push(); b.rotate_x(1.5707963f); b.torus(a[0], a[1], b.segs(n >= 3 ? (int)a[2] : 12), 6); b.pop(); }
        } else if (rv_streq(k, "lathe")) {
            if (n >= 5) b.lathe(a + 1, (n - 1) / 2, b.segs((int)a[0]), true);
        } else if (rv_streq(k, "tube")) {
            if (n >= 7) b.tube(v3(a[0], a[1], a[2]), v3(a[3], a[4], a[5]), a[6], n >= 8 ? a[7] : a[6], b.segs(n >= 9 ? (int)a[8] : 6));
        } else if (rv_streq(k, "prism")) {
            if (n >= 3) {
                int sides = rv_clamp((int)a[0], 3, 12);
                float xz[24];
                for (int s = 0; s < sides; ++s) {
                    float an = (float)s / (float)sides * 6.2831853f;
                    xz[s * 2] = rv_cos(an) * a[1];
                    xz[s * 2 + 1] = rv_sin(an) * a[1];
                }
                b.prism(xz, sides, 0, a[2]);
            }
        } else if (rv_streq(k, "wedge")) { if (n >= 3) b.wedge(a[0], a[1], a[2]); }
        else if (rv_streq(k, "pyr")) { if (n >= 3) b.pyramid(a[0], a[1], a[2]); }
        else if (rv_streq(k, "gable")) { if (n >= 3) b.gable(a[0], a[1], a[2], 0.0f); }
        else if (rv_streq(k, "plate")) { if (n >= 2) b.box(-a[0] / 2, 0, -a[1] / 2, a[0] / 2, 0.004f, a[1] / 2); }
        else if (rv_streq(k, "use")) {
            char id[48];
            int m = 0;
            while (v[m] && v[m] != ' ' && m < 47) { id[m] = v[m]; ++m; }
            id[m] = 0;
            b.push();
            emit(b, db_rec("model", id), depth + 1);
            b.pop();
        }
    }
    while (b.sp > sp0) b.pop();
    return true;
}

void crate(MB &b)
{
    b.hex(0x7a5a36);
    b.boxc(0.3f, 0.25f, 0.3f);
}

}  // namespace

bool model_emit(MB &b, const char *id)
{
    const Rec *r = db_rec("model", id);
    if (!r) return false;
    b.push();
    emit(b, r, 0);
    b.pop();
    return true;
}

Model *model_get(const char *id)
{
    if (!id || !*id) id = "crate";
    for (int i = 0; i < nmodels; ++i)
        if (rv_streq(models[i].id, id)) return &models[i];
    if (nmodels >= MAXMODELS) return &models[0];
    if (!mb_ok) { mb.init(&g_perm, 12000, 36000); mb_ok = true; }
    Model *m = &models[nmodels++];
    rv_memset(m, 0, sizeof *m);
    m->id = g_perm.dup(id);
    mb.reset();
    mb.detail = 2;
    mb.jitter = 0.0f;
    mb.c = col(0.8f, 0.8f, 0.8f, 1);
    const Rec *r = db_rec("model", id);
    if (r) emit(mb, r, 0); else crate(mb);
    /* bounds before upload */
    V3 lo = v3(1e9f, 1e9f, 1e9f), hi = v3(-1e9f, -1e9f, -1e9f);
    for (int i = 0; i < mb.nv; ++i) {
        const RvVert &q = mb.v[i];
        lo.x = rv_min(lo.x, q.x); lo.y = rv_min(lo.y, q.y); lo.z = rv_min(lo.z, q.z);
        hi.x = rv_max(hi.x, q.x); hi.y = rv_max(hi.y, q.y); hi.z = rv_max(hi.z, q.z);
    }
    if (mb.nv == 0) { lo = v3(-0.1f, 0, -0.1f); hi = v3(0.1f, 0.2f, 0.1f); }
    m->bmin = lo;
    m->bmax = hi;
    m->centre = (lo + hi) * 0.5f;
    m->radius = len(hi - lo) * 0.5f;
    if (m->radius < 0.01f) m->radius = 0.01f;
    mb.finish(&m->g);
    m->built = true;
    return m;
}

void model_icon(const char *id, float x, float y, float size, float yaw, int sw, int sh, float alpha)
{
    Model *m = model_get(id);
    /* a little viewport of its own */
    int px = (int)x, py = (int)y, ps = (int)size;
    if (ps < 4) return;
    plat_viewport(px, sh - py - ps, ps, ps);
    M4 proj = M4::ortho(-1, 1, -1, 1, -10, 10);
    M4 view = M4::identity();
    plat_camera(view.m, proj.m);
    float s = 0.86f / m->radius;
    M4 mm = M4::rot_x(0.42f) * M4::rot_y(yaw) * M4::scale(s, s, s) * M4::translate(-m->centre.x, -m->centre.y, -m->centre.z);
    RvLights L;
    rv_memset(&L, 0, sizeof L);
    L.sky[0] = 0.55f; L.sky[1] = 0.53f; L.sky[2] = 0.50f;
    L.ground[0] = 0.20f; L.ground[1] = 0.18f; L.ground[2] = 0.17f;
    L.sun_dir[0] = -0.45f; L.sun_dir[1] = 0.70f; L.sun_dir[2] = 0.55f;
    L.sun[0] = 0.85f; L.sun[1] = 0.80f; L.sun[2] = 0.70f;
    L.fog_near = 1000; L.fog_far = 2000;
    plat_lights(&L);
    float tint[4] = {1, 1, 1, alpha};
    m->g.draw(&mm, alpha < 1.0f ? RV_BLEND | RV_NOFOG : RV_NOFOG, tint);
    plat_viewport(0, 0, sw, sh);
}

void models_free()
{
    for (int i = 0; i < nmodels; ++i) models[i].g.free();
    nmodels = 0;
}
