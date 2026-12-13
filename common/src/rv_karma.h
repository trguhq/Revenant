/* Revenant Risen: the player's nature and standing. The traits a calling
 * gives and the player's own points add to, which deeds raise and lower
 * (0..50, shown in words); the good opinion of men, women, the dead,
 * witches, the fair folk, beasts and the wild; the standing with each
 * person; the trait checks of dialogue and the world; and the word in the
 * console when any of these changes its word.
 * GPL-3.0-or-later; see LICENSE.
 */
#ifndef RV_KARMA_H
#define RV_KARMA_H

#include "rv_game.h"

enum { TRAIT_MAX = 50, TRAIT_MIN = -10 };
enum { CALLING_POINTS = 10, FREE_POINTS = 5 };

const char *trait_label(int m);         /* "Charm", "Guile", "Light fingers" */
const char *trait_about(int m);         /* a line on what it is good for */
bool trait_shown(int m);
int trait_level(float v);               /* 0 little, 1 some, 2 moderate, 3 ample, 4 exceptional */
const char *trait_word(int lv);         /* "little" ... "exceptional" */
int trait_lv(int m);                    /* the player's, now */

/* what a calling gives: CALLING_POINTS among the shown traits, and the
 * hidden ones besides */
int calling_trait(int calling, int m);
int char_spent(const Character &c);     /* the player's own points spent */
/* the traits a game begins with: the calling's, the points spent, and any
 * left unspent put where the calling leans */
void trait_start(const Character &c, float *out);

const char *fac_label(int f);           /* "Men", "The dead", "The fair folk" */
int stand_level(float v);               /* 0 enemy, 1 hostile, 2 suspicious, 3 neutral, 4 cordial, 5 friendly, 6 allies */
const char *stand_word(int lv);
void fame(int f, float amount);         /* good opinion earned (or lost) with a kind of being */
int npc_fac(int n);                     /* the kind a person counts as */
int fac_of_sex(int sex);
int npc_stand_level(int n);             /* the player's standing with one person */

/* A trait tried against a difficulty (on the 0..50 scale). The odds run
 * from 1 in 20 to 19 in 20, even when the trait equals the difficulty; the
 * roll is fixed by the island, the salt and the trait's word, so trying
 * again at the same word gets the same answer. what names the attempt in
 * the console ("Charm"), or 0 to keep it quiet (the hidden traits). */
float trait_odds(int m, int diff);
bool trait_check(int m, int diff, u32 salt, bool report);
const char *odds_word(float p);         /* "likely", "fair", "even", "doubtful", "a long shot" */
/* "[Charm, likely] " */
const char *check_tag(int m, int diff);

void karma_start();                     /* the words as they stand, said to no one */
void karma_update(float dt);            /* says which traits and standings have changed their word */
extern int g_karma_said;                /* testing: how many changes have been announced */

#endif
