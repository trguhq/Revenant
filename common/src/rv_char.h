/* Revenant Risen: people. A character's look, and the low-polygon jointed
 * model made from it, posed by simple animation.
 * GPL-3.0-or-later; see LICENSE.
 */
#ifndef RV_CHAR_H
#define RV_CHAR_H

#include "rv_mesh.h"

enum Dress {
    DR_FROCK_COAT, DR_CASSOCK, DR_FISHER, DR_SAILOR, DR_DRESS, DR_MOURNING, DR_NIGHTGOWN, DR_APRON,
    DR_SERVANT, DR_GENTLEMAN, DR_LADY, DR_WITCH_ROBE, DR_MONK_ROBE, DR_NUN_HABIT, DR_KNIGHT,
    DR_CHILD, DR_RAGS, DR_DOCTOR, DR_KEEPER, DR_WORKMAN, DR_CLOAK, DR_COUNT
};
enum Hat {
    HAT_NONE, HAT_TOP, HAT_BOWLER, HAT_CAP, HAT_BONNET, HAT_VEIL, HAT_WITCH, HAT_HOOD,
    HAT_SOUWESTER, HAT_HELM, HAT_TRICORN, HAT_WIMPLE, HAT_COUNT
};
enum Hair { HAIR_BALD, HAIR_SHORT, HAIR_PARTED, HAIR_LONG, HAIR_BUN, HAIR_RINGLETS, HAIR_BRAID, HAIR_WILD, HAIR_COUNT };
enum Beard { BEARD_NONE, BEARD_MOUSTACHE, BEARD_MUTTONCHOPS, BEARD_FULL, BEARD_GOATEE, BEARD_COUNT };

/* How someone looks. Plain data: saved as it is with the player's
 * character, so add fields only at the end. */
struct Look {
    u8 sex;              /* 0 a man, 1 a woman */
    u8 build;            /* 0 slight, 1 average, 2 stout, 3 huge (the creature) */
    u8 age;              /* years */
    u8 dress, hat, hair, beard;
    u8 spectacles;
    float height;        /* metres, 1.0 (a child) to 2.3 (the creature) */
    u32 skin, hair_col, eye_col;
    u32 main_col;        /* coat, dress or robe */
    u32 trim_col;        /* waistcoat, shawl, collar, apron */
    u32 lower_col;       /* trousers, or the underskirt */
};

const char *dress_name(int d);     /* "frock_coat": as in archetypes.txt */
const char *hat_name(int h);
const char *hair_name(int h);
const char *beard_name(int b);
int dress_by_name(const char *s);  /* -1 if none */
int hat_by_name(const char *s);

/* Skin tones, most of them fair for the setting, a few darker. */
int skin_tone_count();
u32 skin_tone(int i);

/* A plausible look for someone of this sex (0, 1, or -1 for either), age,
 * dress and hat (-1 to choose): hair greys with age, colours fit the dress. */
void look_random(Look *lk, Rng &r, int sex, int age, int dress, int hat);
/* the word for a hair colour as it is drawn: "black", "auburn", "grey"... */
const char *hair_word(u32 col);

/* The arms bend at the elbow: PART_ARM_* are the upper arms, turning at the
 * shoulders, and PART_FOREARM_* the forearms and hands. The skirt hangs from
 * the waist and gives way when its wearer sits or kneels; the flaps are the
 * skirts of a coat (left and right) or a tabard (front and back), and swing
 * with the legs. Parts a look lacks are empty. */
enum {
    PART_BODY, PART_HEAD, PART_ARM_L, PART_ARM_R, PART_LEG_L, PART_LEG_R,
    PART_SKIRT, PART_FLAP_L, PART_FLAP_R, PART_FOREARM_L, PART_FOREARM_R, PART_COUNT
};

struct CharModel {
    Group part[PART_COUNT];
    V3 pivot[PART_COUNT];   /* the joint each part turns about, in the model's space */
    float height;           /* to the top of the head or hat */
    bool skirt;             /* long skirt or robe: the legs barely show */
    bool flaps_fb;          /* the flaps hang front and back, not left and right */
    float stride;           /* the widest swing of the legs the clothes allow (radians) */
    float flap_k;           /* how much of a leg's swing its flap follows */
    bool tails;             /* the flaps are a tailcoat's, behind the legs */
    float arm_back;         /* how far back the arms may swing (a cloak behind them) */
    float arm_out_max;      /* how far out a hanging arm may swing */
    float arm_rest;         /* how far out the arms hang, clear of the clothes */
    float skirt_len;        /* from the skirt's pivot down to its hem */
    float sit_leg;          /* how far forward the legs reach when sitting */
    float sit_k;            /* how far a skirt or a coat's skirts are drawn forward over them */
    float turn_max;         /* how far the head may turn on the body (long hair or a hood behind) */
    V3 mouth;               /* the middle of the lips, a little out from the face, about the head's pivot */
};

/* Build the parts from a look (each part around its own pivot). */
void char_build(CharModel *cm, const Look &lk);
void char_free(CharModel *cm);
/* 0..3: how many triangles new models get */
void char_set_detail(int d);

enum Act {
    ACT_IDLE, ACT_WALK, ACT_RUN, ACT_TALK, ACT_PUNCH, ACT_REACH, ACT_KNEEL, ACT_PRAY,
    ACT_DEAD, ACT_FLOAT, ACT_SIT, ACT_SNEAK, ACT_SWING,
    ACT_LOOK,     /* standing, looking about: the head turns slowly well to each side */
    ACT_WAVE,     /* a greeting: the right arm raised high and waving from the elbow */
    ACT_POINT,    /* the right arm held straight out ahead at shoulder height, pointing */
    ACT_FOLD,     /* arms folded across the chest, weight on one leg, waiting */
    ACT_SCOLD,    /* confronting: leaning in, the right forearm raised and shaking a finger */
    ACT_WORK,     /* bent a little at a task in front at waist height, both hands busy */
    ACT_MOURN,    /* standing, head bowed, hands clasped low in front */
    ACT_COUNT
};

struct Pose {
    int act;
    float t;          /* seconds since the act began */
    float phase;      /* the walk cycle, 0..1, advanced by distance walked */
};

/* Draw at world (feet at the origin, facing +z). flags and tint as for
 * plat_draw: a ghost is drawn RV_BLEND with a pale, translucent tint. */
void char_draw(const CharModel *cm, const M4 &world, const Pose &p, int flags, const float *tint);

/* where the mouth is, posed: origin at the middle of the lips, 2.5 mm out
 * from the face's surface (or the beard's), x to the person's left (the
 * right of one facing them, so that the frame is not mirrored), y up, z out
 * of the face; in world space. It turns with the head exactly as char_draw
 * draws it in that pose. */
M4 char_mouth(const CharModel *cm, const M4 &world, const Pose &p);

#endif
