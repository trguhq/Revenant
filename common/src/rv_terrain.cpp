/* Revenant Risen: the island's terrain.
 *
 * The island is a heightfield: a rough disc whose coast is bent by noise,
 * rising to hills, with cliffs along one stretch of coast and beaches
 * elsewhere. Each point has a biome (sand, grass, heath, forest floor,
 * marsh, rock) that sets its color and what grows there. The meshes are
 * square chunks drawn at two levels of detail, with skirts hiding the
 * cracks between them.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_terrain.h"

/* ------------------------------------------------------------------ noise */

static float lattice(int x, int y, u32 seed)
{
    return rv_hashf(rv_hash3((u32)x, (u32)y, seed)) * 2.0f - 1.0f;
}

float rv_noise2(float x, float y, u32 seed)
{
    float fx = rv_floor(x), fy = rv_floor(y);
    int ix = (int)fx, iy = (int)fy;
    float tx = x - fx, ty = y - fy;
    tx = tx * tx * (3.0f - 2.0f * tx);
    ty = ty * ty * (3.0f - 2.0f * ty);
    float a = lattice(ix, iy, seed), b = lattice(ix + 1, iy, seed);
    float c = lattice(ix, iy + 1, seed), d = lattice(ix + 1, iy + 1, seed);
    return rv_lerp(rv_lerp(a, b, tx), rv_lerp(c, d, tx), ty);
}

float rv_fbm2(float x, float y, u32 seed, int oct)
{
    float s = 0, amp = 0.5f, norm_ = 0;
    for (int i = 0; i < oct; ++i) {
        s += amp * rv_noise2(x, y, seed + (u32)i * 1013u);
        norm_ += amp;
        x = x * 2.03f + 17.1f;
        y = y * 2.03f - 9.7f;
        amp *= 0.5f;
    }
    return s / norm_;
}

/* ---------------------------------------------------------------- colours */

u32 biome_color(int b)
{
    static const u32 c[BIO_COUNT] = {
        0x5e6f63,   /* sea floor */
        0xc2b28a,   /* sand */
        0x5b7a3c,   /* grass */
        0x6f8a45,   /* meadow */
        0x6e5a63,   /* heath: heather */
        0x3f5228,   /* forest floor */
        0x4f5b3a,   /* marsh */
        0x687050,   /* stony ground: thin turf over stone */
        0x625e57,   /* cliff */
        0x8f8068,   /* path */
        0x6d6a58,   /* yard: trodden earth and cobbles */
        0x54473a,   /* mud */
        0x8a8378    /* shingle */
    };
    return c[rv_clamp(b, 0, BIO_COUNT - 1)];
}

/* -------------------------------------------------------------- generation */

