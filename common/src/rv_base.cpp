/* Revenant Risen: base maths, random numbers, strings and memory.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_base.h"
#include "rv_plat.h"

Arena g_perm, g_world, g_frame;

/* ------------------------------------------------------------------ maths */

float rv_floor(float x)
{
    if (x > 2.0e9f || x < -2.0e9f) return x;
    float t = (float)(int)x;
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
    float r = x > 1.0f ? x * 0.5f : 1.0f;
    for (int i = 0; i < 20; ++i) r = 0.5f * (r + x / r);
    return r;
#endif
}

float rv_sin(float x)
{
    float k = rv_floor(x * (1.0f / RV_TAU) + 0.5f);
    x -= k * RV_TAU;
    if (x > RV_PI * 0.5f) x = RV_PI - x;
    else if (x < -RV_PI * 0.5f) x = -RV_PI - x;
    float x2 = x * x;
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

static float atan_unit(float z)   /* |z| <= 1 */
{
    float z2 = z * z;
    return z * (0.9998660f + z2 * (-0.3302995f + z2 * (0.1801410f +
           z2 * (-0.0851330f + z2 * 0.0208351f))));
}

float rv_atan2(float y, float x)
{
    float ax = rv_fabs(x), ay = rv_fabs(y), a;
    if (ax == 0.0f && ay == 0.0f) return 0.0f;
    if (ax >= ay) a = atan_unit(ay / ax);
    else a = RV_PI * 0.5f - atan_unit(ax / ay);
    if (x < 0) a = RV_PI - a;
    if (y < 0) a = -a;
    return a;
}

float rv_acos(float x)
{
    x = rv_clampf(x, -1.0f, 1.0f);
    return rv_atan2(rv_sqrt(1.0f - x * x), x);
}

union FBits { float f; u32 u; };

float rv_exp(float x)
{
    if (x > 88.0f) x = 88.0f;
    if (x < -87.0f) return 0.0f;
    float k = rv_floor(x * 1.44269504f + 0.5f);
    float r = x - k * 0.69314718f;
    float p = 1.0f + r * (1.0f + r * (0.5f + r * (1.0f / 6.0f + r * (1.0f / 24.0f +
              r * (1.0f / 120.0f + r * (1.0f / 720.0f))))));
    FBits b;
    b.u = (u32)((int)k + 127) << 23;
    return p * b.f;
}

float rv_log(float x)
{
    if (x <= 0.0f) return -87.0f;
    FBits b;
    b.f = x;
    int e = (int)((b.u >> 23) & 255) - 127;
    b.u = (b.u & 0x007fffffu) | 0x3f800000u;   /* mantissa in 1..2 */
    float m = b.f;
    if (m > 1.41421356f) { m *= 0.5f; ++e; }
    float s = (m - 1.0f) / (m + 1.0f), s2 = s * s;
    return 2.0f * s * (1.0f + s2 * (1.0f / 3.0f + s2 * (1.0f / 5.0f + s2 * (1.0f / 7.0f +
           s2 * (1.0f / 9.0f))))) + (float)e * 0.69314718f;
}

float rv_pow(float x, float y) { return x <= 0.0f ? 0.0f : rv_exp(y * rv_log(x)); }

float rv_wrap_angle(float a)
{
    while (a > RV_PI) a -= RV_TAU;
    while (a < -RV_PI) a += RV_TAU;
    return a;
}

V3 norm(V3 a) { float l = len(a); return l > 1e-8f ? a * (1.0f / l) : v3(0, 1, 0); }

V3 rot_y(V3 a, float ang)
{
    float c = rv_cos(ang), s = rv_sin(ang);
    return v3(a.x * c + a.z * s, a.y, -a.x * s + a.z * c);
}

M4 M4::identity()
{
    M4 r;
    for (int i = 0; i < 16; ++i) r.m[i] = (i % 5 == 0) ? 1.0f : 0.0f;
    return r;
}

M4 operator*(const M4 &a, const M4 &b)
{
    M4 r;
    for (int c = 0; c < 4; ++c)
        for (int w = 0; w < 4; ++w)
            r.m[c * 4 + w] = a.m[w] * b.m[c * 4] + a.m[4 + w] * b.m[c * 4 + 1] +
                             a.m[8 + w] * b.m[c * 4 + 2] + a.m[12 + w] * b.m[c * 4 + 3];
    return r;
}

M4 M4::perspective(float fovy, float aspect, float n, float f)
{
    M4 r;
    float t = 1.0f / rv_tan(fovy * 0.5f);
    for (int i = 0; i < 16; ++i) r.m[i] = 0;
    r.m[0] = t / aspect;
    r.m[5] = t;
    r.m[10] = (f + n) / (n - f);
    r.m[11] = -1.0f;
    r.m[14] = 2.0f * f * n / (n - f);
    return r;
}

M4 M4::ortho(float l, float r, float b, float t, float n, float f)
{
    M4 o = identity();
    o.m[0] = 2.0f / (r - l);
    o.m[5] = 2.0f / (t - b);
    o.m[10] = -2.0f / (f - n);
    o.m[12] = -(r + l) / (r - l);
    o.m[13] = -(t + b) / (t - b);
    o.m[14] = -(f + n) / (f - n);
    return o;
}

M4 M4::lookat(V3 eye, V3 at, V3 up)
{
    V3 f = norm(at - eye), s = norm(cross(f, up)), u = cross(s, f);
    M4 r = identity();
    r.m[0] = s.x; r.m[4] = s.y; r.m[8] = s.z;
    r.m[1] = u.x; r.m[5] = u.y; r.m[9] = u.z;
    r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z;
    r.m[12] = -dot(s, eye);
    r.m[13] = -dot(u, eye);
    r.m[14] = dot(f, eye);
    return r;
}

M4 M4::translate(float x, float y, float z) { M4 r = identity(); r.m[12] = x; r.m[13] = y; r.m[14] = z; return r; }
M4 M4::scale(float x, float y, float z) { M4 r = identity(); r.m[0] = x; r.m[5] = y; r.m[10] = z; return r; }

M4 M4::rot_x(float a)
{
    float c = rv_cos(a), s = rv_sin(a);
    M4 r = identity();
    r.m[5] = c; r.m[6] = s; r.m[9] = -s; r.m[10] = c;
    return r;
}

M4 M4::rot_y(float a)
{
    float c = rv_cos(a), s = rv_sin(a);
    M4 r = identity();
    r.m[0] = c; r.m[2] = -s; r.m[8] = s; r.m[10] = c;
    return r;
}

M4 M4::rot_z(float a)
{
    float c = rv_cos(a), s = rv_sin(a);
    M4 r = identity();
    r.m[0] = c; r.m[1] = s; r.m[4] = -s; r.m[5] = c;
    return r;
}

V3 M4::point(V3 p) const
{
    return v3(m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12],
              m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13],
              m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14]);
}

