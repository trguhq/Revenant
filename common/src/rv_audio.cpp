/* Revenant Risen: sound. What is played is specified in the sound section
 * of docs/data-format.md: sound effects (sfx.txt), instruments
 * (instruments.txt), songs (music.txt) and procedural music (ambient.txt).
 *
 * Every sound is made on the processor as xglbench's cgsixdemo makes its
 * own (see sound.c there): a carrier sine whose phase is pushed back and
 * forth by a modulator sine (Chowning, 1973), with optional noise.
 *
 * The SPARCstation's compiler calls a subroutine for every multiply, so the
 * loops that make samples only add, shift and look up, as Yamaha's OPL chips
 * did. A wave is kept as how far below full it is, in 256ths of a halving;
 * loudness is counted the same way, so turning a wave down is an addition,
 * and one table of 256 powers of two turns the sum back into a sample. A
 * sound dying away evenly is then one more addition a sample. Whatever needs
 * multiplying -- pitch glides and vibrato, the modulation index moving,
 * tremolo, the curve of an attack, levels and panning -- is worked out once
 * a block of 32 or 64 frames, and the sample loops step evenly from one
 * block's values to the next.
 *
 * The parts, from the bottom up: tables; the data, parsed once at
 * audio_init; voices and their sample loops; sound effects; songs and
 * ambient music on two decks that cross-fade; the room's echo; the mix.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_audio.h"
#include "rv_data.h"

namespace {

/* -------------------------------------------------------------- constants */

enum {
    MAXVOICES = 32,             /* the most audio_init allows */
    NGHOST = 6,                 /* taken-over voices, fading for a block */
    MAXSND = 64,                /* sound effects at once */
    BLOCK_MAX = 64,
    WBITS = 11,
    WLEN = 1 << WBITS,          /* a wave table has 2048 steps a turn */
    WSHIFT = 32 - WBITS,        /* phase >> WSHIFT is the step */
    OCT = 256,                  /* loudness: 256ths of a halving */
    WSIL = 14 * OCT,            /* a wave table's silence */
    AMAX = 18 * OCT - 1,        /* a voice turned all the way down */
    ADONE = 17 * OCT,           /* below one step of the output */
    BASE = 5 * OCT / 2,         /* headroom: a full voice is 1/5.7 of the range */
    MOD_SHIFT = 14,             /* a full modulator, 2^20, pushes 4 turns: 25.1 rad */
    FB_SHIFT = 5,               /* feedback fb: last two outputs << (5 + fb) */
    OUT_SHIFT = 4,              /* the mix is kept 16 times finer than the output */
    KNEE = 24576,               /* soft limiting starts here */
    CLIP_STEP = 5,
    CLIP_N = 2048,
    LIMIT = 30000,              /* a block peaking above this turns the mix down */
    ECHO_MAX = 2400,            /* frames: 44 ms at 48 kHz, with room */
    SMEAR_MAX = 320,
    MAXPARTS = 16,
    MAXCHORD = 8,
    MAXSCALE = 12,
    MAXNOTES = 4096,            /* notes in one part */
    NOISE_TAPS = 0x420000,      /* x^23 + x^18 + 1 */
    G_SFX = 0,                  /* voice groups: a sound effect, */
    G_DECK = 1,                 /* music deck 0 or 1, */
    G_ORPHAN = 3                /* or a voice whose owner has gone */
};

const float AMAXF = (float)AMAX;
const float FADE60 = 2551.6f;           /* 60 dB in 256ths of a halving */
const float MAX_INDEX = 25.132741f;     /* radians a full modulator pushes */
const float FOREVER = 1.0e30f;
const float XFADE = 2.0f;               /* seconds music takes to cross-fade */
const float LN2 = 0.69314718f;
const float ECHO_RING = 0.9f;           /* seconds the room takes to die away 60 dB */

inline float lg2(float x) { return rv_log(x) * 1.44269504f; }
inline float ex2(float x) { return rv_exp(x * LN2); }
inline float fmin2(float a, float b) { return a < b ? a : b; }
inline float fmax2(float a, float b) { return a > b ? a : b; }

/* How far below full a level 0..1 is (can be negative above 1). */
float att_of(float level)
{
    if (!(level > 1.0e-6f)) return AMAXF;
    return -lg2(level) * OCT;
}

/* A number from outside kept in lo..hi; one that is not a number is def. */
float sane(float x, float lo, float hi, float def)
{
    if (!(x == x)) return def;
    return x < lo ? lo : x > hi ? hi : x;
}

int clampa(float a)
{
    if (!(a > 0.0f)) return 0;
    if (a > AMAXF) return AMAX;
    return (int)a;
}

/* ----------------------------------------------------------------- tables */

u16 wave_tab[4][WLEN];      /* how far below full, top bit the sign */
u32 exp_tab[256];           /* 2^20 times 2^(-i/256) */
float lfo_tab[256];         /* a sine for the slow oscillators, worked a block */
u16 clip_tab[CLIP_N];       /* the soft limit above KNEE */
bool tables_ready;

/* A sample `a` below full; a is 0 to 8191, so the shift is under 32. */
#define EXPV(a) ((int)(exp_tab[(a) & 255] >> ((a) >> 8)))

void make_tables()
{
    if (tables_ready) return;
    for (int i = 0; i < 256; ++i)
        exp_tab[i] = (u32)(1048576.0f * rv_exp(-(float)i * (LN2 / OCT)) + 0.5f);
    for (int i = 0; i < WLEN; ++i) {
        float s = rv_sin(((float)i + 0.5f) * (RV_TAU / (float)WLEN));
        int a = clampa(-lg2(rv_fabs(s)) * OCT + 0.5f);
        if (a > WSIL) a = WSIL;
        u16 sign = s < 0 ? 0x8000 : 0;
        int quarter = i / (WLEN / 4);
        wave_tab[0][i] = (u16)(a | sign);                               /* sine */
        wave_tab[1][i] = (u16)(i < WLEN / 2 ? a : WSIL);                /* half sine */
        wave_tab[2][i] = (u16)a;                                        /* absolute sine */
        wave_tab[3][i] = (u16)((quarter & 1) ? WSIL : a);               /* quarter sine */
    }
    for (int i = 0; i < 256; ++i) lfo_tab[i] = rv_sin((float)i * (RV_TAU / 256.0f));
    for (int i = 0; i < CLIP_N; ++i) {
        float room = 32767.0f - KNEE, u = (float)(i << CLIP_STEP) / room;
        float th = 1.0f - 2.0f / (rv_exp(2.0f * u) + 1.0f);
        clip_tab[i] = (u16)(KNEE + room * th);
    }
    tables_ready = true;
}

inline float lfo(float turns) { return lfo_tab[(int)(turns * 256.0f) & 255]; }
inline float wrap1(float x) { return x - rv_floor(x); }

/* ------------------------------------------------------------------- data */

struct Layer {
    float freq, freq2, glide, bend, fmul, detune, ratio, modhz;
    float index, index2, idecay;
    float a, d, s, r, len, vol;
    float noise, ncolor, nhz;
    float vib, vibhz, trem, tremhz, delay;
    int fb, wave, mwave;
    bool glides;                /* freq2 differs from freq */
};

struct Sfx {
    const char *id;
    Layer *layer;
    int nlayer;
    int repeat;
    float every, jitter, vjitter, gain, pan;
    bool loop;
    bool timed;                 /* has `every` or `repeat`: held, it repeats */
};

struct Inst {
    const char *id;
    Layer *layer;
    int nlayer;
};

struct Note {
    int ticks;
    int n;                      /* pitches; 0 is a rest */
    u8 p[MAXCHORD];             /* MIDI note numbers */
};

struct Part {
    int inst;
    float vol, pan, gate;
    int oct;
    Note *note;
    int nnote;
    int len;                    /* ticks */
    bool repeats;               /* short enough to go round within the song */
};

struct Song {
    const char *id, *use;
    float tempo;
    int tpb;
    Part part[MAXPARTS];
    int npart;
    int len;
};

struct Role {
    int inst;                   /* -1: not used */
    float vol, every, density, chance;
    int base;                   /* MIDI note of the scale's first step */
};

enum { R_DRONE, R_PAD, R_MELODY, R_BELL, NROLES };

struct Amb {
    const char *id, *use;
    float tempo;
    int root;
    int scale[MAXSCALE];
    int nscale;
    int fifth;                  /* the scale step a fifth up, or about it */
    Role role[NROLES];
};

Sfx *sfxs;
int nsfx;
Inst *insts;
int ninst;
Song *songs;
int nsong;
Amb *ambs;
int namb;
Layer default_layer;
bool parsed;

float kvc(const char *s, const char *k, float def, float lo, float hi)
{
    return rv_clampf(kv_f(s, k, def), lo, hi);
}

bool kv_has(const char *s, const char *k)
{
    char tmp[8];
    return kv_s(s, k, tmp, sizeof tmp);
}

int wave_of(const char *s, const char *k)
{
    char w[16];
    if (!kv_s(s, k, w, sizeof w)) return 0;
    if (rv_isdigit(w[0])) return rv_clamp(rv_atoi(w), 0, 3);
    if (rv_starts(w, "half")) return 1;
    if (rv_starts(w, "abs")) return 2;
    if (rv_starts(w, "quarter") || rv_starts(w, "pulse")) return 3;
    return 0;
}

