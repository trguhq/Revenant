/* Revenant: building meshes from basic shapes.
 * GPL-3.0-or-later; see LICENSE.
 */
#ifndef RV_MESH_H
#define RV_MESH_H

#include "rv_base.h"
#include "rv_plat.h"

#define MB_MAXV 65000
#define MB_STACK 16

typedef struct {
    RvVert *v;
    u16 *idx;
    int nv, ni, capv, capi;
    RvArena *a;
    float m[16];
    float stack[MB_STACK][16];
    int sp;
    float col[4];
    u8 expo;
    float jitter;          /* random brightness per face, 0..0.2 */
    u32 jseed;
    int detail;            /* 0 coarse .. 3 fine: segments of round things */
    int handles[32];       /* meshes already uploaded when this one filled */
    int nh;
    int dyn, dyn_flags;    /* a per-frame builder: when full it draws and starts again */
} RvMB;

/* What one built model became: one or more uploaded meshes. */
typedef struct { short h[6]; short n; } RvGroup;
void rv_group_draw(const RvGroup *g, const float *model, int flags, const float *tint);
void rv_group_free(RvGroup *g);

void mb_init(RvMB *b, RvArena *a, int capv, int capi);
void mb_reset(RvMB *b);
void mb_color(RvMB *b, float r, float g, float bl);
void mb_hex(RvMB *b, u32 rgb);
void mb_alpha(RvMB *b, float a);
void mb_expo(RvMB *b, float e);
u32 mb_hex_scale(u32 rgb, float s);
u32 mb_hex_mix(u32 a, u32 b, float t);

void mb_push(RvMB *b);
void mb_pop(RvMB *b);
void mb_identity(RvMB *b);
void mb_translate(RvMB *b, float x, float y, float z);
void mb_rotate_x(RvMB *b, float a);
void mb_rotate_y(RvMB *b, float a);
void mb_rotate_z(RvMB *b, float a);
void mb_scale(RvMB *b, float x, float y, float z);
void mb_mul(RvMB *b, const float *m);

void mb_reserve(RvMB *b, int nv, int ni);
int mb_vert(RvMB *b, V3 p, V3 n);
int mb_vert_c(RvMB *b, V3 p, V3 n, const float *col);
void mb_tri(RvMB *b, int i0, int i1, int i2);
/* flat triangle and quad (counter-clockwise seen from the front) */
void mb_ftri(RvMB *b, V3 a, V3 c, V3 d);
void mb_fquad(RvMB *b, V3 a, V3 c, V3 d, V3 e);

/* shapes, in the current transform */
void mb_box(RvMB *b, float x0, float y0, float z0, float x1, float y1, float z1);
void mb_box_open(RvMB *b, float x0, float y0, float z0, float x1, float y1, float z1, int faces);
void mb_cyl(RvMB *b, float r0, float r1, float h, int segs, int caps, int smooth);
void mb_sphere(RvMB *b, float r, int segs, int rings, int smooth);
void mb_ellipsoid(RvMB *b, float rx, float ry, float rz, int segs, int rings);
void mb_disk(RvMB *b, float r, int segs);
void mb_lathe(RvMB *b, const float *prof, int np, int segs, int smooth);
void mb_prism(RvMB *b, const float *xz, int n, float y0, float y1, int caps);
void mb_torus(RvMB *b, float R, float r, int segs, int sides);
void mb_gable(RvMB *b, float w, float d, float h, float over);   /* roof over x -w/2..w/2, z -d/2..d/2 */
void mb_hip(RvMB *b, float w, float d, float h, float over);
void mb_pyramid(RvMB *b, float w, float d, float h);
void mb_wedge(RvMB *b, float w, float d, float h);

int mb_segs(RvMB *b, int base);   /* segments scaled by detail */

/* upload what has been built into g (which may then hold several meshes) */
void mb_finish(RvMB *b, RvGroup *g);
/* a per-frame builder: everything added is drawn with flags by mb_dyn_end */
void mb_dyn_begin(RvMB *b, int flags);
void mb_dyn_end(RvMB *b);

#endif
