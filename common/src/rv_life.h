/* Revenant Risen: the island's life. People keep to a day: they work,
 * pray, mourn at a grave, drink at the inn and sleep, and between times
 * look about them, greet the player or challenge them, lose patience with
 * them, and pass on what they have seen them do. Those who like the player
 * steer them toward what they must do; those who do not lie to them, more
 * as the end draws near. And the animals: crows, the black cat, and the
 * rest, each with its own ways; a crow or the cat may bring something, lead
 * the way to it, or speak.
 * GPL-3.0-or-later; see LICENSE.
 */
#ifndef RV_LIFE_H
#define RV_LIFE_H

#include "rv_game.h"
#include "rv_animal.h"

/* what the player can be seen to do */
enum Deed {
    D_THEFT, D_GRAVE, D_BREAK, D_VIOLENCE, D_MURDER, D_CRUELTY, D_WITCHCRAFT, D_TRESPASS, D_DESECRATE,
    D_PIETY, D_KINDNESS,
    D_SCANDAL,      /* a love the age forbade, seen or spoken of */
    D_COUNT
};
const char *deed_name(int d);   /* "theft": as in the dislike: lines */

/* animals are picked and acted on through the people's verbs, numbered
 * from here */
enum { ANIMAL_BASE = 1000 };
inline bool is_animal_id(int n) { return n >= ANIMAL_BASE; }

void life_new();                       /* once the story and the people are made */
void life_free();
void life_update(float dt);            /* the animals, gossip, the lies found out */
void life_draw();                      /* the animals */
void life_shadows(MB &b);              /* their soft shadows (see shadow_under) */

/* a person's day, for update_npc when nothing more pressing has them */
void life_person(int n, float dt);
/* the player did something; whoever sees it reacts. at: where; victim: the
 * person (or animal id) it was done to, or -1 */
void life_deed(int deed, V3 at, int victim);
/* talking to someone: false if they will not talk now (the line is set) */
bool life_talk_open(int n);
/* lines for the start of a talk: what they have seen or heard, a lie found
 * out, a word in the player's ear or a lie */
void life_talk_lines(int n);
/* a line of theirs for key (their record, their kind's, the island's), or 0 */
const char *life_line(int n, const char *key, TextCtx *c);
/* how many people, but except, could see something done at at */
int life_eyes(V3 at, int except);
/* n asks about: learns what anyone within radius of them knows of the
 * player's deeds; returns how many deeds were new to them */
int life_inquire(int n, float radius);
/* the worst of the player's deeds that n knows of (a Deed), or -1; victim
 * gets whom it was done to (-1 for none) */
int life_worst_known(int n, int *victim);
/* n comes over to the player for a while */
void life_seek(int n, float secs);
/* n is put at pos, ready to go about their day from there */
void life_put(int n, V3 pos, int area);
/* run the player down for secs: faster than a walk, slower than a run */
void life_chase(int n, float secs);
/* the player was rude to them, or pestered them */
void life_annoy(int n, float amount);
/* a code entered at a lock: a lie given by someone may be found out */
void life_code_tried(int hs, const char *code);
/* someone has told the player a lie not yet found out */
bool life_lie_open(int n);
/* pressed on it, they own it (or are caught in it): their answer goes in
 * the dialogue, and the console says what the lie was */
void life_expose_lie(int n);
/* a step done: the clock of idleness restarts, a warning may be found false */
void life_progress(int step);

/* animals as things to point at and act on */
V3 life_animal_pos(int a);
bool life_animal_live(int a);
const char *life_animal_label(int a, char *buf, int cap);
int life_animal_verbs(int a, int *out, int cap);
void life_animal_act(int a, int verb, int thing);
/* the nearest animal hit by a ray, or -1; *t gets the distance */
int life_pick(V3 o, V3 d, float maxd, float *t);

/* what animals say, drawn over them like people's words */
int life_barks(V3 *pos, const char **text, float *alpha, int cap);

/* saving: the day's state of each person, the deeds known, the animals
 * that matter */
int life_save(u8 *out, int cap);
bool life_load(const u8 *in, int len);

/* for the tests: how the island's life stands */
struct LifeStats {
    int animals[AN_COUNT], animals_out[AN_COUNT];  /* made, and about now */
    int animals_bad;          /* in the sea, under the ground, or nowhere */
    int messenger, familiar;  /* the crow and the cat */
    int people, at_haunt, moving, people_bad;      /* the living, where they should be, on their way, in a wall */
    int people_far;           /* stopped short of where they were going */
    int deeds, known;         /* deeds, and how many know of them in all */
    int lies, lies_caught;
    int barks, nudges, lies_told, brought, led, gossip;   /* since the game began */
    int leads;                /* times an animal set off to lead the player */
    int familiar_id;          /* the black cat, as an id for the game, or -1 */
};
void life_stats(LifeStats *s);
/* how a person's last bark is spoken, for its bubble */
enum BarkStyle { BS_SAY, BS_SHOUT, BS_WHISPER };
int life_bark_style(int n);
void life_set_bark_style(int n, int style);
/* testing: the player a few steps from the i-th animal of a kind (or, for
 * kind -1, the i-th person; -2, the i-th ghost), looking at it; false if
 * there is none */
bool life_dev_near(int kind, int i);
/* for the tests: the i-th cat or dog, the player put beside it. What = 0
 * pet it, 1 feed it (a food from the island put in the bag first). Returns
 * -1 none, 0 nothing came of it, 1 petted, 2 it shied away, 3 fed, 4 no
 * food for it on the island; *wary: it would not be touched until fed */
int life_dev_pet(int i, int what, bool *wary);
/* testing: an animal's state, job phase, how far it is from where it is
 * going and from the end of its job, and how long it has waited */
void life_dev_animal(int id, int *state, int *phase, float *to_dist, float *goal_dist, float *wait);

#endif
