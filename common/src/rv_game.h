/* Revenant Risen: the game being played. The player and the camera, the
 * island's people and what they think of the player, inventory and the
 * verbs, dialogue, combat, the clock and the coming catastrophe, the score,
 * the endings, and saving.
 * GPL-3.0-or-later; see LICENSE.
 */
#ifndef RV_GAME_H
#define RV_GAME_H

#include "rv_story.h"
#include "rv_sky.h"

/* ------------------------------------------------------------ settings */

struct Settings {
    u32 magic;
    /* graphics */
    int detail;            /* 0..3 */
    float view;            /* metres drawn */
    float flora;           /* density of trees and plants */
    float render_scale;    /* share of the window's pixels drawn */
    int fog;               /* 0 thin, 1 normal, 2 thick */
    bool show_fps;
    bool reflections;      /* mirrors show what is before them */
    /* input */
    float mouse_sens;
    bool invert_y;
    bool click_move;
    bool edge_hold;        /* hold the left button to keep walking */
    /* gameplay */
    bool autohide;         /* fade the interface when the mouse is still */
    bool tracker;          /* show the quest tracker */
    bool subtitles_slow;   /* keep messages up longer */
    int difficulty;        /* the default for a new game */
    int size;
    bool glints;           /* sparkles over things lying in the open */
    /* sound */
    float master, sfx, music;
    bool music_on;
    float ui_vol;          /* the interface's clicks and rustles */
};
extern Settings g_set;
void settings_defaults();
void settings_load();
void settings_save();
Quality settings_quality();

/* the player's own character, kept between games */
enum Calling { CALL_GENTLEMAN, CALL_SCHOLAR, CALL_DOCTOR, CALL_CLERIC, CALL_ARTIST, CALL_SAILOR, CALL_SPIRITUALIST,
               CALL_WIDOW, CALL_COUNT };
const char *calling_name(int c);
const char *calling_desc(int c);

struct Character {
    u32 magic;
    char first[24], last[32];
    u8 sex, age, calling, pad;
    Look look;
    u8 spend[N_SHOWN];      /* the player's own points, one count per shown trait (rv_karma.h) */
};
extern Character g_char;
extern bool g_char_exists;
void char_defaults(Character *c, u32 seed);
bool char_load();
void char_save();

/* ------------------------------------------------------------ the game */

enum Verb { V_WALK, V_LOOK, V_TAKE, V_OPEN, V_SEARCH, V_USE, V_TALK, V_ATTACK, V_READ, V_PRAY, V_GO, V_LIGHT,
            V_EXAMINE, V_UNCOVER, V_INVOKE, V_UNLOCK, V_LOCK, V_PET, V_FEED, V_COUNT };
/* the scene window's subject when it is a glass held in the hand */
enum { HS_HAND_GLASS = -2 };
const char *verb_label(int v);

struct NpcRt {
    V3 pos;
    float yaw;
    u8 area;
    float hp;
    u16 flags;
    float regard;          /* what the player's dealings with them have earned */
    Pose pose;
    float bark_t, attack_t, think_t;
    const char *bark;
    CharModel model;
    bool model_ok;
    float alpha;
    V3 dest;
    u16 asked;             /* the topics already raised with them, one bit each */
    u16 asked_about;       /* the people already asked about, one bit per role */
    short help_step;       /* the step asked about for help, plus one; 0 for none */
    s8 help_att;           /* their attitude when asked */
    u8 tried[8];           /* the trait checks tried on them: the trait's word plus one when it
                            * failed (tried again only once the word rises), 0xff once won */
    u8 love;               /* a Love (rv_love.h) */
};

enum ChoiceKind { CH_TOPIC, CH_GIVE, CH_ANSWER, CH_ENDING, CH_FOLLOW, CH_LEAVE, CH_RELEASE, CH_BYE, CH_CODE_OK,
                  CH_CHECK,    /* a trait check: arg is which (rv_game.cpp's CK_) */
                  CH_LOVE,     /* words of love: arg is which (rv_love.cpp) */
                  CH_VISIT };  /* to the visitor from the mainland: arg is which (rv_visit.cpp) */

struct Choice {
    u8 kind;
    u8 topic, tone;
    short arg;             /* thing, answer index, ending */
    char text[160];
};

struct Dialog {
    bool open;
    int npc;               /* or -1 for a riddle carved on something */
    int hs;
    char who[64];
    char line[700];
    Choice ch[10];
    int nch;
    int riddle;            /* the riddle being asked, or -1 */
    int answer;            /* which choice is right */
};

