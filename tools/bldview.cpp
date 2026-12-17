/* Revenant Risen: a headless viewer for the building generator. It makes a
 * small island holding the places asked for, with the game's own code,
 * rasterizes each building in software from the front and the back (and,
 * with -i, from above with its roofs off), and writes a PNG contact sheet.
 * It counts the triangles of the shell, the ornament and the furnishings,
 * and looks for gaps: from points inside each roofed room it casts rays
 * outward in every direction, and any ray that meets no wall, roof, pane,
 * door or floor on its way out is a hole in the building.
 *
 *   tools/bldview [options] out.png place [place ...]
 *
 *   -dN   detail level 0..4 (0 the Sun ZX, 4 the Elite3D)        default 2
 *   -a    an American island       -e   a European one (the default)
 *   -rID  a region by its id (regions.txt), which also sets the continent
 *   -sN   the seed (default 1); -nN  N seeds of each place, side by side
 *   -cN   cells of N pixels (default 420)
 *   -i    a third cell: from above, roofs and upper storey off
 *   -wN   winter snow 0..1 on upward faces
 *   -g    only the gap check and the counts, no picture ("-" for out.png)
 *
 * Run from the repository root (it reads common/data/manifest.txt).
 * GPL-3.0-or-later; see LICENSE.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../common/src/rv_base.h"
#include "../common/src/rv_data.h"
#include "../common/src/rv_world.h"
#include "../common/src/rv_story.h"
#include "../common/src/rv_game.h"
#include "../common/src/rv_sky.h"

/* ---- the platform, captured ---- */

struct HostMesh { RvVert *v; int nv; u16 *idx; int ni; bool live; };
enum { MAX_HOST = 1 << 16 };
static HostMesh meshes[MAX_HOST];
static int nmeshes;

extern "C" {
void *plat_pages(u32 bytes) { return calloc(1, bytes); }
void plat_log(const char *m) { if (getenv("RV_LOG")) fprintf(stderr, "%s\n", m); }
void plat_fatal(const char *m) { fprintf(stderr, "fatal: %s\n", m); exit(1); }
int plat_mesh_create(const RvVert *v, int nv, const u16 *idx, int ni)
{
    if (nmeshes >= MAX_HOST) { fprintf(stderr, "too many meshes\n"); exit(1); }
    HostMesh &h = meshes[nmeshes];
    h.v = (RvVert *)malloc(sizeof(RvVert) * (nv ? nv : 1)); memcpy(h.v, v, sizeof(RvVert) * nv);
    h.idx = (u16 *)malloc(2 * (ni ? ni : 1)); memcpy(h.idx, idx, 2 * ni);
    h.nv = nv; h.ni = ni; h.live = true;
    return nmeshes++;
}
void plat_mesh_free(int m)
{
    if (m < 0 || m >= nmeshes || !meshes[m].live) return;
    free(meshes[m].v); free(meshes[m].idx);
    meshes[m].v = 0; meshes[m].idx = 0; meshes[m].nv = meshes[m].ni = 0;
    meshes[m].live = false;
}
void plat_frame_begin(void) {}
void plat_viewport(int, int, int, int) {}
void plat_scissor(int, int, int, int) {}
void plat_winding(int) {}
void plat_clear(float, float, float, int, int) {}
void plat_camera(const float *, const float *) {}
void plat_lights(const RvLights *) {}
void plat_draw(int, const float *, int, const float *) {}
void plat_draw_dyn(const RvVert *, int, const u16 *, int, int) {}
void plat_frame_end(void) {}
int plat_store_write(const char *, const u8 *, u32) { return 0; }
int plat_store_read(const char *, u8 *, u32) { return -1; }
void plat_store_delete(const char *) {}
void plat_store_clear() {}
void plat_export(const char *, const u8 *, u32) {}
void plat_import(void) {}
u32 plat_entropy(void) { return 1; }
void plat_open_url(const char *) {}
void plat_quit(void) {}
void plat_render_scale(float) {}
}

/* ---- a little software rasterizer ---- */

static int CELL = 420;
static int IW, IH;
static unsigned char *img;
static float *zb;

