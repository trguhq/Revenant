/* Revenant Risen: the story. From the seed: a theme, a cast, the items,
 * and a web of puzzles bound to the places of the generated world, whose
 * solving leads to one of several endings. Also the template text that
 * names and describes it all.
 * GPL-3.0-or-later; see LICENSE.
 */
#ifndef RV_STORY_H
#define RV_STORY_H

#include "rv_world.h"
#include "rv_char.h"

/* ---------------------------------------------------------------- items */

enum ItemKind { IK_QUEST, IK_TOOL, IK_TRINKET, IK_TREASURE, IK_GIFT, IK_WEAPON, IK_FOOD, IK_NOTE, IK_COUNT };

/* What sort of thing an item is, for sorting and showing what is carried
 * (an item may be several): the `class:` line of its record. IC_QUEST is
 * never written there: the story decides it, island by island. */
enum ItemClass {
    IC_KEY = 1u << 0, IC_TOOL = 1u << 1, IC_PART = 1u << 2, IC_LIGHT = 1u << 3,
    IC_PAPER = 1u << 4, IC_BOOK = 1u << 5, IC_FOOD = 1u << 6, IC_DRINK = 1u << 7,
    IC_CLOTHING = 1u << 8, IC_JEWELLERY = 1u << 9, IC_WEAPON = 1u << 10, IC_KEEPSAKE = 1u << 11,
    IC_TOY = 1u << 12, IC_TRINKET = 1u << 13, IC_TREASURE = 1u << 14, IC_MONEY = 1u << 15,
    IC_GIFT = 1u << 16, IC_FLOWER = 1u << 17, IC_HOLY = 1u << 18, IC_MAGIC = 1u << 19,
    IC_REMEDY = 1u << 20, IC_POISON = 1u << 21, IC_QUEST = 1u << 22,
    IC_NCLASS = 23
};
extern const char *const CLASS_NAMES[IC_NCLASS];

struct ItemDef {
    const Rec *rec;
    const char *id, *name, *model, *desc, *examine, *tags, *verbs;
    int kind, points, damage;
    u32 classes;           /* IC_ flags */
};

void items_init();                       /* after the database is loaded */
int item_count();
const ItemDef &item_def(int i);
int item_by_id(const char *id);          /* -1 if none */
bool item_tag(int def, const char *tag);
bool item_verb(int def, const char *verb);
/* the result of combining two items, or -1; *keep gets an ingredient kept, or -1 */
int item_combine(int a, int b, int *keep);
/* a recipe making def, or false */
bool item_recipe(int def, int *a, int *b, int *keep);

/* ---------------------------------------------------------------- people */

enum Role { R_PLAYER, R_LOVER, R_HELPER, R_WITCH, R_VILLAIN, R_GHOST, R_ELDER, R_CHILD, R_FOUNDER, R_COUNT };

struct Person {
    char first[24], last[32], title[16];
    u8 sex;                 /* 0 man, 1 woman */
    u8 age;
    short born, died;       /* years; died 0 if living */
    const char *job;
    short home;             /* place index or -1 */
    const char *eyes, *hair;
};

/* the player's traits, which the island's people weigh: what the player was
 * made with, and what their deeds have made of them since (0..50; see
 * rv_karma.h for which are shown and how they read). intellect is shown as
 * Intellect, wit as Guile, courage as Valour, agility as Nimbleness and
 * larceny as Light fingers */
enum Metric { M_CURIOSITY, M_KINDNESS, M_INTELLECT, M_STEALTH, M_STRENGTH, M_WIT, M_CHARM, M_PIETY, M_COURAGE,
              M_HONESTY, M_AGILITY, M_MERCY, M_LOYALTY, M_LARCENY, M_COUNT };
const char *metric_name(int m);
int metric_by_name(const char *w);   /* the data name, or one of the shown names; -1 if none */
/* the traits the player is shown, in the order shown; the rest (curiosity,
 * honesty, mercy, loyalty, larceny) are kept hidden */