/* what the interface shows in the middle of the screen */
enum Popup { POP_NONE, POP_EXAMINE, POP_NOTE, POP_CODE, POP_INTRO, POP_ENDING, POP_DEPART, POP_SCENE };

struct Msg {
    char text[300];
    float t;
    Col col;
};

enum { MAX_INV = 64, MAX_MSG = 6, BAR_N = 12 };

/* the visitor from the mainland (rv_visit.cpp) */
struct VisitRt {
    u8 stage;              /* a VisitStage */
    u8 flags;              /* VF_ */
    u8 verdict;            /* what they made of the player when they met */
    u8 victim;             /* whom it was done to, for the words, or 0xff */
    float t;               /* seconds on the island */
    float ask_t;           /* until they next ask about */
    float chase_t;         /* seconds spent after a fugitive */
};

struct Game {
    bool active;           /* a game is going */
    bool over;
    const char *ending;    /* the ending reached */
    char ending_text[1600];
    char ending_title[64];
    float played;          /* seconds played */
    float clock;           /* hours, 0..24 */
    /* the player */
    V3 pos;
    float yaw;
    int area;
    float hp, hp_max;
    Pose pose;
    bool sneak, run;
    float jump_y, jump_v;    /* a jump: height over the ground, and rising speed (not saved) */
    CharModel model;
    bool model_ok;
    V3 path[64];
    int npath, ipath;
    int go_hs, go_npc, go_verb, go_thing;   /* what to do on arriving */
    float stuck;
    float wade;            /* seconds in deep water */
    int warned_sea;
    float metric[M_COUNT];
    float stand[FA_COUNT];  /* the good opinion of each kind of being, -50..50 */
    float agile_t;          /* since a jump last made the player more agile */
    /* locks tried bare-handed (forced by strength, climbed to by agility)
     * and the trait's word plus one when they held */
    short ltried_hs[32];
    u8 ltried_lv[32];
    int nltried;
    int score;
    int inv[MAX_INV];
    int ninv;
    int bar[BAR_N];        /* the bar along the bottom of the screen: things carried, or -1 for an empty place */
    int held;              /* the thing the cursor holds, or -1 */
    /* what the player has about them, besides the clothes they came in */
    int wield;             /* the weapon in hand, or -1: bare hands */
    int charm;             /* the thing worn at the throat or on the hand, or -1 */
    bool charm_spent;      /* a holy charm that has already turned death aside */
    bool lamp_shut;        /* the lights carried are shuttered */
    bool hat_off, specs_off;
    NpcRt npc[MAX_NPCS];
    /* the camera */
    float cam_yaw, cam_pitch, cam_dist;
    V3 cam_eye, cam_at;
    float shake;
    /* the interface's business */
    Dialog dlg;
    int popup;
    int pop_thing, pop_hs, pop_note;
    /* POP_SCENE: what was said of the thing looked at closely */
    char pop_text[4][320];
    Col pop_col[4];
    int pop_ntext;
    int pop_glass;          /* the glass held up, for the hand-glass window */
    bool pop_mirrored;      /* the note open is written backwards, and no glass is at hand */
    float pop_t;           /* how long the window has been up */
    char code_buf[12];
    int code_len;
    Msg msg[MAX_MSG];
    int nmsg;
    char seq_buf[12];      /* stones pressed so far */
    int seq_place;
    u8 note_read[MAX_NOTES];
    u8 visited[MAX_PLACES];
    int doom_stage;
    float death_t;         /* counting down to an ending */
    const char *pending_ending;
    bool released, rested, bargained, resurrected;
    bool opened;           /* the opening has given its quest */
    u8 told;               /* how much of the island's past the islanders have told */
    u32 known;             /* the people the player has heard named, one bit per person */
    int dark_warned;
    int last_place;
    float lit_t;
    /* what the game was made with, for saving */
    Quality quality;
    Character who;
    int base_nhs;          /* hotspots the world was made with; later ones are things put down */
    VisitRt visit;
};
extern Game g_game;
extern Sky g_sky;

bool game_new(const NewGame &ng);
bool game_new_q(const NewGame &ng, const Quality &q);
void game_free();
void game_update(float dt);
/* the island's sounds fade out while the game does not run (the menu) */
void game_hush(float dt);
void game_draw(int w, int h);
void game_camera(M4 *view, M4 *proj, int w, int h);