void parse_layer(Layer &L, const char *s, bool inst)
{
    L.freq = inst ? 440.0f : kvc(s, "freq", 440.0f, 1.0f, 20000.0f);
    L.freq2 = inst ? L.freq : kvc(s, "freq2", L.freq, 1.0f, 20000.0f);
    L.glides = L.freq2 != L.freq;
    L.glide = kvc(s, "glide", 0.0f, 0.0f, 60000.0f);
    L.bend = kvc(s, "bend", 0.0f, -48.0f, 48.0f);
    L.fmul = kvc(s, "fmul", 1.0f, 0.001f, 64.0f);
    L.detune = kvc(s, "detune", 0.0f, -2400.0f, 2400.0f);
    L.ratio = kvc(s, "ratio", 1.0f, 0.0f, 64.0f);
    L.modhz = kvc(s, "modhz", 0.0f, 0.0f, 20000.0f);
    L.index = kvc(s, "index", 0.0f, 0.0f, 25.0f);
    L.index2 = kvc(s, "index2", L.index, 0.0f, 25.0f);
    L.idecay = kvc(s, "idecay", 0.0f, 0.0f, 60000.0f);
    L.fb = (int)kvc(s, "fb", 0.0f, 0.0f, 7.0f);
    L.wave = wave_of(s, "wave");
    L.mwave = wave_of(s, "mwave");
    L.a = kvc(s, "a", 5.0f, 0.0f, 30000.0f);
    L.d = kvc(s, "d", 100.0f, 0.0f, 60000.0f);
    L.s = kvc(s, "s", 0.7f, 0.0f, 1.0f);
    L.r = kvc(s, "r", 100.0f, 0.0f, 30000.0f);
    L.len = inst ? 0.0f : kvc(s, "len", 200.0f, 0.0f, 600000.0f);
    L.vol = kvc(s, "vol", 1.0f, 0.0f, 4.0f);
    L.noise = kvc(s, "noise", 0.0f, 0.0f, 1.0f);
    L.ncolor = kvc(s, "ncolor", 0.0f, 0.0f, 0.999f);
    L.nhz = kvc(s, "nhz", 0.0f, 0.0f, 96000.0f);
    L.vib = kvc(s, "vib", 0.0f, 0.0f, 2400.0f);
    L.vibhz = kvc(s, "vibhz", 5.0f, 0.0f, 100.0f);
    L.trem = kvc(s, "trem", 0.0f, 0.0f, 1.0f);
    L.tremhz = kvc(s, "tremhz", 4.0f, 0.0f, 100.0f);
    L.delay = kvc(s, "delay", 0.0f, 0.0f, 60000.0f);
    /* index2 without idecay, freq2 without glide: the move takes the
     * sound's length rather than no time at all (worked out at the start) */
    if (!kv_has(s, "index2")) L.index2 = L.index;
}

void parse_layers(const Rec *r, Layer *&out, int &n, bool inst)
{
    n = r->count("layer");
    out = g_perm.make<Layer>(n);
    for (int i = 0; i < n; ++i) parse_layer(out[i], r->get("layer", i), inst);
}

int find_inst(const char *id)
{
    for (int i = 0; i < ninst; ++i) if (rv_streq(insts[i].id, id)) return i;
    return -1;
}

/* A pitch such as C4, F#3, Bb5 or c-1 as a MIDI note (A4 is 69): -1 if it
 * is not one, -2 for a rest. */
int parse_pitch(const char *s, int n)
{
    static const int base[7] = {9, 11, 0, 2, 4, 5, 7};   /* A B C D E F G */
    if (n <= 0) return -1;
    int c = rv_toupper(s[0]);
    if (c == 'R' && (n == 1 || (n == 4 && !rv_strncmp(s, "rest", 4)))) return -2;
    if (c < 'A' || c > 'G') return -1;
    int semi = base[c - 'A'], i = 1;
    while (i < n && (s[i] == '#' || s[i] == 'b' || s[i] == 's')) { semi += s[i] == 'b' ? -1 : 1; ++i; }
    bool neg = false;
    if (i < n && s[i] == '-') { neg = true; ++i; }
    if (i >= n || !rv_isdigit(s[i])) return -1;
    int oct = 0;
    while (i < n && rv_isdigit(s[i])) oct = oct * 10 + (s[i++] - '0');
    if (i != n || oct > 12) return -1;
    if (neg) oct = -oct;
    int m = 12 * (oct + 1) + semi;
    return m < 0 || m > 127 ? -1 : m;
}

inline bool note_sep(int c) { return rv_isspace(c) || c == '|' || c == ','; }

/* Appends the notes of one `notes:` line. A bad pitch is a rest of its
 * length, so that what follows keeps its time. */
void parse_notes(const char *s, Note *out, int &n, int &last, int &bad)
{
    const char *p = s;
    while (*p) {
        while (*p && note_sep(*p)) ++p;
        if (!*p) break;
        Note nt;
        rv_memset(&nt, 0, sizeof nt);
        bool wrong = false;
        if (*p == '[') {
            ++p;
            while (*p && *p != ']') {
                while (*p && note_sep(*p)) ++p;
                const char *q = p;
                while (*q && !note_sep(*q) && *q != ']') ++q;
                if (q > p) {
                    int m = parse_pitch(p, (int)(q - p));
                    if (m >= 0 && nt.n < MAXCHORD) nt.p[nt.n++] = (u8)m;
                    else if (m != -2) wrong = true;
                }
                p = q;
            }
            if (*p == ']') ++p;
            else wrong = true;
        } else {
            const char *q = p;
            while (*q && !note_sep(*q) && *q != ':' && *q != '[') ++q;
            int m = parse_pitch(p, (int)(q - p));
            if (m >= 0) nt.p[nt.n++] = (u8)m;
            else if (m != -2) wrong = true;
            p = q;
        }
        int ticks = last;
        if (*p == ':') {
            ++p;
            if (rv_isdigit(*p) || *p == '.') {
                float t = rv_atof(p);
                ticks = (int)(t + 0.5f);
                if (ticks < 1) { ticks = last; wrong = true; }
                else last = ticks;
            } else wrong = true;
            while (*p && !note_sep(*p) && *p != '[') ++p;
        } else if (*p && !note_sep(*p) && *p != '[') {
            wrong = true;
            while (*p && !note_sep(*p) && *p != '[') ++p;
        }
        if (wrong) ++bad;
        if (n >= MAXNOTES) { ++bad; continue; }
        nt.ticks = rv_min(ticks, 1 << 20);
        out[n++] = nt;
    }
}

void parse_part_params(Part &pt, const char *s)
{
    char inst[64];
    pt.inst = -1;
    if (kv_s(s, "inst", inst, sizeof inst)) {
        pt.inst = find_inst(inst);
        if (pt.inst < 0) rv_log("audio: no instrument %s", inst);
    }
    pt.vol = kvc(s, "vol", 1.0f, 0.0f, 4.0f);
    pt.pan = kvc(s, "pan", 0.0f, -1.0f, 1.0f);
    pt.gate = kvc(s, "gate", 0.9f, 0.01f, 4.0f);
    pt.oct = (int)rv_clampf(kv_f(s, "oct", 0.0f), -6.0f, 6.0f);
}

void parse_song(Song &sg, const Rec *r)
{
    static Note tmp[MAXNOTES];
    sg.id = r->id;
    sg.use = r->get_def("use", "");
    sg.tempo = rv_clampf(r->getf("tempo", 100.0f), 10.0f, 600.0f);
    sg.tpb = rv_clamp(r->geti("tpb", 4), 1, 192);
    sg.npart = 0;
    sg.len = 0;
    int cur = -1, n = 0, last = sg.tpb, bad = 0;
    for (int i = 0; i <= r->nf; ++i) {
        const char *k = i < r->nf ? r->f[i].key : "part";
        bool end = i == r->nf;
        if (!rv_streq(k, "part") && !rv_streq(k, "notes")) continue;
        if (rv_streq(k, "part")) {
            if (cur >= 0) {             /* close the part before */
                Part &pt = sg.part[cur];
                pt.note = g_perm.make<Note>(n);
                rv_memcpy(pt.note, tmp, sizeof(Note) * (u32)n);
                pt.nnote = n;
                pt.len = 0;
                for (int j = 0; j < n; ++j) pt.len += tmp[j].ticks;
            }
            if (end) break;
            if (sg.npart == MAXPARTS) { cur = -2; continue; }
            cur = sg.npart++;
            parse_part_params(sg.part[cur], r->f[i].val);
            n = 0;
            last = sg.tpb;
            continue;
        }
        if (cur == -2) continue;
        if (cur < 0) {                  /* notes before any part: a plain one */
            cur = sg.npart++;
            parse_part_params(sg.part[cur], "");
            n = 0;
        }
        parse_notes(r->f[i].val, tmp, n, last, bad);
    }
    for (int i = 0; i < sg.npart; ++i) sg.len = rv_max(sg.len, sg.part[i].len);
    for (int i = 0; i < sg.npart; ++i) sg.part[i].repeats = sg.part[i].len > 0 && sg.part[i].len * 2 <= sg.len;
    if (bad) rv_log("audio: song %s: %d notes not understood", sg.id, bad);
}

