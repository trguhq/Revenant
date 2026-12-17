/* Revenant Risen: the generated world: the island's places and buildings,
 * the underground areas, what blocks the way, and what can be clicked.
 * GPL-3.0-or-later; see LICENSE.
 */
#ifndef RV_WORLD_H
#define RV_WORLD_H

#include "rv_terrain.h"
#include "rv_props.h"
#include "rv_data.h"
#include "rv_sky.h"

enum { AREA_ISLAND = 0, MAX_AREAS = 10, MAX_PLACES = 48, MAX_BUILDINGS = 64, MAX_DOORS = 96,
       MAX_HOTSPOTS = 1200, MAX_COLLIDERS = 12000, MAX_FLOORS = 320, MAX_LIGHTS = 160, MAX_WAYS = 192,
       MAX_MIRRORS = 24, MIRROR_PTS = 12 };

enum { COL_BOX, COL_CIRCLE };

struct Collider {
    float x, z;            /* centre */
    float hx, hz;          /* half sizes along the box's own axes; a circle's radius is hx */
    float c, s;            /* cos and sin of the box's turn */
    float y0, y1;          /* what heights it blocks */
    u8 kind, area;
    short door;            /* the door this is the leaf of, or -1 */
    bool off;
    bool wall;             /* one of a building's outer walls */
};

/* a flat walkable surface above the ground: a floor, a pier, a bridge */
struct Floor {
    float x, z, hx, hz, c, s;
    float y;
    u8 area;
    short building;        /* -1 if outdoors (a pier) */
    short section;
};

enum HsKind {
    HS_NONE, HS_ITEM, HS_CONTAINER, HS_SPOT, HS_DOOR, HS_MECH, HS_WATER, HS_GRAVE, HS_SIGN,
    HS_ALTAR, HS_FIRE, HS_BOAT, HS_BLOCK, HS_FEATURE, HS_STAIRS, HS_COUNT
};

/* what keeps a hotspot shut */
enum Lock {
    LK_NONE, LK_KEY, LK_CODE, LK_FORCE, LK_DIG, LK_REACH, LK_CUT, LK_BURN, LK_FILL, LK_FISH,
    LK_DARK, LK_SEQ, LK_RIDDLE, LK_GHOST, LK_SUMMON, LK_NPC, LK_STORY, LK_COUNT
};

enum {
    HF_OPEN = 1, HF_SEARCHED = 2, HF_SOLVED = 4, HF_HIDDEN = 8, HF_LOOKED = 16, HF_USED = 32,
    HF_LIT = 64, HF_BROKEN = 128, HF_TAKEN = 256, HF_SECRET = 512, HF_STORY = 1024
};

struct Hotspot {
    u8 kind, area;
    short place;
    V3 pos;                /* the middle of what is clicked */
    float r, h;            /* a standing cylinder: radius and height, centred on pos */
    float yaw;             /* which way it faces: where to stand to use it */
    const char *name;      /* "a weathered headstone" */
    const char *look;      /* when looked at (a template) */
    const char *sub;       /* spot id, mechanism kind, container kind */
    short prop;            /* the prop it is, or -1 */
    short building;
    /* set by the story */
    short step;            /* the puzzle step that uses it, or -1 */
    u8 lock;
    short key;             /* an item id index for LK_KEY and tool locks */
    char code[12];         /* LK_CODE, LK_SEQ: the answer */
    short door;
    short target;          /* stairs: the hotspot at the other end */
    short contents[4];     /* item instances inside, or -1 */
    short npc;             /* LK_NPC: whose leave is needed */
    u16 flags;
    u8 points;
    u32 seed;              /* its prop's seed: a painting's picture, a mirror's glass */
};

struct Door {
    V3 hinge;
    float yaw, width, height;
    float open, target;    /* 0 shut .. 1 open */
    Group leaf;
    short col, hs, building;
    u8 area;
    bool gate;             /* an iron gate rather than a door */
};

/* one room of a building: walls on four sides, which fade when the camera
 * is beyond them, and a roof that goes when the player is inside */