struct Tri { float x[3], y[3], z[3]; float r, g, b, a; bool blend; };

static void raster(const Tri &t, int ox, int oy)
{
    float minx = fminf(t.x[0], fminf(t.x[1], t.x[2])), maxx = fmaxf(t.x[0], fmaxf(t.x[1], t.x[2]));
    float miny = fminf(t.y[0], fminf(t.y[1], t.y[2])), maxy = fmaxf(t.y[0], fmaxf(t.y[1], t.y[2]));
    int x0 = (int)fmaxf(0, floorf(minx)), x1 = (int)fminf(CELL - 1, ceilf(maxx));
    int y0 = (int)fmaxf(0, floorf(miny)), y1 = (int)fminf(CELL - 1, ceilf(maxy));
    float d = (t.x[1] - t.x[0]) * (t.y[2] - t.y[0]) - (t.x[2] - t.x[0]) * (t.y[1] - t.y[0]);
    if (fabsf(d) < 1e-6f) return;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            float px = x + 0.5f, py = y + 0.5f;
            float w0 = ((t.x[1] - px) * (t.y[2] - py) - (t.x[2] - px) * (t.y[1] - py)) / d;
            float w1 = ((t.x[2] - px) * (t.y[0] - py) - (t.x[0] - px) * (t.y[2] - py)) / d;
            float w2 = 1 - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            float z = w0 * t.z[0] + w1 * t.z[1] + w2 * t.z[2];
            int gx = ox + x, gy = oy + y;
            float &zz = zb[gy * IW + gx];
            if (z >= zz) continue;
            unsigned char *p = img + (gy * IW + gx) * 3;
            if (t.a >= 0.99f && !t.blend) zz = z;
            p[0] = (unsigned char)(p[0] * (1 - t.a) + 255 * fminf(1, t.r) * t.a);
            p[1] = (unsigned char)(p[1] * (1 - t.a) + 255 * fminf(1, t.g) * t.a);
            p[2] = (unsigned char)(p[2] * (1 - t.a) + 255 * fminf(1, t.b) * t.a);
        }
}

struct Inst { int mesh; M4 m; int flags; int part; };
enum { PT_SHELL, PT_TRIM, PT_INNER, PT_GLASS, PT_DOOR, PT_GROUND, PT_COUNT };
enum { MAX_INST = 2048 };
static Inst inst[MAX_INST];
static int ninst;

static void add_group(const Group &g, const M4 &m, int flags, int part)
{
    for (int i = 0; i < g.n && ninst < MAX_INST; ++i) {
        inst[ninst].mesh = g.h[i]; inst[ninst].m = m; inst[ninst].flags = flags; inst[ninst].part = part;
        ++ninst;
    }
}

static int part_tris(int part)
{
    int n = 0;
    for (int k = 0; k < ninst; ++k)
        if (inst[k].part == part) n += meshes[inst[k].mesh].ni / 3;
    return n;
}

static void render_cell(int cx, int cy, V3 c, float rad, float yaw, float pitch)
{
    int ox = cx * CELL, oy = cy * CELL;
    M4 view = M4::rot_x(pitch) * M4::rot_y(yaw);
    V3 light = norm(v3(-0.4f, 0.75f, 0.55f));
    for (int pass = 0; pass < 2; ++pass)
        for (int k = 0; k < ninst; ++k) {
            bool blend = (inst[k].flags & RV_BLEND) != 0;
            if (blend != (pass == 1)) continue;
            HostMesh &h = meshes[inst[k].mesh];
            for (int i = 0; i + 2 < h.ni; i += 3) {
                Tri t;
                V3 wp[3];
                float nr = 0, ng = 0, nb = 0, na = 0;
                V3 nsum = v3(0, 0, 0);
                for (int j = 0; j < 3; ++j) {
                    const RvVert &q = h.v[h.idx[i + j]];
                    wp[j] = inst[k].m.point(v3(q.x, q.y, q.z));
                    nsum += inst[k].m.dir(v3(q.nx / 127.0f, q.ny / 127.0f, q.nz / 127.0f));
                    nr += q.r / 255.0f; ng += q.g / 255.0f; nb += q.b / 255.0f; na += q.a / 255.0f;
                    V3 vp = view.point(wp[j] - c);
                    t.x[j] = CELL * 0.5f + vp.x / rad * CELL * 0.47f;
                    t.y[j] = CELL * 0.5f - vp.y / rad * CELL * 0.47f;
                    t.z[j] = -vp.z;
                }
                float area = (t.x[1] - t.x[0]) * (t.y[2] - t.y[0]) - (t.x[2] - t.x[0]) * (t.y[1] - t.y[0]);
                if (area > 0 && !(inst[k].flags & RV_TWOSIDED)) continue;
                V3 nn = len(nsum) > 1e-6f ? norm(nsum) : v3(0, 1, 0);
                float l = 0.42f + 0.68f * fmaxf(0, dot(nn, light));
                t.r = nr / 3 * l; t.g = ng / 3 * l; t.b = nb / 3 * l; t.a = na / 3;
                t.blend = blend;
                raster(t, ox, oy);
            }
        }
}

