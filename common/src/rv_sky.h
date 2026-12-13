/* Revenant Risen: sky, sun and moon, weather, and the light they give.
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
    /* the season, from set_season: 0 for rise and set means 6 and 18 */
    int season;            /* SEASON_SPRING.. */
    float rise, set;       /* hours of sunrise and sunset */
    float sun_peak;        /* how high the sun climbs at noon, 0..1; 0 means 0.85 */
    float sun_south;       /* how far south it stands; 0 means 0.42 */
    bool showers;          /* rain that comes and goes */
    bool snowing;          /* what falls is snow, not rain */
    bool thunder;          /* lightning now and then, whatever the weather */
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

    /* the season's days and weather: short days and snow in winter, long
     * and clear in summer, showers in spring, rain, fog and gales in
     * autumn. roll (0..9) picks the weather, as the game draws it; snow is
     * the island's snow (0 none .. 1 deep) */
    void set_season(int season, float snow, int roll);
    float sunrise() const { return rise > 0 ? rise : 6.0f; }
    float sunset() const { return set > 0 ? set : 18.0f; }
    bool night_at(float h) const;              /* dark: from two hours after sunset to half an hour before sunrise */
    bool dusk_at(float h) const;               /* the twilights about sunrise and sunset */
    bool falling() const { return weather == WX_RAIN || weather == WX_STORM; }
    bool lightning() const { return thunder || (weather == WX_STORM && !snowing); }
    /* the doom's weather closing in, at warning stage (1..3), for its sky
     * tag: a storm, a blizzard, a gale */
    void doom_weather(int stage);
    /* rain or snow falling about the camera, t the time in seconds; detail
     * 0..3 sets how much */
    void draw_fall(MB &b, V3 cam, float t, int detail);
};

#endif
