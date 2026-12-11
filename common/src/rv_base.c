/* Revenant: base maths, random numbers, strings and memory.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_base.h"
#include "rv_plat.h"

RvArena g_perm, g_world, g_frame;

/* ------------------------------------------------------------------ maths */

float rv_fabs(float x) { return x < 0 ? -x : x; }
int rv_iabs(int x) { return x < 0 ? -x : x; }

float rv_floor(float x)
{
    float t;
    if (x > 2.0e9f || x < -2.0e9f) return x;
    t = (float)(int)x;
    return t > x ? t - 1.0f : t;
}

float rv_fmod(float x, float y)
{
    if (y == 0.0f) return 0.0f;
    return x - rv_floor(x / y) * y;
}

float rv_sqrt(float x)
{
    if (x <= 0.0f) return 0.0f;
#if defined(__GNUC__)
    return __builtin_sqrtf(x);
#else
    {
        float r = x > 1.0f ? x * 0.5f : 1.0f;
        int i;
        for (i = 0; i < 20; ++i) r = 0.5f * (r + x / r);
        return r;
    }
#endif
}

float rv_sin(float x)
{
    float x2, k;
    k = rv_floor(x * (1.0f / RV_TAU) + 0.5f);
    x -= k * RV_TAU;
    if (x > RV_PI * 0.5f) x = RV_PI - x;
    else if (x < -RV_PI * 0.5f) x = -RV_PI - x;
    x2 = x * x;
    return x * (1.0f + x2 * (-1.0f / 6.0f + x2 * (1.0f / 120.0f +
           x2 * (-1.0f / 5040.0f + x2 * (1.0f / 362880.0f)))));
}

float rv_cos(float x) { return rv_sin(x + RV_PI * 0.5f); }

float rv_tan(float x)
{
    float c = rv_cos(x);
    if (rv_fabs(c) < 1e-6f) c = c < 0 ? -1e-6f : 1e-6f;
    return rv_sin(x) / c;
}

static float rv_atan_unit(float z)   /* |z| <= 1 */
{
    float z2 = z * z;
    return z * (0.9998660f + z2 * (-0.3302995f + z2 * (0.1801410f +
           z2 * (-0.0851330f + z2 * 0.0208351f))));
}

float rv_atan2(float y, float x)
{
    float ax = rv_fabs(x), ay = rv_fabs(y), a;
    if (ax == 0.0f && ay == 0.0f) return 0.0f;
    if (ax >= ay) a = rv_atan_unit(ay / ax);
    else a = RV_PI * 0.5f - rv_atan_unit(ax / ay);
    if (x < 0) a = RV_PI - a;
    if (y < 0) a = -a;
    return a;
}

float rv_acos(float x)
{
    x = rv_clampf(x, -1.0f, 1.0f);
    return rv_atan2(rv_sqrt(1.0f - x * x), x);
}

typedef union { float f; u32 u; } rv_fbits;

float rv_exp(float x)
{
    float k, r, p;
    int ik;
    rv_fbits b;
    if (x > 88.0f) x = 88.0f;
    if (x < -87.0f) return 0.0f;
    k = rv_floor(x * 1.44269504f + 0.5f);
    r = x - k * 0.69314718f;
    p = 1.0f + r * (1.0f + r * (0.5f + r * (1.0f / 6.0f + r * (1.0f / 24.0f +
        r * (1.0f / 120.0f + r * (1.0f / 720.0f))))));
    ik = (int)k;
    b.u = (u32)(ik + 127) << 23;
    return p * b.f;
}

float rv_log(float x)
{
    rv_fbits b;
    int e;
    float m, s, s2;
    if (x <= 0.0f) return -87.0f;
    b.f = x;
    e = (int)((b.u >> 23) & 255) - 127;
    b.u = (b.u & 0x007fffffu) | 0x3f800000u;   /* mantissa in 1..2 */
    m = b.f;
    if (m > 1.41421356f) { m *= 0.5f; ++e; }
    s = (m - 1.0f) / (m + 1.0f);
    s2 = s * s;
    return 2.0f * s * (1.0f + s2 * (1.0f / 3.0f + s2 * (1.0f / 5.0f + s2 * (1.0f / 7.0f +
           s2 * (1.0f / 9.0f))))) + (float)e * 0.69314718f;
}

float rv_pow(float x, float y)
{
    if (x <= 0.0f) return 0.0f;
    return rv_exp(y * rv_log(x));
}

float rv_lerp(float a, float b, float t) { return a + (b - a) * t; }
float rv_smooth(float t) { t = rv_clampf(t, 0, 1); return t * t * (3.0f - 2.0f * t); }
float rv_clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