/* Where a role plays: so many octaves from the root, then folded into
 * lo..hi so that a low root's drone is still heard and a high root's bell
 * is not shrill; oct=n on the line puts it n octaves from the root. */
void parse_role(Role &ro, const char *s, int root, int oct, int lo, int hi, float every)
{
    char inst[64];
    ro.inst = -1;
    if (!s) return;
    if (kv_s(s, "inst", inst, sizeof inst)) {
        ro.inst = find_inst(inst);
        if (ro.inst < 0) rv_log("audio: no instrument %s", inst);
    }
    if (ro.inst < 0) ro.inst = ninst;           /* the plain instrument */
    ro.vol = kvc(s, "vol", 0.7f, 0.0f, 4.0f);
    ro.every = kvc(s, "every", every, 1.0f, 256.0f);
    ro.density = kvc(s, "density", 0.5f, 0.0f, 1.0f);
    ro.chance = kvc(s, "chance", 0.15f, 0.0f, 1.0f);
    ro.base = root + 12 * oct;
    if (kv_has(s, "oct")) ro.base = root + 12 * (int)rv_clampf(kv_f(s, "oct", 0.0f), -4.0f, 4.0f);
    else {
        while (ro.base < lo) ro.base += 12;
        while (ro.base > hi) ro.base -= 12;
    }
}

void parse_amb(Amb &a, const Rec *r)
{
    a.id = r->id;
    a.use = r->get_def("use", "");
    a.tempo = rv_clampf(r->getf("tempo", 60.0f), 10.0f, 400.0f);
    a.root = rv_clamp(r->geti("root", 50), 12, 108);
    /* the scale: semitones above the root, as distinct steps in an octave */
    bool have[12];
    for (int i = 0; i < 12; ++i) have[i] = false;
    const char *sc = r->get("scale");
    int nw = rv_nwords(sc);
    for (int i = 0; i < nw; ++i) {
        char w[16];
        rv_word(sc, i, w, sizeof w);
        if (!rv_isdigit(w[0]) && w[0] != '-') continue;
        int v = rv_atoi(w);
        have[((v % 12) + 12) % 12] = true;
    }
    have[0] = true;
    a.nscale = 0;
    for (int i = 0; i < 12; ++i) if (have[i]) a.scale[a.nscale++] = i;
    if (a.nscale < 2) {                         /* no scale: aeolian */
        static const int aeolian[7] = {0, 2, 3, 5, 7, 8, 10};
        a.nscale = 7;
        for (int i = 0; i < 7; ++i) a.scale[i] = aeolian[i];
    }
    a.fifth = a.nscale / 2;
    for (int i = 0; i < a.nscale; ++i) if (a.scale[i] == 7) a.fifth = i;
    parse_role(a.role[R_DRONE], r->get("drone"), a.root, 0, 36, 60, 16.0f);
    parse_role(a.role[R_PAD], r->get("pad"), a.root, 1, 48, 72, 8.0f);
    parse_role(a.role[R_MELODY], r->get("melody"), a.root, 1, 63, 82, 1.0f);
    parse_role(a.role[R_BELL], r->get("bell"), a.root, 2, 67, 88, 1.0f);
}

void parse_all()
{
    const Rec *const *r;
    int n;
    parse_layer(default_layer, "", true);       /* the doc's defaults: a plain sine */

    n = db_recs("instrument", &r);
    /* one more at the end: a plain sine, for parts naming no instrument */
    insts = g_perm.make<Inst>(n + 1);
    ninst = 0;
    for (int i = 0; i < n; ++i) {
        Inst &in = insts[ninst++];
        in.id = r[i]->id;
        parse_layers(r[i], in.layer, in.nlayer, true);
    }
    insts[ninst].id = "";
    insts[ninst].layer = &default_layer;
    insts[ninst].nlayer = 1;

    n = db_recs("sfx", &r);
    sfxs = g_perm.make<Sfx>(n);
    nsfx = n;
    for (int i = 0; i < n; ++i) {
        Sfx &s = sfxs[i];
        s.id = r[i]->id;
        parse_layers(r[i], s.layer, s.nlayer, false);
        s.repeat = rv_clamp(r[i]->geti("repeat", 1), 1, 10000);
        s.every = rv_clampf(r[i]->getf("every", 0.0f), 0.0f, 600000.0f);
        s.jitter = rv_clampf(r[i]->getf("jitter", 0.0f), 0.0f, 2400.0f);
        s.vjitter = rv_clampf(r[i]->getf("vjitter", 0.0f), 0.0f, 1.0f);
        s.gain = rv_clampf(r[i]->getf("gain", 1.0f), 0.0f, 4.0f);
        s.pan = rv_clampf(r[i]->getf("pan", 0.0f), -1.0f, 1.0f);
        const char *lp = r[i]->get("loop");
        s.loop = lp && (rv_atoi(lp) != 0 || lp[0] == 'y' || lp[0] == 't');
        s.timed = s.every > 0.0f || s.repeat > 1;
        if (s.every <= 0.0f) {                  /* repeats come one after another */
            float longest = 50.0f;
            for (int j = 0; j < s.nlayer; ++j)
                longest = fmax2(longest, s.layer[j].delay + s.layer[j].len);
            s.every = longest;
        }
    }

    n = db_recs("song", &r);
    songs = g_perm.make<Song>(n);
    nsong = n;
    for (int i = 0; i < n; ++i) parse_song(songs[i], r[i]);

    n = db_recs("ambient", &r);
    ambs = g_perm.make<Amb>(n);
    namb = n;
    for (int i = 0; i < n; ++i) parse_amb(ambs[i], r[i]);

    parsed = true;
    rv_log("audio: %d sfx, %d instruments, %d songs, %d ambient", nsfx, ninst, nsong, namb);
}

/* ----------------------------------------------------------------- voices */

struct Voice {
    /* what the sample loops use */
    u32 cph, cstep, mph, mstep;     /* carrier and modulator phase; 2^32 a turn */
    int al, ar;                     /* the tone, how far below full on each side */
    int nl, nr;                     /* the noise's */
    int ma;                         /* the modulator: the index, as how far below 25 rad */
    int fb1, fb2, fbsh;             /* the modulator's last two outputs, feedback shift */
    u32 lfsr, nph, nstep;           /* noise, and the phase that says when it moves */
    int nsg, nyl, nyr;              /* noise sign, filtered noise each side */
    int nk1, nk2, nm2;              /* the noise filter: two shifts, the second masked */
    const u16 *cw, *mw;             /* carrier and modulator waves */
    /* the rest, used once a block */
    const Layer *L;
    int live, ghost, dying, wait;
    int fm, noise, inst;
    int group, owner;
    u32 serial;
    float t;                        /* seconds since it started */
    float hz;                       /* its frequency with fmul, detune, pitch */
    float gl_oct, gl_t;             /* glide: octaves, seconds */
    float bend, bend_t;             /* bend: octaves, seconds */
    float idec;                     /* seconds the index takes */
    float satt;                     /* sustain, how far below full; < 0 dies away */
    float trel, arel, relrate;      /* release: when, from what, how fast a second */
    float volatt, fmatt, natt, ncomp;
    int pl, pr;                     /* pan, each side */
    float own;                      /* its owner's level, last block */
    int opl, opr;
    float vibph, tremph;
    float nhz;
    int nrate;                      /* the rate the noise filter suits */
    float lvl;                      /* how loud it is or is about to be, for taking */
};

Voice voices[MAXVOICES];
Voice ghosts[NGHOST];
int nvoices;
u32 serial;
bool ready;

int g_rate, g_block, g_bshift;
float g_inv_rate;
int mixL[BLOCK_MAX], mixR[BLOCK_MAX];

/* levels: what was asked, and what is heard (moved there smoothly) */
float want_master = 1.0f, want_sfx = 1.0f, want_music = 1.0f, want_ui = 0.6f;
bool music_on = true;
float lv_sfx = 1.0f, lv_music = 1.0f, lv_ui = 0.6f;
float sfx_att, ui_att, deck_att[2];
float lim;                          /* the limiter: how far the mix is turned down */

u32 hz_step(float hz)
{
    float x = hz * g_inv_rate;
    x -= rv_floor(x);
    if (x >= 0.5f) x -= 1.0f;           /* above half the rate it folds, as it would */
    return (u32)(int)(x * 4294967296.0f);
}

void pan_att(float pan, int &l, int &r)
{
    float ang = (rv_clampf(pan, -1.0f, 1.0f) + 1.0f) * (RV_PI * 0.25f);
    l = clampa(att_of(rv_cos(ang)));
    r = clampa(att_of(rv_sin(ang)));
}

/* Attack, decay and sustain at t seconds, how far below full. */
float ads(const Voice &v, float t)
{
    const Layer &L = *v.L;
    float A = L.a * 0.001f;
    if (t < A) return t <= 0.0f ? AMAXF : fmin2(-lg2(t / A) * OCT, AMAXF);
    t -= A;
    float D = L.d * 0.001f;
    if (v.satt >= 0.0f) return t >= D ? v.satt : v.satt * t / D;
    return D <= 0.0f ? AMAXF : fmin2(t * (FADE60 / D), AMAXF);
}

