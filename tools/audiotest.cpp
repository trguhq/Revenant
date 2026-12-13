/* Revenant Risen: a headless check of the sound engine on the host. It
 * loads the data as the game does, renders every sound effect, the first
 * 8 seconds of every song and ambient generator, and a crowded moment (eight
 * effects over a song), writes each to a WAV file and prints its peak, RMS
 * and whether it is silent or clipping. It also renders the songs at the
 * SPARCstation's 11025 Hz with 8 voices.
 *
 *   tools/audiotest [datadir [outdir]]
 *
 * datadir defaults to common/data (run from the repository root); outdir to
 * build/audio. Exits 1 if anything that
 * should sound is silent or clips badly.
 * GPL-3.0-or-later; see LICENSE.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../common/src/rv_base.h"
#include "../common/src/rv_data.h"
#include "../common/src/rv_audio.h"
#include "../common/src/rv_plat.h"

/* ---- the platform: memory and messages; the rest does nothing ---- */

static int nlogs;

extern "C" {
void *plat_pages(u32 bytes) { return calloc(1, bytes); }
void plat_log(const char *m) { printf("  log: %s\n", m); ++nlogs; }
void plat_fatal(const char *m) { fprintf(stderr, "fatal: %s\n", m); exit(2); }
int plat_mesh_create(const RvVert *, int, const u16 *, int) { return 0; }
void plat_mesh_free(int) {}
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
u32 plat_entropy(void) { return 0; }
void plat_open_url(const char *) {}
void plat_quit(void) {}
void plat_render_scale(float) {}
}

/* ---- loading ---- */

static char *slurp(const char *path, long *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *t = (char *)malloc((size_t)n + 1);
    if (fread(t, 1, (size_t)n, f) != (size_t)n) n = 0;
    t[n] = 0;
    fclose(f);
    *len = n;
    return t;
}

static bool load(const char *dir, const char *name)
{
    char path[1024];
    long n;
    snprintf(path, sizeof path, "%s/%s", dir, name);
    char *t = slurp(path, &n);
    if (!t) { printf("  (no %s)\n", path); return false; }
    db_add(name, t, (int)n);       /* the database keeps pointers into copies it makes */
    free(t);
    return true;
}

static void load_all(const char *dir)
{
    static const char *sound_files[4] = {"sfx.txt", "instruments.txt", "music.txt", "ambient.txt"};
    bool had[4] = {false, false, false, false};
    char path[1024];
    long n;
    snprintf(path, sizeof path, "%s/manifest.txt", dir);
    char *m = slurp(path, &n);
    if (m) {
        char *p = m;
        while (*p) {
            char *e = p;
            while (*e && *e != '\n') ++e;
            char save = *e;
            *e = 0;
            char *a = p, *b = e;
            while (a < b && (*a == ' ' || *a == '\t' || *a == '\r')) ++a;
            while (b > a && (b[-1] == ' ' || b[-1] == '\t' || b[-1] == '\r')) *--b = 0;
            int len = (int)(b - a);
            if (len > 4 && *a != '#' && !strcmp(a + len - 4, ".txt")) {
                load(dir, a);
                for (int i = 0; i < 4; ++i) if (!strcmp(a, sound_files[i])) had[i] = true;
            }
            *e = save;
            p = *e ? e + 1 : e;
        }
        free(m);
    } else printf("  (no manifest in %s)\n", dir);
    for (int i = 0; i < 4; ++i) if (!had[i]) load(dir, sound_files[i]);
}

/* ---- rendering and measuring ---- */

struct Take {
    short *s;
    long frames, cap;
};

static void take_reset(Take &t) { t.frames = 0; }

static void render(Take &t, int rate, double secs)
{
    long want = (long)(secs * rate);
    if (t.frames + want > t.cap) {
        t.cap = (t.frames + want) * 2 + 4096;
        t.s = (short *)realloc(t.s, sizeof(short) * 2 * (size_t)t.cap);
    }
    /* the web asks 1024 frames at a time; odd sizes test partial blocks */
    long done = 0;
    int chunk = 0;
    static const int chunks[5] = {1024, 512, 333, 1024, 77};
    while (done < want) {
        int n = chunks[chunk++ % 5];
        if (n > want - done) n = (int)(want - done);
        audio_mix(t.s + 2 * (t.frames + done), n, rate);
        done += n;
    }
    t.frames += want;
}

static void put32(FILE *f, u32 v) { fputc(v & 255, f); fputc((v >> 8) & 255, f); fputc((v >> 16) & 255, f); fputc(v >> 24, f); }
static void put16(FILE *f, u32 v) { fputc(v & 255, f); fputc((v >> 8) & 255, f); }

