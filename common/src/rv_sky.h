/* Revenant Arisen: sky, sun and moon, weather, and the light they give.
 * GPL-3.0-or-later; see LICENSE.
 */
#ifndef RV_SKY_H
#define RV_SKY_H

#include "rv_base.h"
#include "rv_plat.h"
#include "rv_mesh.h"

enum Weather { WX_CLEAR, WX_OVERCAST, WX_MIST, WX_RAIN, WX_STORM, WX_COUNT };

struct Sky {
    float hour;            /* 0..24 */
    int day_of_year;
    int moon_phase;        /* 0 new .. 7 */
    int weather;
    float wetness;         /* 0..1 rain strength */
    float flash;           /* lightning, 0..1, decays */
    float doom;            /* 0..1: how near the catastrophe is; reddens and darkens */
    int doom_sky;          /* an effect tag from doom.txt, 0 none */
    float fog_scale;       /* from the quality setting */
    bool underground;
    float indoor;          /* 0..1, dims the sky's share when inside */
    /* worked out by update() */
    float zenith[3], horizon[3];
    V3 sun_dir, moon_dir;
    float sun_up, moon_up; /* 0..1 how high */
    float darkness;        /* 0 day .. 1 deepest night */
    RvLights L;
    u32 seed;

    void update(float dt, u32 seed);
    void draw(MB &b, V3 cam);
    const char *hour_words(char *buf, int cap) const;
};

#endif
