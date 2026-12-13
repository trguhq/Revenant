/* Revenant Risen: a visitor from the mainland. On about a third of islands
 * someone comes over partway through the stay: a constable, an inspector
 * from the detective branch, a private inquiry agent, a coroner or an
 * officer of the revenue. They land at the docks, go about asking questions
 * (learning what the islanders know of the player's deeds), and seek the
 * player out. What they do then depends on what they have heard: a murderer
 * is arrested (an ending) unless talked or tricked out of it, or runs for
 * it; lesser wrongs earn a caution; a clean name may earn a word of help, or
 * passage back to the mainland (an ending of its own). After a while they
 * leave as they came.
 * GPL-3.0-or-later; see LICENSE.
 */
#ifndef RV_VISIT_H
#define RV_VISIT_H

#include "rv_game.h"

enum VisitStage { VS_NONE, VS_COMING, VS_HERE, VS_GONE };
enum VisitFlag { VF_MET = 1, VF_CLEARED = 2, VF_FLED = 4, VF_HELPED = 8, VF_ANSWERED = 16, VF_CHASED = 32 };
/* what they made of the player */
enum Verdict { VD_CLEAN, VD_ODD, VD_PETTY, VD_GRAVE, VD_VIOLENT, VD_MURDER };

/* what the player may say to them: the arg of a CH_VISIT choice */
enum VisitAnswer { VA_QUIET = 1, VA_DENY, VA_PLEAD, VA_RUN, VA_SORRY, VA_LIE, VA_PASSAGE, VA_HELP };

void visit_new();               /* at the start of a game, after the people */
void visit_update(float dt);
bool visit_is(int n);           /* n is the visitor */
bool visit_here();              /* they are on the island now */
/* the talk: their say on meeting, and what can be said back (CH_VISIT) */
void visit_talk(int n);
void visit_choices(int n);
void visit_chosen(int n, int what);
const char *visit_kind();       /* the visitor's archetype id, or 0 */

/* for the tests: bring them now */
void visit_arrive_now();
/* they will have a word with the player whether the player is welcome or
 * not: they have not yet met, or they are making an arrest */
bool visit_pressing(int n);
/* the player is under arrest: the talk is only of that */
bool visit_arresting(int n);

#endif