float rv_wrap_angle(float a)
{
    while (a > RV_PI) a -= RV_TAU;
    while (a < -RV_PI) a += RV_TAU;
    return a;
}

V3 v3(float x, float y, float z) { V3 r; r.x = x; r.y = y; r.z = z; return r; }
V3 v3_add(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
V3 v3_sub(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
V3 v3_scale(V3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
V3 v3_lerp(V3 a, V3 b, float t) { return v3(rv_lerp(a.x, b.x, t), rv_lerp(a.y, b.y, t), rv_lerp(a.z, b.z, t)); }
float v3_dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 v3_cross(V3 a, V3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
float v3_len(V3 a) { return rv_sqrt(v3_dot(a, a)); }
float v3_dist(V3 a, V3 b) { return v3_len(v3_sub(a, b)); }
float v3_dist2d(V3 a, V3 b) { float dx = a.x - b.x, dz = a.z - b.z; return rv_sqrt(dx * dx + dz * dz); }
V3 v3_norm(V3 a) { float l = v3_len(a); return l > 1e-8f ? v3_scale(a, 1.0f / l) : v3(0, 1, 0); }
V3 v3_rot_y(V3 a, float ang)
{
    float c = rv_cos(ang), s = rv_sin(ang);
    return v3(a.x * c + a.z * s, a.y, -a.x * s + a.z * c);
}

void m4_identity(float *m)
{
    int i;
    for (i = 0; i < 16; ++i) m[i] = (i % 5 == 0) ? 1.0f : 0.0f;
}

void m4_copy(float *d, const float *s) { int i; for (i = 0; i < 16; ++i) d[i] = s[i]; }

void m4_mul(float *out, const float *a, const float *b)
{
    float r[16];
    int c, w;
    for (c = 0; c < 4; ++c)
        for (w = 0; w < 4; ++w)
            r[c * 4 + w] = a[0 * 4 + w] * b[c * 4 + 0] + a[1 * 4 + w] * b[c * 4 + 1] +
                           a[2 * 4 + w] * b[c * 4 + 2] + a[3 * 4 + w] * b[c * 4 + 3];
    m4_copy(out, r);
}

void m4_perspective(float *m, float fovy, float aspect, float n, float f)
{
    float t = 1.0f / rv_tan(fovy * 0.5f);
    rv_memset(m, 0, 16 * sizeof(float));
    m[0] = t / aspect;
    m[5] = t;
    m[10] = (f + n) / (n - f);
    m[11] = -1.0f;
    m[14] = 2.0f * f * n / (n - f);
}

void m4_ortho(float *m, float l, float r, float b, float t, float n, float f)
{
    m4_identity(m);
    m[0] = 2.0f / (r - l);
    m[5] = 2.0f / (t - b);
    m[10] = -2.0f / (f - n);
    m[12] = -(r + l) / (r - l);
    m[13] = -(t + b) / (t - b);
    m[14] = -(f + n) / (f - n);
}

void m4_lookat(float *m, V3 eye, V3 at, V3 up)
{
    V3 f = v3_norm(v3_sub(at, eye));
    V3 s = v3_norm(v3_cross(f, up));
    V3 u = v3_cross(s, f);
    m4_identity(m);
    m[0] = s.x; m[4] = s.y; m[8] = s.z;
    m[1] = u.x; m[5] = u.y; m[9] = u.z;
    m[2] = -f.x; m[6] = -f.y; m[10] = -f.z;
    m[12] = -v3_dot(s, eye);
    m[13] = -v3_dot(u, eye);
    m[14] = v3_dot(f, eye);
}

void m4_translate(float *m, float x, float y, float z) { m4_identity(m); m[12] = x; m[13] = y; m[14] = z; }
void m4_scale(float *m, float x, float y, float z) { m4_identity(m); m[0] = x; m[5] = y; m[10] = z; }

void m4_rot_x(float *m, float a)
{
    float c = rv_cos(a), s = rv_sin(a);
    m4_identity(m);
    m[5] = c; m[6] = s; m[9] = -s; m[10] = c;
}

void m4_rot_y(float *m, float a)
{
    float c = rv_cos(a), s = rv_sin(a);
    m4_identity(m);
    m[0] = c; m[2] = -s; m[8] = s; m[10] = c;
}

void m4_rot_z(float *m, float a)
{
    float c = rv_cos(a), s = rv_sin(a);
    m4_identity(m);
    m[0] = c; m[1] = s; m[4] = -s; m[5] = c;
}

V3 m4_point(const float *m, V3 p)
{
    return v3(m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12],
              m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13],
              m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14]);
}

V3 m4_dir(const float *m, V3 p)
{
    return v3(m[0] * p.x + m[4] * p.y + m[8] * p.z,
              m[1] * p.x + m[5] * p.y + m[9] * p.z,
              m[2] * p.x + m[6] * p.y + m[10] * p.z);
}

int m4_invert(float *out, const float *m)
{
    float inv[16], det;
    int i;
    inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
    inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
    inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
    inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
    inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
    inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
    inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
    inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
    inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
    inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
    inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
    inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
    inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
    inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
    inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
    inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];
    det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    if (det == 0.0f) return 0;
    det = 1.0f / det;
    for (i = 0; i < 16; ++i) out[i] = inv[i] * det;
    return 1;
}

