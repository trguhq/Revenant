/* Revenant Risen: what the game core asks of the platform it runs on.
 * The WebGL build implements these in JavaScript (web/revenant.js); a later
 * XGL build implements them in C with Sun XGL, /dev/audio and X11.
 *
 * Drawing is deliberately simple and close to what XGL offers: triangles
 * with a color, normal and "exposure" at each corner, no textures; lighting
 * with an ambient term, one directional light and up to four positional
 * lights with attenuation; linear fog (XGL's depth cueing); alpha blending
 * for glass, water and ghosts.
 * GPL-3.0-or-later; see LICENSE.
 */
#ifndef RV_PLAT_H
#define RV_PLAT_H

#include "rv_base.h"

/* One corner of a triangle: 20 bytes. */
typedef struct {
    float x, y, z;
    u8 r, g, b, a;          /* albedo, or the final color when drawn unlit */
    s8 nx, ny, nz;          /* normal, scaled to 127 */
    u8 e;                   /* exposure to sky and sun, 255 outdoors, low indoors */
} RvVert;

/* draw flags */
#define RV_UNLIT    1       /* vertex color as is, no lights */
#define RV_BLEND    2       /* alpha blended, no depth write */
#define RV_NODEPTH  4       /* no depth test */
#define RV_TWOSIDED 8       /* no back-face culling */
#define RV_NOFOG    16
#define RV_ADDITIVE 32      /* blended by adding: glows, mist */
#define RV_NOCOLOR  64      /* depth only: writes no colour (a mirror's glass, marking its place) */

#define RV_MAX_POINT_LIGHTS 4

typedef struct {
    float sky[3];           /* ambient from above */
    float ground[3];        /* ambient from below */
    float sun_dir[3];       /* toward the sun or moon */
    float sun[3];           /* its color */
    int npoint;
    float ppos[RV_MAX_POINT_LIGHTS][3];
    float pcol[RV_MAX_POINT_LIGHTS][3];
    float prange[RV_MAX_POINT_LIGHTS];
    float fog[3];
    float fog_near, fog_far;
} RvLights;

#ifdef __cplusplus
extern "C" {
#endif

/* ---- memory and diagnostics ---- */
void *plat_pages(u32 bytes);                  /* a large zeroed block, never freed */
void plat_log(const char *msg);
void plat_fatal(const char *msg);

/* ---- drawing ---- */
int plat_mesh_create(const RvVert *v, int nv, const u16 *idx, int ni);
void plat_mesh_free(int mesh);
void plat_frame_begin(void);
void plat_viewport(int x, int y, int w, int h);   /* pixels from the bottom left */
/* draw (and clear) only inside this rectangle, in pixels from the bottom
 * left; w <= 0 for the whole viewport again */
void plat_scissor(int x, int y, int w, int h);
/* 1 while drawing the world seen in a mirror, where every face turns about:
 * the faces that count as front are then the clockwise ones */
void plat_winding(int cw);
void plat_clear(float r, float g, float b, int color, int depth);
void plat_camera(const float *view, const float *proj);
void plat_lights(const RvLights *lights);
void plat_draw(int mesh, const float *model, int flags, const float *tint);
void plat_draw_dyn(const RvVert *v, int nv, const u16 *idx, int ni, int flags);
void plat_frame_end(void);

/* ---- storage ----
 * Slots 0..9 are kept by the platform (browser storage, or files in the
 * user's directory). plat_export offers the data as a file to keep;
 * plat_import asks for one, and the platform later calls rv_import(). */
int plat_store_write(const char *key, const u8 *data, u32 len);
int plat_store_read(const char *key, u8 *buf, u32 cap);    /* length or -1 */
void plat_store_delete(const char *key);
void plat_store_clear(void);                               /* forget all the game keeps */
void plat_export(const char *filename, const u8 *data, u32 len);
void plat_import(void);

/* ---- misc ---- */
u32 plat_entropy(void);                       /* for a fresh random seed */
void plat_open_url(const char *url);
void plat_quit(void);
void plat_render_scale(float s);                /* draw at this share of the window's pixels */

#ifdef __cplusplus
}
#endif

#endif
