/* Revenant Arisen: the island's animals as models. Each kind is one small
 * jointed model built once a game from basic shapes (no textures), posed by
 * simple animation, as people are in rv_char. What the animals do is in
 * rv_life.
 * GPL-3.0-or-later; see LICENSE.
 */
#ifndef RV_ANIMAL_H
#define RV_ANIMAL_H

#include "rv_mesh.h"

enum AnimalKind {
    AN_CROW,      /* black, ~0.45 m beak to tail: hops, pecks, flies */
    AN_CAT,       /* black, ~0.5 m body: prowls, sits, curls up, washes, arches and hisses */
    AN_BAT,       /* ~0.3 m wingspan: flits, hangs head down */
    AN_RAT,       /* ~0.25 m body and as long a tail: scurries, sits up sniffing */
    AN_OWL,       /* a barn or tawny owl, ~0.35 m tall: perches, turns its head, glides */
    AN_GULL,      /* white with grey wings, yellow beak: stands, walks, wheels, cries */
    AN_SHEEP,     /* a woolly body on thin dark legs: grazes, walks, lies down */
    AN_DOG,       /* a working dog or hound, ~0.6 m at the shoulder */
    AN_HARE,      /* long ears, long hind legs: sits up, lopes, bolts */
    AN_TOAD,      /* squat, ~0.12 m: sits, hops */
    AN_SWAN,      /* white, long neck: swims, raises its wings and hisses */
    AN_GRIM,      /* the church grim: a great shaggy black dog, its eyes faintly red */
    AN_COUNT
};

/* what a pose shows; a kind that cannot do an act shows the nearest it can
 * (a toad asked to run hops, a sheep asked to sit lies down) */
enum AnimalAct {
    AA_STAND,     /* still, breathing, the head moving a little */
    AA_WALK,      /* a bird's hop or walk, a beast's walk; phase is the stride */
    AA_RUN,       /* gallop, bound, scurry */
    AA_FLY,       /* wings beating; phase is the beat */
    AA_GLIDE,     /* wings spread and still */
    AA_PECK,      /* a bird pecking at the ground; a beast sniffing it */
    AA_GRAZE,     /* head down eating, as sheep and hares do */
    AA_SIT,       /* a cat's or dog's sit; a hare up on its haunches; a bird settled */
    AA_LIE,       /* lying down; a cat curled asleep */
    AA_WASH,      /* a cat licking a forepaw and passing it over its ear */
    AA_HISS,      /* a cat's arched back and raised tail; a swan's raised wings; a dog's growl, head low */
    AA_CALL,      /* caw, mew, bark, bleat, hoot: the head up, the beak or mouth open */
    AA_SWIM,      /* afloat: only the swan, but a dog can paddle (any beast
                   * paddles, a bird floats); the origin is at the water's surface */
    AA_HANG,      /* a bat hanging head down by its feet */
    AA_COUNT
};

struct AnimalPose {
    int act;
    float t;          /* seconds since the act began */
    float phase;      /* stride or wingbeat, 0..1, advanced by the caller */
    float look;       /* the head turned to the side, radians (an owl can manage 2.5);
                       * positive turns it to the animal's own left (+x) */
    float look_up;    /* the head raised (positive) or lowered, radians */
};

/* variants: colours within a kind. 0 is the usual; a kind with fewer
 * variants uses variant % its count. */
int animal_variants(int kind);
/* metres: the length (beak to tail or nose to rump) and height when standing */
float animal_length(int kind);
float animal_height(int kind);
const char *animal_name(int kind);        /* "crow": as in animals.txt */
int animal_by_name(const char *s);        /* -1 if none */

/* build every kind's models (call once a game, after the mesh system is up)
 * at a detail of 0..3, and free them */
void animals_build(int detail);
void animals_free();

/* Draw with its feet (or, flying, its middle) at the origin of world, facing
 * +z. flags and tint as for plat_draw: the grim is drawn RV_BLEND with a
 * dark translucent tint. A swan's hiss is drawn afloat, as its swim is; a
 * bat's hang has the hanging feet at the origin. The grim's eyes are drawn
 * after the rest, unlit (and additive when it is translucent), untinted,
 * so they glow through the tint. */
void animal_draw(int kind, int variant, const M4 &world, const AnimalPose &p, int flags, const float *tint);

/* Where something carried in the beak or mouth goes, as a transform in the
 * same space as world: its origin between the jaws, +z forward. Used to
 * draw a ring, a key or a scrap of paper being brought. */
M4 animal_mouth(int kind, const M4 &world, const AnimalPose &p);

#endif