struct Section {
    V3 c;
    float yaw, w, d, wall_h;
    float t;               /* the walls' thickness */
    float storey;          /* the upper floor's height, or 0 for a single storey */
    Group wall[4];         /* outward toward +z, +x, -z, -x in the section's own space;
                            * with an upper storey, the ground storey's part */
    Group wall_up[4];      /* the upper storey's part of each wall */
    Group roof;
    /* ornament, laid over the shell and drawn only from near by: it fades
     * and goes with the wall or roof it is on, and nothing depends on it */
    Group trim[4], trim_up[4];
    Group roof_trim;
    bool roofless;
};

/* A wall inside a building, between rooms, on one storey */
struct Screen {
    Group g;
    V3 c;                  /* world, its middle at the foot */
    float yaw, hx, hz;     /* half its length (x) and thickness (z), turned by yaw */
    float h;               /* its height */
    u8 level;              /* 0 the ground storey, 1 the upper */
    float gap_t, gap_w;    /* its doorway, along it from one end, and how wide (0: none) */
};

enum BuildKind {
    BK_CHURCH, BK_RUINED_CHURCH, BK_CHAPEL, BK_ABBEY, BK_MAUSOLEUM, BK_MANSION, BK_WITCH_HUT,
    BK_COTTAGE, BK_INN, BK_BOATHOUSE, BK_FISHER_HUT, BK_LIGHTHOUSE, BK_WINDMILL, BK_CASTLE,
    BK_FOLLY, BK_ORANGERY, BK_HERMITAGE, BK_DOCK, BK_SHIPWRECK, BK_BRIDGE, BK_WELL, BK_HOLY_WELL,
    BK_GIBBET, BK_WAYSIDE_CROSS, BK_STONE_CIRCLE, BK_STANDING_STONE, BK_FAIRY_CIRCLE,
    BK_CEMETERY, BK_GARDEN, BK_CAVE_MOUTH, BK_CRYPT_STAIR, BK_COUNT
};

struct Building {
    int kind;
    short place;
    u8 area;
    V3 pos;
    float yaw, floor_y;
    float radius;          /* for culling */
    Group outer;           /* towers, spires, porches, chimneys, steps: always drawn */
    Group outer_trim;      /* their ornament, drawn only from near by */
    Group glass;           /* window panes, blended */
    Group glass_up;        /* the upper storey's panes */
    Group inner;           /* floors and furniture */
    Section sec[6];
    int nsec;
    Group inner_up;        /* the upper storey: its floor, banisters and furniture */
    Group sign;            /* an inn's painted signboard, made once the inn has its name */
    Group shade_out;       /* soft shadows on the ground about it, in the world */
    Group shade, shade_up; /* under its furniture, on each storey */
    V3 sign_o, sign_u, sign_v, sign_n;   /* the board: centre, half-width, half-height, face */
    int sign_icon;         /* what is painted on it, -1 none */
    float storey;          /* the upper floor's height over floor_y, 0 if none */
    V3 stair_foot, stair_top;   /* world: before the first step, and off the last */
    Screen scr[10];
    int nscr;
    u8 lvl;                /* the storey the player is on, while inside (worked out each frame) */
    bool inside;           /* the player is in it (worked out each frame) */
    bool trim_on;          /* near enough for its ornament (worked out each frame) */
    float fade;            /* how far its near walls are faded */
    int col0, col1;        /* its colliders: col[col0] up to col[col1] */
};

enum AreaKind { AK_ISLAND, AK_CRYPT, AK_CAVE, AK_CELLAR, AK_VAULT };

struct Area {
    int kind;
    short place;
    V3 origin;
    float w, d, floor_y, ceil_y;
    bool dark;
    Group mesh;
    Group shade;           /* soft shadows under its furniture */
    V3 spawn;
    float spawn_yaw;
    short exit_hs;
    float ambient[3];
    int col0, col1;        /* its colliders */
};

struct Place {
    const char *type;      /* a places.txt id: "church" */
    const Rec *rec;
    char name[64];
    V3 pos;
    float yaw, r;
    short building, area, parent;
    bool placed, visited;
    V3 entry;              /* where to stand to arrive */
};