void Terrain::generate(u32 sd, float rad, float hm)
{
    seed = sd;
    radius = rad;
    hmax = hm;
    n = Terrain::CHUNK * 12 + 1;
    half = rad * 1.5f + 60.0f;
    cell = 2.0f * half / (float)(n - 1);
    nch = (n - 1) / Terrain::CHUNK;
    h = g_world.make<float>(n * n);
    bio = g_world.make<u8>(n * n);
    flag = g_world.make<u8>(n * n);
    litter = 0;
    has_pond = false;

    Rng r;
    r.seed(seed, "terrain");
    cliff_ang = r.f(-RV_PI, RV_PI);
    cliff_w = r.f(0.5f, 1.1f);
    u32 s1 = r.next(), s2 = r.next(), s3 = r.next(), s4 = r.next();
    float peak_x = r.f(-0.3f, 0.3f) * rad, peak_z = r.f(-0.3f, 0.3f) * rad;
    /* the island's shape, and how wet it is */
    {
        int k = r.below(9);
        form = k < 3 ? TERRAIN_ROUND : k < 5 ? TERRAIN_LONG : k < 7 ? TERRAIN_TWIN : TERRAIN_BAY;
    }
    form_ang = r.f(-RV_PI, RV_PI);
    wet = r.f(-1.0f, 1.0f);
    float fc = rv_cos(form_ang), fs = rv_sin(form_ang);
    /* each shape's radius scaled to keep about a round island's land */
    float frad = form == TERRAIN_LONG ? rad * 0.98f : form == TERRAIN_TWIN ? rad * 1.07f : form == TERRAIN_BAY ? rad * 1.07f : rad;
    /* a twin's second hill, and the bay's mouth turned from the cliffs */
    float peak2_x = 0, peak2_z = 0;
    if (form == TERRAIN_TWIN) {
        peak_x = fc * 0.52f * frad; peak_z = fs * 0.52f * frad;
        peak2_x = -fc * 0.66f * frad - fs * 0.08f * frad; peak2_z = -fs * 0.66f * frad + fc * 0.08f * frad;
    }
    if (form == TERRAIN_BAY && rv_fabs(rv_wrap_angle(form_ang - cliff_ang)) < 1.2f) {
        form_ang = rv_wrap_angle(cliff_ang + RV_PI);
        fc = rv_cos(form_ang); fs = rv_sin(form_ang);
    }
    /* how the land rises: a twin keeps its two hills */
    {
        int k = r.below(20);
        relief = k < 3 ? RELIEF_DOME : k < 7 ? RELIEF_RIDGE : k < 12 ? RELIEF_HILLS : k < 16 ? RELIEF_PLATEAU : RELIEF_LOW;
        if (form == TERRAIN_TWIN) relief = RELIEF_DOME;
    }
    /* several hills apart: where they stand, how wide and how high */
    float hx[4], hz[4], hr[4], hh[4];
    int nh = 2 + r.below(3);
    for (int k = 0; k < 4; ++k) {
        float a = r.f(0, RV_TAU), d = r.f(0.15f, 0.62f);
        float u0 = rv_cos(a) * d * (form == TERRAIN_LONG ? 1.3f : 1.0f), v0 = rv_sin(a) * d * (form == TERRAIN_LONG ? 0.6f : 1.0f);
        hx[k] = (u0 * fc - v0 * fs) * frad;
        hz[k] = (u0 * fs + v0 * fc) * frad;
        hr[k] = r.f(0.20f, 0.34f) * frad;
        hh[k] = r.f(0.45f, 0.85f);
    }
    hh[0] = 0.9f;
    /* a spine's line: along a long island, or across a round one */
    float sp_c = form == TERRAIN_LONG ? fc : rv_cos(form_ang + 0.6f), sp_s = form == TERRAIN_LONG ? fs : rv_sin(form_ang + 0.6f);

    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            float x = gx(i), z = gx(j);
            float d = rv_sqrt(x * x + z * z) / rad;
            float ang = rv_atan2(z, x);
            float warp = rv_fbm2(x * 0.0055f, z * 0.0055f, s1, 4);
            float u = x * fc + z * fs, v = -x * fs + z * fc;   /* along and across the shape */
            float shape;
            float wk = 0.30f;
            if (form == TERRAIN_LONG) {
                shape = 1.0f - rv_sqrt((u / 1.42f) * (u / 1.42f) + (v / 0.72f) * (v / 0.72f)) / frad;
            } else if (form == TERRAIN_TWIN) {
                /* two round hills joined by a neck of land */
                float d1 = rv_sqrt((u - 0.52f * frad) * (u - 0.52f * frad) + v * v) / (0.76f * frad);
                float d2 = rv_sqrt((u + 0.66f * frad) * (u + 0.66f * frad) + (v - 0.08f * frad) * (v - 0.08f * frad)) / (0.58f * frad);
                shape = 1.0f - rv_min(d1, d2);
                if (u > -0.66f * frad && u < 0.52f * frad) {
                    float neck = 0.30f - rv_fabs(v - 0.04f * frad) / frad * 1.05f;
                    if (neck > shape) shape = neck;
                    float m = u < 0 ? -u / (0.66f * frad) : u / (0.52f * frad);
                    wk = 0.34f * (0.4f + 0.6f * m);
                } else {
                    wk = 0.34f;
                }
            } else if (form == TERRAIN_BAY) {
                /* a round island with a deep bay bitten from one side */
                float dd = rv_sqrt(x * x + z * z) / frad;
                float bx = x - fc * 0.98f * frad, bz = z - fs * 0.98f * frad;
                float bay = (rv_sqrt(bx * bx + bz * bz) / frad - 0.48f) * 1.4f;
                shape = rv_min(1.0f - dd, bay);
            } else {
                shape = 1.0f - d;
            }
            float coast = shape + wk * warp + 0.06f * rv_fbm2(x * 0.03f, z * 0.03f, s2, 2);
            float da = rv_fabs(rv_wrap_angle(ang - cliff_ang)) / cliff_w;
            float cliffy = da < 1.0f ? rv_smooth(1.0f - da) : 0.0f;
            float y;
            if (coast > 0) {
                float hills = rv_fbm2(x * 0.010f, z * 0.010f, s2, 5) * 0.5f + 0.5f;
                float ridge = 1.0f - rv_fabs(rv_fbm2(x * 0.007f, z * 0.007f, s3, 3));
                float pd = rv_sqrt((x - peak_x) * (x - peak_x) + (z - peak_z) * (z - peak_z)) / rad;
                float peak = rv_smooth(1.0f - pd * 1.3f);
                if (form == TERRAIN_TWIN) {
                    float pd2 = rv_sqrt((x - peak2_x) * (x - peak2_x) + (z - peak2_z) * (z - peak2_z)) / rad;
                    peak = rv_max(peak * 1.1f, rv_smooth(1.0f - pd2 * 1.6f) * 0.8f);
                }
                float g = rv_min(coast, 1.0f);
                /* away from the dome, the land climbs from the shore over
                 * its first fifth and then goes its own way */
                float rise = rv_smooth(rv_min(g / 0.22f, 1.0f));
                float f;
                if (relief == RELIEF_RIDGE) {
                    float across = rv_fabs(-x * sp_s + z * sp_c + 0.05f * frad * warp) / frad;
                    float along = x * sp_c + z * sp_s;
                    float spine = rv_smooth(rv_clampf(1.0f - across / 0.36f, 0, 1));
                    float saddle = 0.62f + 0.38f * rv_fbm2(along * 0.011f, 3.7f, s3 + 11u, 2);
                    f = rise * (0.16f + 0.30f * hills) + spine * saddle * rv_smooth(rv_min(g / 0.3f, 1.0f)) * 0.78f;
                } else if (relief == RELIEF_HILLS) {
                    float top = 0;
                    for (int k = 0; k < nh; ++k) {
                        float dd = rv_sqrt((x - hx[k]) * (x - hx[k]) + (z - hz[k]) * (z - hz[k])) / hr[k];
                        top = rv_max(top, rv_smooth(rv_clampf(1.0f - dd, 0, 1)) * hh[k]);
                    }
                    f = rise * (0.14f + 0.30f * hills + top * 0.78f);
                } else if (relief == RELIEF_PLATEAU) {
                    /* an upland with a flattish top and a steeper edge */
                    float up = rv_smooth(rv_clampf((g - 0.14f) / 0.20f, 0, 1));
                    f = rise * 0.10f + up * (0.58f + 0.18f * hills + 0.08f * ridge * ridge) + peak * 0.12f;
                } else if (relief == RELIEF_LOW) {
                    f = rise * (0.12f + 0.42f * hills * hills + 0.16f * ridge * ridge) + peak * 0.22f;
                } else {
                    f = rv_pow(g, 1.25f) * (0.35f + 0.45f * hills + 0.25f * ridge * ridge) + peak * 0.35f;
                }
                float base = f * hm;
                float cl = cliffy * hm * 0.32f * rv_smooth(g / 0.03f);
                y = base * (1.0f - cliffy * 0.4f) + cl + 0.4f;
                y += 0.6f * rv_noise2(x * 0.15f, z * 0.15f, s4);
            } else {
                y = coast * (60.0f + 140.0f * cliffy) - 0.5f;
                if (y < -28.0f) y = -28.0f;
            }
            h[j * n + i] = y;
        }

    /* biomes */
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            int k = j * n + i;
            float x = gx(i), z = gx(j), y = h[k];
            float sl = slope(x, z);
            float moist = rv_fbm2(x * 0.012f + 40.0f, z * 0.012f, s3 + 7u, 3) + wet * 0.22f;
            float sh = rv_fbm2(x * 0.05f, z * 0.05f, s4 + 3u, 2);
            /* stony ground comes in patches wherever the soil is thin and
             * dry, low or high, not on the hills alone */
            float stony = rv_fbm2(x * 0.022f + 17.0f, z * 0.022f - 9.0f, s4 + 11u, 2);
            int b;
            if (y < -0.2f) b = BIO_SEA;
            else if (y < 1.1f) b = sh > 0.25f ? BIO_SHINGLE : BIO_SAND;
            else if (sl > 0.62f) b = BIO_CLIFF;
            /* a steep bank: bracken and heather, or rough turf */
            else if (sl > 0.48f) b = moist > -0.1f ? BIO_HEATH : BIO_GRASS;
            else if (y > 3.0f && stony > 0.4f && moist < 0.1f) b = BIO_ROCK;
            /* the tops: a wooded crown, heather, or open turf */
            else if (y > hm * 0.72f) b = moist > 0.18f ? BIO_FOREST : moist > -0.22f ? BIO_HEATH : BIO_MEADOW;
            else if (y < 6.0f && moist > 0.28f) b = BIO_MARSH;
            else if (moist > 0.12f) b = BIO_FOREST;
            else if (y > hm * 0.42f) b = BIO_HEATH;
            else b = moist < -0.25f ? BIO_MEADOW : BIO_GRASS;
            bio[k] = (u8)b;
            if (b == BIO_SAND || b == BIO_SHINGLE) flag[k] |= TF_BEACH;
            if (b == BIO_CLIFF || b == BIO_SEA) flag[k] |= TF_NOTREE;
        }
}