float envelope(const Voice &v, float t)
{
    if (t >= v.trel) return fmin2(v.arel + (t - v.trel) * v.relrate, AMAXF);
    return ads(v, t);
}

/* The modulation index at t, as how far below MAX_INDEX: it moves from
 * index to index2 along a curve that starts quickly, as a struck thing's
 * brightness does, and arrives at idecay. */
int index_att(const Voice &v, float t)
{
    const Layer &L = *v.L;
    float idx = L.index2;
    if (t < v.idec) {
        const float e3 = 0.04978707f;   /* e^-3 */
        float c = (rv_exp(-3.0f * t / v.idec) - e3) * (1.0f / (1.0f - e3));
        idx = L.index2 + (L.index - L.index2) * c;
    }
    if (idx < 0.001f) return AMAX;
    return clampa(lg2(MAX_INDEX / idx) * OCT);
}

/* The noise's one-pole filter, as two shifts, for this rate. ncolor is
 * taken as at 22050 Hz, so that the noise is as dark at any rate. Dark noise
 * is quieter, which the level makes up for (by as much as the headroom);
 * noise held at nhz is already dark, and the filter takes less from it. */
void noise_setup(Voice &v)
{
    v.nrate = g_rate;
    v.nk1 = 0;
    v.nk2 = 31;
    v.nm2 = 0;
    v.ncomp = 0.0f;
    float c = v.L->ncolor;
    if (c < 0.01f) return;
    float g = 1.0f - rv_pow(c, 22050.0f * g_inv_rate);
    if (g > 0.9f) return;
    float best = 1.0e9f;
    for (int k1 = 1; k1 <= 15; ++k1) {
        float g1 = ex2(-(float)k1);
        if (g1 > g * 1.05f) continue;
        for (int k2 = k1 + 1; k2 <= 17; ++k2) {
            float gg = k2 == 17 ? g1 : g1 + ex2(-(float)k2);
            float err = rv_fabs(lg2(gg / g));
            if (err < best) { best = err; v.nk1 = k1; v.nk2 = k2 == 17 ? 31 : k2; v.nm2 = k2 == 17 ? 0 : -1; }
        }
    }
    float ga = ex2(-(float)v.nk1) + (v.nm2 ? ex2(-(float)v.nk2) : 0.0f);
    if (v.nhz > 0.0f && v.nhz < (float)g_rate)     /* over one held value */
        ga = 1.0f - rv_pow(1.0f - ga, (float)g_rate / v.nhz);
    if (ga > 0.999f) return;
    v.ncomp = fmin2(0.5f * lg2((2.0f - ga) / ga) * OCT, (float)BASE);
}

/* The group's level, the owner's and the pan, for this block. */
struct Sound;
void owner_level(Voice &v, float &own, int &pl, int &pr);

/* Picks a voice for something about to sound: a free one, or else the
 * quietest, which fades out over a block as a ghost so that taking it does
 * not click. */
Voice *voice_take()
{
    Voice *q = 0;
    for (int i = 0; i < nvoices; ++i) {
        Voice &v = voices[i];
        if (!v.live) return &v;
        if (!q || v.lvl > q->lvl || (v.lvl == q->lvl && v.serial < q->serial)) q = &v;
    }
    if (!q) return 0;
    if (q->wait == 0 && q->lvl < (float)ADONE) {
        for (int i = 0; i < NGHOST; ++i)
            if (!ghosts[i].live) { ghosts[i] = *q; ghosts[i].ghost = 1; break; }
    }
#ifdef RV_AUDIO_DEBUG
    rv_log("audio: took a voice (%d below full)", (int)q->lvl);
#endif
    return q;
}

/* Starts a layer at hz. hold: seconds before release, < 0 to hold until
 * released. wait: frames into the coming block (or later) it starts. */
Voice *voice_start(const Layer &L, float hz, float hold, int group, int owner,
                   float vol, float pan, int wait, float pitch, bool inst)
{
    float volatt = att_of(vol * L.vol);
    Voice *v = voice_take();
    if (!v) return 0;
    rv_memset(v, 0, sizeof *v);
    v->live = 1;
    v->L = &L;
    v->group = group;
    v->owner = owner;
    v->serial = ++serial;
    v->wait = wait + (int)(L.delay * 0.001f * (float)g_rate);
    v->inst = inst;
    v->hz = hz * L.fmul * (L.detune != 0.0f ? ex2(L.detune * (1.0f / 1200.0f)) : 1.0f);
    float len = hold >= 0.0f ? hold : 1.0f;
    if (!inst && L.glides) {
        v->gl_oct = lg2(L.freq2 / L.freq);
        v->gl_t = L.glide > 0.0f ? L.glide * 0.001f : fmax2(len, 0.01f);
    }
    if (inst && L.bend != 0.0f) {
        v->bend = L.bend * (1.0f / 12.0f);
        v->bend_t = L.glide > 0.0f ? L.glide * 0.001f : 0.04f;
    }
    v->idec = L.idecay * 0.001f;
    if (v->idec <= 0.0f && L.index2 != L.index)
        v->idec = inst ? fmax2((L.a + L.d) * 0.001f, 0.01f) : fmax2(len, 0.01f);
    v->satt = L.s >= 0.001f ? att_of(L.s) : -1.0f;
    v->relrate = FADE60 / fmax2(L.r * 0.001f, 0.003f);
    v->trel = hold >= 0.0f ? hold : FOREVER;
    v->arel = hold >= 0.0f ? ads(*v, hold) : 0.0f;
    v->volatt = volatt;
    pan_att(pan, v->pl, v->pr);
    v->fm = L.noise < 0.999f;
    v->noise = L.noise > 0.001f;
    v->fmatt = v->fm ? att_of(1.0f - L.noise) : AMAXF;
    v->natt = v->noise ? att_of(L.noise) : AMAXF;
    v->cw = wave_tab[L.wave];
    v->mw = wave_tab[L.mwave];
    v->fbsh = L.fb ? FB_SHIFT + L.fb : 0;
    v->lfsr = (rv_hash32(v->serial) & 0x7fffffu) | 1u;
    v->nhz = L.nhz * (inst ? 1.0f : pitch);
    v->nstep = 0xffffffffu;
    v->al = v->ar = v->nl = v->nr = AMAX;
    v->ma = v->fm ? index_att(*v, 0.0f) : AMAX;
    v->lvl = volatt + BASE;
    v->nrate = 0;
    return v;
}

/* Lets go of a voice: it dies away at its release, or at `secs` if that is
 * quicker. One not yet started is dropped. */
void voice_release(Voice &v, float secs)
{
    if (!v.live) return;
    if (v.wait > 0) { v.live = 0; return; }
    float now = envelope(v, v.t);
    float rate = v.relrate;
    if (secs > 0.0f) rate = fmax2(rate, FADE60 / secs);
    if (v.t < v.trel || rate != v.relrate) { v.arel = now; v.trel = v.t; }
    v.relrate = rate;
}

inline int step_of(int d, int n)
{
    if (n == g_block) return d >= 0 ? d >> g_bshift : -((-d) >> g_bshift);
    return d / n;
}

/* ---- the sample loops: adds, shifts and table lookups only ----
 * MODE 0: the carrier alone; 1: pushed by the modulator; 2: with the
 * modulator fed back on itself. */
template <int MODE>
void ring(Voice &v, int *L, int *R, int n, int dl, int dr, int dma)
{
    u32 cph = v.cph, mph = v.mph;
    const u32 cstep = v.cstep, mstep = v.mstep;
    int al = v.al, ar = v.ar, ma = v.ma;
    int f1 = v.fb1, f2 = v.fb2;
    const int fsh = v.fbsh;
    const u16 *cw = v.cw, *mw = v.mw;
    for (int i = 0; i < n; ++i) {
        u32 push = 0;
        if (MODE >= 1) {
            mph += mstep;
            u32 e;
            if (MODE == 2) e = mw[(mph + ((u32)(f1 + f2) << fsh)) >> WSHIFT];
            else e = mw[mph >> WSHIFT];
            int w = (int)(e & 0x7fff), sg = -(int)(e >> 15);
            if (MODE == 2) { f2 = f1; f1 = (EXPV(w) ^ sg) - sg; }
            int a = w + ma;
            push = (u32)((EXPV(a) ^ sg) - sg) << MOD_SHIFT;
            ma += dma;
        }
        cph += cstep;
        u32 e = cw[(cph + push) >> WSHIFT];
        int w = (int)(e & 0x7fff), sg = -(int)(e >> 15);
        int a = w + al, b = w + ar;
        L[i] += (EXPV(a) ^ sg) - sg;
        R[i] += (EXPV(b) ^ sg) - sg;
        al += dl;
        ar += dr;
    }
    v.cph = cph;
    v.mph = mph;
    v.fb1 = f1;
    v.fb2 = f2;
}

/* Noise: a 23-bit shift register, stepped every sample or, held, at nhz;
 * FILT darkens it with a one-pole low-pass made of two shifts. */
