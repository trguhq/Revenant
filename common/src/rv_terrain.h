/* Revenant: the island's terrain.
 * GPL-3.0-or-later; see LICENSE.
 */
#ifndef RV_TERRAIN_H
#define RV_TERRAIN_H

#include "rv_base.h"
#include "rv_mesh.h"

enum {
    BIO_SEA, BIO_SAND, BIO_GRASS, BIO_MEADOW, BIO_HEATH, BIO_FOREST, BIO_MARSH,
    BIO_ROCK, BIO_CLIFF, BIO_PATH, BIO_YARD, BIO_MUD, BIO_COUNT
};

/* cell flags */
#define TF_PATH   1
#define TF_SITE   2      /* flattened for a place */
#define TF_NOTREE 4
#define TF_POND   8
#define TF_BLOCK  16     /* not walkable: walls and such */
#define TF_BEACH  32

#define TER_CHUNK 32

typedef struct {
    int n;                 /* grid points a side */
    float cell, half;      /* metres a cell; the grid spans -half..half */
    float radius;          /* rough radius of the island */
    float *h;              /* n*n heights */
    u8 *bio;               /* n*n biome at each point */
    u8 *flag;              /* n*n */
    float hmax;
    float cliff_ang, cliff_w;
    int has_pond;
    float pond_x, pond_z, pond_r, pond_y;
    float stream;          /* unused for now */
    u32 seed;
    /* meshes */
    int nch;               /* chunks a side */
    RvGroup *mesh;         /* nch*nch, fine */
    RvGroup *mesh_far;     /* coarse */
    float *ch_minh, *ch_maxh;
    RvGroup water, pond;
} RvTerrain;

float rv_noise2(float x, float y, u32 seed);         /* -1..1 value noise */
float rv_fbm2(float x, float y, u32 seed, int oct);  /* -1..1 */

void ter_generate(RvTerrain *t, u32 seed, float radius, float hmax);
float ter_h(const RvTerrain *t, float x, float z);   /* bilinear */
V3 ter_normal(const RvTerrain *t, float x, float z);
float ter_slope(const RvTerrain *t, float x, float z);
int ter_bio(const RvTerrain *t, float x, float z);
int ter_flag(const RvTerrain *t, float x, float z);
void ter_set_flag(RvTerrain *t, float x, float z, float r, int flag);
void ter_flatten(RvTerrain *t, float x, float z, float r, float blend, float y, int bio);
void ter_paint(RvTerrain *t, float x, float z, float r, int bio, int flag);
void ter_carve_pond(RvTerrain *t, float x, float z, float r);
float ter_coast_dist(const RvTerrain *t, float x, float z);   /* rough: >0 inland */
int ter_in(const RvTerrain *t, float x, float z);
void ter_build_meshes(RvTerrain *t, int step, int far_step);
u32 ter_bio_color(int bio);

#endif