/* What the player wears and carries ready: the clothes they came in (a
 * hat and spectacles can be taken off), a weapon in hand, a light that can
 * be shuttered (no light, but harder to see at night), and a charm worn
 * (one that is holy blunts the blows of ghosts and the dead, and turns
 * death aside once). */
enum Slot { SLOT_HEAD, SLOT_EYES, SLOT_BODY, SLOT_HAND, SLOT_LIGHT, SLOT_WORN, SLOT_COUNT };
const char *slot_name(int slot);
int game_lamp();                   /* the light carried, or -1 */
bool game_lamp_lit();              /* a light carried and not shuttered */
bool game_can_wield(int t);
bool game_can_wear(int t);
void game_wield(int t);            /* -1: put it away */
void game_wear(int t);             /* -1: take it off */
void game_lamp_toggle();
void game_hat_toggle();
void game_specs_toggle();
void game_dress();                 /* the player's model, from their look and what they have taken off */
bool game_charm_holy();            /* a holy charm worn, not yet spent */
/* the plain name of what is worn in a clothing slot ("a top hat", "a frock
 * coat", "spectacles"), or 0 if nothing is */
const char *game_clothes(int slot);

/* what is under the mouse */
struct Pick { int hs, npc; float t; V3 ground; bool has_ground; };
Pick game_pick(float mx, float my, int w, int h);
/* the verbs that make sense for a hotspot or person, default first */
bool npc_visible(int n);
/* a soft shadow on whatever lies under p (the ground, a floor), fainter and
 * wider the higher p is above it */
void shadow_under(MB &b, V3 p, int area, float rx, float rz, float yaw, float alpha);
/* People are solid to one another, the player included (ghosts pass
 * through and are passed through): pushes a step that would end inside
 * someone back out, steering a head-on walker to its right. self is the
 * mover: an npc, -1 the player (who shoves people gently aside, as does an
 * npc with shove: the law running the player down), -2 an animal. True
 * when it touched someone. */
bool people_push(V3 *p, V3 from, int self, int area, float r, bool shove = false);
int game_verbs(int hs, int npc, int *out, int cap);
const char *game_hs_label(int hs, char *buf, int cap);
const char *game_npc_label(int npc, char *buf, int cap);

/* doing things */
/* which building someone standing at p is in, -1 out of doors: as
 * World::inside, but one in the opening between two rooms of a building
 * is in it, and is reached from those rooms, not from out of doors. (The
 * player's own place, and where they may stand, still go by World::inside,
 * as the paths do.) */
int game_side_at(V3 p, int ar);
void game_walk_to(V3 p);
int game_dev_visit(int n);    /* testing: into the n-th building */
int game_dev_bkind(int b);    /* testing: the kind of building b */
int game_dev_stairs(int k);   /* testing: take the k-th stairs here */
int game_dev_thing(int k);    /* testing: beside the k-th thing laid on furniture */
int game_dev_examine(int k);
/* a glass that can be held up and looked into */
bool game_is_glass(int t);
/* a glass to read backwards writing by: one carried (its thing), or a clear
 * looking-glass close by (-2); -1 if none */
int game_glass_at_hand();
void game_look_glass(int t);
void game_draw_hand_glass(int x, int y, int w, int h, int sh);  /* testing: before the k-th painting, or the (k-1000)th mirror, and examine it */
int game_dev_give(int n);
void game_dev_hold(int t);              /* put this thing in the bag */
int game_dev_die();     /* testing: n things into the bag */
void game_act(int verb, int hs, int npc, int thing);     /* walk there first if far */
void game_use_thing(int thing, int hs, int npc);         /* the held thing on something */
void game_combine(int a, int b);
void game_examine(int thing);
void game_drop(int thing);
bool game_has_thing(int thing);
/* the bar: a thing put in a place on it (taken from any other place; the
 * place's old thing goes to where this one was, or off the bar), or taken
 * off it; the first empty place, or -1 */
void game_bar_put(int thing, int slot);
void game_bar_take(int thing);
int game_bar_slot(int thing);
void game_bar_fix();
/* what sort of thing it is: its item's classes, IC_QUEST while the story
 * still wants it, IC_PAPER for any thing carrying a note */