/* ---- PNG, uncompressed ---- */

static u32 crc_table[256];
static u32 crc(const unsigned char *b, size_t n, u32 c = 0xffffffffu)
{
    if (!crc_table[1]) for (u32 i = 0; i < 256; ++i) { u32 k = i; for (int j = 0; j < 8; ++j) k = k & 1 ? 0xedb88320u ^ (k >> 1) : k >> 1; crc_table[i] = k; }
    for (size_t i = 0; i < n; ++i) c = crc_table[(c ^ b[i]) & 0xff] ^ (c >> 8);
    return c;
}
static void be32(unsigned char *p, u32 v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void chunk(FILE *f, const char *type, const unsigned char *data, u32 n)
{
    unsigned char hd[8]; be32(hd, n); memcpy(hd + 4, type, 4);
    fwrite(hd, 1, 8, f); if (n) fwrite(data, 1, n, f);
    u32 c = crc((const unsigned char *)type, 4); c = crc(data, n, c) ^ 0xffffffffu;
    unsigned char cb[4]; be32(cb, c); fwrite(cb, 1, 4, f);
}
static void write_png(const char *path)
{
    size_t row = (size_t)IW * 3 + 1, raw = row * IH;
    unsigned char *r = (unsigned char *)malloc(raw);
    for (int y = 0; y < IH; ++y) { r[y * row] = 0; memcpy(r + y * row + 1, img + (size_t)y * IW * 3, (size_t)IW * 3); }
    size_t nblocks = (raw + 65534) / 65535;
    unsigned char *z = (unsigned char *)malloc(raw + nblocks * 5 + 6);
    size_t o = 0; z[o++] = 0x78; z[o++] = 0x01;
    u32 a = 1, b = 0;
    for (size_t i = 0; i < raw; ++i) { a = (a + r[i]) % 65521; b = (b + a) % 65521; }
    for (size_t i = 0; i < raw; i += 65535) {
        size_t n = raw - i < 65535 ? raw - i : 65535;
        z[o++] = i + n >= raw ? 1 : 0; z[o++] = n & 0xff; z[o++] = n >> 8; z[o++] = ~n & 0xff; z[o++] = (~n >> 8) & 0xff;
        memcpy(z + o, r + i, n); o += n;
    }
    be32(z + o, (b << 16) | a); o += 4;
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(1); }
    static const unsigned char sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    fwrite(sig, 1, 8, f);
    unsigned char ih[13]; be32(ih, IW); be32(ih + 4, IH); ih[8] = 8; ih[9] = 2; ih[10] = ih[11] = ih[12] = 0;
    chunk(f, "IHDR", ih, 13); chunk(f, "IDAT", z, (u32)o); chunk(f, "IEND", 0, 0);
    fclose(f);
    free(r); free(z);
}

/* ---- data ---- */

