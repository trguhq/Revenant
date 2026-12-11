/* Revenant: base types, deterministic maths, random numbers, strings, memory.
 * Portable C89. The same code builds for WebAssembly (freestanding, no libc)
 * and for Solaris/XGL, so nothing here calls the C library: every function a
 * world is generated from is our own, and a seed makes the same world on
 * every machine.
 * GPL-3.0-or-later; see LICENSE.
 */
#ifndef RV_BASE_H
#define RV_BASE_H

#include <stdarg.h>

typedef unsigned int u32;   /* 32 bits on every target: SPARC, wasm32, x86-64 */
typedef int s32;
typedef unsigned short u16;
typedef short s16;
typedef unsigned char u8;
typedef signed char s8;

#ifndef NULL
#define NULL ((void *)0)
#endif

#define RV_PI 3.14159265358979f
#define RV_TAU 6.28318530717959f
#define RV_DEG (RV_PI / 180.0f)

#define RV_MIN(a, b) ((a) < (b) ? (a) : (b))
#define RV_MAX(a, b) ((a) > (b) ? (a) : (b))
#define RV_CLAMP(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))
#define RV_COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

/* ---- maths (own implementations, identical on every target) ---- */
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
float rv_fabs(float x);
float rv_fmod(float x, float y);
float rv_lerp(float a, float b, float t);
float rv_smooth(float t);           /* smoothstep of t in 0..1 */
float rv_clampf(float v, float lo, float hi);
float rv_wrap_angle(float a);       /* to -pi..pi */
int rv_iabs(int x);

typedef struct { float x, y, z; } V3;
V3 v3(float x, float y, float z);
V3 v3_add(V3 a, V3 b);
V3 v3_sub(V3 a, V3 b);
V3 v3_scale(V3 a, float s);
V3 v3_lerp(V3 a, V3 b, float t);
float v3_dot(V3 a, V3 b);
V3 v3_cross(V3 a, V3 b);
float v3_len(V3 a);
float v3_dist(V3 a, V3 b);
float v3_dist2d(V3 a, V3 b);        /* distance in the ground plane (x, z) */
V3 v3_norm(V3 a);
V3 v3_rot_y(V3 a, float ang);

/* 4x4 matrices, column major as OpenGL keeps them: m[col * 4 + row] */
void m4_identity(float *m);
void m4_mul(float *out, const float *a, const float *b);
void m4_perspective(float *m, float fovy, float aspect, float znear, float zfar);
void m4_ortho(float *m, float l, float r, float b, float t, float n, float f);
void m4_lookat(float *m, V3 eye, V3 at, V3 up);
void m4_translate(float *m, float x, float y, float z);
void m4_scale(float *m, float x, float y, float z);
void m4_rot_x(float *m, float a);
void m4_rot_y(float *m, float a);
void m4_rot_z(float *m, float a);
V3 m4_point(const float *m, V3 p);
V3 m4_dir(const float *m, V3 p);
int m4_invert(float *out, const float *m);
void m4_copy(float *dst, const float *src);

/* ---- random numbers ---- */
typedef struct { u32 s; } RvRng;
u32 rv_hash32(u32 x);
u32 rv_hash2(u32 a, u32 b);
u32 rv_hash3(u32 a, u32 b, u32 c);
u32 rv_hash_str(const char *s);
void rv_rng_seed(RvRng *r, u32 seed);
u32 rv_rand(RvRng *r);
int rv_randi(RvRng *r, int n);                 /* 0 .. n-1 */
int rv_rand_range(RvRng *r, int lo, int hi);   /* lo .. hi inclusive */
float rv_randf(RvRng *r);                      /* 0 .. 1 */
float rv_randf_range(RvRng *r, float lo, float hi);
int rv_chance(RvRng *r, float p);
void rv_shuffle(RvRng *r, int *a, int n);
float rv_hashf(u32 h);                         /* 0 .. 1 from a hash */

/* ---- memory ---- */
typedef struct {
    u8 *base;
    u32 size, used, peak;
    const char *name;
} RvArena;

void rv_arena_init(RvArena *a, u32 size, const char *name);
void *rv_alloc(RvArena *a, u32 n);             /* zeroed, 8-byte aligned */
void rv_arena_reset(RvArena *a);
u32 rv_arena_mark(RvArena *a);
void rv_arena_release(RvArena *a, u32 mark);

extern RvArena g_perm;    /* lives for the whole run: database, fonts */
extern RvArena g_world;   /* one generated world; reset for a new game */
extern RvArena g_frame;   /* scratch for one frame */

void rv_memset(void *p, int c, u32 n);
void rv_memcpy(void *d, const void *s, u32 n);
void rv_memmove(void *d, const void *s, u32 n);

/* ---- strings ---- */
int rv_strlen(const char *s);
int rv_strcmp(const char *a, const char *b);
int rv_strncmp(const char *a, const char *b, int n);
int rv_stricmp(const char *a, const char *b);
void rv_strcpy(char *d, const char *s, int cap);
void rv_strcat(char *d, const char *s, int cap);
char *rv_strdup(RvArena *a, const char *s);
char *rv_strndup(RvArena *a, const char *s, int n);
const char *rv_strstr(const char *h, const char *n);
int rv_isspace(int c);
int rv_isdigit(int c);
int rv_isalpha(int c);
int rv_toupper(int c);
int rv_tolower(int c);
int rv_atoi(const char *s);
float rv_atof(const char *s);
int rv_fmt(char *buf, int cap, const char *fmt, ...);
int rv_vfmt(char *buf, int cap, const char *fmt, va_list ap);
char *rv_afmt(RvArena *a, const char *fmt, ...);
int rv_starts(const char *s, const char *prefix);
int rv_word_in(const char *list, const char *word);   /* word in a space-separated list */

/* a growable text buffer in an arena (grows by copying) */
typedef struct { char *s; int len, cap; RvArena *a; } RvStr;
void rv_str_init(RvStr *b, RvArena *a, int cap);
void rv_str_add(RvStr *b, const char *s);
void rv_str_addn(RvStr *b, const char *s, int n);
void rv_str_addc(RvStr *b, int c);
void rv_str_addf(RvStr *b, const char *fmt, ...);

void rv_log(const char *fmt, ...);
void rv_fatal(const char *fmt, ...);

#endif