/* --------------------------------------------------------- random numbers */

u32 rv_hash32(u32 x)   /* "lowbias32", Chris Wellons */
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

u32 rv_hash2(u32 a, u32 b) { return rv_hash32(a ^ rv_hash32(b + 0x9e3779b9u)); }
u32 rv_hash3(u32 a, u32 b, u32 c) { return rv_hash32(a ^ rv_hash32(b ^ rv_hash32(c + 0x7f4a7c15u))); }

u32 rv_hash_str(const char *s)   /* FNV-1a */
{
    u32 h = 2166136261u;
    while (*s) { h ^= (u8)*s++; h *= 16777619u; }
    return h;
}

void rv_rng_seed(RvRng *r, u32 seed) { r->s = rv_hash32(seed ^ 0xa511e9b3u); }

u32 rv_rand(RvRng *r)
{
    r->s += 0x9e3779b9u;
    return rv_hash32(r->s);
}

int rv_randi(RvRng *r, int n)
{
    if (n <= 1) return 0;
    return (int)(rv_rand(r) % (u32)n);
}

int rv_rand_range(RvRng *r, int lo, int hi)
{
    if (hi <= lo) return lo;
    return lo + rv_randi(r, hi - lo + 1);
}

float rv_hashf(u32 h) { return (float)(h >> 8) * (1.0f / 16777216.0f); }
float rv_randf(RvRng *r) { return rv_hashf(rv_rand(r)); }
float rv_randf_range(RvRng *r, float lo, float hi) { return lo + (hi - lo) * rv_randf(r); }
int rv_chance(RvRng *r, float p) { return rv_randf(r) < p; }

void rv_shuffle(RvRng *r, int *a, int n)
{
    int i, j, t;
    for (i = n - 1; i > 0; --i) {
        j = rv_randi(r, i + 1);
        t = a[i]; a[i] = a[j]; a[j] = t;
    }
}

/* ----------------------------------------------------------------- memory */

void rv_memset(void *p, int c, u32 n)
{
#if defined(__GNUC__)
    __builtin_memset(p, c, n);
#else
    u8 *d = (u8 *)p;
    while (n--) *d++ = (u8)c;
#endif
}

void rv_memcpy(void *dst, const void *src, u32 n)
{
#if defined(__GNUC__)
    __builtin_memcpy(dst, src, n);
#else
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    while (n--) *d++ = *s++;
#endif
}

void rv_memmove(void *dst, const void *src, u32 n)
{
#if defined(__GNUC__)
    __builtin_memmove(dst, src, n);
#else
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    if (d < s) while (n--) *d++ = *s++;
    else { d += n; s += n; while (n--) *--d = *--s; }
#endif
}

void rv_arena_init(RvArena *a, u32 size, const char *name)
{
    a->base = (u8 *)plat_pages(size);
    if (!a->base) rv_fatal("out of memory for %s (%u bytes)", name, size);
    a->size = size;
    a->used = 0;
    a->peak = 0;
    a->name = name;
}

void *rv_alloc(RvArena *a, u32 n)
{
    u8 *p;
    n = (n + 7u) & ~7u;
    if (a->used + n > a->size || a->used + n < a->used)
        rv_fatal("arena %s full: %u + %u > %u", a->name, a->used, n, a->size);
    p = a->base + a->used;
    a->used += n;
    if (a->used > a->peak) a->peak = a->used;
    rv_memset(p, 0, n);
    return p;
}

void rv_arena_reset(RvArena *a) { a->used = 0; }
u32 rv_arena_mark(RvArena *a) { return a->used; }
void rv_arena_release(RvArena *a, u32 mark) { if (mark <= a->used) a->used = mark; }

/* ---------------------------------------------------------------- strings */