float Terrain::height(float x, float z) const
{
    float fx = (x + half) / cell, fz = (z + half) / cell;
    if (fx < 0) fx = 0;
    if (fz < 0) fz = 0;
    if (fx > (float)(n - 1) - 0.001f) fx = (float)(n - 1) - 0.001f;
    if (fz > (float)(n - 1) - 0.001f) fz = (float)(n - 1) - 0.001f;
    int i = (int)fx, j = (int)fz;
    float tx = fx - (float)i, tz = fz - (float)j;
    const float *p = h + j * n + i;
    /* the triangle each grid square is drawn as: split along i+1,j - i,j+1 */
    if (tx + tz <= 1.0f) return p[0] + (p[1] - p[0]) * tx + (p[n] - p[0]) * tz;
    return p[n + 1] + (p[n] - p[n + 1]) * (1.0f - tx) + (p[1] - p[n + 1]) * (1.0f - tz);
}

V3 Terrain::normal(float x, float z) const
{
    float e = cell;
    float hx = height(x + e, z) - height(x - e, z);
    float hz = height(x, z + e) - height(x, z - e);
    return norm(v3(-hx, 2.0f * e, -hz));
}

float Terrain::slope(float x, float z) const
{
    V3 nn = normal(x, z);
    return 1.0f - nn.y;
}