static void load_data()
{
    FILE *mf = fopen("common/data/manifest.txt", "rb");
    if (!mf) { fprintf(stderr, "run from the repository root\n"); exit(1); }
    char line[256];
    while (fgets(line, sizeof line, mf)) {
        char *e = line + strlen(line);
        while (e > line && (e[-1] == '\n' || e[-1] == '\r' || e[-1] == ' ')) *--e = 0;
        if (!line[0] || line[0] == '#') continue;
        if (strstr(line, ".jhf")) continue;
        char path[300];
        snprintf(path, sizeof path, "common/data/%s", line);
        FILE *f = fopen(path, "rb");
        if (!f) { fprintf(stderr, "missing %s\n", path); continue; }
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        char *t = (char *)malloc(n + 1);
        size_t got = fread(t, 1, n, f);
        t[got] = 0;
        fclose(f);
        db_add(line, t, (int)got);
    }
    fclose(mf);
    db_done();
}

/* ---- the gap check ---- */

/* does the ray from o along d (unit) meet triangle a b c, within tmax? */
static bool ray_tri(V3 o, V3 d, V3 a, V3 b, V3 c, float tmax)
{
    V3 e1 = b - a, e2 = c - a;
    V3 p = cross(d, e2);
    float det = dot(e1, p);
    if (fabsf(det) < 1e-9f) return false;
    float inv = 1.0f / det;
    V3 s = o - a;
    float u = dot(s, p) * inv;
    if (u < -1e-4f || u > 1.0001f) return false;
    V3 q = cross(s, e1);
    float v = dot(d, q) * inv;
    if (v < -1e-4f || u + v > 1.0001f) return false;
    float t = dot(e2, q) * inv;
    return t > 0.02f && t < tmax;
}

struct WTri { V3 a, b, c; };
static WTri *wtris;
static int nwtris, cap_wtris;

static void gather_tris()
{
    nwtris = 0;
    for (int k = 0; k < ninst; ++k) {
        if (inst[k].part == PT_GROUND) continue;
        HostMesh &h = meshes[inst[k].mesh];
        for (int i = 0; i + 2 < h.ni; i += 3) {
            if (nwtris >= cap_wtris) { cap_wtris = cap_wtris ? cap_wtris * 2 : 65536; wtris = (WTri *)realloc(wtris, sizeof(WTri) * cap_wtris); }
            WTri &t = wtris[nwtris++];
            const RvVert &q0 = h.v[h.idx[i]], &q1 = h.v[h.idx[i + 1]], &q2 = h.v[h.idx[i + 2]];
            t.a = inst[k].m.point(v3(q0.x, q0.y, q0.z));
            t.b = inst[k].m.point(v3(q1.x, q1.y, q1.z));
            t.c = inst[k].m.point(v3(q2.x, q2.y, q2.z));
        }
    }
}

/* an open way through a wall at floor level: rays through it are let out */
static bool through_way(const World &W, V3 o, V3 d, float tmax)
{
    for (int i = 0; i < W.nway; ++i) {
        const Doorway &k = W.way[i];
        if (k.area != AREA_ISLAND) continue;
        float dn = dot(d, k.n);
        if (fabsf(dn) < 1e-5f) continue;
        float t = dot(k.c - o, k.n) / dn;
        if (t < 0.02f || t > tmax) continue;
        V3 p = o + d * t - k.c;
        if (fabsf(dot(p, k.ax)) < k.hw + 0.05f && p.y > -0.3f && p.y < 6.0f) return true;
    }
    return false;
}

/* rays out of every roofed room; returns how many got out, and where the
 * first few went */
/* ---- room to move ----
 * Over the ground floor of each room, on a quarter-metre grid: can a person
 * (0.3 m round) stand at this point? `stand` is the floor where one can,
 * `floor` all of it, and `cut` the standing room that is not joined to the
 * largest piece of it (furniture closing off a corner). Doors are taken as
 * open. */