enum { N_SHOWN = 9 };
extern const int SHOWN_TRAIT[N_SHOWN];

/* the kinds of being whose good opinion the player earns or loses */
enum Fac { FA_MEN, FA_WOMEN, FA_DEAD, FA_WITCHES, FA_FAIRIES, FA_BEASTS, FA_WILD, FA_COUNT };

enum Attitude { ATT_HOSTILE, ATT_NEUTRAL, ATT_FRIENDLY, ATT_AFFECTION };
enum NpcState { NS_LIVING, NS_GHOST, NS_WITCH, NS_UNDEAD };

enum {
    NF_MET = 1, NF_DEAD = 2, NF_FOLLOW = 4, NF_HIDDEN = 8,      /* hidden: not yet summoned or found */
    NF_GAVE = 16, NF_ANGRY = 32, NF_RIDDLE_OK = 64, NF_INTRO = 128, NF_FREED = 256, NF_STRUCK = 512,
    NF_WANT_KNOWN = 1024, NF_WAIT = 2048,     /* wait: kept on the shore by the opening */
    NF_SPOKE = 4096,                          /* an unseen ghost has spoken to the player first */
    NF_GLASS = 8192,                          /* a looking-glass has shown the player what they are */
    NF_WARY = 16384                           /* has the player down for a trickster */
};

struct Npc {
    const Rec *arch;
    Person p;
    short role;             /* a Role, or -1 for the islanders */
    u8 state;               /* NpcState */
    Look look;
    short place;            /* home */
    V3 home_pos;
    float home_yaw;
    u8 area;
    float hp_max;
    bool aggressive;
    float base;             /* attitude from the story: a villain starts low */
    float like[M_COUNT];    /* how much each of the player's metrics counts */
    short want;             /* item def wanted (trade, pay, gift), or -1 */
    short gives;            /* thing given when satisfied, or -1 */
    short step;             /* the step they are part of, or -1 */
    short riddle;           /* riddle record index, or -1 */
    u32 voice;              /* seed for their lines */
    u16 init_flags;         /* NF_ flags at the start */
    u8 drawn;               /* whom they could love: 0 the other sex, 1 their own (about one in ten) */
    u8 visitor;             /* come over from the mainland partway through (rv_visit.cpp) */
};

/* --------------------------------------------------------------- puzzles */

enum Tmpl {
    T_FOUND, T_HIDDEN, T_CONTAINER_KEY, T_CONTAINER_CODE, T_DOOR_KEY, T_FORCE, T_DIG, T_DARK, T_COMBINE,
    T_TRADE, T_PERSUADE, T_FISH, T_REACH, T_SEQUENCE, T_RIDDLE, T_GIVE_GHOST, T_CUT, T_FILL, T_BURN,
    T_SUMMON, T_PAY, T_ASSEMBLE, T_SIGNAL, T_COUNT
};
const char *tmpl_name(int t);

enum Where { IN_NOWHERE, IN_HS, IN_INV, IN_NPC, IN_GONE };

/* an item in the world */
struct Thing {
    short def;
    u8 where;
    short at;               /* the hotspot or npc holding it */
    short step;             /* the step that yields it, or -1 */
    short note;             /* for notes: the note it carries, or -1 */
    bool quest;             /* needed by the story */
    const char *name;       /* its own name (a note's, from its title), or 0 for the kind's */
};
const char *thing_name(int t);

enum { SF_DONE = 1, SF_KNOWN = 2, SF_SEEN = 4 };

struct Step {
    u8 tmpl, goal, points, depth;
    short thing;            /* what it yields, or -1 */
    short hs;               /* where it happens */
    short npc;              /* who, or -1 */
    short need, need2;      /* things it needs (the key, the tool, the gift, the ingredients), or -1 */
    short clue;             /* a note thing, or a hotspot with the clue (clue_hs), or -1 */
    short clue_hs;
    short pre[4];           /* other steps that must be done first */
    int npre;
    short parent;           /* the step this one serves, or -1 for a goal's need */
    u16 flags;
    u8 hints;               /* hints taken, 0..3 */
    char code[12];
    short riddle;
};