int Terrain::biome(float x, float z) const { return bio[gi(z) * n + gi(x)]; }
int Terrain::flags(float x, float z) const { return flag[gi(z) * n + gi(x)]; }

void Terrain::set_flag(float x, float z, float r, int f)
{
    int i0 = gi(x - r), i1 = gi(x + r), j0 = gi(z - r), j1 = gi(z + r);
    for (int j = j0; j <= j1; ++j)
        for (int i = i0; i <= i1; ++i) {
            float dx = gx(i) - x, dz = gx(j) - z;
            if (dx * dx + dz * dz <= r * r) flag[j * n + i] |= (u8)f;
        }
}

void Terrain::paint(float x, float z, float r, int b, int f)
{
    int i0 = gi(x - r), i1 = gi(x + r), j0 = gi(z - r), j1 = gi(z + r);
    for (int j = j0; j <= j1; ++j)
        for (int i = i0; i <= i1; ++i) {
            float dx = gx(i) - x, dz = gx(j) - z;
            if (dx * dx + dz * dz <= r * r) {
                if (b >= 0 && h[j * n + i] > -0.2f) bio[j * n + i] = (u8)b;
                flag[j * n + i] |= (u8)f;
            }
        }
}

void Terrain::flatten(float x, float z, float r, float blend, float y, int b)
{
    float R = r + blend;
    int i0 = gi(x - R), i1 = gi(x + R), j0 = gi(z - R), j1 = gi(z + R);
    for (int j = j0; j <= j1; ++j)
        for (int i = i0; i <= i1; ++i) {
            float dx = gx(i) - x, dz = gx(j) - z, d = rv_sqrt(dx * dx + dz * dz);
            if (d > R) continue;
            int k = j * n + i;
            float t = d <= r ? 0.0f : rv_smooth((d - r) / blend);
            h[k] = rv_lerp(y, h[k], t);
            if (d <= r) {
                flag[k] |= TF_SITE | TF_NOTREE;
                if (b >= 0) bio[k] = (u8)b;
            }
        }
}