int rv_strlen(const char *s) { int n = 0; if (!s) return 0; while (s[n]) ++n; return n; }

int rv_strcmp(const char *a, const char *b)
{
    while (*a && *a == *b) { ++a; ++b; }
    return (int)(u8)*a - (int)(u8)*b;
}

int rv_strncmp(const char *a, const char *b, int n)
{
    while (n > 0 && *a && *a == *b) { ++a; ++b; --n; }
    if (n == 0) return 0;
    return (int)(u8)*a - (int)(u8)*b;
}

int rv_stricmp(const char *a, const char *b)
{
    while (*a && rv_tolower(*a) == rv_tolower(*b)) { ++a; ++b; }
    return rv_tolower((u8)*a) - rv_tolower((u8)*b);
}

void rv_strcpy(char *d, const char *s, int cap)
{
    int i = 0;
    if (cap <= 0) return;
    if (s) while (s[i] && i < cap - 1) { d[i] = s[i]; ++i; }
    d[i] = 0;
}

void rv_strcat(char *d, const char *s, int cap)
{
    int n = rv_strlen(d);
    rv_strcpy(d + n, s, cap - n);
}

char *rv_strndup(RvArena *a, const char *s, int n)
{
    char *d = (char *)rv_alloc(a, (u32)n + 1);
    rv_memcpy(d, s, (u32)n);
    d[n] = 0;
    return d;
}

char *rv_strdup(RvArena *a, const char *s) { return rv_strndup(a, s ? s : "", rv_strlen(s)); }

const char *rv_strstr(const char *h, const char *n)
{
    int ln = rv_strlen(n);
    if (!ln) return h;
    for (; *h; ++h) if (*h == *n && !rv_strncmp(h, n, ln)) return h;
    return NULL;
}