static void write_wav(const char *path, const Take &t, int rate)
{
    FILE *f = fopen(path, "wb");
    if (!f) { printf("  cannot write %s\n", path); return; }
    u32 bytes = (u32)t.frames * 4u;
    fwrite("RIFF", 1, 4, f); put32(f, 36 + bytes); fwrite("WAVE", 1, 4, f);
    fwrite("fmt ", 1, 4, f); put32(f, 16); put16(f, 1); put16(f, 2); put32(f, (u32)rate);
    put32(f, (u32)rate * 4u); put16(f, 4); put16(f, 16);
    fwrite("data", 1, 4, f); put32(f, bytes);
    for (long i = 0; i < t.frames * 2; ++i) put16(f, (u16)t.s[i]);
    fclose(f);
}

struct Stats {
    int peak;
    double rms, rms_active, dur;   /* dur: seconds from first to last sample above -60 dB */
    long hot, clip;                /* samples in the soft limit, samples at full */
    double lr;                     /* left minus right in dB */
};

static Stats measure(const Take &t, int rate)
{
    Stats s;
    memset(&s, 0, sizeof s);
    double sum = 0, suml = 0, sumr = 0;
    long first = -1, last = -1;
    for (long i = 0; i < t.frames; ++i) {
        int l = t.s[2 * i], r = t.s[2 * i + 1];
        int a = abs(l) > abs(r) ? abs(l) : abs(r);
        if (a > s.peak) s.peak = a;
        if (a > 24576) ++s.hot;
        if (a >= 32760) ++s.clip;
        if (a > 33) { if (first < 0) first = i; last = i; }
        sum += (double)l * l + (double)r * r;
        suml += (double)l * l;
        sumr += (double)r * r;
    }
    s.rms = t.frames ? sqrt(sum / (2.0 * t.frames)) : 0;
    if (first >= 0) {
        double sa = 0;
        for (long i = first; i <= last; ++i) sa += (double)t.s[2 * i] * t.s[2 * i] + (double)t.s[2 * i + 1] * t.s[2 * i + 1];
        s.rms_active = sqrt(sa / (2.0 * (last - first + 1)));
        s.dur = (double)(last - first + 1) / rate;
    }
    s.lr = (suml > 0 && sumr > 0) ? 10 * log10(suml / sumr) : 0;
    return s;
}

static double db(double x) { return x > 0 ? 20 * log10(x / 32768.0) : -999; }

static int problems;

static void report(const char *kind, const char *id, const Take &t, int rate, const char *dir, bool may_be_silent)
{
    Stats s = measure(t, rate);
    char path[1024];
    snprintf(path, sizeof path, "%s/%s_%s.wav", dir, kind, id);
    write_wav(path, t, rate);
    const char *verdict = "ok";
    if (s.peak < 33) verdict = may_be_silent ? "silent (expected)" : "SILENT";
    else if (s.clip > t.frames / 1000) verdict = "CLIPPING";
    else if (s.hot > t.frames / 50) verdict = "hot (soft-limited)";
    else if (s.peak < 600) verdict = "quiet";
    if (!strcmp(verdict, "SILENT") || !strcmp(verdict, "CLIPPING")) ++problems;
    printf("%-8s %-22s peak %6d (%6.1f dB)  rms %5.0f (%6.1f dB, active %6.1f dB)  %5.2fs  L-R %+5.1f dB  %s\n",
           kind, id, s.peak, db(s.peak), s.rms, db(s.rms), db(s.rms_active), s.dur, s.lr, verdict);
}

