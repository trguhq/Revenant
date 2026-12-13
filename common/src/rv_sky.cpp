/* Revenant Risen: sky, sun and moon, weather, and the light they give.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_sky.h"

static void mix3(float *o, const float *a, const float *b, float t)
{
    o[0] = rv_lerp(a[0], b[0], t);
    o[1] = rv_lerp(a[1], b[1], t);
    o[2] = rv_lerp(a[2], b[2], t);
}

static void set3(float *o, float r, float g, float b) { o[0] = r; o[1] = g; o[2] = b; }
static void scale3(float *o, float s) { o[0] *= s; o[1] *= s; o[2] *= s; }

void Sky::update(float dt, u32 sd)
{
    seed = sd;
    if (flash > 0) flash -= dt * 3.0f;
    if (flash < 0) flash = 0;

    float t = (hour - 6.0f) / 12.0f * RV_PI;
    sun_dir = norm(v3(rv_cos(t), rv_sin(t) * 0.85f, 0.42f));
    float tm = t + RV_PI + (float)(moon_phase - 4) * 0.35f;
    moon_dir = norm(v3(rv_cos(tm), rv_sin(tm) * 0.75f, 0.30f));
    float daylight = rv_smooth((sun_dir.y + 0.10f) / 0.32f);
    darkness = 1.0f - daylight;
    sun_up = rv_clampf(sun_dir.y * 4.0f + 0.2f, 0, 1);
    moon_up = rv_clampf(moon_dir.y * 4.0f + 0.2f, 0, 1);
    float twilight = rv_exp(-(sun_dir.y / 0.13f) * (sun_dir.y / 0.13f));
    float moonlight = moon_up * (0.35f + 0.65f * (1.0f - rv_fabs((float)moon_phase - 4.0f) / 4.0f));

    static const float night_z[3] = {0.020f, 0.030f, 0.070f}, night_h[3] = {0.070f, 0.085f, 0.130f};
    static const float day_z[3] = {0.30f, 0.43f, 0.62f}, day_h[3] = {0.70f, 0.74f, 0.76f};
    static const float dusk_h[3] = {0.78f, 0.45f, 0.30f}, dusk_z[3] = {0.25f, 0.24f, 0.38f};
    mix3(zenith, night_z, day_z, daylight);
    mix3(horizon, night_h, day_h, daylight);
    mix3(zenith, zenith, dusk_z, twilight * 0.6f);
    mix3(horizon, horizon, dusk_h, twilight * 0.75f);

    float grey = 0, dim = 1, far = 700.0f;
    switch (weather) {
    case WX_OVERCAST: grey = 0.65f; dim = 0.78f; far = 480.0f; break;
    case WX_MIST: grey = 0.8f; dim = 0.85f; far = 150.0f; break;
    case WX_RAIN: grey = 0.85f; dim = 0.62f; far = 260.0f; break;
    case WX_STORM: grey = 0.9f; dim = 0.45f; far = 210.0f; break;
    default: break;
    }
    {
        float lz = (zenith[0] + zenith[1] + zenith[2]) / 3.0f, lh = (horizon[0] + horizon[1] + horizon[2]) / 3.0f;
        float gz[3] = {lz, lz * 1.02f, lz * 1.08f}, gh[3] = {lh, lh * 1.01f, lh * 1.04f};
        mix3(zenith, zenith, gz, grey);
        mix3(horizon, horizon, gh, grey);
        scale3(zenith, dim);
        scale3(horizon, dim);
    }
    if (doom > 0.0f) {
        float d = rv_smooth(doom);
        float tint[3] = {0.35f, 0.08f, 0.05f};
        if (doom_sky == 3 || doom_sky == 5) set3(tint, 0.25f, 0.28f, 0.22f);      /* fog, plague: sickly */
        if (doom_sky == 2) set3(tint, 0.08f, 0.12f, 0.18f);                         /* flood */
        mix3(zenith, zenith, tint, d * 0.6f);
        mix3(horizon, horizon, tint, d * 0.5f);
        far *= 1.0f - d * 0.4f;
    }

    RvLights &l = L;
    rv_memset(&l, 0, sizeof l);
    /* ambient from the sky and from the ground */
    for (int i = 0; i < 3; ++i) {
        l.sky[i] = (zenith[i] * 0.55f + horizon[i] * 0.45f) * 0.85f;
        l.ground[i] = l.sky[i] * 0.42f;
    }
    l.sky[0] += 0.055f; l.sky[1] += 0.065f; l.sky[2] += 0.10f;    /* the eye adapts: nights are not black */
    l.sky[0] += moonlight * 0.04f; l.sky[1] += moonlight * 0.05f; l.sky[2] += moonlight * 0.08f;
    l.ground[0] += 0.03f; l.ground[1] += 0.03f; l.ground[2] += 0.04f;
    if (daylight > 0.15f) {
        float k = rv_smooth((daylight - 0.15f) / 0.5f) * (weather >= WX_OVERCAST ? 0.45f : 0.95f) * dim;
        set3(l.sun, rv_lerp(1.0f, 1.0f, twilight) * k, rv_lerp(0.94f, 0.62f, twilight) * k, rv_lerp(0.82f, 0.42f, twilight) * k);
        l.sun_dir[0] = sun_dir.x; l.sun_dir[1] = rv_max(sun_dir.y, 0.05f); l.sun_dir[2] = sun_dir.z;
    } else {
        float k = moonlight * 0.30f * (weather >= WX_RAIN ? 0.4f : 1.0f);
        set3(l.sun, 0.62f * k, 0.72f * k, 1.0f * k);
        l.sun_dir[0] = moon_dir.x; l.sun_dir[1] = rv_max(moon_dir.y, 0.1f); l.sun_dir[2] = moon_dir.z;
    }
    {
        V3 sdn = norm(v3(l.sun_dir[0], l.sun_dir[1], l.sun_dir[2]));
        l.sun_dir[0] = sdn.x; l.sun_dir[1] = sdn.y; l.sun_dir[2] = sdn.z;
    }
    if (flash > 0) {
        for (int i = 0; i < 3; ++i) { l.sky[i] += flash * 0.8f; l.sun[i] += flash * 0.4f; }
    }
    for (int i = 0; i < 3; ++i) l.fog[i] = horizon[i];
    l.fog_near = 15.0f;
    l.fog_far = far * (fog_scale > 0 ? fog_scale : 1.0f) * (0.75f + 0.25f * daylight);
    if (underground) {
        set3(l.sky, 0.05f, 0.05f, 0.06f);
        set3(l.ground, 0.03f, 0.03f, 0.03f);
        set3(l.sun, 0, 0, 0);
        set3(l.fog, 0.01f, 0.01f, 0.012f);
        l.fog_near = 4.0f;
        l.fog_far = 38.0f;
    }
}