static void room_check(World &W, const Building &B, float *floor, float *stand, float *cut)
{
    const float STEP = 0.25f;
    static unsigned char grid[160 * 160];
    static int stack[160 * 160];
    M4 bm = M4::translate(B.pos.x, B.pos.y, B.pos.z) * M4::rot_y(B.yaw);
    for (int i = 0; i < W.ncol; ++i)
        if (W.col[i].door >= 0) W.col[i].off = true;
    for (int s = 0; s < B.nsec; ++s) {
        const Section &sc = B.sec[s];
        M4 sm = bm * M4::translate(sc.c.x, sc.c.y, sc.c.z) * M4::rot_y(sc.yaw);
        float x0 = -sc.w * 0.5f + sc.t, z0 = -sc.d * 0.5f + sc.t;
        int nx = (int)((sc.w - 2 * sc.t) / STEP), nz = (int)((sc.d - 2 * sc.t) / STEP);
        if (nx < 1 || nz < 1 || nx > 160 || nz > 160) continue;
        int free = 0;
        for (int j = 0; j < nz; ++j)
            for (int i = 0; i < nx; ++i) {
                V3 p = sm.point(v3(x0 + (i + 0.5f) * STEP, 0.05f, z0 + (j + 0.5f) * STEP));
                p.y = W.ground(p, AREA_ISLAND);
                bool ok = !W.blocked(p, 0.3f, AREA_ISLAND);
                grid[j * nx + i] = ok ? 1 : 0;
                free += ok;
            }
        /* the largest joined piece */
        int best = 0;
        for (int c = 0; c < nx * nz; ++c) {
            if (grid[c] != 1) continue;
            int n = 0, sp = 0;
            stack[sp++] = c;
            grid[c] = 2;
            while (sp) {
                int k = stack[--sp];
                ++n;
                int i = k % nx, j = k / nx;
                if (i > 0 && grid[k - 1] == 1) { grid[k - 1] = 2; stack[sp++] = k - 1; }
                if (i < nx - 1 && grid[k + 1] == 1) { grid[k + 1] = 2; stack[sp++] = k + 1; }
                if (j > 0 && grid[k - nx] == 1) { grid[k - nx] = 2; stack[sp++] = k - nx; }
                if (j < nz - 1 && grid[k + nx] == 1) { grid[k + nx] = 2; stack[sp++] = k + nx; }
            }
            if (n > best) best = n;
        }
        *floor += nx * nz * STEP * STEP;
        *stand += free * STEP * STEP;
        *cut += (free - best) * STEP * STEP;
    }
    for (int i = 0; i < W.ncol; ++i)
        if (W.col[i].door >= 0) W.col[i].off = false;
}