u32 game_thing_classes(int thing);
void game_spend(int thing);                              /* out of the bag for good */
bool game_thing_wanted(int thing);                       /* the story still needs it */
void game_dialog_choose(int i);
void game_code_key(int ch);                              /* a digit or note for the code panel */
void game_code_submit();
void game_close_popup();
void game_attack(int npc);
void game_message(const char *text, Col c);
void game_messagef(const char *fmt, ...);

/* reputation */
int npc_attitude(int npc);           /* an Attitude */
/* How a ghost shows itself, chosen by the seed among what its archetype
 * allows ("ghost: glow 3 faint 2 light 1 unseen 1 seeming 1 fitful 1"):
 *   glow     a body that shines and lights what is about it
 *   faint    a body so faint it is barely there
 *   light    a light and no body
 *   unseen   nothing to see at all
 *   seeming  solid as the living, but for a flicker now and then
 *   fitful   unseen, but now and then there as plain as anyone, for a while
 * -1 for anyone who is not a ghost. */
enum GhostForm { GF_GLOW, GF_FAINT, GF_LIGHT, GF_UNSEEN, GF_SEEMING, GF_FITFUL, GF_COUNT };
int ghost_form(int npc);
void ghost_colour(int npc, float *rgb);  /* the colour of its light ("glow: rrggbb") */
/* how much a seeming ghost is flickering, or a fitful one is there, 0..1;
 * 0 for the other forms */
float ghost_presence(int npc);
/* nothing of them to be seen just now (unseen, or fitful and away) */
bool ghost_hidden(int npc);
extern int g_dev_ghost_form;          /* testing: every ghost in this form, or -1 */
/* a ghost that cannot be seen speaks to the player first, out of the air
 * beside them: the dialogue opens as if the player had spoken to it */
void game_ghost_speaks(int npc);
/* someone come over to demand an answer: the dialogue opens on their
 * demand, and the player must answer it or walk away */
void game_npc_demands(int npc, const char *line);
float npc_regard(int npc);
void rep(int metric, float amount);

/* the tracker */
int game_tracker(char lines[][200], int *indent, int *steps, int cap);   /* returns line count */
const char *goal_title(const Goal &g, char *buf, int cap);
void game_hint(int step);            /* take the next hint for a step */
int hint_cost(int level);
bool step_is_done(int s);

/* light in the dark */
bool game_has_light();
bool game_dark_here();

/* places on the map */
int game_place_at(V3 p);
/* the journal's likeness of a place: drawn into the box x, y (from the top
 * left), w by h pixels of a screen sw by sh, from a vantage chosen once to
 * see it clear of trees and hills, by a fixed soft daylight (a place below
 * ground by lamplight). The caller clears the depth first and puts back
 * its own viewport and camera after. */
void game_draw_place(int place, int x, int y, int w, int h, int sw, int sh);
/* a fixed thing as it stands, seen from in front of it, for the Examine
 * window (pixels from the top left) */
void game_draw_spot(int h, int x, int y, int w, int ht, int sw, int sh);
/* a painting's picture, close to: its sitter, its view or its still life
 * (the sky of a view is painted behind it first: painting_sky's colours) */
void game_draw_painting(int h, int x, int y, int w, int ht, int sw, int sh);
void painting_sky(int light, float *top, float *bottom);
/* what a painting's brass plate says: "Lady Isolde Varley, MDCCCXLIII" */
void painting_plate(int h, char *out, int cap);

/* the ending's score bonus */
int ending_points(const char *id);

/* saving: a blob of the game's changes from its seed */
int game_save_blob(u8 *out, int cap);
bool game_load_blob(const u8 *data, int len);
/* the island made again at another quality, the game going on as it was */
bool game_regrade(const Quality &q);
bool game_save_slot(int slot);
bool game_load_slot(int slot);
bool game_slot_info(int slot, char *out, int cap);       /* false if empty */
void game_slots_clear();                                /* forget every saved game */
void game_export();
/* a person named in something shown to the player: now heard of */
void game_heard(const Person *p);
/* the player has heard of them, or met them and been told their name */
bool game_knows(int n);
/* for rv_love.cpp: a choice in the open dialogue, and a line of the answer */
void game_dlg_add(int kind, int arg, const char *text);
/* for rv_visit.cpp: end the game, the ending about person who (or -1);
 * and open the dialogue with person n, as if the player had spoken first */
void game_end(const char *ending, int who);
void game_dialog_open(int n);
void game_dlg_line(const char *s);
void game_import(const u8 *data, u32 len);

#endif