template <int FILT>
void hiss(Voice &v, int *L, int *R, int n, int dl, int dr)
{
    u32 lfsr = v.lfsr, nph = v.nph;
    const u32 nstep = v.nstep;
    int al = v.nl, ar = v.nr, sg = v.nsg, yl = v.nyl, yr = v.nyr;
    const int k1 = v.nk1, k2 = v.nk2, m2 = v.nm2;
    for (int i = 0; i < n; ++i) {
        u32 was = nph;
        nph += nstep;
        if (nph < was) {
            lfsr = (lfsr >> 1) ^ ((0u - (lfsr & 1u)) & (u32)NOISE_TAPS);
            sg = -(int)(lfsr & 1u);
        }
        int l = (EXPV(al) ^ sg) - sg, r = (EXPV(ar) ^ sg) - sg;
        if (FILT) {
            int d = l - yl;
            yl += (d >> k1) + ((d >> k2) & m2);
            d = r - yr;
            yr += (d >> k1) + ((d >> k2) & m2);
            l = yl;
            r = yr;
        }
        L[i] += l;
        R[i] += r;
        al += dl;
        ar += dr;
    }
    v.lfsr = lfsr;
    v.nph = nph;
    v.nsg = sg;
    v.nyl = yl;
    v.nyr = yr;
}

/* One voice for a block: work out where it should be at the block's end,
 * then step there sample by sample. */
void voice_run(Voice &v, int n)
{
    int off = 0;
    if (v.wait > 0) {
        if (v.wait >= n) { v.wait -= n; return; }
        off = v.wait;
        v.wait = 0;
    }
    int m = n - off;
    int al1, ar1, nl1, nr1, ma1 = v.ma;
    if (v.ghost) {
        al1 = ar1 = nl1 = nr1 = AMAX;
        v.dying = 1;
    } else {
        const Layer &L = *v.L;
        float dt = (float)m * g_inv_rate, tm = v.t + 0.5f * dt;
        v.t += dt;
        float t = v.t;
        if (v.noise && v.nrate != g_rate) noise_setup(v);
        /* pitch: glide, bend and vibrato, all in octaves */
        float oc = 0.0f;
        if (v.gl_t > 0.0f) oc += v.gl_oct * fmin2(tm / v.gl_t, 1.0f);
        if (v.bend != 0.0f) oc += v.bend * (1.0f - fmin2(tm / v.bend_t, 1.0f));
        if (L.vib > 0.0f) {
            v.vibph = wrap1(v.vibph + L.vibhz * dt);
            oc += L.vib * (1.0f / 1200.0f) * lfo(v.vibph);
        }
        float f = oc != 0.0f ? v.hz * ex2(oc) : v.hz;
        v.cstep = hz_step(f);
        if (v.fm) {
            v.mstep = hz_step(L.modhz > 0.0f ? L.modhz : f * L.ratio);
            ma1 = index_att(v, t);
        }
        if (v.noise)
            v.nstep = v.nhz > 0.0f ? (u32)(fmin2(v.nhz * g_inv_rate, 0.999f) * 4294967296.0f) : 0xffffffffu;
        /* loudness */
        float e = envelope(v, t);
        if (L.trem > 0.0f) {
            v.tremph = wrap1(v.tremph + L.tremhz * dt);
            e += att_of(1.0f - L.trem * (0.5f - 0.5f * lfo(v.tremph + 0.25f)));
        }
        float own;
        int pl, pr;
        owner_level(v, own, pl, pr);
        float lv = e + v.volatt + own;
        al1 = clampa(lv + (float)pl + v.fmatt);
        ar1 = clampa(lv + (float)pr + v.fmatt);
        nl1 = clampa(lv + (float)pl + v.natt - v.ncomp);
        nr1 = clampa(lv + (float)pr + v.natt - v.ncomp);
        bool fading = t >= v.trel || (v.satt < 0.0f && t >= L.a * 0.001f);
        int least = rv_min(rv_min(al1, ar1), rv_min(nl1, nr1));
        if (fading && least >= ADONE) v.dying = 1;
        /* how loud, for taking voices: one still rising counts as risen */
        float shares = fmin2(v.fmatt, v.natt - v.ncomp) + (float)rv_min(pl, pr);
        v.lvl = (t < L.a * 0.001f ? lv - e : lv) + shares;
    }
    int *Lb = mixL + off, *Rb = mixR + off;
    if (v.fm && (v.al < ADONE || v.ar < ADONE || al1 < ADONE || ar1 < ADONE)) {
        int dl = step_of(al1 - v.al, m), dr = step_of(ar1 - v.ar, m), dma = step_of(ma1 - v.ma, m);
        if (v.ma >= AMAX && ma1 >= AMAX) ring<0>(v, Lb, Rb, m, dl, dr, 0);
        else if (v.fbsh) ring<2>(v, Lb, Rb, m, dl, dr, dma);
        else ring<1>(v, Lb, Rb, m, dl, dr, dma);
    } else if (v.fm) {
        v.cph += v.cstep * (u32)m;      /* silent: keep time, once a block */
        v.mph += v.mstep * (u32)m;
    }
    if (v.noise && (v.nl < ADONE || v.nr < ADONE || nl1 < ADONE || nr1 < ADONE)) {
        int dl = step_of(nl1 - v.nl, m), dr = step_of(nr1 - v.nr, m);
        if (v.nk1) hiss<1>(v, Lb, Rb, m, dl, dr);
        else hiss<0>(v, Lb, Rb, m, dl, dr);
    }
    v.al = al1;
    v.ar = ar1;
    v.nl = nl1;
    v.nr = nr1;
    v.ma = ma1;
    if (v.dying) v.live = 0;
}

/* ---------------------------------------------------------- sound effects */

struct Sound {
    const Sfx *sfx;
    u32 gen;
    int used, stopping, holdv, alive;
    int ui;                         /* an interface sound, at the interface's level */
    int left;                       /* plays still to come; -1 for ever */
    float next;                     /* seconds to the next */
    float vol, pan, pitch;
    float att;                      /* this block: its level with the sfx group's */
    int pl, pr;
};

Sound sounds[MAXSND];
Rng rng;

void owner_level(Voice &v, float &own, int &pl, int &pr)
{
    if (v.group == G_SFX && v.owner >= 0 && v.owner < MAXSND && sounds[v.owner].used) {
        const Sound &s = sounds[v.owner];
        own = s.att;
        pl = s.pl;
        pr = s.pr;
    } else if (v.group == G_DECK || v.group == G_DECK + 1) {
        own = deck_att[v.group - G_DECK];
        pl = v.pl;
        pr = v.pr;
    } else {
        own = v.own;                /* an orphan keeps the level it had */
        pl = v.opl;
        pr = v.opr;
    }
    v.own = own;
    v.opl = pl;
    v.opr = pr;
}

/* Turns every voice of a group (and owner, if >= 0) loose: it keeps its
 * level and dies away within secs. */
void orphan(int group, int owner, float secs)
{
    for (int i = 0; i < nvoices; ++i) {
        Voice &v = voices[i];
        if (!v.live || v.group != group || (owner >= 0 && v.owner != owner)) continue;
        v.group = G_ORPHAN;
        voice_release(v, secs);
    }
}

const Sfx *find_sfx(const char *id)
{
    if (!id) return 0;
    for (int i = 0; i < nsfx; ++i) if (rv_streq(sfxs[i].id, id)) return &sfxs[i];
    return 0;
}

/* One play of a sound: each layer a voice, `off` frames into the block. */
void sound_play_once(int slot, int off)
{
    Sound &s = sounds[slot];
    const Sfx &x = *s.sfx;
    float pitch = s.pitch;
    if (x.jitter > 0.0f) pitch *= ex2(rng.f(-1.0f, 1.0f) * x.jitter * (1.0f / 1200.0f));
    float vol = x.gain * (1.0f - x.vjitter * rng.f());
    for (int i = 0; i < x.nlayer; ++i) {
        const Layer &L = x.layer[i];
        float hold = s.holdv ? -1.0f : L.len * 0.001f;
        voice_start(L, L.freq * pitch, hold, G_SFX, slot, vol, 0.0f, off, pitch, false);
    }
}

int sound_new(const char *id, float vol, float pan, float pitch, bool loop)
{
    if (!ready) return -1;
    const Sfx *x = find_sfx(id);
    if (!x) return -1;
    int slot = -1;
    for (int i = 0; i < MAXSND; ++i) if (!sounds[i].used) { slot = i; break; }
    if (slot < 0) return -1;
    Sound &s = sounds[slot];
    u32 gen = (s.gen + 1) & 0x3fffffu;
    rv_memset(&s, 0, sizeof s);
    s.gen = gen ? gen : 1;
    s.used = 1;
    s.sfx = x;
    s.vol = sane(vol, 0.0f, 4.0f, 1.0f);
    s.pan = sane(sane(pan, -1.0f, 1.0f, 0.0f) + x->pan, -1.0f, 1.0f, 0.0f);
    s.pitch = sane(pitch, 0.01f, 16.0f, 1.0f);
    /* Held (loop: 1, or snd_loop) with `every` or `repeat`, it plays again
     * and again until stopped; held without, its voices stay at their
     * sustain until stopped. */
    bool held = loop || x->loop;
    s.holdv = held && !x->timed;
    s.left = held ? (s.holdv ? 1 : -1) : x->repeat;
    s.next = 0.0f;
    pan_att(s.pan, s.pl, s.pr);
    return (int)(s.gen << 8) | slot;
}