static int gap_check(const World &W, const Building &B, int *cast, bool tell)
{
    gather_tris();
    int leaks = 0, n = 0;
    M4 bm = M4::translate(B.pos.x, B.pos.y, B.pos.z) * M4::rot_y(B.yaw);
    for (int s = 0; s < B.nsec; ++s) {
        const Section &sc = B.sec[s];
        if (sc.roofless) continue;
        M4 sm = bm * M4::translate(sc.c.x, sc.c.y, sc.c.z) * M4::rot_y(sc.yaw);
        int bands = sc.storey > 0 ? 2 : 1;
        for (int band = 0; band < bands; ++band) {
            float y = band == 0 ? 1.3f : sc.storey + 1.3f;
            static const float OFF[5][2] = {{0, 0}, {-0.3f, -0.3f}, {0.3f, -0.3f}, {-0.3f, 0.3f}, {0.3f, 0.3f}};
            for (int k = 0; k < 5; ++k) {
                V3 o = sm.point(v3(OFF[k][0] * sc.w, y, OFF[k][1] * sc.d));
                /* directions over the whole sphere */
                const int NA = 40, NE = 21;
                for (int e = 0; e < NE; ++e) {
                    float el = -1.45f + 2.9f * e / (NE - 1);
                    for (int a = 0; a < NA; ++a) {
                        float az = 6.2831853f * (a + 0.37f * e) / NA;
                        V3 d = v3(cosf(el) * sinf(az), sinf(el), cosf(el) * cosf(az));
                        ++n;
                        bool hit = false;
                        for (int t = 0; t < nwtris && !hit; ++t) hit = ray_tri(o, d, wtris[t].a, wtris[t].b, wtris[t].c, 80.0f);
                        if (hit) continue;
                        /* below the floor is the ground, which is not drawn here */
                        if (d.y < 0 && o.y + d.y * 80.0f < B.floor_y - 0.5f) {
                            float tg = (B.floor_y - 0.02f - o.y) / d.y;
                            V3 g = o + d * tg;
                            V3 lg = v3(0, 0, 0);
                            M4 inv;
                            if (sm.invert(inv)) lg = inv.point(g);
                            /* it reached the ground inside the room: a hole in the floor */
                            if (fabsf(lg.x) < sc.w * 0.5f - sc.t - 0.05f && fabsf(lg.z) < sc.d * 0.5f - sc.t - 0.05f) {
                                ++leaks;
                                if (tell && leaks <= 6) printf("      floor hole: room %d at %.2f %.2f\n", s, lg.x, lg.z);
                                continue;
                            }
                            /* it went into the ground under a wall or a threshold */
                            if (fabsf(lg.x) < sc.w * 0.5f + 0.15f && fabsf(lg.z) < sc.d * 0.5f + 0.15f) continue;
                            /* it left above ground: look for the way out */
                        }
                        if (through_way(W, o, d, 80.0f)) continue;
                        ++leaks;
                        if (tell && leaks <= 6) {
                            M4 inv;
                            V3 ld = d;
                            if (sm.invert(inv)) ld = inv.dir(d);
                            printf("      gap: room %d%s from (%.1f %.1f) toward %.2f %.2f %.2f\n", s, band ? " upstairs" : "",
                                   OFF[k][0] * sc.w, OFF[k][1] * sc.d, ld.x, ld.y, ld.z);
                        }
                    }
                }
            }
        }
    }
    *cast = n;
    return leaks;
}

/* ---- main ---- */