void Terrain::flatten_rect(V3 c, float w, float d, float ang, float blend, float y, int b)
{
    float R = rv_sqrt(w * w + d * d) * 0.5f + blend;
    float cs = rv_cos(ang), sn = rv_sin(ang);
    int i0 = gi(c.x - R), i1 = gi(c.x + R), j0 = gi(c.z - R), j1 = gi(c.z + R);
    for (int j = j0; j <= j1; ++j)
        for (int i = i0; i <= i1; ++i) {
            float dx = gx(i) - c.x, dz = gx(j) - c.z;
            float lx = dx * cs - dz * sn, lz = dx * sn + dz * cs;
            float e = rv_max(rv_fabs(lx) - w * 0.5f, rv_fabs(lz) - d * 0.5f);
            if (e > blend) continue;
            int k = j * n + i;
            float t = e <= 0 ? 0.0f : rv_smooth(e / blend);
            h[k] = rv_lerp(y, h[k], t);
            if (e <= 0) {
                flag[k] |= TF_SITE | TF_NOTREE;
                if (b >= 0) bio[k] = (u8)b;
            }
        }
}

void Terrain::carve_pond(float x, float z, float r)
{
    float y0 = height(x, z);
    has_pond = true;
    pond_x = x; pond_z = z; pond_r = r;
    pond_y = y0 - 0.35f;
    float R = r * 1.6f;
    int i0 = gi(x - R), i1 = gi(x + R), j0 = gi(z - R), j1 = gi(z + R);
    for (int j = j0; j <= j1; ++j)
        for (int i = i0; i <= i1; ++i) {
            float dx = gx(i) - x, dz = gx(j) - z, d = rv_sqrt(dx * dx + dz * dz);
            int k = j * n + i;
            float wob = 1.0f + 0.15f * rv_noise2(gx(i) * 0.15f, gx(j) * 0.15f, seed + 99u);
            float rr = r * wob;
            if (d < rr) {
                float t = d / rr;
                h[k] = pond_y - 0.2f - 2.2f * (1.0f - t * t);
                bio[k] = BIO_MUD;
                flag[k] |= TF_POND | TF_NOTREE;
            } else if (d < R) {
                float t = rv_smooth((d - rr) / (R - rr));
                h[k] = rv_lerp(y0, h[k], t);
                if (d < rr + 2.5f) { bio[k] = BIO_MARSH; flag[k] |= TF_NOTREE; }
            }
        }
}

void Terrain::drop_leaves(float x, float z, float r, float amount)
{
    if (!litter) litter = g_world.make<u8>(n * n);   /* zeroed */
    int i0 = gi(x - r), i1 = gi(x + r), j0 = gi(z - r), j1 = gi(z + r);
    for (int j = j0; j <= j1; ++j)
        for (int i = i0; i <= i1; ++i) {
            float dx = gx(i) - x, dz = gx(j) - z;
            float d = rv_sqrt(dx * dx + dz * dz) / r;
            if (d >= 1.0f) continue;
            /* thickest under the crown's edge, thinning out beyond it */
            float a = amount * (1.0f - rv_smooth((d - 0.45f) / 0.55f));
            int k = j * n + i, v = litter[k] + (int)(a * 255.0f);
            litter[k] = (u8)(v > 255 ? 255 : v);
        }
}

float Terrain::shore_dist(float x, float z) const
{
    /* walk outward in 16 directions until the sea: the nearest is the answer */
    if (height(x, z) < 0) return -1.0f;
    float best = 1e9f;
    for (int a = 0; a < 16; ++a) {
        float an = RV_TAU * (float)a / 16.0f, dx = rv_cos(an), dz = rv_sin(an);
        for (float d = 4.0f; d < best && d < half; d += 4.0f)
            if (height(x + dx * d, z + dz * d) < 0) { if (d < best) best = d; break; }
    }
    return best;
}