enum GoalKind { G_ESCAPE, G_LOVER, G_REST, G_BARGAIN, G_RESURRECT, G_KEEPER, G_COUNT };

struct Goal {
    u8 kind;
    short root[8];          /* the steps that are its needs */
    int nroot;
    short final_step;       /* the step that completes it, or -1 */
    bool known, done;
    const char *ending;     /* the ending it leads to */
};

/* a note's text, kept as the record and the variant chosen */
struct Note {
    const Rec *rec;
    short step;             /* the step whose clue it is, or -1 */
    short author;           /* a role, or -1 */
    u32 seed;
    char code[12];
    const char *spot, *spotm, *place, *item, *seq;
    bool mirror;            /* written backwards, to be read in a looking-glass */
};

enum { MAX_NPCS = 20, MAX_PERSONS = 120, MAX_THINGS = 400, MAX_STEPS = 200, MAX_NOTES = 80, MAX_GOALS = 6,
       MAX_PAINTINGS = 32 };

/* what a painting on a wall shows when looked at closely */
enum PaintKind { PK_PORTRAIT, PK_LANDSCAPE, PK_SEA, PK_STILL };
enum PaintLight { PL_DAY, PL_DUSK, PL_NIGHT, PL_STORM };
struct Painting {
    short hs;
    u8 kind, light;
    short npc, person;      /* a portrait's sitter: one of the island's people, or one of the dead */
    short place;            /* a landscape's or sea piece's place, or -1 (the island from the sea) */
    short item[3];          /* a still life's things (item defs), or -1 */
    short year;             /* when it was painted */
    short step;             /* the step whose clue it bears (its year), or -1 */
    bool roman;             /* the year on its plate in Roman numerals */
    char title[72];         /* what the brass plate says, before the year */
};

/* what a new game is made from */
struct NewGame {
    u32 seed;
    int difficulty;         /* 0 easy, 1 normal, 2 hard */
    int size;               /* 0 small, 1 middling, 2 large island */
    int theme;              /* -1 chosen by the seed, else a theme's index */
    int region;             /* -1 chosen by the seed */
    int hours;              /* 0: chosen by the seed (2..8), else the time allowed */
    int season;             /* -1 chosen by the seed, else SEASON_SPRING .. SEASON_WINTER */
    int continent;          /* -1 chosen by the seed, 0 Europe, 1 North America (a chosen region settles it) */
};
void newgame_defaults(NewGame *ng);

struct Story {
    NewGame ng;
    const Rec *theme, *region, *escape, *doom;
    bool american;          /* the island is in North America, else in Europe */
    int escape_kind;        /* an escape's index in the world builder's list */
    char island[48], village[48], church[64], saint[32], town[32], sea[40], coast[48], menace[24], ship[40];
    char menace_id[16];
    int season;             /* SEASON_SPRING .. SEASON_WINTER */
    float snow;             /* in winter, how much snow lies (0: a hard frost) */
    char month[12];
    int month_no;           /* 0 January .. 11 December */
    int year;
    float start_hour;       /* the clock at the start */
    float limit;            /* seconds allowed */
    const char *motive, *intro, *backstory[3], *secret, *title;
    const char *season_line;   /* what the season is like on the island, for the intro and the journal */
    const char *feast;         /* the feast or holy day of the month: "All Hallows' Eve" */
    const char *culture[8];
    int culture_w[8], nculture;

    Person player;          /* filled from the player's character */
    Look player_look;
    int calling;