int main(int argc, char **argv)
{
    int detail = 2, nseeds = 1;
    u32 seed = 1;
    bool american = false, interior = false, only_check = false;
    const char *region = 0;
    float snow = 0;
    while (argc > 1 && argv[1][0] == '-' && argv[1][1]) {
        const char *a = argv[1];
        if (a[1] == 'd') detail = atoi(a + 2);
        else if (a[1] == 'a') american = true;
        else if (a[1] == 'e') american = false;
        else if (a[1] == 'r') region = a + 2;
        else if (a[1] == 's') seed = (u32)strtoul(a + 2, 0, 10);
        else if (a[1] == 'n') nseeds = atoi(a + 2);
        else if (a[1] == 'c') CELL = atoi(a + 2) > 64 ? atoi(a + 2) : 420;
        else if (a[1] == 'i') interior = true;
        else if (a[1] == 'w') snow = (float)atof(a + 2);
        else if (a[1] == 'g') only_check = true;
        else break;
        ++argv; --argc;
    }
    if (argc < 3) { fprintf(stderr, "usage: bldview [-dN] [-a|-e] [-rID] [-sN] [-nN] [-cN] [-i] [-g] out.png place...\n"); return 1; }
    const char *out = argv[1];
    g_perm.init(64u << 20, "perm");
    g_world.init(160u << 20, "world");
    g_frame.init(16u << 20, "frame");
    db_init();
    load_data();
    items_init();
    settings_defaults();

    int ntypes = argc - 2;
    int views = interior ? 3 : 2;
    int cols = views * nseeds, rows = ntypes;
    IW = cols * CELL; IH = rows * CELL;
    img = (unsigned char *)malloc((size_t)IW * IH * 3);
    zb = (float *)malloc(sizeof(float) * IW * IH);
    for (int i = 0; i < IW * IH; ++i) { img[i * 3] = 150; img[i * 3 + 1] = 168; img[i * 3 + 2] = 188; zb[i] = 1e9f; }

    const Rec *rg = region ? db_rec("region", region) : 0;
    if (region && !rg) { fprintf(stderr, "no region %s\n", region); return 1; }
    if (rg) american = rv_streq(rg->get_def("continent", "europe"), "america");
    BuildStyle st;
    build_style_for(rg, american, &st);
    int total_leaks = 0;
    World &W = g_world_data;
    for (int ti = 0; ti < ntypes; ++ti) {
        for (int si = 0; si < nseeds; ++si) {
            const char *type = argv[2 + ti];
            W.free_all();
            g_world.reset();
            Quality q;
            q.detail = detail;
            q.flora = 0.2f;
            q.view = 220;
            q.terrain_step = 1;
            g_snow = snow;
            W.style = st;
            W.escape = "rowboat";
            Rng names;
            names.seed(seed + si, "names");
            const char *types[3];
            int nt = 0;
            types[nt++] = type;
            W.generate(seed + si, 190.0f, 40.0f, types, nt, "oak hawthorn", q, names);
            W.finish(0, 0);
            int pl = W.find_place(type);
            if (pl < 0) { printf("%-14s no such place\n", type); continue; }
            /* every building of the place, drawn together */
            V3 lo = v3(1e9f, 1e9f, 1e9f), hi = v3(-1e9f, -1e9f, -1e9f);
            ninst = 0;
            int nb = 0, leaks = 0, cast = 0;
            const Building *first = 0;
            M4 id = M4::identity();
            for (int b = 0; b < W.nbld; ++b) {
                const Building &B = W.bld[b];
                if (B.place != pl || B.area != AREA_ISLAND) continue;
                if (!first) first = &B;
                ++nb;
                int i0 = ninst;
                add_group(B.outer, id, 0, PT_SHELL);
                add_group(B.sign, id, 0, PT_SHELL);
                add_group(B.outer_trim, id, 0, PT_TRIM);
                for (int s = 0; s < B.nsec; ++s) {
                    const Section &sc = B.sec[s];
                    for (int w = 0; w < 4; ++w) {
                        add_group(sc.wall[w], id, 0, PT_SHELL);
                        add_group(sc.wall_up[w], id, 0, PT_SHELL);
                        add_group(sc.trim[w], id, 0, PT_TRIM);
                        add_group(sc.trim_up[w], id, 0, PT_TRIM);
                    }
                    add_group(sc.roof, id, 0, PT_SHELL);
                    add_group(sc.roof_trim, id, 0, PT_TRIM);
                }
                add_group(B.inner, id, 0, PT_INNER);
                add_group(B.inner_up, id, 0, PT_INNER);
                for (int k = 0; k < B.nscr; ++k) add_group(B.scr[k].g, id, 0, PT_INNER);
                add_group(B.glass, id, RV_BLEND | RV_TWOSIDED, PT_GLASS);
                add_group(B.glass_up, id, RV_BLEND | RV_TWOSIDED, PT_GLASS);
                for (int i = 0; i < W.ndoor; ++i) {
                    const Door &dr = W.door[i];
                    if (dr.building != b) continue;
                    M4 m = M4::translate(dr.hinge.x, dr.hinge.y, dr.hinge.z) * M4::rot_y(dr.yaw);
                    add_group(dr.leaf, m, 0, PT_DOOR);
                }
                for (int k = i0; k < ninst; ++k) {
                    if (inst[k].part == PT_INNER) continue;
                    HostMesh &h = meshes[inst[k].mesh];
                    for (int i = 0; i < h.nv; ++i) {
                        V3 p = inst[k].m.point(v3(h.v[i].x, h.v[i].y, h.v[i].z));
                        lo.x = fminf(lo.x, p.x); lo.y = fminf(lo.y, p.y); lo.z = fminf(lo.z, p.z);
                        hi.x = fmaxf(hi.x, p.x); hi.y = fmaxf(hi.y, p.y); hi.z = fmaxf(hi.z, p.z);
                    }
                }
            }
            if (!first) { printf("%-14s seed %u: no building\n", type, seed + si); continue; }
            /* gaps, building by building (each against the whole place's triangles) */
            for (int b = 0; b < W.nbld; ++b) {
                const Building &B = W.bld[b];
                if (B.place != pl || B.area != AREA_ISLAND) continue;
                int c2 = 0;
                leaks += gap_check(W, B, &c2, true);
                cast += c2;
            }
            total_leaks += leaks;
            int shell = part_tris(PT_SHELL) + part_tris(PT_GLASS) + part_tris(PT_DOOR), trim = part_tris(PT_TRIM), inner = part_tris(PT_INNER);
            /* floor space: the ground floor of the rooms, how much of it a
             * person can stand on, and how much of that is cut off */
            float fa = 0, stand = 0, cut = 0;
            for (int b = 0; b < W.nbld; ++b) {
                const Building &B = W.bld[b];
                if (B.place != pl || B.area != AREA_ISLAND) continue;
                room_check(W, B, &fa, &stand, &cut);
            }
            printf("%-14s seed %-4u %s d%d: %d building(s), shell %5d + ornament %5d = %5d triangles outside, %5d inside; floor %4.0f m2, standing room %4.0f m2 (%2.0f%%), cut off %.1f m2; gaps %d of %d rays\n",
                   type, seed + si, st.american ? "america" : "europe ", detail, nb, shell, trim, shell + trim, inner, fa, stand, fa > 0 ? stand * 100.0f / fa : 0.0f, cut, leaks, cast);
            if (only_check) continue;
            V3 c = (lo + hi) * 0.5f;
            float rad = len(hi - lo) * 0.5f + 0.5f;
            /* the ground it stands on */
            static RvVert gv[4];
            static u16 gi[6] = {0, 1, 2, 0, 2, 3};
            float gy = first->floor_y - 0.03f, gr = rad * 3;
            for (int k = 0; k < 4; ++k) {
                memset(&gv[k], 0, sizeof gv[k]);
                gv[k].x = c.x + (k == 0 || k == 3 ? -gr : gr); gv[k].y = gy; gv[k].z = c.z + (k < 2 ? gr : -gr);
                gv[k].ny = 127; gv[k].r = snow > 0.5f ? 215 : 96; gv[k].g = snow > 0.5f ? 220 : 112; gv[k].b = snow > 0.5f ? 226 : 78; gv[k].a = 255;
            }
            int gm = plat_mesh_create(gv, 4, gi, 6);
            int cx0 = si * views;
            /* front and back, three-quarter views; the interior from above */
            for (int v = 0; v < views; ++v) {
                int keep = ninst;
                if (v == 2) {
                    /* roofs, upper walls and the upper storey off */
                    int m = 0;
                    for (int k = 0; k < ninst; ++k) inst[m++] = inst[k];
                    ninst = 0;
                    for (int b = 0; b < W.nbld; ++b) {
                        const Building &B = W.bld[b];
                        if (B.place != pl || B.area != AREA_ISLAND) continue;
                        add_group(B.outer, id, 0, PT_SHELL);
                        for (int s = 0; s < B.nsec; ++s)
                            for (int w = 0; w < 4; ++w) { add_group(B.sec[s].wall[w], id, 0, PT_SHELL); add_group(B.sec[s].trim[w], id, 0, PT_TRIM); }
                        add_group(B.inner, id, 0, PT_INNER);
                        for (int k = 0; k < B.nscr; ++k)
                            if (B.scr[k].level == 0) add_group(B.scr[k].g, id, 0, PT_INNER);
                    }
                }
                if (ninst < MAX_INST) { inst[ninst].mesh = gm; inst[ninst].m = id; inst[ninst].flags = RV_TWOSIDED; inst[ninst].part = PT_GROUND; ++ninst; }
                float yaw = -first->yaw + (v == 0 ? -0.55f : v == 1 ? 3.14159f - 0.55f : 0.0f);
                float pitch = v == 2 ? 1.25f : 0.33f;
                render_cell(cx0 + v, ti, c, v == 2 ? rad * 0.8f : rad, yaw, pitch);
                if (v != 2) --ninst;
                else ninst = keep;
            }
            plat_mesh_free(gm);
        }
    }
    if (!only_check && strcmp(out, "-") != 0) {
        write_png(out);
        printf("wrote %s (%dx%d)\n", out, IW, IH);
    }
    if (total_leaks) printf("%d gap(s) in all\n", total_leaks);
    return total_leaks ? 2 : 0;
}
