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

    /* showers come and go, some minutes apiece (the clock keeps the
     * player's time) */
    if (showers) {
        float w = rv_sin(hour * 41.0f + (float)(seed % 97u)) + 0.6f * rv_sin(hour * 17.0f + (float)(seed % 13u));
        weather = w > 0.35f ? WX_RAIN : WX_OVERCAST;
    }
    /* the sun crosses the sky between sunrise and sunset, and the night
     * side of its circle between sunset and sunrise */
    float sr = sunrise(), ss = sunset(), t;
    if (hour >= sr && hour <= ss) t = (hour - sr) / (ss - sr) * RV_PI;
    else t = RV_PI + (hour < sr ? hour + 24.0f - ss : hour - ss) / (24.0f - (ss - sr)) * RV_PI;
    sun_dir = norm(v3(rv_cos(t), rv_sin(t) * (sun_peak > 0 ? sun_peak : 0.85f), sun_south > 0 ? sun_south : 0.42f));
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
    if (sun_peak > 0) {
        /* a pale cold winter sky, a mellow autumn one */
        static const float win_z[3] = {0.40f, 0.48f, 0.60f}, win_h[3] = {0.76f, 0.79f, 0.84f};
        static const float aut_h[3] = {0.78f, 0.72f, 0.62f};
        if (season == SEASON_WINTER) { mix3(zenith, zenith, win_z, daylight * 0.45f); mix3(horizon, horizon, win_h, daylight * 0.45f); }
        else if (season == SEASON_AUTUMN) mix3(horizon, horizon, aut_h, daylight * 0.25f);
    }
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
        if (doom_sky == 11 || doom_sky == 12) set3(tint, 0.55f, 0.60f, 0.68f);     /* blizzard, frost: white */
        if (doom_sky == 13) set3(tint, 0.16f, 0.18f, 0.20f);                        /* gale: slate */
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

/* the two axes across the sky at dir: u level, w up */
static void sky_axes(V3 dir, V3 *u, V3 *w)
{
    *u = norm(cross(dir, v3(0, 1, 0.001f)));
    *w = norm(cross(*u, dir));
}

/* a round disc facing the eye, or (r0 > 0) a ring from r0 to r1 whose colour
 * runs from k0 at the inner edge to k1 at the outer */
static void sky_ring(MB &b, V3 c, V3 dir, float r0, float r1, Col k0, Col k1, int segs)
{
    V3 u, w;
    sky_axes(dir, &u, &w);
    if (r0 <= 0) {
        b.reserve(segs + 1, segs * 6);
        int i = b.vert(c, -dir, k0);
        for (int s = 0; s < segs; ++s) {
            float a = RV_TAU * (float)s / (float)segs;
            b.vert(c + u * (rv_cos(a) * r1) + w * (rv_sin(a) * r1), -dir, k1);
        }
        for (int s = 0; s < segs; ++s) {
            int p = i + 1 + s, q = i + 1 + (s + 1) % segs;
            b.tri(i, p, q);
            b.tri(i, q, p);
        }
        return;
    }
    b.reserve(segs * 2, segs * 12);
    int i = b.nv;
    for (int s = 0; s < segs; ++s) {
        float a = RV_TAU * (float)s / (float)segs;
        V3 d = u * rv_cos(a) + w * rv_sin(a);
        b.vert(c + d * r0, -dir, k0);
        b.vert(c + d * r1, -dir, k1);
    }
    for (int s = 0; s < segs; ++s) {
        int p = i + s * 2, q = i + ((s + 1) % segs) * 2;
        b.tri(p, p + 1, q + 1); b.tri(p, q + 1, q);
        b.tri(p, q + 1, p + 1); b.tri(p, q, q + 1);
    }
}

/* The lit part of the moon: between the limb on the side toward lit (a
 * unit vector across the sky) and the terminator, a half ellipse whose
 * width runs from the lit limb (term 1, nothing lit) through the middle
 * (term 0, a half moon) to the far limb (term -1, the full moon). */