    Npc npc[MAX_NPCS];
    int nnpc;
    short visitor;          /* the npc who comes over during the stay, or -1 */
    float visit_at;         /* when they come: a share of the time allowed */
    float visit_stay;       /* and how long they stay, in seconds */
    int carry;              /* the most quest things a greedy player carries at once */
    short role[R_COUNT];    /* the npc in each role, or -1 (the founder is a person: role_person) */
    short role_person[R_COUNT];
    Person person[MAX_PERSONS];   /* everyone: npcs first, then the dead */
    int nperson;
    short grave_person[MAX_HOTSPOTS / 8];
    short grave_hs[MAX_HOTSPOTS / 8];
    int ngrave;

    Thing thing[MAX_THINGS];
    int nthing;
    Step step[MAX_STEPS];
    int nstep;
    Goal goal[MAX_GOALS];
    int ngoal;
    Note note[MAX_NOTES];
    int nnote;
    int max_points;         /* all the points there are */
    int lover_grave;        /* hotspot, or -1 */

    /* where the player comes ashore, and what meets them there: the opening
     * gives the first of the goals, and the rest are found on the island */
    V3 spawn_pos;
    float spawn_yaw;
    short spawn_place;
    const Rec *opening;
    short open_goal;        /* the goal it gives, or -1 */
    short open_npc;         /* the person waiting there, or -1 */
    short open_thing;       /* the paper lying there, or -1 */
    char vehicle[48], vehicle_place[64];
    Painting paint[MAX_PAINTINGS];
    int npaint;
};

extern Story g_story;

/* make the story and its world; false if it could not be made */
bool story_make(const NewGame &ng, const Person &player, const Look &look, int calling, const Quality &q);
/* play the story through: false (and why) if a goal cannot be reached */
bool story_solve_check(char *why, int cap, bool verbose);
/* hotspot grave -> the person buried there, or -1 */
int story_grave_person(int hs);
/* hotspot -> its painting's subject, or 0 */
const Painting *story_painting(int hs);
/* a painting's sitter, or 0 */
const Person *painting_sitter(const Painting *p);
/* "MDCCCXLIII" */
void roman_year(int y, char *out, int cap);
/* a person in a role (npc or not), or 0 */
const Person *role_person(int role);
Npc *role_npc(int role);
/* for tests */
u32 story_hash();
void story_summary(char *out, int cap);
void story_dump();
/* the frontier of a goal's need: the first step that can be done now, or -1 */
int step_frontier(int s);
bool step_ready(int s);        /* everything it needs is done */
/* the thing a step needs that the player must bring, or -1 */
int step_task(int s, char *out, int cap);   /* what to do, for the tracker */
void step_hint(int s, int level, char *out, int cap);

/* ---------------------------------------------------------------- text */

/* what a template may speak of besides the story's globals */
struct TextCtx {
    const Person *speaker, *subject, *dead;
    const char *item, *target, *place, *spot, *spotm, *code, *seq, *want, *tool, *answer;
    u32 seed;
};
void ctx_clear(TextCtx *c, u32 seed);
/* the context a note's text is expanded in */
void note_ctx(int note, TextCtx *c);

/* expand {...} in a template */
int text_expand(char *out, int cap, const char *tmpl, const TextCtx *c);
/* expanded into the frame arena */
const char *text_frame(const char *tmpl, const TextCtx *c);
/* one of a record's lines for key (or for key.<season>), chosen by seed, expanded */
const char *rec_text(const Rec *r, const char *key, const TextCtx *c);
/* an entry of a list or of the list for the season (id.autumn), chosen by
 * h, not expanded; 0 if neither has any */
const char *season_line(const char *list_id, u32 h);
/* "a lantern" -> "A lantern" in place */
void text_cap(char *s);
/* "a crowbar" -> "crowbar" (no article) */
const char *item_bare(const char *name);
const char *person_name(const Person *p, char *buf, int cap);   /* "Miss Eliza Thorne" */
/* names heard: while learning is on, each person a template names by name
 * (not merely "she" or "the widow") is passed to the hook. On by default;
 * off while the story is made and for the player's own lines. */
typedef void (*TextHeardFn)(const Person *p);
void text_set_heard(TextHeardFn fn);
int text_learn(int on);   /* sets it; returns what it was */

#endif