Sound *sound_get(int h)
{
    if (h < 0) return 0;
    int slot = h & 255;
    if (slot >= MAXSND) return 0;
    Sound &s = sounds[slot];
    if (!s.used || s.gen != ((u32)h >> 8)) return 0;
    return &s;
}

void sound_stop(int slot)
{
    Sound &s = sounds[slot];
    s.stopping = 1;
    s.left = 0;
    for (int i = 0; i < nvoices; ++i)
        if (voices[i].live && voices[i].group == G_SFX && voices[i].owner == slot) voice_release(voices[i], 0.0f);
}

void sounds_step(int n, float dt)
{
    for (int i = 0; i < MAXSND; ++i) {
        Sound &s = sounds[i];
        if (!s.used) continue;
        s.att = att_of(s.vol) + (s.ui ? ui_att : sfx_att);
        pan_att(s.pan, s.pl, s.pr);
        while (s.left != 0 && !s.stopping && s.next < dt) {
            int off = rv_clamp((int)(s.next * (float)g_rate), 0, n - 1);
            sound_play_once(i, off);
            if (s.left > 0) --s.left;
            s.next += fmax2(s.sfx->every * 0.001f, 0.02f);
        }
        s.next -= dt;
    }
}

void sounds_reap()
{
    for (int i = 0; i < MAXSND; ++i) sounds[i].alive = 0;
    for (int i = 0; i < nvoices; ++i)
        if (voices[i].live && voices[i].group == G_SFX && voices[i].owner >= 0 && voices[i].owner < MAXSND)
            sounds[voices[i].owner].alive = 1;
    for (int i = 0; i < MAXSND; ++i) {
        Sound &s = sounds[i];
        if (!s.used || s.alive) continue;
        if (s.stopping || (s.left == 0 && !s.holdv)) s.used = 0;
    }
}

/* ------------------------------------------------------------------ music */

struct Deck {
    int on;
    const Song *song;
    const Amb *amb;
    const char *id;
    float fade, fdir;               /* level 0..1 and its change a second */
    /* a song */
    float pos;                      /* ticks into it */
    float nt[MAXPARTS];             /* the tick of each part's next note */
    int ei[MAXPARTS];
    /* ambient music */
    float next;                     /* half beats to the next */
    u32 half;
    u32 seed;
    int mdeg, phrase, rest, chord, drone_deg;
    int gap, span;                  /* melody: half beats to its next note; the phrase's length */
    u32 drone_end, pad_end;         /* beats when the held drone and chord end */
};

Deck decks[2];
int cur_deck = -1;
bool music_was_on = true;

inline float midi_hz(int m) { return 440.0f * ex2((float)(m - 69) * (1.0f / 12.0f)); }

void deck_note(int d, int owner, const Inst &in, int midi, float hold, float vol, float pan, int off)
{
    if (!music_on || lv_music <= 0.0f) return;
    midi = rv_clamp(midi, 12, 120);
    float hz = midi_hz(midi);
#ifdef RV_AUDIO_DEBUG
    rv_log("note deck %d owner %d midi %d hold %d ms", d, owner, midi, (int)(hold * 1000.0f));
#endif
    for (int i = 0; i < in.nlayer; ++i)
        voice_start(in.layer[i], hz, hold, G_DECK + d, owner, vol, pan, off, 1.0f, true);
}

void song_event(int d, int p, int off)
{
    Deck &k = decks[d];
    const Song &sg = *k.song;
    const Part &pt = sg.part[p];
    const Note &nt = pt.note[k.ei[p]];
    if (nt.n) {
        float tick = 60.0f / (sg.tempo * (float)sg.tpb);
        const Inst &in = insts[pt.inst >= 0 ? pt.inst : ninst];
        for (int j = 0; j < nt.n; ++j)
            deck_note(d, p, in, nt.p[j] + 12 * pt.oct, (float)nt.ticks * tick * pt.gate, pt.vol, pt.pan, off);
    }
}

void song_step(int d, int n)
{
    Deck &k = decks[d];
    const Song &sg = *k.song;
    if (sg.len <= 0) return;
    float tpf = sg.tempo * (float)sg.tpb * g_inv_rate * (1.0f / 60.0f);   /* ticks a frame */
    float end = k.pos + tpf * (float)n;
    for (int round = 0; round < 4; ++round) {
        float stop = fmin2(end, (float)sg.len);
        for (int p = 0; p < sg.npart; ++p) {
            const Part &pt = sg.part[p];
            int guard = 0;
            while (k.ei[p] < pt.nnote && k.nt[p] < stop && guard++ < 4096) {
                int off = rv_clamp((int)((k.nt[p] - k.pos) / tpf), 0, n - 1);
                song_event(d, p, off);
                k.nt[p] += (float)pt.note[k.ei[p]].ticks;
                if (++k.ei[p] == pt.nnote && pt.repeats && k.nt[p] < (float)sg.len) k.ei[p] = 0;
            }
        }
        if (end < (float)sg.len) break;
        /* round again: everything starts over with the song */
        end -= (float)sg.len;
        k.pos -= (float)sg.len;
        for (int p = 0; p < sg.npart; ++p) { k.nt[p] = 0.0f; k.ei[p] = 0; }
    }
    k.pos = end;
}

/* Ambient music, half a beat at a time. Each half beat's choices come from
 * the seed and the half beat's number, so the same music plays every time. */
int scale_note(const Amb &a, int deg, const Role &ro)
{
    int ns = a.nscale;
    int o = deg >= 0 ? deg / ns : -((-deg + ns - 1) / ns);
    int i = deg - o * ns;
    return ro.base + 12 * o + a.scale[i];
}

/* An instrument that holds its notes (some layer has a sustain), whose
 * held note can be given back if its voice is taken. */
bool sustains(const Inst &in)
{
    for (int i = 0; i < in.nlayer; ++i) if (in.layer[i].s >= 0.001f) return true;
    return false;
}

bool role_sounds(int d, int role)
{
    for (int i = 0; i < nvoices; ++i)
        if (voices[i].live && voices[i].group == G_DECK + d && voices[i].owner == role) return true;
    return false;
}

void amb_pad(int d, int off, float beats)
{
    Deck &k = decks[d];
    const Amb &a = *k.amb;
    const Role &pd = a.role[R_PAD];
    int notes = nvoices <= 8 ? 2 : 3;
    static const float pans[3] = {-0.35f, 0.35f, 0.0f};
    for (int j = 0; j < notes; ++j) {
        int deg = k.chord + (j == 1 && notes == 2 ? 4 : 2 * j);
        int m = scale_note(a, deg, pd);
        while (m > pd.base + 14) m -= 12;       /* inverted, to stay in its register */
        deck_note(d, R_PAD, insts[pd.inst], m, beats * 60.0f / a.tempo,
                  pd.vol * (j ? 0.8f : 1.0f), pans[j], off);
    }
}