static void moon_lit(MB &b, V3 c, V3 dir, V3 lit, float r, float term, Col k, int segs)
{
    V3 up = norm(cross(dir, lit));
    b.reserve((segs + 1) * 2, segs * 12);
    int i = b.nv;
    for (int s = 0; s <= segs; ++s) {
        float a = -RV_PI * 0.5f + RV_PI * (float)s / (float)segs;
        float x = rv_cos(a) * r, y = rv_sin(a) * r;
        b.vert(c + lit * x + up * y, -dir, k);
        b.vert(c + lit * (x * term) + up * y, -dir, k);
    }
    for (int s = 0; s < segs; ++s) {
        int p = i + s * 2;
        b.tri(p, p + 1, p + 3); b.tri(p, p + 3, p + 2);
        b.tri(p, p + 3, p + 1); b.tri(p, p + 2, p + 3);
    }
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
        /* a round disc, with a soft glow about it that dies away */
        float k = weather == WX_OVERCAST ? 0.35f : weather == WX_MIST ? 0.5f : 1.0f;
        V3 c = cam + sun_dir * (R * 0.9f);
        Col disc = col(1.0f * k, 0.92f * k, 0.75f * k, sun_up);
        sky_ring(b, c, sun_dir, 22.0f, 54.0f, col(disc.r, disc.g, disc.b, 0.30f * sun_up), col(disc.r, disc.g, disc.b, 0.0f), 24);
        sky_ring(b, c, sun_dir, 0, 22.0f, disc, disc, 24);
    }
    if (moon_up > 0 && darkness > 0.3f && weather < WX_RAIN) {
        /* a round moon: the dark of it just seen, and the lit part, a
         * crescent to a full disc, turned toward the sun */
        float ph = 1.0f - rv_fabs((float)moon_phase - 4.0f) / 4.0f;
        float k = (0.35f + 0.65f * ph) * (weather == WX_OVERCAST ? 0.4f : 1.0f);
        V3 c = cam + moon_dir * (R * 0.9f);
        const float MR = 17.0f;
        sky_ring(b, c, moon_dir, 0, MR, col(0.42f, 0.47f, 0.58f, 0.16f * moon_up), col(0.42f, 0.47f, 0.58f, 0.16f * moon_up), 24);
        Col lit = col(0.85f * k, 0.88f * k, 0.95f * k, moon_up);
        if (ph >= 0.97f) {
            sky_ring(b, c, moon_dir, 0, MR, lit, lit, 24);
        } else if (ph > 0.03f) {
            V3 u, w;
            sky_axes(moon_dir, &u, &w);
            V3 toward = sun_dir - moon_dir * dot(sun_dir, moon_dir);
            if (len(toward) < 0.05f) toward = u * ((float)moon_phase < 4 ? 1.0f : -1.0f);
            moon_lit(b, c + moon_dir * -2.0f, moon_dir, norm(toward), MR, 1.0f - 2.0f * ph, lit, 12);
        }
    }
}

void Sky::set_season(int s, float snow, int roll)
{
    /* sunrise and sunset: about 6 and 19.30 in spring, 4.30 and 21.30 in
     * summer, 7 and 17.30 in autumn, 8 and 16 in winter; the noon sun
     * high in summer and low in the south in winter */
    static const float RISE[SEASON_COUNT] = { 6.0f, 4.5f, 7.0f, 8.0f };
    static const float SET[SEASON_COUNT] = { 19.5f, 21.5f, 17.5f, 16.0f };
    static const float PEAK[SEASON_COUNT] = { 0.8f, 0.95f, 0.7f, 0.5f };
    static const float SOUTH[SEASON_COUNT] = { 0.42f, 0.32f, 0.5f, 0.7f };
    season = rv_clamp(s, 0, SEASON_COUNT - 1);
    rise = RISE[season];
    set = SET[season];
    sun_peak = PEAK[season];
    sun_south = SOUTH[season];
    snowing = season == SEASON_WINTER;
    thunder = showers = false;
    (void)snow;
    int r = rv_clamp(roll, 0, 9);
    switch (season) {
    case SEASON_SPRING:   /* bright, with showers */
        weather = r < 4 ? WX_CLEAR : r < 6 ? WX_OVERCAST : r < 7 ? WX_MIST : WX_RAIN;
        showers = weather == WX_RAIN;
        break;
    case SEASON_SUMMER:   /* mostly fair; now and then thundery */
        weather = r < 6 ? WX_CLEAR : r < 8 ? WX_OVERCAST : r < 9 ? WX_MIST : WX_RAIN;
        showers = thunder = weather == WX_RAIN;
        break;
    case SEASON_AUTUMN:   /* rain, fog and gales */
        weather = r < 2 ? WX_CLEAR : r < 4 ? WX_OVERCAST : r < 6 ? WX_MIST : r < 8 ? WX_RAIN : WX_STORM;
        break;
    default:              /* winter: hard bright frost, grey skies, snow, now and then a blizzard */
        weather = r < 3 ? WX_CLEAR : r < 5 ? WX_OVERCAST : r < 6 ? WX_MIST : r < 9 ? WX_RAIN : WX_STORM;
        break;
    }
}

bool Sky::night_at(float h) const
{
    float dark = rv_min(sunset() + 2.0f, 23.5f);
    return h >= dark || h < sunrise() - 0.5f;
}