bool Terrain::ray(V3 o, V3 d, float maxd, V3 *hit) const
{
    float step = cell * 0.5f, prev = 0;
    for (float t = 0; t < maxd; t += step) {
        V3 p = o + d * t;
        if (!inside(p.x, p.z)) return false;
        if (p.y <= height(p.x, p.z)) {
            float lo = prev, hi = t;
            for (int k = 0; k < 10; ++k) {
                float mid = (lo + hi) * 0.5f;
                V3 q = o + d * mid;
                if (q.y <= height(q.x, q.z)) hi = mid; else lo = mid;
            }
            *hit = o + d * hi;
            return true;
        }
        prev = t;
    }
    return false;
}

/* ------------------------------------------------------------------ meshes */

/* the ground in g_season: fresh green in spring, yellowing in summer and
 * the meadows going to hay, tawny in autumn with leaves fallen under the
 * trees, dun in winter, and then snow lying, or a hoar frost, on whatever
 * faces the sky above the tide */
static Col season_ground(const Terrain &t, int k, Col c, float x, float y, float z)
{
    int b = t.bio[k];
    float v = rv_noise2(x * 0.07f, z * 0.07f, t.seed + 41u) * 0.5f + 0.5f;   /* broad patches, 0..1 */
    bool turf = b == BIO_GRASS || b == BIO_MEADOW || b == BIO_FOREST || b == BIO_MARSH || b == BIO_ROCK || b == BIO_HEATH;
    switch (g_season) {
    case SEASON_SPRING:
        if (b == BIO_GRASS || b == BIO_MEADOW) c = colmix(c, hexcol(0x72a040), 0.3f + 0.1f * v);
        else if (b == BIO_FOREST) c = colmix(c, hexcol(0x4c6c2c), 0.3f);
        else if (b == BIO_MARSH || b == BIO_ROCK) c = colmix(c, hexcol(0x62803e), 0.25f);
        break;
    case SEASON_SUMMER:
        if (b == BIO_GRASS) c = colmix(c, hexcol(0x7c8a3c), 0.22f + 0.18f * v);
        else if (b == BIO_MEADOW) c = colmix(c, hexcol(0x9c9650), 0.25f + 0.25f * v);    /* going to hay */
        else if (b == BIO_ROCK) c = colmix(c, hexcol(0x807c52), 0.25f);
        break;
    case SEASON_AUTUMN:
        if (b == BIO_GRASS) c = colmix(c, hexcol(0x7c7444), 0.3f + 0.2f * v);
        else if (b == BIO_MEADOW) c = colmix(c, hexcol(0x8c7a48), 0.38f + 0.2f * v);
        else if (b == BIO_FOREST) c = colmix(c, hexcol(0x684828), 0.45f);
        else if (b == BIO_ROCK) c = colmix(c, hexcol(0x7a6c4a), 0.3f);
        else if (b == BIO_HEATH) c = colmix(c, hexcol(0x704c38), 0.3f);      /* bracken turning */
        else if (b == BIO_MARSH) c = colmix(c, hexcol(0x6c6440), 0.35f);
        break;
    case SEASON_WINTER:
        if (turf) c = colmix(c, hexcol(0x6c6a52), 0.55f);                   /* dead grass */
        if (b == BIO_FOREST) c = colmix(c, hexcol(0x4c4032), 0.35f);
        else if (b == BIO_HEATH) c = colmix(c, hexcol(0x5c4844), 0.3f);
        break;
    default: break;
    }
    if (t.litter && t.litter[k]) {
        float a = (float)t.litter[k] / 255.0f;
        float w = rv_noise2(x * 0.9f, z * 0.9f, t.seed + 43u) * 0.5f + 0.5f;
        Col lc = g_season == SEASON_WINTER ? hexcol(0x5a4632)
               : colmix(colmix(hexcol(0x9c5624), hexcol(0xb08a30), w), hexcol(0x7a4a26), v * 0.5f);
        c = colmix(c, lc, rv_min(a, 1.0f) * 0.8f);
    }
    if (g_season == SEASON_WINTER && b != BIO_SEA) {
        V3 nn = t.normal(x, z);
        float up = rv_smooth((nn.y - 0.62f) / 0.3f);
        float tide = rv_smooth((y - 0.5f) / 1.6f);
        float s, w = rv_noise2(x * 0.5f, z * 0.5f, t.seed + 47u) * 0.5f + 0.5f;
        Col sc;
        if (g_snow >= 0.5f) {
            float high = 0.85f + 0.3f * rv_clampf(y / (t.hmax + 0.01f), 0, 1);
            s = rv_clampf(g_snow * high * (0.85f + 0.15f * w), 0, 0.96f);
            sc = colmix(hexcol(0xe6eaf0), hexcol(0xd2dae6), v * 0.6f);
        } else {
            s = 0.3f + 0.25f * v + 0.15f * w + g_snow * 0.3f;               /* hoar frost */
            sc = hexcol(0xd0d6de);
        }
        s *= up * tide;
        if ((t.flag[k] & TF_PATH) || b == BIO_PATH || b == BIO_YARD || b == BIO_MUD) {
            s *= 0.5f;                                                    /* trodden to slush */
            sc = colmix(sc, hexcol(0x8a8a88), 0.35f);
        }
        c = colmix(c, sc, s);
    }
    return c;
}

