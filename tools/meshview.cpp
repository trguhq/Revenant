/* Revenant Risen: a headless mesh viewer for the host. It builds models,
 * props or characters with the game's own code, rasterizes them in software
 * (flat shaded, z-buffered) and writes a PNG contact sheet, so shapes can be
 * checked without a browser.
 *
 *   tools/meshview model out.png id [id ...]      (or "all")
 *   tools/meshview prop out.png name [name ...]   (or "all")   needs -DWITH_PROPS
 *   tools/meshview char out.png seed [seed ...]                needs -DWITH_CHAR
 *   tools/meshview pose out.png seed[:dress[:hat[:act[:time[:sex[:creature|revenant]]]]]] ...
 *                                                              needs -DWITH_CHAR
 *       a person posed by char_draw ("-" to choose; time is the walk phase for
 *       walk, run and sneak, else seconds); drawn to one scale, feet at the bottom
 *   tools/meshview animal out.png kind[:variant[:act[:time[:look[:look_up]]]]] ...
 *                                                              needs -DWITH_ANIMAL
 *       an animal posed by animal_draw. kind "all" is every kind; variant "-" (or
 *       none given) is every variant; act "all" is every act (stand walk run fly
 *       glide peck graze sit lie wash hiss call swim hang). time is seconds into
 *       the act, and its fraction is the stride or wingbeat phase. Each kind is
 *       drawn to its own scale, the same in every cell; a grey floor is at the
 *       feet, blue water at the surface for swim (and a swan's hiss), none in
 *       flight.
 *       e.g. meshview animal a.png all:-:walk:0.25     every kind walking
 *            meshview animal c.png cat:0:all:2         the cat in every act
 *   options before the mode: -dN  build people and animals at detail N (0..3);
 *       -cN  cells of N pixels; -zY,R  frame posed people about height Y with radius
 *       R (a close look); -yA  turn the view by A radians (default -0.6);
 *       -pA  look down at A radians (0.35); -bRRGGBB  the background colour;
 *       -sN[,S]  props in season N (0 spring, 1 summer, the default, 2 autumn,
 *       3 winter), with snow S (0..1) on their upward faces;
 *       animals only: -g  the grim drawn as the game draws it (dark, translucent);
 *       -m  a yellow marker where animal_mouth puts a carried thing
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
#include "../common/src/rv_mesh.h"
#include "../common/src/rv_model.h"
#ifdef WITH_PROPS
#include "../common/src/rv_props.h"
#endif
#ifdef WITH_CHAR
#include "../common/src/rv_char.h"
#endif
#ifdef WITH_ANIMAL
#include "../common/src/rv_animal.h"
#endif

/* ---- the platform, captured ---- */

struct HostMesh { RvVert *v; int nv; u16 *idx; int ni; bool live; };
static HostMesh meshes[4096];
static int nmeshes;