bool Sky::dusk_at(float h) const
{
    float sr = sunrise(), ss = sunset();
    return (h >= ss - 0.5f && h < rv_min(ss + 2.0f, 23.5f)) || (h >= sr - 0.5f && h < sr + 1.0f);
}

void Sky::doom_weather(int stage)
{
    if (stage < 2) return;
    switch (doom_sky) {
    case 1:     /* a storm: thunder with it in summer */
    case 13:    /* a gale */
        showers = false;
        if (weather < WX_STORM) weather = stage == 2 ? WX_RAIN : WX_STORM;
        if (doom_sky == 1 && season == SEASON_SUMMER) thunder = true;
        break;
    case 11:    /* a blizzard */
        showers = false;
        snowing = true;
        if (weather < WX_STORM) weather = stage == 2 ? WX_RAIN : WX_STORM;
        break;
    case 12:    /* the great frost: a freezing fog */
        showers = false;
        if (weather != WX_MIST && weather < WX_RAIN) weather = WX_MIST;
        break;
    default: break;
    }
}

void Sky::draw_fall(MB &b, V3 cam, float t, int detail)
{
    if (underground || !falling()) return;
    bool storm = weather == WX_STORM;
    int n = snowing ? (storm ? 420 : 260) : (storm ? 300 : 180);
    if (detail <= 0) n /= 3;
    else if (detail == 1) n = n * 2 / 3;
    const float S = 26.0f, H = 14.0f;      /* the box about the camera they fall in */
    float lite = rv_clampf(1.0f - darkness * 0.7f, 0.3f, 1.0f) + flash * 0.5f;
    V3 wind = storm ? v3(2.6f, 0, 1.1f) : v3(0.5f, 0, 0.2f);
    b.reserve(n * 4, n * 6);
    for (int i = 0; i < n; ++i) {
        u32 h = rv_hash2(seed + 77u, (u32)i);
        float hx = rv_hashf(h), hz = rv_hashf(rv_hash32(h)), hy = rv_hashf(rv_hash32(h + 1u));
        float sp = snowing ? 0.9f + 0.5f * hx : 9.0f + 3.0f * hz;
        float y = hy * H - t * sp;
        y -= rv_floor(y / H) * H;                       /* 0..H, falling and coming round */
        float fall = H - y;                             /* how far it has come: the wind carries it */
        float px = hx * S + wind.x * fall / sp, pz = hz * S + wind.z * fall / sp;
        if (snowing) {
            px += 0.35f * rv_sin(t * 1.3f + (float)i);
            pz += 0.35f * rv_cos(t * 1.1f + (float)i * 1.7f);
        }
        px -= cam.x; pz -= cam.z;
        px -= rv_floor(px / S) * S; pz -= rv_floor(pz / S) * S;
        V3 p = v3(cam.x + px - S * 0.5f, cam.y + y - H * 0.45f, cam.z + pz - S * 0.5f);
        V3 to = p - cam;
        float d2 = to.x * to.x + to.y * to.y + to.z * to.z;
        if (d2 < (snowing ? 7.0f : 4.0f)) continue;      /* none in the eye: they would be great blots */
        V3 fwd = to * (1.0f / rv_sqrt(d2));
        V3 side = norm(cross(fwd, v3(0, 1, 0.001f)));
        if (snowing) {
            /* a flake: a little diamond turned to the eye */
            float r = 0.045f + 0.03f * hz;
            V3 up = norm(cross(side, fwd));
            Col k = col(0.92f * lite, 0.94f * lite, 0.98f * lite, 0.85f);
            int v = b.vert(p + up * r, -fwd, k);
            b.vert(p + side * r, -fwd, k);
            b.vert(p - up * r, -fwd, k);
            b.vert(p - side * r, -fwd, k);
            b.tri(v, v + 1, v + 2);
            b.tri(v, v + 2, v + 3);
        } else {
            /* a streak along its fall */
            V3 dir = norm(v3(wind.x, -sp, wind.z));
            float len = 0.45f, w = 0.012f;
            Col k = col(0.70f * lite, 0.74f * lite, 0.80f * lite, 0.32f), k2 = col(0.70f * lite, 0.74f * lite, 0.80f * lite, 0.0f);
            int v = b.vert(p - side * w, -fwd, k);
            b.vert(p + side * w, -fwd, k);
            b.vert(p + side * w - dir * len, -fwd, k2);
            b.vert(p - side * w - dir * len, -fwd, k2);
            b.tri(v, v + 1, v + 2);
            b.tri(v, v + 2, v + 3);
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