struct PropInst {
    u16 kind;
    u8 area, flags;
    V3 pos;
    float yaw, scale;
    u32 seed;
};

/* the flat top of a piece of furniture, where a thing may be laid: a desk,
 * a table, a mantelpiece, an altar, a bench, a chest tomb */
struct Surface {
    V3 pos;                /* the middle of the part to lay things on, in the world */
    float yaw, hx, hz;     /* half sizes along its own x and z */
    short prop, building, place, hs;   /* hs: the container it also is, or -1 */
    u8 area, flags;
};
enum { SU_PAPER = 1, SU_THINGS = 2, SU_SMALL = 4, SU_HOLY = 8 };

/* a way through a wall at floor level (a door, an arch, a gap): walkers are
 * steered through it and furniture is kept out of it */
struct Doorway {
    V3 c;                  /* the middle, at the floor, in the wall's middle */
    V3 n, ax;              /* outward, and along the wall */
    float hw;              /* half the width */
    u8 area;
};

struct Light {
    V3 pos;
    float col[3];
    float range;
    u8 area;
    short hs;              /* lit or put out by a hotspot, or -1 */
    bool on, flicker;
};

/* a looking-glass: the outline of its glass, in the world */
struct Mirror {
    V3 pt[MIRROR_PTS];     /* round the glass, as seen from in front */
    int n;
    V3 c, nrm;             /* its middle, and the way it faces */
    float rad;             /* from the middle to the furthest corner */
    short hs, bld;         /* its hotspot (or -1), its building (or -1) */
    u8 area;
};

/* How an island builds, from its region. Every island is in Europe or in
 * North America, and its buildings are those of its coast. */
enum BuildManner {
    BM_BRITISH,            /* granite and slate, whitewash, Georgian and Gothic houses */
    BM_CELTIC,             /* low stone and thatch, tower houses */
    BM_FRENCH,             /* stone under steep slates, chateaux, shutters */
    BM_LOWLAND,            /* brick and red tile, stepped gables */
    BM_NORDIC,             /* painted timber, turf and shingle */
    BM_AMERICAN,           /* clapboard and shingle, white steeples, turrets and porches */
    BM_COUNT
};
struct BuildStyle {
    bool american;
    u8 manner;
};

/* how many triangles the world may draw */
enum { DETAIL_MAX = 4 };
struct Quality {
    int detail;            /* 0..4 for the builders: 0 a bare shell (the Sun ZX), 4 the finest (an Elite3D) */
    float flora;           /* density of trees and plants, 0.2..1.5 */
    float view;            /* how far to draw, metres */
    int terrain_step;      /* 1 fine, 2 coarse */
};

struct World {
    u32 seed;
    Terrain T;
    Quality q;
    Place place[MAX_PLACES];
    int nplace;
    Building bld[MAX_BUILDINGS];
    int nbld;
    Door door[MAX_DOORS];
    int ndoor;
    Hotspot hs[MAX_HOTSPOTS];
    int nhs;
    Mirror mirror[MAX_MIRRORS];
    int nmirror;
    Collider *col;
    int ncol;
    Floor floor[MAX_FLOORS];
    int nfloor;
    Area area[MAX_AREAS];
    int narea;
    Light light[MAX_LIGHTS];
    int nlight;
    Doorway way[MAX_WAYS];
    int nway;
    Array<PropInst> props;
    Array<Surface> surfs;
    /* collision lookup: colliders by 8 m cell on the island */
    int gn;
    float gcell;
    int *gstart, *glist;
    /* baked flora and outdoor props, one group a terrain chunk */
    Group *chunk_props;
    Group *chunk_shade;    /* soft shadows under them, drawn after all the ground */
    void bake_shadows(const int *chunk_counts);
    /* paths between places, for the walkers */
    Array<V3> path_pts;
    /* walking grid: one bit a metre on the island */
    int nav_n;
    float nav_half;
    u8 *nav;
    /* the sea level menace and flora */
    const char *flora;
    const char *escape;    /* the escape's id (escapes.txt): what waits at the docks */
    BuildStyle style;      /* set before generate() */
    float sea_y;
    /* draw every wall and roof as it is, nothing cut away (for a picture or
     * a reflection rather than the player's own view) */
    bool solid;