void amb_half(int d, u32 h, int off)
{
    Deck &k = decks[d];
    const Amb &a = *k.amb;
    Rng r;
    r.seed(rv_hash3(k.seed, h, 0x51ed27u));
    float beat_s = 60.0f / a.tempo;
    u32 beat = h >> 1;
    bool on = !(h & 1);
    const Role &dr = a.role[R_DRONE], &pd = a.role[R_PAD], &ml = a.role[R_MELODY], &bl = a.role[R_BELL];

    if (on && dr.inst >= 0) {
        u32 every = (u32)dr.every;
        if (beat % every == 0) {
            /* the tonic, and now and then the fifth below it for a while */
            k.drone_deg = (beat / every) % 4 == 3 && r.chance(0.5f) ? a.fifth - a.nscale : 0;
            k.drone_end = beat + every;
            deck_note(d, R_DRONE, insts[dr.inst], scale_note(a, k.drone_deg, dr),
                      (float)every * beat_s * 1.02f, dr.vol, 0.0f, off);
        } else if (beat + 1 < k.drone_end && sustains(insts[dr.inst]) && !role_sounds(d, R_DRONE)) {
            /* its voice was taken for something louder: it comes back */
            deck_note(d, R_DRONE, insts[dr.inst], scale_note(a, k.drone_deg, dr),
                      (float)(k.drone_end - beat) * beat_s * 1.02f, dr.vol, 0.0f, off);
        }
    }
    if (on && pd.inst >= 0) {
        u32 every = (u32)pd.every;
        if (beat % every == 0) {
            /* a chord on a step of the scale, wandering from the tonic and
             * back to it, as modal music does: i, then iv, v, VI or VII */
            if (beat == 0) k.chord = 0;
            else if (k.chord != 0 && r.chance(0.5f)) k.chord = 0;
            else {
                /* a step whose chord has a true fifth (no diminished
                 * chords), where the scale has such steps */
                static const int steps[5] = {3, 4, 5, 6, 1};
                int c = 0;
                for (int tries = 0; tries < 8; ++tries) {
                    c = steps[r.below(5)];
                    if (c == 4) c = a.fifth;
                    if (c >= a.nscale) continue;
                    int fifth = scale_note(a, c + 4, pd) - scale_note(a, c, pd);
                    if (fifth == 7 || a.nscale != 7) break;
                }
                k.chord = c < a.nscale ? c : 0;
            }
            k.pad_end = beat + every;
            amb_pad(d, off, (float)every);
        } else if (beat + 1 < k.pad_end && sustains(insts[pd.inst]) && !role_sounds(d, R_PAD)) {
            amb_pad(d, off, (float)(k.pad_end - beat));
        }
    }
    bool alone = dr.inst < 0 && pd.inst < 0 && ml.inst < 0;
    if (on && bl.inst >= 0 && (r.chance(bl.chance) || (h == 0 && alone))) {
        static const int tones[5] = {0, 2, 4, 7, 0};
        int deg = tones[r.below(5)];
        if (deg == 4) deg = a.fifth;
        if (deg == 7) deg = a.nscale;
        deck_note(d, R_BELL, insts[bl.inst], scale_note(a, deg, bl),
                  2.0f * beat_s, bl.vol, r.f(-0.6f, 0.6f), off);
    }
    /* The melody comes in phrases of 3 to 7 notes, a beat or two each with
     * now and then a quicker pair, moving mostly by step and coming to rest
     * on the tonic or the fifth. Between phrases it rests long enough that
     * it plays about `density` notes a beat. The first beat always has a
     * note, so the music starts when it is asked for. */
    if (ml.inst >= 0) {
        if (k.rest > 0) { --k.rest; return; }
        if (k.gap > 0) { --k.gap; return; }
        if (k.phrase <= 0) {
            static const int starts[3] = {0, 2, 4};
            k.mdeg = starts[r.below(3)];
            if (k.mdeg == 4) k.mdeg = a.fifth;
            k.phrase = 3 + r.below(5);
            k.span = 0;
        } else {
            static const int moves[8] = {-2, -1, -1, 0, 1, 1, 2, -3};
            int mv = moves[r.below(8)];
            if (k.mdeg > a.nscale + 2 && mv > 0) mv = -mv;
            if (k.mdeg < -2 && mv < 0) mv = -mv;
            k.mdeg += mv;
        }
        static const int lengths[6] = {2, 2, 2, 4, 1, 3};    /* half beats */
        int len = lengths[r.below(6)];
        bool last = --k.phrase <= 0;
        if (last) {
            int to = r.chance(0.6f) ? 0 : a.fifth;      /* the nearest, by octave */
            while (to + a.nscale - k.mdeg <= k.mdeg - to) to += a.nscale;
            while (k.mdeg - (to - a.nscale) < to - k.mdeg) to -= a.nscale;
            k.mdeg = to;
            len = 4 + r.below(3);
        }
        k.span += len;
        k.gap = len - 1;
        if (last) {
            float dens = fmax2(ml.density, 0.02f);
            float rest = (float)k.span * (1.0f - dens) / dens * r.f(0.6f, 1.4f);
            k.rest = (int)fmin2(rest, 64.0f);
        }
        /* one line: the note before stops */
        for (int i = 0; i < nvoices; ++i)
            if (voices[i].live && voices[i].group == G_DECK + d && voices[i].owner == R_MELODY)
                voice_release(voices[i], 0.25f);
        deck_note(d, R_MELODY, insts[ml.inst], scale_note(a, k.mdeg, ml),
                  (float)len * 0.5f * beat_s * 0.95f, ml.vol, r.f(-0.2f, 0.2f), off);
    }
}

void amb_step(int d, int n)
{
    Deck &k = decks[d];
    float adv = k.amb->tempo * 2.0f * (1.0f / 60.0f) * g_inv_rate * (float)n;   /* half beats */
    int guard = 0;
    while (k.next < adv && guard++ < 64) {
        int off = rv_clamp((int)(k.next / adv * (float)n), 0, n - 1);
        amb_half(d, k.half++, off);
        k.next += 1.0f;
    }
    k.next -= adv;
}

void decks_step(int n, float dt)
{
    for (int d = 0; d < 2; ++d) {
        Deck &k = decks[d];
        if (!k.on) { deck_att[d] = AMAXF; continue; }
        k.fade = rv_clampf(k.fade + k.fdir * dt, 0.0f, 1.0f);
        if (k.fade <= 0.0f && k.fdir < 0.0f) {
            k.on = 0;
            orphan(G_DECK + d, -1, 0.05f);
            deck_att[d] = AMAXF;
            continue;
        }
        deck_att[d] = att_of(lv_music * k.fade) + BASE + lim;
        if (k.song) song_step(d, n);
        else if (k.amb) amb_step(d, n);
    }
}

const Song *find_song(const char *id)
{
    for (int i = 0; i < nsong; ++i) if (rv_streq(songs[i].id, id)) return &songs[i];
    return 0;
}

const Amb *find_amb(const char *id)
{
    for (int i = 0; i < namb; ++i) if (rv_streq(ambs[i].id, id)) return &ambs[i];
    return 0;
}

/* ------------------------------------------------------------------- echo */

/* The room: two short delays that smear a sound into a rustle, then four
 * that feed themselves, a way across a stone room each, losing a little and
 * growing duller each time round, two heard on each side. As in cgsixdemo,
 * the losses are shifts, and it is skipped when nothing has sounded lately. */
int echo_line[4][ECHO_MAX], echo_len[4], echo_at[4], echo_dull[4], echo_k1[4], echo_k2[4];
int smear_line[2][SMEAR_MAX], smear_len[2], smear_at[2];
int echo_tail, echo_dk;
int echo_in[BLOCK_MAX];

void echo_clear()
{
    rv_memset(echo_line, 0, sizeof echo_line);
    rv_memset(smear_line, 0, sizeof smear_line);
    rv_memset(echo_dull, 0, sizeof echo_dull);
    echo_tail = 0;
}

void echo_setup(int rate)
{
    static const float ways[4] = {29.7f, 37.1f, 41.1f, 43.7f};     /* ms */
    static const float smears[2] = {5.5f, 1.7f};
    for (int j = 0; j < 4; ++j) {
        int len = (int)(ways[j] * 0.001f * (float)rate) | 1;
        echo_len[j] = rv_clamp(len, 3, ECHO_MAX - 1);
        echo_at[j] = 0;
        float keep = rv_pow(10.0f, -3.0f * (float)echo_len[j] / ((float)rate * ECHO_RING));
        float best = 2.0f;
        for (int a = 1; a < 9; ++a)
            for (int b = a; b < 16; ++b) {
                float fit = rv_fabs(1.0f - ex2(-(float)a) - ex2(-(float)b) - keep);
                if (fit < best) { best = fit; echo_k1[j] = a; echo_k2[j] = b; }
            }
    }
    for (int j = 0; j < 2; ++j) {
        smear_len[j] = rv_clamp((int)(smears[j] * 0.001f * (float)rate) | 1, 3, SMEAR_MAX - 1);
        smear_at[j] = 0;
    }
    echo_dk = rate > 30000 ? 1 : 0;     /* the walls' dullness, about the same at any rate */
    echo_clear();
}

void echo_run(int n)
{
    for (int i = 0; i < n; ++i) echo_in[i] = (mixL[i] + mixR[i]) >> 5;
    for (int j = 0; j < 2; ++j) {
        int *line = smear_line[j], at = smear_at[j], len = smear_len[j];
        for (int i = 0; i < n; ++i) {
            int was = line[at];
            int x = echo_in[i] + (was >> 1);
            line[at] = x;
            echo_in[i] = was - (x >> 1);
            if (++at == len) at = 0;
        }
        smear_at[j] = at;
    }
    for (int j = 0; j < 4; ++j) {
        int *line = echo_line[j], at = echo_at[j], len = echo_len[j];
        int dull = echo_dull[j], k1 = echo_k1[j], k2 = echo_k2[j], dk = 1 + echo_dk;
        int *wet = (j & 1) ? mixR : mixL;
        for (int i = 0; i < n; ++i) {
            int was = line[at];
            dull += (was - dull) >> dk;
            line[at] = echo_in[i] + dull - (dull >> k1) - (dull >> k2);
            if (++at == len) at = 0;
            wet[i] += was;
        }
        echo_at[j] = at;
        echo_dull[j] = dull;
    }
}

/* -------------------------------------------------------------------- mix */

int dc_xl, dc_yl, dc_xr, dc_yr, dc_k;

void set_rate(int rate)
{
    g_rate = rate;
    g_inv_rate = 1.0f / (float)rate;
    g_block = rate > 24000 ? 64 : 32;
    g_bshift = g_block == 64 ? 6 : 5;
    dc_k = rate > 32000 ? 9 : rate > 16000 ? 8 : 7;
    echo_setup(rate);
}

void levels_step(float dt)
{
    float k = fmin2(1.0f, dt / 0.05f);
    float ts = want_master * want_sfx, tm = music_on ? want_master * want_music : 0.0f;
    float tu = want_master * want_ui;
    lv_ui += (tu - lv_ui) * k;
    if (rv_fabs(tu - lv_ui) < 0.0005f) lv_ui = tu;
    ui_att = att_of(lv_ui) + BASE + lim;
    lv_sfx += (ts - lv_sfx) * k;
    lv_music += (tm - lv_music) * k;
    if (rv_fabs(ts - lv_sfx) < 0.0005f) lv_sfx = ts;
    if (rv_fabs(tm - lv_music) < 0.0005f) lv_music = tm;
    sfx_att = att_of(lv_sfx) + BASE + lim;
    if (music_was_on && !music_on) {
        orphan(G_DECK, -1, 0.3f);
        orphan(G_DECK + 1, -1, 0.3f);
    }
    music_was_on = music_on;
}