extern "C" {
void *plat_pages(u32 bytes) { return calloc(1, bytes); }
void plat_log(const char *m) { fprintf(stderr, "%s\n", m); }
void plat_fatal(const char *m) { fprintf(stderr, "fatal: %s\n", m); exit(1); }
int plat_mesh_create(const RvVert *v, int nv, const u16 *idx, int ni)
{
    HostMesh &h = meshes[nmeshes];
    h.v = (RvVert *)malloc(sizeof(RvVert) * nv); memcpy(h.v, v, sizeof(RvVert) * nv);
    h.idx = (u16 *)malloc(2 * ni); memcpy(h.idx, idx, 2 * ni);
    h.nv = nv; h.ni = ni; h.live = true;
    return nmeshes++;
}
void plat_mesh_free(int m) { if (m >= 0 && m < nmeshes) meshes[m].live = false; }
void plat_frame_begin(void) {}
void plat_viewport(int, int, int, int) {}
void plat_scissor(int, int, int, int) {}
void plat_winding(int) {}
void plat_clear(float, float, float, int, int) {}
void plat_camera(const float *, const float *) {}
void plat_lights(const RvLights *) {}
/* plat_draw calls are captured while posed people and animals are drawn */
static int cap_mesh[64];
static float cap_model[64][16];
static int cap_flags[64];
static float cap_tint[64][4];
static int ncap;
static bool capturing;
void plat_draw(int mesh, const float *model, int flags, const float *tint)
{
    if (!capturing || ncap >= 64) return;
    cap_mesh[ncap] = mesh;
    for (int i = 0; i < 16; ++i) cap_model[ncap][i] = model ? model[i] : (i % 5 == 0 ? 1.0f : 0.0f);
    cap_flags[ncap] = flags;
    for (int i = 0; i < 4; ++i) cap_tint[ncap][i] = tint ? tint[i] : 1.0f;
    ++ncap;
}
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

static int CELL = 256;   /* -cN sets it */
static int W, H;
static unsigned char *img;
static float *zb;

struct Tri { float x[3], y[3], z[3]; float r, g, b, a; bool blend, add; };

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
            float &zz = zb[gy * W + gx];
            if (z >= zz) continue;
            unsigned char *p = img + (gy * W + gx) * 3;
            if (t.add) {   /* added light: a glow */
                p[0] = (unsigned char)fminf(255, p[0] + 255 * fminf(1, t.r) * t.a);
                p[1] = (unsigned char)fminf(255, p[1] + 255 * fminf(1, t.g) * t.a);
                p[2] = (unsigned char)fminf(255, p[2] + 255 * fminf(1, t.b) * t.a);
                continue;
            }
            if (t.a >= 0.99f && !t.blend) zz = z;
            p[0] = (unsigned char)(p[0] * (1 - t.a) + 255 * fminf(1, t.r) * t.a);
            p[1] = (unsigned char)(p[1] * (1 - t.a) + 255 * fminf(1, t.g) * t.a);
            p[2] = (unsigned char)(p[2] * (1 - t.a) + 255 * fminf(1, t.b) * t.a);
        }
}

/* Render the triangles of meshes [first, last) with model matrices into cell c,
 * with the draw flags and tint they were drawn with, if any (as the game's
 * shader does: the tint multiplies the lit colour and its alpha; RV_UNLIT,
 * RV_BLEND, RV_ADDITIVE and RV_TWOSIDED are honoured). */
