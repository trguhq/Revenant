/* Revenant Risen: the library of stock models drawn from basic shapes:
 * trees, bushes, rocks, grave markers, ritual stones, outdoor furniture and
 * the furniture of rooms. Each is built at the builder's current transform,
 * standing on y = 0 and facing +z, in metres.
 * GPL-3.0-or-later; see LICENSE.
 */
#ifndef RV_PROPS_H
#define RV_PROPS_H

#include "rv_mesh.h"

enum Prop {
    /* trees */
    P_OAK, P_YEW, P_PINE, P_FIR, P_BIRCH, P_WILLOW, P_HAWTHORN, P_APPLE, P_CYPRESS, P_DEAD_TREE,
    /* small plants */
    P_GORSE, P_HEATHER, P_BRAMBLE, P_FERN, P_REED, P_BUSH, P_HEDGE, P_ROSE, P_TOADSTOOL, P_GRASS,
    P_FLOWERS, P_WOODFLOWERS,
    /* stone */
    P_ROCK, P_BOULDER, P_SEA_STACK, P_PEBBLES,
    /* the dead */
    P_HEADSTONE, P_CELTIC_CROSS, P_GRAVE_ANGEL, P_TOMB_CHEST, P_OBELISK, P_GRAVE_MOUND, P_GRAVE_OPEN,
    P_IRON_RAIL, P_SKULL, P_BONES,
    /* old stones */
    P_STANDING_STONE, P_TRILITHON, P_SMALL_STONE, P_ALTAR_STONE,
    /* outdoors */
    P_FENCE, P_STONE_WALL, P_GATE, P_LAMP_POST, P_BENCH, P_WELL, P_WAYSIDE_CROSS, P_GIBBET,
    P_CART, P_BARREL, P_CRATE, P_ROWBOAT, P_ANCHOR, P_NET_RACK, P_LOBSTER_POT, P_BUOY, P_BOLLARD,
    P_SIGNPOST, P_HAYSTACK, P_BEEHIVE, P_SCARECROW, P_STATUE, P_SUNDIAL, P_URN, P_FOUNTAIN,
    P_WOODPILE, P_MAST, P_HULL_RIB, P_LANTERN,
    /* rooms */
    P_TABLE, P_CHAIR, P_BED, P_PEW, P_ALTAR, P_BOOKSHELF, P_FIREPLACE, P_CLOCK, P_PIANO, P_ORGAN,
    P_COFFIN, P_CHEST, P_CANDLESTICK, P_CANDELABRA, P_CAULDRON, P_PAINTING, P_MIRROR, P_LECTERN,
    P_FONT, P_SAINT, P_SARCOPHAGUS, P_DESK, P_WARDROBE, P_STOVE, P_BELL, P_SHELF_JARS, P_RUG,
    P_CUPBOARD, P_GLOBE, P_TELESCOPE, P_GALVANIC, P_SLAB, P_CRYSTAL_BALL, P_SPINNING_WHEEL,
    P_ROCKING_CHAIR, P_CRADLE, P_BIRDCAGE, P_HARP, P_DRESSER, P_WASHSTAND, P_BATH, P_BARREL_RACK,
    P_CHEVAL,
    P_COUNT
};

enum {
    PF_BLOCK  = 1,     /* stops the player (a circle of prop_radius) */
    PF_TREE   = 2,
    PF_PLANT  = 4,     /* walk through it */
    PF_ROOM   = 8,     /* belongs indoors */
    PF_WALL   = 16,    /* hangs on a wall: its back is at z = 0 */
    PF_SEAT   = 32,
    PF_OPEN   = 64,    /* can hold things (a container) */
    PF_LIGHT  = 128,   /* gives light (a lamp, a fire) */
    PF_GRAVE  = 256,
    PF_SEGMENT = 512   /* a length of fence or wall, 2 m along x */
};

struct PropInfo {
    const char *name;      /* "oak", "headstone": as in data files */
    float radius;          /* to collide, at scale 1 */
    float height;          /* at scale 1 */
    int flags;
};

const PropInfo &prop_info(int kind);
int prop_by_name(const char *name);           /* -1 if none */
/* a tree that sheds its leaves: russet in autumn, bare in winter */
bool prop_deciduous(int kind);

/* Build a prop. seed varies it (a tree's lean, a stone's tilt and shade,
 * the colours of a painting); scale is 1 for its usual size. The builder's
 * detail (0..3) sets how round things are. Trees and plants are made for
 * g_season: leaves, blossom, fruit and flowers, or bare in winter. */
void prop_build(MB &b, int kind, u32 seed, float scale = 1.0f);
/* a painting's picture, as its prop draws it from the seed: 0 a portrait,
 * 1 a landscape, 2 a sea piece, 3 a still life; its frame's size before
 * scaling */
void painting_shape(u32 seed, int *kind, float *w, float *h);
/* a looking-glass's glass (P_MIRROR on a wall, P_CHEVAL standing): its
 * outline in the prop's own x-y plane, before scaling, counter-clockwise
 * seen from in front (+z), and the z of its face. False for other props. */
bool mirror_glass(int kind, u32 seed, float *xy, int *n, int cap, float *z);

#endif
