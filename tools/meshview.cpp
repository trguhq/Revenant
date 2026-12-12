/* Revenant Arisen: a headless mesh viewer for the host. It builds models,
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
 *   options before the mode: -dN  build people at detail N (0..3); -cN  cells of N pixels;
 *       -zY,R  frame posed people about height Y with radius R (a close look);
 *       -yA  turn the view by A radians (default -0.6); -pA  look down at A radians (0.35)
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
void plat_clear(float, float, float, int, int) {}
void plat_camera(const float *, const float *) {}
void plat_lights(const RvLights *) {}
/* plat_draw calls are captured while posed people are drawn */
static int cap_mesh[64];
static float cap_model[64][16];
static int ncap;
static bool capturing;
void plat_draw(int mesh, const float *model, int, const float *)
{
    if (!capturing || ncap >= 64) return;
    cap_mesh[ncap] = mesh;
    for (int i = 0; i < 16; ++i) cap_model[ncap][i] = model ? model[i] : (i % 5 == 0 ? 1.0f : 0.0f);
    ++ncap;
}
void plat_draw_dyn(const RvVert *, int, const u16 *, int, int) {}
void plat_frame_end(void) {}
int plat_store_write(const char *, const u8 *, u32) { return 0; }
int plat_store_read(const char *, u8 *, u32) { return -1; }
void plat_store_delete(const char *) {}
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

struct Tri { float x[3], y[3], z[3]; float r, g, b, a; };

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
            if (t.a >= 0.99f) zz = z;
            p[0] = (unsigned char)(p[0] * (1 - t.a) + 255 * fminf(1, t.r) * t.a);
            p[1] = (unsigned char)(p[1] * (1 - t.a) + 255 * fminf(1, t.g) * t.a);
            p[2] = (unsigned char)(p[2] * (1 - t.a) + 255 * fminf(1, t.b) * t.a);
        }
}

/* Render the triangles of meshes [first, last) with model matrices into cell c. */
struct Inst { int mesh; M4 m; };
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
            ++*tris;
            if (len(fn) > 1e-9f && dot(norm(fn), nsum) < 0) ++*backfaces;   /* winding disagrees with normals */
            if (area > 0) continue;   /* culled, like the game */
            V3 nn = len(nsum) > 1e-6f ? norm(nsum) : v3(0, 1, 0);
            float l = 0.45f + 0.65f * fmaxf(0, dot(nn, light));
            t.r = nr / 3 * l; t.g = ng / 3 * l; t.b = nb / 3 * l; t.a = na / 3;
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

int main(int argc, char **argv)
{
    while (argc > 1 && argv[1][0] == '-' && (argv[1][1] == 'd' || argv[1][1] == 'c' || argv[1][1] == 'z' || argv[1][1] == 'y' || argv[1][1] == 'p')) {
        if (argv[1][1] == 'y') view_yaw = (float)atof(argv[1] + 2);
        else if (argv[1][1] == 'p') view_pitch = (float)atof(argv[1] + 2);
        else if (argv[1][1] == 'c') CELL = atoi(argv[1] + 2) > 32 ? atoi(argv[1] + 2) : 256;
        else if (argv[1][1] == 'z') { const char *c = strchr(argv[1], ','); frame_y = (float)atof(argv[1] + 2); if (c) frame_r = (float)atof(c + 1); }
#ifdef WITH_CHAR
        else char_set_detail(atoi(argv[1] + 2));
#endif
        ++argv; --argc;
    }
    if (argc < 4) { fprintf(stderr, "usage: meshview [-dN] model|prop|char|pose out.png ids...\n"); return 1; }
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
    else for (int i = 3; i < argc && nid < 512; ++i) ids[nid++] = argv[i];
    if (!nid) { fprintf(stderr, "nothing to draw\n"); return 1; }
    int cols = nid < 6 ? nid : 6, rows = (nid + cols - 1) / cols;
    W = cols * CELL; H = rows * CELL;
    img = (unsigned char *)malloc((size_t)W * H * 3);
    zb = (float *)malloc(sizeof(float) * W * H);
    for (int i = 0; i < W * H; ++i) { zb[i] = 1e30f; img[i * 3] = 46; img[i * 3 + 1] = 52; img[i * 3 + 2] = 60; }
    for (int k = 0; k < nid; ++k) {
        int first = nmeshes;
        Inst inst[64]; int ni = 0;
        if (strcmp(mode, "model") == 0) {
            Model *m = model_get(ids[k]);
            for (int i = 0; i < m->g.n; ++i) { inst[ni].mesh = m->g.h[i]; inst[ni].m = M4::identity(); ++ni; }
        }
#ifdef WITH_PROPS
        else if (strcmp(mode, "prop") == 0) {
            int kind = prop_by_name(ids[k]);
            if (kind < 0) { fprintf(stderr, "no prop %s\n", ids[k]); continue; }
            static MB b; static bool ok; if (!ok) { b.init(&g_perm, 60000, 180000); ok = true; }
            b.reset(); b.detail = 2;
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
