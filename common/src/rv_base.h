/* Revenant Risen: base types, deterministic maths, random numbers, strings,
 * memory arenas and small containers.
 *
 * C++98, for g++ 4.x on Solaris/XGL and clang to WebAssembly. No standard
 * library, no exceptions, no RTTI, no global objects with constructors:
 * every type here is plain data with member functions. Nothing a world is
 * generated from calls the C library, so a seed makes the same world on
 * every machine.
 * GPL-3.0-or-later; see LICENSE.
 */
#ifndef RV_BASE_H
#define RV_BASE_H

#include <stdarg.h>
#include <stddef.h>

typedef unsigned int u32;   /* 32 bits on every target: SPARC, wasm32, x86-64 */
typedef int s32;
typedef unsigned short u16;
typedef short s16;
typedef unsigned char u8;
typedef signed char s8;

typedef char rv_u32_is_32_bits[sizeof(u32) == 4 ? 1 : -1];

#define RV_PI 3.14159265358979f
#define RV_TAU 6.28318530717959f
#define RV_DEG (RV_PI / 180.0f)
#define RV_COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

template <class T> inline T rv_min(T a, T b) { return a < b ? a : b; }
template <class T> inline T rv_max(T a, T b) { return a > b ? a : b; }
template <class T> inline T rv_clamp(T v, T lo, T hi) { return v < lo ? lo : v > hi ? hi : v; }
template <class T> inline void rv_swap(T &a, T &b) { T t = a; a = b; b = t; }

/* ------------------------------------------------------------------ maths */
float rv_sqrt(float x);
float rv_sin(float x);
float rv_cos(float x);
float rv_tan(float x);
float rv_atan2(float y, float x);
float rv_acos(float x);
float rv_exp(float x);
float rv_log(float x);
float rv_pow(float x, float y);
float rv_floor(float x);
float rv_fmod(float x, float y);
float rv_wrap_angle(float a);       /* to -pi..pi */
inline float rv_fabs(float x) { return x < 0 ? -x : x; }
inline int rv_iabs(int x) { return x < 0 ? -x : x; }
inline float rv_lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float rv_clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
inline float rv_smooth(float t) { t = rv_clampf(t, 0, 1); return t * t * (3.0f - 2.0f * t); }
inline float rv_sign(float x) { return x < 0 ? -1.0f : 1.0f; }