V3 M4::dir(V3 p) const
{
    return v3(m[0] * p.x + m[4] * p.y + m[8] * p.z,
              m[1] * p.x + m[5] * p.y + m[9] * p.z,
              m[2] * p.x + m[6] * p.y + m[10] * p.z);
}

bool M4::invert(M4 &out) const
{
    float inv[16];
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
    float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    if (det == 0.0f) return false;
    det = 1.0f / det;
    for (int i = 0; i < 16; ++i) out.m[i] = inv[i] * det;
    return true;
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
    if (s) while (*s) { h ^= (u8)*s++; h *= 16777619u; }
    return h;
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

void Arena::init(u32 bytes, const char *nm)
{
    base = (u8 *)plat_pages(bytes);
    if (!base) rv_fatal("out of memory for %s (%u bytes)", nm, bytes);
    size = bytes;
    used = peak = 0;
    name = nm;
}

void *Arena::alloc(u32 n)
{
    n = (n + 7u) & ~7u;
    if (used + n > size || used + n < used) rv_fatal("arena %s full: %u + %u > %u", name, used, n, size);
    u8 *p = base + used;
    used += n;
    if (used > peak) peak = used;
    rv_memset(p, 0, n);
    return p;
}

char *Arena::dupn(const char *s, int n)
{
    char *d = (char *)alloc((u32)n + 1);
    if (n) rv_memcpy(d, s, (u32)n);
    d[n] = 0;
    return d;
}

char *Arena::dup(const char *s) { return dupn(s ? s : "", rv_strlen(s)); }

char *Arena::fmt(const char *f, ...)
{
    char tmp[4096];
    va_list ap;
    va_start(ap, f);
    rv_vfmt(tmp, sizeof tmp, f, ap);
    va_end(ap);
    return dup(tmp);
}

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

const char *rv_strstr(const char *h, const char *n)
{
    int ln = rv_strlen(n);
    if (!ln) return h;
    for (; *h; ++h) if (*h == *n && !rv_strncmp(h, n, ln)) return h;
    return 0;
}

const char *rv_stristr(const char *h, const char *n)
{
    int ln = rv_strlen(n);
    if (!ln) return h;
    for (; *h; ++h) {
        int i = 0;
        while (i < ln && h[i] && rv_tolower(h[i]) == rv_tolower(n[i])) ++i;
        if (i == ln) return h;
    }
    return 0;
}

int rv_atoi(const char *s)
{
    int v = 0;
    bool neg = false;
    if (!s) return 0;
    while (rv_isspace(*s)) ++s;
    if (*s == '-') { neg = true; ++s; } else if (*s == '+') ++s;
    while (rv_isdigit(*s)) v = v * 10 + (*s++ - '0');
    return neg ? -v : v;
}

float rv_atof(const char *s)
{
    float v = 0, f = 0.1f;
    bool neg = false;
    if (!s) return 0;
    while (rv_isspace(*s)) ++s;
    if (*s == '-') { neg = true; ++s; } else if (*s == '+') ++s;
    while (rv_isdigit(*s)) v = v * 10.0f + (float)(*s++ - '0');
    if (*s == '.') {
        ++s;
        while (rv_isdigit(*s)) { v += f * (float)(*s++ - '0'); f *= 0.1f; }
    }
    return neg ? -v : v;
}

bool rv_starts(const char *s, const char *p) { return s && rv_strncmp(s, p, rv_strlen(p)) == 0; }

bool rv_word_in(const char *list, const char *word)
{
    int n = rv_strlen(word);
    if (!list || !n) return false;
    const char *p = list;
    while (*p) {
        while (*p && rv_isspace(*p)) ++p;
        if (!rv_strncmp(p, word, n) && (p[n] == 0 || rv_isspace(p[n]))) return true;
        while (*p && !rv_isspace(*p)) ++p;
    }
    return false;
}

int rv_word(const char *s, int n, char *out, int cap)
{
    int k = 0;
    if (cap) out[0] = 0;
    if (!s) return 0;
    while (*s) {
        while (*s && rv_isspace(*s)) ++s;
        if (!*s) break;
        if (n == 0) {
            while (*s && !rv_isspace(*s) && k < cap - 1) out[k++] = *s++;
            out[k] = 0;
            return 1;
        }
        while (*s && !rv_isspace(*s)) ++s;
        --n;
    }
    return 0;
}

int rv_nwords(const char *s)
{
    int n = 0;
    if (!s) return 0;
    while (*s) {
        while (*s && rv_isspace(*s)) ++s;
        if (!*s) break;
        ++n;
        while (*s && !rv_isspace(*s)) ++s;
    }
    return n;
}

static int fmt_put(char *buf, int cap, int at, int c)
{
    if (at < cap - 1) buf[at] = (char)c;
    return at + 1;
}

int rv_vfmt(char *buf, int cap, const char *fmt, va_list ap)
{
    int at = 0;
    char tmp[48];
    while (*fmt) {
        if (*fmt != '%') { at = fmt_put(buf, cap, at, *fmt++); continue; }
        ++fmt;
        int width = 0, prec = -1, n = 0;
        bool zero = false, left = false;
        const char *s = tmp;
        if (*fmt == '-') { left = true; ++fmt; }
        if (*fmt == '0') { zero = true; ++fmt; }
        while (rv_isdigit(*fmt)) width = width * 10 + (*fmt++ - '0');
        if (*fmt == '.') { ++fmt; prec = 0; while (rv_isdigit(*fmt)) prec = prec * 10 + (*fmt++ - '0'); }
        switch (*fmt) {
        case 'd': case 'i': {
            int v = va_arg(ap, int);
            u32 u = v < 0 ? (u32)(-v) : (u32)v;
            char rev[16];
            int k = 0;
            do { rev[k++] = (char)('0' + u % 10); u /= 10; } while (u);
            if (v < 0) tmp[n++] = '-';
            while (k) tmp[n++] = rev[--k];
            break; }
        case 'u': case 'x': {
            u32 u = va_arg(ap, u32), base = *fmt == 'x' ? 16u : 10u;
            char rev[16];
            int k = 0;
            do { rev[k++] = "0123456789abcdef"[u % base]; u /= base; } while (u);
            while (k) tmp[n++] = rev[--k];
            break; }
        case 'c': tmp[n++] = (char)va_arg(ap, int); break;
        case 's':
            s = va_arg(ap, const char *);
            if (!s) s = "(null)";
            n = rv_strlen(s);
            if (prec >= 0 && n > prec) n = prec;
            break;
        case 'f': {
            float v = (float)va_arg(ap, double);
            if (prec < 0) prec = 2;
            if (prec > 6) prec = 6;
            u32 scale = 1;
            for (int i = 0; i < prec; ++i) scale *= 10;
            if (v < 0) { tmp[n++] = '-'; v = -v; }
            v += 0.5f / (float)scale;
            if (v > 4.0e9f) v = 4.0e9f;
            u32 ip = (u32)v;
            float fr = v - (float)ip;
            char rev[16];
            int k = 0;
            do { rev[k++] = (char)('0' + ip % 10); ip /= 10; } while (ip);
            while (k) tmp[n++] = rev[--k];
            if (prec > 0) {
                tmp[n++] = '.';
                u32 k2 = (u32)(fr * (float)scale);
                for (int i = prec - 1; i >= 0; --i) { rev[i] = (char)('0' + k2 % 10); k2 /= 10; }
                for (int i = 0; i < prec; ++i) tmp[n++] = rev[i];
            }
            break; }
        case '%': tmp[n++] = '%'; break;
        default: tmp[n++] = '?'; break;
        }
        if (*fmt) ++fmt;
        if (!left) for (int i = n; i < width; ++i) at = fmt_put(buf, cap, at, zero ? '0' : ' ');
        for (int i = 0; i < n; ++i) at = fmt_put(buf, cap, at, s[i]);
        if (left) for (int i = n; i < width; ++i) at = fmt_put(buf, cap, at, ' ');
    }
    if (cap > 0) buf[at < cap ? at : cap - 1] = 0;
    return at;
}

int rv_fmt(char *buf, int cap, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = rv_vfmt(buf, cap, fmt, ap);
    va_end(ap);
    return n;
}

void Str::init(Arena *ar, int c)
{
    if (c < 16) c = 16;
    a = ar;
    cap = c;
    len = 0;
    s = (char *)ar->alloc((u32)c);
}

void Str::addn(const char *t, int n)
{
    if (n <= 0) return;
    if (len + n + 1 > cap) {
        int c = cap * 2;
        while (len + n + 1 > c) c *= 2;
        char *ns = (char *)a->alloc((u32)c);
        rv_memcpy(ns, s, (u32)len + 1);
        s = ns;
        cap = c;
    }
    rv_memcpy(s + len, t, (u32)n);
    len += n;
    s[len] = 0;
}

void Str::add(const char *t) { addn(t, rv_strlen(t)); }
void Str::addc(int c) { char ch = (char)c; addn(&ch, 1); }

void Str::addf(const char *fmt, ...)
{
    char tmp[2048];
    va_list ap;
    va_start(ap, fmt);
    rv_vfmt(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    add(tmp);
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

/* ---------------------------------------------------------------- seasons */

int g_season = SEASON_SUMMER;
float g_snow = 0.0f;

int season_of_seed(u32 seed)
{
    /* a salt of its own: nothing else is drawn from this hash */
    u32 k = rv_hash2(seed, 0x5ea50eu) % 5u;
    return k < 2 ? SEASON_AUTUMN : k == 2 ? SEASON_SUMMER : k == 3 ? SEASON_WINTER : SEASON_SPRING;
}

float season_snow(u32 seed, int season)
{
    if (season != SEASON_WINTER) return 0.0f;
    float u = rv_hashf(rv_hash2(seed, 0x5a0f1aeu));
    /* three winters in five the snow lies; otherwise a hard white frost */
    return u < 0.6f ? 0.7f + 0.5f * u : 0.28f + 0.3f * (u - 0.6f);
}

const char *season_name(int season)
{
    static const char *const N[SEASON_COUNT] = {"spring", "summer", "autumn", "winter"};
    return season >= 0 && season < SEASON_COUNT ? N[season] : "autumn";
}

u32 rv_hex(const char *s)
{
    u32 v = 0;
    for (int i = 0; s && i < 8 && s[i]; ++i) {
        int c = s[i];
        int d = c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= '0' && c <= '9' ? c - '0' : -1;
        if (d < 0) break;
        v = v * 16 + (u32)d;
    }
    return v;
}
