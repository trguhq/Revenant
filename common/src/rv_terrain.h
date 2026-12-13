/* Revenant Risen: the island's terrain.
 * GPL-3.0-or-later; see LICENSE.
 */
#ifndef RV_TERRAIN_H
#define RV_TERRAIN_H

#include "rv_base.h"
#include "rv_mesh.h"

enum Biome {
    BIO_SEA, BIO_SAND, BIO_GRASS, BIO_MEADOW, BIO_HEATH, BIO_FOREST, BIO_MARSH,
    BIO_ROCK, BIO_CLIFF, BIO_PATH, BIO_YARD, BIO_MUD, BIO_SHINGLE, BIO_COUNT
};

/* flags at each grid point */
enum {
    TF_PATH = 1,      /* a path: gravel underfoot */
    TF_SITE = 2,      /* flattened for a place */
    TF_NOTREE = 4,
    TF_POND = 8,
    TF_BLOCK = 16,    /* not walkable */
    TF_BEACH = 32
};

float rv_noise2(float x, float y, u32 seed);         /* -1..1 value noise */
float rv_fbm2(float x, float y, u32 seed, int oct);  /* about -1..1 */

enum { TERRAIN_ROUND, TERRAIN_LONG, TERRAIN_TWIN, TERRAIN_BAY, TERRAIN_FORMS };
/* how the land rises inside the coast: one hill in the middle, a spine of
 * high ground, several hills apart, a flat-topped upland, or low and rolling */
enum { RELIEF_DOME, RELIEF_RIDGE, RELIEF_HILLS, RELIEF_PLATEAU, RELIEF_LOW, RELIEF_KINDS };

struct Terrain {
    enum { CHUNK = 32 };
    int n;                 /* grid points a side */
    float cell, half;      /* metres a cell; the grid spans -half..half */
    float radius;          /* rough radius of the island */
    float *h;              /* n*n heights */
    u8 *bio;
    u8 *flag;
    u8 *litter;            /* n*n fallen leaves, 0..255; null if none fell */
    float hmax;
    float cliff_ang, cliff_w;
    int form;              /* the island's shape: TERRAIN_ROUND... */
    float form_ang;        /* which way a long island or a bay lies */
    float wet;             /* -1 bare and stony .. 1 wet and wooded */
    int relief;            /* RELIEF_DOME... */
    bool has_pond;
    float pond_x, pond_z, pond_r, pond_y;
    u32 seed;
    int nch;               /* chunks a side */
    Group *mesh, *mesh_far;
    float *ch_minh, *ch_maxh;
    Group water, pond;

    void generate(u32 seed, float radius, float hmax);
    float height(float x, float z) const;          /* bilinear */
    V3 normal(float x, float z) const;
    float slope(float x, float z) const;           /* 0 flat .. 1 vertical */
    int biome(float x, float z) const;
    int flags(float x, float z) const;
    bool inside(float x, float z) const { return x > -half && x < half && z > -half && z < half; }
    void set_flag(float x, float z, float r, int f);
    void flatten(float x, float z, float r, float blend, float y, int bio);
    void flatten_rect(V3 c, float w, float d, float ang, float blend, float y, int bio);
    void paint(float x, float z, float r, int bio, int f);
    void carve_pond(float x, float z, float r);
    /* leaves fallen in a ring about (x, z), r across, up to amount (0..1);
     * the ground is coloured for them, and for g_season, by build_meshes */
    void drop_leaves(float x, float z, float r, float amount);
    float shore_dist(float x, float z) const;      /* rough distance inland; < 0 at sea */
    void build_meshes(int step, int far_step);
    bool ray(V3 o, V3 d, float maxd, V3 *hit) const;
    int gi(float x) const { return rv_clamp((int)((x + half) / cell + 0.5f), 0, n - 1); }
    float gx(int i) const { return -half + (float)i * cell; }
};

u32 biome_color(int bio);

#endif