static Col point_color(const Terrain &t, int i, int j)
{
    int k = j * t.n + i;
    float x = t.gx(i), z = t.gx(j), y = t.h[k];
    Col c = hexcol(biome_color(t.bio[k]));
    float nz = rv_noise2(x * 0.11f, z * 0.11f, t.seed + 5u) * 0.10f + rv_noise2(x * 0.6f, z * 0.6f, t.seed + 6u) * 0.05f;
    c = colscale(c, 1.0f + nz);
    if (t.bio[k] == BIO_SAND && y < 0.45f) c = colscale(c, 0.78f);              /* wet sand */
    if (t.bio[k] == BIO_SEA) c = colmix(c, hexcol(0x2c4a50), rv_clampf(-y / 14.0f, 0, 1));
    if (t.flag[k] & TF_PATH) c = colmix(c, hexcol(biome_color(BIO_PATH)), 0.85f);
    return season_ground(t, k, c, x, y, z);
}

static void build_chunk(Terrain &t, int cx, int cz, int step, Group *g)
{
    MB b;
    u32 mk = g_frame.mark();
    int cells = Terrain::CHUNK / step;
    int verts = (cells + 1) * (cells + 1) + 4 * (cells + 1) * 2;
    b.init(&g_frame, verts, cells * cells * 6 + 4 * cells * 6);
    int i0 = cx * Terrain::CHUNK, j0 = cz * Terrain::CHUNK;
    int base = b.nv;
    for (int j = 0; j <= cells; ++j)
        for (int i = 0; i <= cells; ++i) {
            int gi_ = i0 + i * step, gj = j0 + j * step;
            V3 p = v3(t.gx(gi_), t.h[gj * t.n + gi_], t.gx(gj));
            b.vert(p, t.normal(p.x, p.z), point_color(t, gi_, gj));
        }
    for (int j = 0; j < cells; ++j)
        for (int i = 0; i < cells; ++i) {
            int k = base + j * (cells + 1) + i;
            b.tri(k, k + cells + 1, k + 1);
            b.tri(k + 1, k + cells + 1, k + cells + 2);
        }
    /* skirts: a strip hanging below each edge, so a neighbour drawn at
     * another level of detail shows no gap */
    for (int side = 0; side < 4; ++side) {
        int sb = b.nv;
        for (int s = 0; s <= cells; ++s) {
            int i = 0, j = 0;
            if (side == 0) { i = s; j = 0; }
            else if (side == 1) { i = cells; j = s; }
            else if (side == 2) { i = cells - s; j = cells; }
            else { i = 0; j = cells - s; }
            int gi_ = i0 + i * step, gj = j0 + j * step;
            V3 p = v3(t.gx(gi_), t.h[gj * t.n + gi_], t.gx(gj));
            Col c = point_color(t, gi_, gj);
            V3 nn = t.normal(p.x, p.z);
            b.vert(p, nn, c);
            b.vert(p - v3(0, 2.5f * (float)step, 0), nn, colscale(c, 0.7f));
        }
        for (int s = 0; s < cells; ++s) {
            int k = sb + s * 2;
            b.tri(k, k + 1, k + 3);
            b.tri(k, k + 3, k + 2);
        }
    }
    b.finish(g);
    g_frame.release(mk);
}