void mix_block(short *out, int n)
{
    float dt = (float)n * g_inv_rate;
    levels_step(dt);
    sounds_step(n, dt);
    decks_step(n, dt);
    rv_memset(mixL, 0, sizeof(int) * (u32)n);
    rv_memset(mixR, 0, sizeof(int) * (u32)n);
    bool live = false;
    for (int i = 0; i < nvoices; ++i) if (voices[i].live) { live = true; voice_run(voices[i], n); }
    for (int i = 0; i < NGHOST; ++i) if (ghosts[i].live) { live = true; voice_run(ghosts[i], n); }
    sounds_reap();
#ifndef RV_AUDIO_NO_ECHO
    if (live) echo_tail = (int)(ECHO_RING * 1.5f * (float)g_rate);
#endif
    if (echo_tail > 0) {
        echo_run(n);
        echo_tail -= n;
        if (echo_tail <= 0) echo_clear();
    } else if (!live && !dc_yl && !dc_yr && !dc_xl && !dc_xr) {
        rv_memset(out, 0, sizeof(short) * 2u * (u32)n);
        lim = fmax2(0.0f, lim - OCT * dt);
        return;
    }
    /* out: the slow drift taken off, then softly limited to 16 bits */
    int peak = 0, k = dc_k;
    int xl = dc_xl, yl = dc_yl, xr = dc_xr, yr = dc_yr;
    for (int i = 0; i < n; ++i) {
        int l = mixL[i], r = mixR[i];
        yl += l - xl - (yl >> k);
        xl = l;
        yr += r - xr - (yr >> k);
        xr = r;
        int o[2];
        o[0] = yl >> OUT_SHIFT;
        o[1] = yr >> OUT_SHIFT;
        for (int c = 0; c < 2; ++c) {
            int x = o[c], ax = x < 0 ? -x : x;
            if (ax > peak) peak = ax;
            if (ax > KNEE) {
                int j = (ax - KNEE) >> CLIP_STEP;
                int y = j < CLIP_N ? clip_tab[j] : 32767;
                x = x < 0 ? -y : y;
            }
            out[2 * i + c] = (short)x;
        }
    }
    /* a quiet mix leaves the drift filter at rest */
    if (!live && echo_tail <= 0 && rv_iabs(yl) < (2 << k) && rv_iabs(yr) < (2 << k)) xl = yl = xr = yr = 0;
    dc_xl = xl; dc_yl = yl; dc_xr = xr; dc_yr = yr;
    /* the limiter: a block that went over turns what follows down at once,
     * and it comes back up by 6 dB a second */
    if (peak > LIMIT) lim = fmin2(lim + lg2((float)peak / (float)LIMIT) * OCT + 4.0f, 6.0f * OCT);
    else lim = fmax2(0.0f, lim - OCT * dt);
}

}  /* namespace */

/* ------------------------------------------------------------- interface */

void audio_init(int nv)
{
    make_tables();
    if (!parsed || (nsfx + ninst + nsong + namb) == 0) parse_all();
    nvoices = rv_clamp(nv, 1, (int)MAXVOICES);
    rv_memset(voices, 0, sizeof voices);
    rv_memset(ghosts, 0, sizeof ghosts);
    rv_memset(sounds, 0, sizeof sounds);
    rv_memset(decks, 0, sizeof decks);
    cur_deck = -1;
    rng.seed(0x5eed50u);
    lim = 0.0f;
    dc_xl = dc_yl = dc_xr = dc_yr = 0;
    deck_att[0] = deck_att[1] = AMAXF;
    if (!g_rate) set_rate(22050);
    else echo_clear();
    ready = true;
}

void audio_mix(short *out, int frames, int rate)
{
    if (!out || frames <= 0) return;
    if (!ready) { rv_memset(out, 0, sizeof(short) * 2u * (u32)frames); return; }
    rate = rv_clamp(rate, 4000, 96000);
    if (rate != g_rate) set_rate(rate);
    while (frames > 0) {
        int n = rv_min(frames, g_block);
        mix_block(out, n);
        out += 2 * n;
        frames -= n;
    }
}

void audio_levels(float master, float sfx, float music, bool on)
{
    want_master = sane(master, 0.0f, 1.0f, 1.0f);
    want_sfx = sane(sfx, 0.0f, 1.0f, 1.0f);
    want_music = sane(music, 0.0f, 1.0f, 1.0f);
    music_on = on;
}

int snd_play(const char *id, float vol, float pan, float pitch)
{
    return sound_new(id, vol, pan, pitch, false);
}

void audio_ui_level(float ui) { want_ui = sane(ui, 0.0f, 1.0f, 0.6f); }

int snd_play_ui(const char *id, float vol, float pitch)
{
    if (want_ui <= 0.001f) return -1;
    int h = sound_new(id, vol, 0.0f, pitch, false);
    Sound *s = sound_get(h);
    if (s) {
        s->ui = 1;
        s->att = att_of(s->vol) + ui_att;
    }
    return h;
}

int snd_loop(const char *id, float vol, float pan)
{
    return sound_new(id, vol, pan, 1.0f, true);
}

void snd_set(int h, float vol, float pan)
{
    Sound *s = sound_get(h);
    if (!s) return;
    s->vol = sane(vol, 0.0f, 4.0f, s->vol);
    s->pan = sane(sane(pan, -1.0f, 1.0f, 0.0f) + s->sfx->pan, -1.0f, 1.0f, s->pan);
}

void snd_stop(int h)
{
    Sound *s = sound_get(h);
    if (s) sound_stop((int)(s - sounds));
}

bool snd_playing(int h) { return sound_get(h) != 0; }

void snd_stop_all()
{
    for (int i = 0; i < MAXSND; ++i) if (sounds[i].used) sound_stop(i);
}

void music_play(const char *id)
{
    if (!ready) return;
    Deck *cur = cur_deck >= 0 && decks[cur_deck].on ? &decks[cur_deck] : 0;
    if (!id || !*id) {
        if (cur) cur->fdir = -1.0f / XFADE;
        cur_deck = -1;
        return;
    }
    if (cur && rv_streq(cur->id, id)) { cur->fdir = 1.0f / XFADE; return; }
    for (int i = 0; i < 2; ++i)
        if (decks[i].on && rv_streq(decks[i].id, id)) {    /* one fading out comes back */
            decks[i].fdir = 1.0f / XFADE;
            if (cur) cur->fdir = -1.0f / XFADE;
            cur_deck = i;
            return;
        }
    const Song *sg = find_song(id);
    const Amb *am = sg ? 0 : find_amb(id);
    if (!sg && !am) { rv_log("audio: no song or ambient %s", id); return; }
    /* a free deck, or else the one fading out, which goes at once */
    int d = !decks[0].on ? 0 : !decks[1].on ? 1 : cur_deck >= 0 ? 1 - cur_deck : 0;
    Deck &k = decks[d];
    if (k.on) orphan(G_DECK + d, -1, 0.25f);
    bool heard = decks[1 - d].on && decks[1 - d].fade > 0.01f;
    if (cur) cur->fdir = -1.0f / XFADE;
    rv_memset(&k, 0, sizeof k);
    k.on = 1;
    k.song = sg;
    k.amb = am;
    k.id = sg ? sg->id : am->id;
    k.fade = heard ? 0.0f : 1.0f;
    k.fdir = 1.0f / XFADE;
    k.seed = rv_hash_str(k.id);
    cur_deck = d;
}

namespace {
/* a song or ambient worth choosing: tagged, and with something to play */
bool song_for(int i, const char *tag) { return songs[i].len > 0 && rv_word_in(songs[i].use, tag); }
bool amb_for(int i, const char *tag)
{
    if (!rv_word_in(ambs[i].use, tag)) return false;
    for (int r = 0; r < NROLES; ++r) if (ambs[i].role[r].inst >= 0) return true;
    return false;
}
}

const char *music_for(const char *tag, u32 seed, bool prefer_song)
{
    if (!tag || !*tag) return 0;
    int ns = 0, na = 0;
    for (int i = 0; i < nsong; ++i) if (song_for(i, tag)) ++ns;
    for (int i = 0; i < namb; ++i) if (amb_for(i, tag)) ++na;
    if (!ns && !na) return 0;
    bool songs_first = prefer_song ? ns > 0 : na == 0;
    Rng r;
    r.seed(seed, tag);
    int pick = r.below(songs_first ? ns : na);
    if (songs_first) {
        for (int i = 0; i < nsong; ++i) if (song_for(i, tag) && pick-- == 0) return songs[i].id;
    } else {
        for (int i = 0; i < namb; ++i) if (amb_for(i, tag) && pick-- == 0) return ambs[i].id;
    }
    return 0;
}

const char *music_current()
{
    if (cur_deck >= 0 && decks[cur_deck].on) return decks[cur_deck].id;
    return "";
}