static void star_quad(MB &b, V3 c, V3 dir, float size, Col k)
{
    V3 u = norm(cross(dir, v3(0, 1, 0.001f)));
    V3 w = norm(cross(u, dir));
    V3 p0 = c - u * size - w * size, p1 = c + u * size - w * size, p2 = c + u * size + w * size, p3 = c - u * size + w * size;
    b.reserve(4, 6);
    int i = b.vert(p0, -dir, k);
    b.vert(p1, -dir, k);
    b.vert(p2, -dir, k);
    b.vert(p3, -dir, k);
    b.tri(i, i + 2, i + 1);
    b.tri(i, i + 3, i + 2);
    b.tri(i, i + 1, i + 2);
    b.tri(i, i + 2, i + 3);
}

void Sky::draw(MB &b, V3 cam)
{
    if (underground) return;
    const int segs = 20, rings = 9;
    const float R = 800.0f;
    b.reserve((segs + 1) * (rings + 1), segs * rings * 6);
    int base = b.nv;
    V3 sd = darkness < 0.6f ? sun_dir : moon_dir;
    for (int r = 0; r <= rings; ++r) {
        float el = -0.25f + 1.25f * (float)r / (float)rings;     /* below the horizon to the top */
        float ang = el * RV_PI * 0.5f;
        float ce = rv_cos(ang), se = rv_sin(ang);
        for (int s = 0; s <= segs; ++s) {
            float az = RV_TAU * (float)s / (float)segs;
            V3 d = v3(rv_cos(az) * ce, se, rv_sin(az) * ce);
            float t = el <= 0 ? 0.0f : rv_pow(el, 0.55f);
            Col c = col(rv_lerp(horizon[0], zenith[0], t), rv_lerp(horizon[1], zenith[1], t), rv_lerp(horizon[2], zenith[2], t));
            float glow = rv_max(0.0f, dot(d, sd));
            glow = glow * glow;
            glow = glow * glow * glow;
            float gk = (darkness < 0.6f ? 0.35f * (1.0f - darkness) : 0.08f) * (weather >= WX_RAIN ? 0.3f : 1.0f);
            c.r += glow * gk; c.g += glow * gk * 0.85f; c.b += glow * gk * 0.6f;
            if (flash > 0) { c.r += flash * 0.5f; c.g += flash * 0.5f; c.b += flash * 0.6f; }
            b.vert(cam + d * R, -d, colscale(c, 1.0f));
        }
    }
    for (int r = 0; r < rings; ++r)
        for (int s = 0; s < segs; ++s) {
            int k = base + r * (segs + 1) + s;
            b.tri(k, k + segs + 1, k + 1);
            b.tri(k + 1, k + segs + 1, k + segs + 2);
        }
    /* stars */
    if (darkness > 0.55f && weather <= WX_OVERCAST) {
        float a = rv_smooth((darkness - 0.55f) / 0.3f) * (weather == WX_OVERCAST ? 0.25f : 1.0f);
        for (int i = 0; i < 260; ++i) {
            u32 h = rv_hash2(seed, (u32)i * 7919u);
            float az = rv_hashf(h) * RV_TAU, el = rv_hashf(rv_hash32(h)) * 1.4f + 0.05f;
            V3 d = v3(rv_cos(az) * rv_cos(el), rv_sin(el), rv_sin(az) * rv_cos(el));
            float br = 0.4f + 0.6f * rv_hashf(rv_hash32(h + 1u));
            /* points of light: two or three pixels across at most */
            star_quad(b, cam + d * (R * 0.95f), d, 0.6f + br * 0.6f, col(br, br, br * 1.1f, a));
        }
    }
    /* sun and moon */
    if (sun_up > 0 && weather < WX_RAIN) {
        float k = weather == WX_OVERCAST ? 0.35f : weather == WX_MIST ? 0.5f : 1.0f;
        star_quad(b, cam + sun_dir * (R * 0.9f), sun_dir, 26.0f, col(1.0f * k, 0.92f * k, 0.75f * k, sun_up));
    }
    if (moon_up > 0 && darkness > 0.3f && weather < WX_RAIN) {
        float ph = 1.0f - rv_fabs((float)moon_phase - 4.0f) / 4.0f;
        float k = (0.35f + 0.65f * ph) * (weather == WX_OVERCAST ? 0.4f : 1.0f);
        star_quad(b, cam + moon_dir * (R * 0.9f), moon_dir, 18.0f, col(0.85f * k, 0.88f * k, 0.95f * k, moon_up));
        if (ph < 0.95f) {   /* the shadow side: a darker disc over part of it */
            V3 u = norm(cross(moon_dir, v3(0, 1, 0.001f)));
            float off = (1.0f - ph) * 22.0f * ((float)moon_phase < 4 ? 1.0f : -1.0f);
            star_quad(b, cam + moon_dir * (R * 0.89f) + u * off, moon_dir, 18.5f, col(zenith[0], zenith[1], zenith[2], 1.0f));
        }
    }
}