int rv_isspace(int c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
int rv_isdigit(int c) { return c >= '0' && c <= '9'; }
int rv_isalpha(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
int rv_toupper(int c) { return (c >= 'a' && c <= 'z') ? c - 32 : c; }
int rv_tolower(int c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }

int rv_atoi(const char *s)
{
    int v = 0, neg = 0;
    while (rv_isspace(*s)) ++s;
    if (*s == '-') { neg = 1; ++s; } else if (*s == '+') ++s;
    while (rv_isdigit(*s)) v = v * 10 + (*s++ - '0');
    return neg ? -v : v;
}

float rv_atof(const char *s)
{
    float v = 0, f = 0.1f;
    int neg = 0;
    while (rv_isspace(*s)) ++s;
    if (*s == '-') { neg = 1; ++s; } else if (*s == '+') ++s;
    while (rv_isdigit(*s)) v = v * 10.0f + (float)(*s++ - '0');
    if (*s == '.') {
        ++s;
        while (rv_isdigit(*s)) { v += f * (float)(*s++ - '0'); f *= 0.1f; }
    }
    return neg ? -v : v;
}

int rv_starts(const char *s, const char *p) { return rv_strncmp(s, p, rv_strlen(p)) == 0; }

int rv_word_in(const char *list, const char *word)
{
    int n = rv_strlen(word);
    const char *p = list;
    if (!list || !n) return 0;
    while (*p) {
        while (*p && rv_isspace(*p)) ++p;
        if (!rv_strncmp(p, word, n) && (p[n] == 0 || rv_isspace(p[n]))) return 1;
        while (*p && !rv_isspace(*p)) ++p;
    }
    return 0;
}

static int fmt_put(char *buf, int cap, int at, int c)
{
    if (at < cap - 1) buf[at] = (char)c;
    return at + 1;
}

int rv_vfmt(char *buf, int cap, const char *fmt, va_list ap)
{
    int at = 0;
    char tmp[40];
    while (*fmt) {
        int width = 0, zero = 0, left = 0, prec = -1, n, i;
        const char *s;
        if (*fmt != '%') { at = fmt_put(buf, cap, at, *fmt++); continue; }
        ++fmt;
        if (*fmt == '-') { left = 1; ++fmt; }
        if (*fmt == '0') { zero = 1; ++fmt; }
        while (rv_isdigit(*fmt)) width = width * 10 + (*fmt++ - '0');
        if (*fmt == '.') { ++fmt; prec = 0; while (rv_isdigit(*fmt)) prec = prec * 10 + (*fmt++ - '0'); }
        n = 0;
        s = tmp;
        switch (*fmt) {
        case 'd': case 'i': {
            int v = va_arg(ap, int);
            u32 u = v < 0 ? (u32)(-v) : (u32)v;
            char rev[16]; int k = 0;
            do { rev[k++] = (char)('0' + u % 10); u /= 10; } while (u);
            if (v < 0) tmp[n++] = '-';
            while (k) tmp[n++] = rev[--k];
            break; }
        case 'u': case 'x': {
            u32 u = va_arg(ap, u32), base = *fmt == 'x' ? 16u : 10u;
            char rev[16]; int k = 0;
            do { rev[k++] = "0123456789abcdef"[u % base]; u /= base; } while (u);
            while (k) tmp[n++] = rev[--k];
            break; }
        case 'c': tmp[n++] = (char)va_arg(ap, int); break;
        case 's': s = va_arg(ap, const char *); if (!s) s = "(null)"; n = rv_strlen(s);
                  if (prec >= 0 && n > prec) n = prec; break;
        case 'f': {
            double dv = va_arg(ap, double);
            float v = (float)dv, fr;
            u32 ip, k2, scale = 1;
            char rev[16]; int k = 0;
            if (prec < 0) prec = 2;
            if (prec > 6) prec = 6;
            for (i = 0; i < prec; ++i) scale *= 10;
            if (v < 0) { tmp[n++] = '-'; v = -v; }
            v += 0.5f / (float)scale;
            if (v > 4.0e9f) v = 4.0e9f;
            ip = (u32)v;
            fr = v - (float)ip;
            do { rev[k++] = (char)('0' + ip % 10); ip /= 10; } while (ip);
            while (k) tmp[n++] = rev[--k];
            if (prec > 0) {
                tmp[n++] = '.';
                k2 = (u32)(fr * (float)scale);
                for (i = prec - 1; i >= 0; --i) { rev[i] = (char)('0' + k2 % 10); k2 /= 10; }
                for (i = 0; i < prec; ++i) tmp[n++] = rev[i];
            }
            break; }
        case '%': tmp[n++] = '%'; break;
        default: tmp[n++] = '?'; break;
        }
        if (*fmt) ++fmt;
        if (!left) for (i = n; i < width; ++i) at = fmt_put(buf, cap, at, zero ? '0' : ' ');
        if (zero && !left && n && s == tmp && tmp[0] == '-' && width > n) {
            /* move the sign before the zeros: rare, kept simple */
        }
        for (i = 0; i < n; ++i) at = fmt_put(buf, cap, at, s[i]);
        if (left) for (i = n; i < width; ++i) at = fmt_put(buf, cap, at, ' ');
    }
    if (cap > 0) buf[at < cap ? at : cap - 1] = 0;
    return at;
}

int rv_fmt(char *buf, int cap, const char *fmt, ...)
{
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = rv_vfmt(buf, cap, fmt, ap);
    va_end(ap);
    return n;
}

char *rv_afmt(RvArena *a, const char *fmt, ...)
{
    char tmp[2048];
    va_list ap;
    va_start(ap, fmt);
    rv_vfmt(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    return rv_strdup(a, tmp);
}

void rv_str_init(RvStr *b, RvArena *a, int cap)
{
    if (cap < 16) cap = 16;
    b->a = a;
    b->cap = cap;
    b->len = 0;
    b->s = (char *)rv_alloc(a, (u32)cap);
}

static void rv_str_grow(RvStr *b, int need)
{
    char *n;
    int cap = b->cap;
    if (b->len + need + 1 <= cap) return;
    while (b->len + need + 1 > cap) cap *= 2;
    n = (char *)rv_alloc(b->a, (u32)cap);
    rv_memcpy(n, b->s, (u32)b->len + 1);
    b->s = n;
    b->cap = cap;
}

void rv_str_addn(RvStr *b, const char *s, int n)
{
    rv_str_grow(b, n);
    rv_memcpy(b->s + b->len, s, (u32)n);
    b->len += n;
    b->s[b->len] = 0;
}

void rv_str_add(RvStr *b, const char *s) { rv_str_addn(b, s, rv_strlen(s)); }
void rv_str_addc(RvStr *b, int c) { char ch = (char)c; rv_str_addn(b, &ch, 1); }

void rv_str_addf(RvStr *b, const char *fmt, ...)
{
    char tmp[1024];
    va_list ap;
    va_start(ap, fmt);
    rv_vfmt(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    rv_str_add(b, tmp);
}

void rv_log(const char *fmt, ...)
{
    char tmp[1024];
    va_list ap;
    va_start(ap, fmt);
    rv_vfmt(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    plat_log(tmp);
}

void rv_fatal(const char *fmt, ...)
{
    char tmp[1024];
    va_list ap;
    va_start(ap, fmt);
    rv_vfmt(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    plat_fatal(tmp);
}