struct V3 {
    float x, y, z;
};
inline V3 v3(float x, float y, float z) { V3 r; r.x = x; r.y = y; r.z = z; return r; }
inline V3 operator+(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
inline V3 operator-(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
inline V3 operator-(V3 a) { return v3(-a.x, -a.y, -a.z); }
inline V3 operator*(V3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
inline V3 operator*(float s, V3 a) { return v3(a.x * s, a.y * s, a.z * s); }
inline V3 operator/(V3 a, float s) { return v3(a.x / s, a.y / s, a.z / s); }
inline V3 &operator+=(V3 &a, V3 b) { a.x += b.x; a.y += b.y; a.z += b.z; return a; }
inline V3 &operator-=(V3 &a, V3 b) { a.x -= b.x; a.y -= b.y; a.z -= b.z; return a; }
inline V3 &operator*=(V3 &a, float s) { a.x *= s; a.y *= s; a.z *= s; return a; }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
inline float len(V3 a) { return rv_sqrt(dot(a, a)); }
inline float dist(V3 a, V3 b) { return len(a - b); }
inline float dist2d(V3 a, V3 b) { float dx = a.x - b.x, dz = a.z - b.z; return rv_sqrt(dx * dx + dz * dz); }
inline V3 lerp(V3 a, V3 b, float t) { return a + (b - a) * t; }
V3 norm(V3 a);
V3 rot_y(V3 a, float ang);
inline V3 flat(V3 a) { return v3(a.x, 0, a.z); }

/* 4x4 matrix, column major as OpenGL keeps it: m[col * 4 + row] */
struct M4 {
    float m[16];
    static M4 identity();
    static M4 translate(float x, float y, float z);
    static M4 translate(V3 p) { return translate(p.x, p.y, p.z); }
    static M4 scale(float x, float y, float z);
    static M4 rot_x(float a);
    static M4 rot_y(float a);
    static M4 rot_z(float a);
    static M4 perspective(float fovy, float aspect, float znear, float zfar);
    static M4 ortho(float l, float r, float b, float t, float n, float f);
    static M4 lookat(V3 eye, V3 at, V3 up);
    V3 point(V3 p) const;
    V3 dir(V3 p) const;
    bool invert(M4 &out) const;
    float &operator[](int i) { return m[i]; }
    float operator[](int i) const { return m[i]; }
};
M4 operator*(const M4 &a, const M4 &b);

/* --------------------------------------------------------- random numbers */
u32 rv_hash32(u32 x);
u32 rv_hash2(u32 a, u32 b);
u32 rv_hash3(u32 a, u32 b, u32 c);
u32 rv_hash_str(const char *s);
inline float rv_hashf(u32 h) { return (float)(h >> 8) * (1.0f / 16777216.0f); }

struct Rng {
    u32 s;
    void seed(u32 v) { s = rv_hash32(v ^ 0xa511e9b3u); }
    void seed(u32 a, const char *stream) { seed(rv_hash2(a, rv_hash_str(stream))); }
    u32 next() { s += 0x9e3779b9u; return rv_hash32(s); }
    int below(int n) { return n <= 1 ? 0 : (int)(next() % (u32)n); }
    int range(int lo, int hi) { return hi <= lo ? lo : lo + below(hi - lo + 1); }
    float f() { return rv_hashf(next()); }
    float f(float lo, float hi) { return lo + (hi - lo) * f(); }
    bool chance(float p) { return f() < p; }
    template <class T> void shuffle(T *a, int n)
    {
        for (int i = n - 1; i > 0; --i) { int j = below(i + 1); rv_swap(a[i], a[j]); }
    }
};

/* ---------------------------------------------------------------- seasons
 * Every island is made in a season, chosen from the seed by a hash of its
 * own (so the choice draws nothing from any generator's Rng): autumn two
 * islands in five, and spring, summer and winter one in five each. The
 * builders read g_season and g_snow while they make a world: the trees'
 * leaves, the ground, the plants and the snow on the roofs. */
enum Season { SEASON_SPRING, SEASON_SUMMER, SEASON_AUTUMN, SEASON_WINTER, SEASON_COUNT };
int season_of_seed(u32 seed);
/* in winter, how much snow lies: 0 for none (a hard frost) up to 1 */
float season_snow(u32 seed, int season);
const char *season_name(int season);   /* "autumn" */
extern int g_season;      /* the season worlds are being made in (summer until a story says otherwise) */
extern float g_snow;      /* how white the upward faces of the ground and the roofs are, 0..1 */

/* ----------------------------------------------------------------- memory */
void rv_memset(void *p, int c, u32 n);
void rv_memcpy(void *d, const void *s, u32 n);
void rv_memmove(void *d, const void *s, u32 n);

struct Arena {
    u8 *base;
    u32 size, used, peak;
    const char *name;
    void init(u32 bytes, const char *name);
    void *alloc(u32 n);                   /* zeroed, 8-byte aligned */
    template <class T> T *make(int n = 1) { return (T *)alloc((u32)(sizeof(T) * (n > 0 ? n : 1))); }
    void reset() { used = 0; }
    u32 mark() const { return used; }
    void release(u32 m) { if (m <= used) used = m; }
    char *dup(const char *s);
    char *dupn(const char *s, int n);
    char *fmt(const char *f, ...);
};

extern Arena g_perm;    /* the whole run: database, fonts, settings */
extern Arena g_world;   /* one generated world: reset for each game */
extern Arena g_frame;   /* one frame's scratch */

/* A growable array of plain data in an arena. It grows by copying, and the
 * old storage stays in the arena until the arena is reset. */
template <class T> struct Array {
    T *p;
    int n, cap;
    Arena *a;
    void init(Arena *ar, int c = 8)
    {
        a = ar; n = 0; cap = c > 0 ? c : 1;
        p = ar->make<T>(cap);
    }
    void grow(int need)
    {
        if (need <= cap) return;
        int c = cap * 2;
        while (c < need) c *= 2;
        T *q = a->make<T>(c);
        rv_memcpy(q, p, (u32)(sizeof(T) * n));
        p = q; cap = c;
    }
    T &push() { grow(n + 1); rv_memset(&p[n], 0, sizeof(T)); return p[n++]; }
    void add(const T &v) { grow(n + 1); p[n++] = v; }
    T &operator[](int i) { return p[i]; }
    const T &operator[](int i) const { return p[i]; }
    T &last() { return p[n - 1]; }
    int size() const { return n; }
    void clear() { n = 0; }
    void remove_swap(int i) { p[i] = p[n - 1]; --n; }
    void remove_at(int i) { for (int k = i; k < n - 1; ++k) p[k] = p[k + 1]; --n; }
    int find(const T &v) const { for (int i = 0; i < n; ++i) if (p[i] == v) return i; return -1; }
    bool has(const T &v) const { return find(v) >= 0; }
};

/* ---------------------------------------------------------------- strings */
int rv_strlen(const char *s);
int rv_strcmp(const char *a, const char *b);
int rv_strncmp(const char *a, const char *b, int n);
int rv_stricmp(const char *a, const char *b);
inline bool rv_streq(const char *a, const char *b) { return a && b && rv_strcmp(a, b) == 0; }
void rv_strcpy(char *d, const char *s, int cap);
void rv_strcat(char *d, const char *s, int cap);
const char *rv_strstr(const char *h, const char *n);
const char *rv_stristr(const char *h, const char *n);
inline bool rv_isspace(int c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
inline bool rv_isdigit(int c) { return c >= '0' && c <= '9'; }
inline bool rv_isalpha(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
inline int rv_toupper(int c) { return (c >= 'a' && c <= 'z') ? c - 32 : c; }
inline int rv_tolower(int c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
int rv_atoi(const char *s);
u32 rv_hex(const char *s);     /* "1c1c24": an RGB colour */
float rv_atof(const char *s);
int rv_fmt(char *buf, int cap, const char *fmt, ...);
int rv_vfmt(char *buf, int cap, const char *fmt, va_list ap);
bool rv_starts(const char *s, const char *prefix);
bool rv_word_in(const char *list, const char *word);   /* a word of a space-separated list */
int rv_word(const char *s, int n, char *out, int cap);   /* n-th word; 0 past the end */
int rv_nwords(const char *s);

/* a growable text buffer in an arena */
struct Str {
    char *s;
    int len, cap;
    Arena *a;
    void init(Arena *ar, int c = 256);
    void add(const char *t);
    void addn(const char *t, int n);
    void addc(int c);
    void addf(const char *fmt, ...);
    void clear() { len = 0; if (s) s[0] = 0; }
    const char *c_str() const { return s ? s : ""; }
};

void rv_log(const char *fmt, ...);
void rv_fatal(const char *fmt, ...);

#endif