const char *Sky::hour_words(char *buf, int cap) const
{
    static const char *names[12] = {"twelve", "one", "two", "three", "four", "five", "six",
                                    "seven", "eight", "nine", "ten", "eleven"};
    int mins = (int)(hour * 60.0f + 0.5f) % (24 * 60);
    int h = mins / 60, m = mins % 60;
    int r = ((m + 7) / 15) * 15;
    int hh = h, next = (h + 1) % 24;
    const char *hn = (hh % 12 == 0) ? (hh == 0 ? "midnight" : "noon") : names[hh % 12];
    const char *nn = (next % 12 == 0) ? (next == 0 ? "midnight" : "noon") : names[next % 12];
    if (r == 0 || r == 60) {
        const char *w = r == 0 ? hn : nn;
        if (m == 0) rv_fmt(buf, cap, (w[0] == 'm' || w[0] == 'n') ? "%s" : "%s o'clock", w);
        else if (m < 8) rv_fmt(buf, cap, "a little after %s", w);
        else rv_fmt(buf, cap, "nearly %s", w);
    } else if (r == 15) rv_fmt(buf, cap, "a quarter past %s", hn);
    else if (r == 30) rv_fmt(buf, cap, "half past %s", hn);
    else rv_fmt(buf, cap, "a quarter to %s", nn);
    return buf;
}