void Terrain::build_meshes(int step, int far_step)
{
    mesh = g_world.make<Group>(nch * nch);
    mesh_far = g_world.make<Group>(nch * nch);
    ch_minh = g_world.make<float>(nch * nch);
    ch_maxh = g_world.make<float>(nch * nch);
    for (int cz = 0; cz < nch; ++cz)
        for (int cx = 0; cx < nch; ++cx) {
            int k = cz * nch + cx;
            float lo = 1e9f, hi = -1e9f;
            for (int j = 0; j <= CHUNK; ++j)
                for (int i = 0; i <= CHUNK; ++i) {
                    float y = h[(cz * CHUNK + j) * n + cx * CHUNK + i];
                    if (y < lo) lo = y;
                    if (y > hi) hi = y;
                }
            ch_minh[k] = lo;
            ch_maxh[k] = hi;
            build_chunk(*this, cx, cz, step, &mesh[k]);
            if (far_step != step) build_chunk(*this, cx, cz, far_step, &mesh_far[k]);
            else mesh_far[k] = mesh[k];
        }

    /* the sea: rings around the island, fine near it so fog falls evenly */
    {
        MB b;
        u32 mk = g_frame.mark();
        const int segs = 48, rings = 18;
        b.init(&g_frame, (segs + 1) * (rings + 1), segs * rings * 6);
        for (int r = 0; r <= rings; ++r) {
            float rr = (float)r / (float)rings;
            float R = 40.0f + rr * rr * 2600.0f;
            /* clear over the shallows, opaque beyond the end of the sea floor */
            float al = rv_lerp(0.70f, 1.0f, rv_smooth((R - half * 0.75f) / (half * 0.25f)));
            Col c = colmix(hexcol(0x2f5560, al), hexcol(0x223f48, al), rv_smooth(R / (half * 1.5f)));
            /* a leaden winter sea, a little grey in autumn */
            if (g_season == SEASON_WINTER) c = colmix(c, hexcol(0x46525a, al), 0.3f);
            else if (g_season == SEASON_AUTUMN) c = colmix(c, hexcol(0x3e4a50, al), 0.12f);
            for (int s = 0; s <= segs; ++s) {
                float an = RV_TAU * (float)s / (float)segs;
                b.vert(v3(rv_cos(an) * R, 0, rv_sin(an) * R), v3(0, 1, 0), c);
            }
        }
        for (int r = 0; r < rings; ++r)
            for (int s = 0; s < segs; ++s) {
                int k = r * (segs + 1) + s;
                b.tri(k, k + 1, k + segs + 1);
                b.tri(k + 1, k + segs + 2, k + segs + 1);
            }
        /* the middle */
        Col mid = hexcol(0x2f5560, 0.7f);
        if (g_season == SEASON_WINTER) mid = colmix(mid, hexcol(0x46525a, 0.7f), 0.3f);
        else if (g_season == SEASON_AUTUMN) mid = colmix(mid, hexcol(0x3e4a50, 0.7f), 0.12f);
        int c = b.vert(v3(0, 0, 0), v3(0, 1, 0), mid);
        for (int s = 0; s < segs; ++s) b.tri(c, s + 1, s);
        b.finish(&water);
        g_frame.release(mk);
    }
    if (has_pond) {
        MB b;
        u32 mk = g_frame.mark();
        b.init(&g_frame, 64, 200);
        /* frozen over in winter, green with weed in summer, dark with
         * fallen leaves in autumn */
        Col pc = hexcol(0x2b4034, 0.8f);
        if (g_season == SEASON_WINTER) pc = g_snow >= 0.5f ? hexcol(0xbcc8d0, 0.95f) : hexcol(0x8a9ca6, 0.9f);
        else if (g_season == SEASON_SUMMER) pc = hexcol(0x34482c, 0.82f);
        else if (g_season == SEASON_AUTUMN) pc = hexcol(0x2e3a2c, 0.82f);
        b.color(pc);
        b.translate(pond_x, pond_y, pond_z);
        b.disk(pond_r * 1.15f, 24);
        b.finish(&pond);
        g_frame.release(mk);
    }
}