    /* make a world for these place types (a list of places.txt ids): the
     * land, the places and their buildings; then, once the story has laid
     * out its things and people, finish() grows the trees and plants round
     * them (and round the nkeep spots in keep) and bakes the island */
    void generate(u32 seed, float radius, float hmax, const char *const *types, int ntypes,
                  const char *flora_list, const Quality &q, Rng &names);
    void finish(const V3 *keep, int nkeep);
    void build_grid();
    void build_nav();
    int find_place(const char *type) const;

    /* the ground or floor under p, in an area */
    float ground(V3 p, int ar, bool *on_floor = 0) const;
    bool deep_water(V3 p, int ar) const;
    /* push a walker's circle out of what blocks it; true if it was pushed */
    bool collide(V3 *p, float radius, int ar) const;
    bool blocked(V3 p, float radius, int ar) const;
    /* find a way; returns points written to out (at most cap) */
    int find_path(V3 from, V3 to, int ar, V3 *out, int cap) const;
    /* a way across the upper storey of building b, through its doorways */
    int upper_path(int b, V3 from, V3 to, V3 *out, int cap) const;
    /* the nearest floor (a gallery, a deck, a storey) a ray meets, or -1 */
    int ray_floor(V3 o, V3 d, int ar, float maxt, float *tout, int skip_bld = -1) const;
    void nav_update_door(int d);
    int through_doorways(V3 from, V3 *pts, int m, int cap) const;
    int grid_path(V3 from, V3 to, int ar, V3 *out, int cap) const;
    bool outer_doorway(int b, V3 a, V3 c, V3 *in, V3 *outp) const;
    /* the building and section p is in, or -1 */
    int inside(V3 p, int ar, int *section = 0) const;
    /* which storey of building b a height is on: 0 the ground, 1 the upper */
    int level(int b, float y) const
    {
        if (b < 0 || b >= nbld || bld[b].storey <= 0) return 0;
        return y - bld[b].floor_y > bld[b].storey - 0.7f ? 1 : 0;
    }
    /* the nearest hotspot hit by a ray from the eye, or -1; *t gets the distance */
    int pick(V3 o, V3 d, int ar, float maxd, float *t) const;

    /* focus: the player's head; what stands between it and the eye is made
     * see-through */
    void draw(V3 eye, V3 look, int ar, const Sky &sky, float time, int player_bld, V3 focus);
    void update(float dt);   /* doors swing */
    void free_all();

    /* used while generating (rv_build.cpp) */
    int add_hotspot(int kind, V3 pos, float r, float h, const char *name, int place, int ar);
    bool near_building(float x, float z, float r) const;
    int add_box(V3 c, float hx, float hz, float yaw, float y0, float y1, int ar);
    int add_circle(V3 c, float r, float y0, float y1, int ar);
    int add_floor(V3 c, float hx, float hz, float yaw, int ar, int bld, int sec);
    int add_light(V3 p, u32 rgb, float range, int ar, bool flicker);
    int add_prop(int kind, V3 p, float yaw, float scale, int ar, u32 seed);
};

extern World g_world_data;

/* buildings (rv_build.cpp) */
/* the manner of building for a region (regions.txt: continent, build);
 * without one, plain British or plain American */
void build_style_for(const Rec *region, bool american, BuildStyle *out);
const char *build_manner_name(int manner);
/* how far off a building's ornament is still drawn, for a detail level */
float build_trim_range(int detail);
int build_kind_for(const char *place_type);
float build_footprint(int kind, float *w, float *d);   /* size of the flat site it needs */
void build_place(World &W, int place, Rng &r);
void build_areas(World &W, Rng &r);
/* once the places have their names: paint each inn's signboard to suit */
void paint_inn_signs(World &W, u32 seed);
const char *inn_sign_words(const World &W, int building);   /* "a gilt anchor on bottle green", or 0 */
/* the hotspot names and looks of things (shared with the story) */
const char *prop_noun(int prop);

#endif
