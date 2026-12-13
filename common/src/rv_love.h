/* Revenant Risen: falling in love. Any grown man or woman on the island,
 * living or dead, may come to love the player: first growing fond, then
 * courted, then sweethearts, and at last betrothed, or estranged if the
 * player wrongs them or turns to another. Most are drawn to the other sex;
 * about one in ten to their own, and a love between two men or two women
 * must be kept secret, as the age demanded: seen, it is talked of, and the
 * island thinks the less of the player for it. Children are never courted.
 * GPL-3.0-or-later; see LICENSE.
 */
#ifndef RV_LOVE_H
#define RV_LOVE_H

#include "rv_game.h"

enum Love {
    LV_NONE,        /* nothing between them */
    LV_FOND,        /* they are taken with the player */
    LV_COURTING,    /* the player has made their interest known, and it was welcome */
    LV_SWEETHEARTS, /* love declared, and returned */
    LV_BETROTHED,   /* promised to marry (or, for two of a sex, pledged in secret) */
    LV_ESTRANGED,   /* it was, and is no more */
    LV_DECLINED,    /* the player's suit was turned away: they cannot love the player */
    LV_COUNT
};

bool npc_adult(int n);          /* grown, and not a child's ghost */
bool love_possible(int n);      /* could love the player at all */
bool love_secret(int n);        /* a love that must be hidden: the same sex as the player */
int love_of(int n);             /* a Love */
/* "Courting", "Sweethearts, in secret"; 0 for nothing to say (a child) */
const char *love_word(int n);
float love_regard(int n);       /* what love adds to their regard of the player */

void love_new();                /* at the start of a game */
void love_update(float dt);     /* someone grows fond, or cools; told in the log */

/* talk */
bool love_flirt_offered(int n); /* whether to offer the first word of courtship */
void love_flirt(int n);         /* that word said: the answer goes in the dialogue */
void love_choices(int n);       /* the words of love that can be said now (CH_LOVE) */
void love_chosen(int n, int what);
void love_wronged(int n, float how);   /* insulted or struck: love may die of it */

/* a living sweetheart or betrothed going with the player, or -1 */
int love_companion();

/* for the tests */
void love_set(int n, int lv);

#endif