struct Inst { int mesh; M4 m; int flags; float tint[4]; };
static bool frame_given;                           /* a centre and radius chosen for this cell */
static V3 frame_c; static float frame_rad;
static bool fixed_frame;   /* one scale for every cell (people side by side) */
static float frame_y = 1.08f, frame_r = 1.35f;   /* -zY,R sets them */
static float view_yaw = -0.6f;                    /* -yA turns the view */
static float view_pitch = 0.35f;                  /* -pA looks down at A radians */
static void render_cell(int cell, const Inst *in, int n, int cols, float yaw, int *backfaces, int *tris)
{
    int ox = (cell % cols) * CELL, oy = (cell / cols) * CELL;
    /* bounds */
    V3 lo = v3(1e9f, 1e9f, 1e9f), hi = v3(-1e9f, -1e9f, -1e9f);
    for (int k = 0; k < n; ++k) {
        HostMesh &h = meshes[in[k].mesh];
        for (int i = 0; i < h.nv; ++i) {
            V3 p = in[k].m.point(v3(h.v[i].x, h.v[i].y, h.v[i].z));
            lo.x = fminf(lo.x, p.x); lo.y = fminf(lo.y, p.y); lo.z = fminf(lo.z, p.z);
            hi.x = fmaxf(hi.x, p.x); hi.y = fmaxf(hi.y, p.y); hi.z = fmaxf(hi.z, p.z);
        }
    }
    V3 c = (lo + hi) * 0.5f;
    float rad = len(hi - lo) * 0.5f + 1e-3f;
    if (fixed_frame) { c = v3(0, frame_y, 0); rad = frame_r; }
    if (frame_given) { c = frame_c; rad = frame_rad; }
    M4 view = M4::rot_x(view_pitch) * M4::rot_y(yaw);
    V3 light = norm(v3(-0.4f, 0.75f, 0.55f));
    for (int k = 0; k < n; ++k) {
        HostMesh &h = meshes[in[k].mesh];
        for (int i = 0; i + 2 < h.ni; i += 3) {
            Tri t;
            V3 wp[3];
            float nr = 0, ng = 0, nb = 0, na = 0;
            V3 nsum = v3(0, 0, 0);
            for (int j = 0; j < 3; ++j) {
                const RvVert &q = h.v[h.idx[i + j]];
                wp[j] = in[k].m.point(v3(q.x, q.y, q.z));
                nsum += in[k].m.dir(v3(q.nx / 127.0f, q.ny / 127.0f, q.nz / 127.0f));
                nr += q.r / 255.0f; ng += q.g / 255.0f; nb += q.b / 255.0f; na += q.a / 255.0f;
                V3 vp = view.point(wp[j] - c);
                t.x[j] = CELL * 0.5f + vp.x / rad * CELL * 0.46f;
                t.y[j] = CELL * 0.5f - vp.y / rad * CELL * 0.46f;
                t.z[j] = -vp.z;
            }
            V3 fn = cross(wp[1] - wp[0], wp[2] - wp[0]);
            /* screen winding: counter-clockwise front means negative area with y down */
            float area = (t.x[1] - t.x[0]) * (t.y[2] - t.y[0]) - (t.x[2] - t.x[0]) * (t.y[1] - t.y[0]);
            if (!(in[k].flags & 0x10000)) ++*tris;   /* not the floor */
            if (len(fn) > 1e-9f && dot(norm(fn), nsum) < 0) ++*backfaces;   /* winding disagrees with normals */
            if (area > 0 && !(in[k].flags & RV_TWOSIDED)) continue;   /* culled, like the game */
            V3 nn = len(nsum) > 1e-6f ? norm(nsum) : v3(0, 1, 0);
            float l = (in[k].flags & RV_UNLIT) ? 1.0f : 0.45f + 0.65f * fmaxf(0, dot(nn, light));
            static const float none[4] = { 1, 1, 1, 1 };
            const float *tn = in[k].tint[3] > 0 ? in[k].tint : none;
            t.r = nr / 3 * l * tn[0]; t.g = ng / 3 * l * tn[1]; t.b = nb / 3 * l * tn[2]; t.a = na / 3 * tn[3];
            t.blend = (in[k].flags & (RV_BLEND | RV_ADDITIVE)) != 0;
            t.add = (in[k].flags & RV_ADDITIVE) != 0;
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
    size_t row = (size_t)W * 3 + 1, raw = row * H;
    unsigned char *r = (unsigned char *)malloc(raw);
    for (int y = 0; y < H; ++y) { r[y * row] = 0; memcpy(r + y * row + 1, img + (size_t)y * W * 3, (size_t)W * 3); }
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
    unsigned char ih[13]; be32(ih, W); be32(ih + 4, H); ih[8] = 8; ih[9] = 2; ih[10] = ih[11] = ih[12] = 0;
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
        char path[300]; snprintf(path, sizeof path, "common/data/%s", line);
        FILE *f = fopen(path, "rb");
        if (!f) { fprintf(stderr, "missing %s\n", path); continue; }
        fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
        char *t = (char *)malloc(n + 1); size_t got = fread(t, 1, n, f); t[got] = 0; fclose(f); n = (long)got;
        db_add(line, t, (int)n);
    }
    fclose(mf);
    db_done();
}

#ifdef WITH_CHAR
void char_set_detail(int d);   /* in rv_char.cpp */
static int act_by_name(const char *s)
{
    static const char *const acts[ACT_COUNT] = { "idle", "walk", "run", "talk", "punch", "reach", "kneel", "pray",
                                                 "dead", "float", "sit", "sneak", "swing", "look", "wave", "point",
                                                 "fold", "scold", "work", "mourn" };
    for (int i = 0; i < ACT_COUNT; ++i) if (strcmp(s, acts[i]) == 0) return i;
    return ACT_IDLE;
}
static int part_tris(const CharModel &cm, int p)
{
    int n = 0;
    for (int i = 0; i < cm.part[p].n; ++i) n += meshes[cm.part[p].h[i]].ni / 3;
    return n;
}
#endif

#ifdef WITH_ANIMAL
static const char *const ANIMAL_ACTS[AA_COUNT] = { "stand", "walk", "run", "fly", "glide", "peck", "graze",
                                                   "sit", "lie", "wash", "hiss", "call", "swim", "hang" };
struct ACell { int kind, var, act; float t, look, look_up; };
static ACell acells[512];
static char alabels[512][64];
static bool ghostly;      /* -g: the grim as the game draws it, dark and translucent */
static bool show_mouth;   /* -m: a yellow marker where animal_mouth puts a carried thing */
static int animal_act_by_name(const char *s)
{
    for (int i = 0; i < AA_COUNT; ++i) if (strcmp(s, ANIMAL_ACTS[i]) == 0) return i;
    return -1;
}
/* kind[:variant[:act[:time[:look[:look_up]]]]], kind "all", variant "-", act "all" */
static int expand_animals(char **specs, int nspec, const char **ids)
{
    int n = 0;
    for (int s = 0; s < nspec; ++s) {
        char buf[160]; strncpy(buf, specs[s], sizeof buf - 1); buf[sizeof buf - 1] = 0;
        const char *fld[6] = { "all", "-", "stand", "1", "0", "0" };
        int nf = 0; char *q = buf; fld[nf++] = q;
        for (; *q && nf < 6; ++q) if (*q == ':') { *q = 0; fld[nf++] = q + 1; }
        int k0 = 0, k1 = AN_COUNT - 1;
        if (strcmp(fld[0], "all")) {
            k0 = k1 = animal_by_name(fld[0]);
            if (k0 < 0) { fprintf(stderr, "no animal %s\n", fld[0]); continue; }
        }
        int a0 = 0, a1 = AA_COUNT - 1;
        if (strcmp(fld[2], "all")) {
            a0 = a1 = animal_act_by_name(fld[2]);
            if (a0 < 0) { fprintf(stderr, "no act %s\n", fld[2]); continue; }
        }
        for (int k = k0; k <= k1; ++k) {
            int v0 = 0, v1 = animal_variants(k) - 1;
            if (strcmp(fld[1], "-")) v0 = v1 = atoi(fld[1]) % animal_variants(k);
            for (int v = v0; v <= v1; ++v)
                for (int a = a0; a <= a1 && n < 512; ++a) {
                    ACell &c = acells[n];
                    c.kind = k; c.var = v; c.act = a;
                    c.t = (float)atof(fld[3]); c.look = (float)atof(fld[4]); c.look_up = (float)atof(fld[5]);
                    snprintf(alabels[n], sizeof alabels[n], "%s:%d:%s:%g", animal_name(k), v, ANIMAL_ACTS[a], c.t);
                    ids[n] = alabels[n];
                    ++n;
                }
        }
    }
    return n;
}
/* a flat quad at y, of half size r about c, as an uploaded mesh */
static int flat_mesh(V3 c, float y, float r, u8 cr, u8 cg, u8 cb, u8 ca)
{
    RvVert v[4]; u16 idx[6] = { 0, 1, 2, 0, 2, 3 };
    const float xz[4][2] = { { -1, -1 }, { -1, 1 }, { 1, 1 }, { 1, -1 } };
    for (int i = 0; i < 4; ++i) {
        v[i].x = c.x + xz[i][0] * r; v[i].y = y; v[i].z = c.z + xz[i][1] * r;
        v[i].r = cr; v[i].g = cg; v[i].b = cb; v[i].a = ca; v[i].nx = 0; v[i].ny = 127; v[i].nz = 0; v[i].e = 255;
    }
    return plat_mesh_create(v, 4, idx, 6);
}
static void inst_plain(Inst &in, int mesh, const M4 &m)
{
    in.mesh = mesh; in.m = m; in.flags = 0;
    in.tint[0] = in.tint[1] = in.tint[2] = in.tint[3] = 1.0f;
}
/* a little box, for the mouth marker */
static int box_mesh(float h)
{
    MB b; b.init(&g_perm, 64, 64); b.hex(0xffe020); b.box(-h, -h, -h, h, h, h);
    return plat_mesh_create(b.v, b.nv, b.idx, b.ni);
}
#endif

int main(int argc, char **argv)
{
    int detail = 2;
    unsigned char bg[3] = { 46, 52, 60 };
    while (argc > 1 && argv[1][0] == '-' && argv[1][1] && strchr("dczypbgms", argv[1][1])) {
        if (argv[1][1] == 'd') detail = atoi(argv[1] + 2);
        if (argv[1][1] == 's') {
            /* -sN: props in season N (0 spring .. 3 winter); -sN,S with S snow 0..1 */
            g_season = atoi(argv[1] + 2) % SEASON_COUNT;
            const char *c = strchr(argv[1], ',');
            g_snow = c ? (float)atof(c + 1) : 0.0f;
        }
        if (argv[1][1] == 'b') {
            unsigned v = (unsigned)strtoul(argv[1] + 2, 0, 16);
            bg[0] = (unsigned char)(v >> 16); bg[1] = (unsigned char)(v >> 8); bg[2] = (unsigned char)v;
        }
#ifdef WITH_ANIMAL
        if (argv[1][1] == 'g') ghostly = true;
        if (argv[1][1] == 'm') show_mouth = true;
#endif
        if (argv[1][1] == 'y') view_yaw = (float)atof(argv[1] + 2);
        else if (argv[1][1] == 'p') view_pitch = (float)atof(argv[1] + 2);
        else if (argv[1][1] == 'c') CELL = atoi(argv[1] + 2) > 32 ? atoi(argv[1] + 2) : 256;
        else if (argv[1][1] == 'z') { const char *c = strchr(argv[1], ','); frame_y = (float)atof(argv[1] + 2); if (c) frame_r = (float)atof(c + 1); }
#ifdef WITH_CHAR
        else if (argv[1][1] == 'd') char_set_detail(atoi(argv[1] + 2));
#endif
        ++argv; --argc;
    }
    if (argc < 4) { fprintf(stderr, "usage: meshview [-dN] model|prop|char|pose|animal out.png ids...\n"); return 1; }
    g_perm.init(64u << 20, "perm"); g_world.init(64u << 20, "world"); g_frame.init(16u << 20, "frame");
    db_init();
    load_data();
    const char *mode = argv[1], *out = argv[2];
    const char *ids[512]; int nid = 0;
    bool all = argc == 4 && strcmp(argv[3], "all") == 0;
    if (all && strcmp(mode, "model") == 0) {
        const Rec *const *rs; int n = db_recs("model", &rs);
        for (int i = 0; i < n && nid < 512; ++i) ids[nid++] = rs[i]->id;
    }
#ifdef WITH_PROPS
    else if (all && strcmp(mode, "prop") == 0) { for (int i = 0; i < P_COUNT && nid < 512; ++i) ids[nid++] = prop_info(i).name; }
#endif
#ifdef WITH_ANIMAL
    else if (strcmp(mode, "animal") == 0) { animals_build(detail); nid = expand_animals(argv + 3, argc - 3, ids); }
#endif
    else for (int i = 3; i < argc && nid < 512; ++i) ids[nid++] = argv[i];
    if (!nid) { fprintf(stderr, "nothing to draw\n"); return 1; }
    int cols = nid < 6 ? nid : 6, rows = (nid + cols - 1) / cols;
    W = cols * CELL; H = rows * CELL;
    img = (unsigned char *)malloc((size_t)W * H * 3);
    zb = (float *)malloc(sizeof(float) * W * H);
    for (int i = 0; i < W * H; ++i) { zb[i] = 1e30f; img[i * 3] = bg[0]; img[i * 3 + 1] = bg[1]; img[i * 3 + 2] = bg[2]; }
    for (int k = 0; k < nid; ++k) {
        int first = nmeshes;
        Inst inst[64]; int ni = 0;
        memset(inst, 0, sizeof inst);   /* no flags, no tint */
        if (strcmp(mode, "model") == 0) {
            Model *m = model_get(ids[k]);
            for (int i = 0; i < m->g.n; ++i) { inst[ni].mesh = m->g.h[i]; inst[ni].m = M4::identity(); ++ni; }
        }
#ifdef WITH_PROPS
        else if (strcmp(mode, "prop") == 0) {
            int kind = prop_by_name(ids[k]);
            if (kind < 0) { fprintf(stderr, "no prop %s\n", ids[k]); continue; }
            static MB b; static bool ok; if (!ok) { b.init(&g_perm, 60000, 180000); ok = true; }
            b.reset(); b.detail = 2; b.snow = g_snow;
            prop_build(b, kind, 12345u + k, 1.0f);
            Group g; b.finish(&g);
            for (int i = 0; i < g.n; ++i) { inst[ni].mesh = g.h[i]; inst[ni].m = M4::identity(); ++ni; }
        }
#endif
#ifdef WITH_CHAR
        else if (strcmp(mode, "char") == 0) {
            Look lk; Rng r; r.seed((u32)atoi(ids[k]), "look");
            look_random(&lk, r, -1, -1, -1, -1);
            CharModel cm; char_build(&cm, lk);
            for (int p = 0; p < PART_COUNT; ++p)
                for (int i = 0; i < cm.part[p].n; ++i) { inst[ni].mesh = cm.part[p].h[i]; inst[ni].m = M4::translate(cm.pivot[p].x, cm.pivot[p].y, cm.pivot[p].z); ++ni; }
            fprintf(stderr, "%s: %s %s %s\n", ids[k], dress_name(lk.dress), hat_name(lk.hat), lk.sex ? "woman" : "man");
        }
        else if (strcmp(mode, "pose") == 0) {
            char buf[160]; strncpy(buf, ids[k], sizeof buf - 1); buf[sizeof buf - 1] = 0;
            const char *fld[7] = { "0", "-", "-", "idle", "0", "-", "-" };
            int nf = 0; char *q = buf; fld[nf++] = q;
            for (; *q && nf < 7; ++q) if (*q == ':') { *q = 0; fld[nf++] = q + 1; }
            int dress = strcmp(fld[1], "-") ? dress_by_name(fld[1]) : -1;
            int hat = strcmp(fld[2], "-") ? hat_by_name(fld[2]) : -1;
            int sex = strcmp(fld[5], "-") ? atoi(fld[5]) : -1;
            Look lk; Rng r; r.seed((u32)atoi(fld[0]), "look");
            look_random(&lk, r, sex, -1, dress, hat);
            if (strcmp(fld[6], "creature") == 0) { lk.build = 3; lk.height = 2.2f; lk.skin = 0x7f9a78; lk.hair_col = 0x141412; }
            else if (strcmp(fld[6], "revenant") == 0) lk.skin = 0xa9b0ab;
            CharModel cm; char_build(&cm, lk);
            Pose po; po.act = act_by_name(fld[3]); po.t = (float)atof(fld[4]); po.phase = po.t;
            capturing = true; ncap = 0;
            char_draw(&cm, M4::identity(), po, 0, 0);
            capturing = false;
            for (int i = 0; i < ncap && ni < 64; ++i) { inst[ni].mesh = cap_mesh[i]; memcpy(inst[ni].m.m, cap_model[i], sizeof cap_model[i]); ++ni; }
            fixed_frame = true;
            fprintf(stderr, "%s: %s %s %s age %d %s %s%s, %.2f m (%.2f with hat); body %d head %d arms %d legs %d\n", ids[k],
                    dress_name(lk.dress), hat_name(lk.hat), lk.sex ? "woman" : "man", lk.age, hair_name(lk.hair),
                    beard_name(lk.beard), lk.spectacles ? " spectacles" : "", lk.height, cm.height,
                    part_tris(cm, PART_BODY), part_tris(cm, PART_HEAD), part_tris(cm, PART_ARM_L) + part_tris(cm, PART_ARM_R),
                    part_tris(cm, PART_LEG_L) + part_tris(cm, PART_LEG_R));
        }
#endif
#ifdef WITH_ANIMAL
        else if (strcmp(mode, "animal") == 0) {
            const ACell &c = acells[k];
            AnimalPose po;
            po.act = c.act; po.t = c.t; po.phase = c.t - floorf(c.t); po.look = c.look; po.look_up = c.look_up;
            float tint[4] = { 0.42f, 0.4f, 0.46f, 0.78f };
            bool ghost = ghostly && c.kind == AN_GRIM;
            capturing = true; ncap = 0;
            animal_draw(c.kind, c.var, M4::identity(), po, ghost ? RV_BLEND : 0, ghost ? tint : 0);
            capturing = false;
            int tris = 0;
            for (int i = 0; i < ncap && ni < 60; ++i) {
                Inst &in = inst[ni++];
                in.mesh = cap_mesh[i]; memcpy(in.m.m, cap_model[i], sizeof cap_model[i]);
                in.flags = cap_flags[i]; memcpy(in.tint, cap_tint[i], sizeof in.tint);
                tris += meshes[cap_mesh[i]].ni / 3;
            }
            /* one scale for a kind, centred on what is drawn */
            V3 lo = v3(1e9f, 1e9f, 1e9f), hi = v3(-1e9f, -1e9f, -1e9f);
            for (int q = 0; q < ni; ++q) {
                HostMesh &h = meshes[inst[q].mesh];
                for (int i = 0; i < h.nv; ++i) {
                    V3 p = inst[q].m.point(v3(h.v[i].x, h.v[i].y, h.v[i].z));
                    lo.x = fminf(lo.x, p.x); lo.y = fminf(lo.y, p.y); lo.z = fminf(lo.z, p.z);
                    hi.x = fmaxf(hi.x, p.x); hi.y = fmaxf(hi.y, p.y); hi.z = fmaxf(hi.z, p.z);
                }
            }
            frame_given = true;
            frame_c = (lo + hi) * 0.5f;
            frame_rad = 0.62f * fmaxf(animal_length(c.kind), animal_height(c.kind)) + 0.03f;
            frame_rad = fmaxf(frame_rad, 0.5f * len(hi - lo));   /* wide wings */
            bool air = c.act == AA_FLY || c.act == AA_GLIDE || c.kind == AN_BAT;   /* a bat flies or hangs */
            if (show_mouth) {
                inst_plain(inst[ni], box_mesh(0.012f * animal_length(c.kind) / 0.5f + 0.004f), animal_mouth(c.kind, M4::identity(), po));
                inst[ni].flags = 0x10000; ++ni;
            }
            if (c.act == AA_SWIM || (c.kind == AN_SWAN && c.act == AA_HISS)) {   /* a swan hisses afloat */
                inst_plain(inst[ni], flat_mesh(frame_c, 0.0f, frame_rad * 1.6f, 60, 110, 170, 140), M4::identity());
                inst[ni].flags = 0x10000 | RV_BLEND; ++ni;
            } else if (!air) {
                /* the floor goes first, so a part under it is hidden as in the game */
                for (int q = ni; q > 0; --q) inst[q] = inst[q - 1];
                inst_plain(inst[0], flat_mesh(frame_c, 0.0f, frame_rad * 1.6f, 92, 96, 88, 255), M4::identity());
                inst[0].flags = 0x10000; ++ni;
            }
            fprintf(stderr, "%-22s %.2f long, %.2f high, %.2f wide; ", ids[k], hi.z - lo.z, hi.y, hi.x - lo.x);
            fprintf(stderr, "%d draws, %d triangles, mouth at %.3f %.3f %.3f\n", ncap, tris,
                    animal_mouth(c.kind, M4::identity(), po).m[12], animal_mouth(c.kind, M4::identity(), po).m[13],
                    animal_mouth(c.kind, M4::identity(), po).m[14]);
        }
#endif
        else { fprintf(stderr, "unknown mode %s\n", mode); return 1; }
        (void)first;
        int back = 0, tris = 0;
        render_cell(k, inst, ni, cols, view_yaw, &back, &tris);
        printf("%-24s %5d triangles%s\n", ids[k], tris, back ? "" : "");
        if (back) printf("%-24s   %d triangles wound against their normals\n", "", back);
    }
    write_png(out);
    printf("wrote %s (%dx%d)\n", out, W, H);
    return 0;
}