/* lets everything die away, so the next take starts from silence */
static void settle(int rate)
{
    Take t;
    memset(&t, 0, sizeof t);
    snd_stop_all();
    music_play(0);
    for (int i = 0; i < 40; ++i) {
        take_reset(t);
        render(t, rate, 0.5);
        Stats s = measure(t, rate);
        if (s.peak == 0 && i > 5) break;
    }
    free(t.s);
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "common/data";
    const char *out = argc > 2 ? argv[2] : "build/audio";
    char cmd[1200];
    snprintf(cmd, sizeof cmd, "mkdir -p '%s'", out);
    if (system(cmd) != 0) printf("  cannot make %s\n", out);

    g_perm.init(64u << 20, "perm");
    g_world.init(1u << 20, "world");
    g_frame.init(1u << 20, "frame");
    db_init();
    load_all(dir);
    db_done();
    audio_init(16);
    audio_levels(1, 1, 1, true);

    const int rate = 22050;
    Take t;
    memset(&t, 0, sizeof t);

    /* every sound effect, alone */
    const Rec *const *r;
    int n = db_recs("sfx", &r);
    printf("\n%d sound effects at %d Hz, 16 voices:\n", n, rate);
    for (int i = 0; i < n; ++i) {
        const Rec *x = r[i];
        bool loop = x->has("loop") && rv_atoi(x->get("loop")) != 0;
        int h = loop ? snd_loop(x->id) : snd_play(x->id);
        take_reset(t);
        if (h < 0) { printf("sfx      %-22s did not start\n", x->id); ++problems; continue; }
        if (loop) {
            render(t, rate, 3.0);
            if (!snd_playing(h)) printf("  %s: a loop that stopped by itself\n", x->id);
            snd_stop(h);
        }
        double secs = 0;
        while (snd_playing(h) && secs < 12.0) { render(t, rate, 0.1); secs += 0.1; }
        if (snd_playing(h)) printf("  %s: still playing after 12 s\n", x->id);
        render(t, rate, 0.3);   /* the room's echo */
        report("sfx", x->id, t, rate, out, x->count("layer") == 0);
        settle(rate);
    }

    /* songs and ambient music: the first 8 seconds */
    n = db_recs("song", &r);
    printf("\n%d songs, first 8 s:\n", n);
    for (int i = 0; i < n; ++i) {
        music_play(r[i]->id);
        take_reset(t);
        render(t, rate, 8.0);
        report("song", r[i]->id, t, rate, out, r[i]->count("notes") == 0);
        settle(rate);
    }
    const Rec *const *ra;
    int na = db_recs("ambient", &ra);
    printf("\n%d ambient generators, first 8 s:\n", na);
    for (int i = 0; i < na; ++i) {
        music_play(ra[i]->id);
        take_reset(t);
        render(t, rate, 8.0);
        bool none = !ra[i]->has("drone") && !ra[i]->has("pad") && !ra[i]->has("melody") && !ra[i]->has("bell");
        report("ambient", ra[i]->id, t, rate, out, none);
        settle(rate);
    }

    /* a crowded moment: a song, then eight effects at once */
    const Rec *const *rs;
    int nfx = db_recs("sfx", &rs);
    if (n > 0 || nfx > 0) {
        printf("\ncrowded: a song with 8 effects over it:\n");
        if (n > 0) music_play(r[0]->id);
        else if (na > 0) music_play(ra[0]->id);
        take_reset(t);
        render(t, rate, 1.0);
        for (int i = 0, k = 0; k < 8 && i < nfx; ++i) {
            const Rec *x = rs[(i * 7) % nfx];
            if (x->has("loop") && rv_atoi(x->get("loop")) != 0) continue;
            snd_play(x->id, 1.0f, (float)(k % 3) - 1.0f, 1.0f);
            ++k;
        }
        render(t, rate, 4.0);
        report("mix", "crowded", t, rate, out, false);
        /* a cross-fade from one piece to another */
        if (n + na > 1) {
            take_reset(t);
            render(t, rate, 2.0);
            music_play(n > 1 ? r[1]->id : ra[0]->id);
            render(t, rate, 4.0);
            report("mix", "crossfade", t, rate, out, false);
        }
        settle(rate);
    }

    /* the SPARCstation: 11025 Hz, 8 voices */
    audio_init(8);
    printf("\nat 11025 Hz with 8 voices:\n");
    for (int i = 0; i < n; ++i) {
        music_play(r[i]->id);
        take_reset(t);
        render(t, 11025, 8.0);
        report("sun", r[i]->id, t, 11025, out, r[i]->count("notes") == 0);
        settle(11025);
    }
    for (int i = 0; i < na && i < 4; ++i) {
        music_play(ra[i]->id);
        take_reset(t);
        render(t, 11025, 8.0);
        report("sun", ra[i]->id, t, 11025, out, false);
        settle(11025);
    }

    /* what must not crash */
    printf("\nunknown ids: snd_play %d, snd_loop %d, music_for(\"nothing\") %s\n",
           snd_play("no_such_sound"), snd_loop(""), music_for("no_such_tag", 1, true) ? "found" : "none");
    snd_stop(-1); snd_stop(12345); snd_set(-7, 1, 0);
    music_play("no_such_song");
    take_reset(t);
    render(t, 8000, 0.2);
    render(t, 48000, 0.2);
    static const char *tags[6] = {"title", "church", "night", "danger", "cemetery", "ending_sad"};
    for (int i = 0; i < 6; ++i) {
        const char *a = music_for(tags[i], 7, true), *b = music_for(tags[i], 7, false);
        printf("music_for(%s): song first %s, ambient first %s\n", tags[i], a ? a : "-", b ? b : "-");
    }
    printf("\n%d problem(s); WAV files in %s\n", problems, out);
    free(t.s);
    return problems ? 1 : 0;
}
