# Revenant Arisen: design notes

## Targets

The game is written for a 60 MHz SPARCstation 10 with ZX graphics under Sun
XGL first, and for WebGL second. The same sources are meant to build for both.
Several XGLQuake findings shape the engine:

- **Polygons are the cost, not pixels.** The ZX transforms and lights in
  hardware, but each primitive call costs a great deal on the host. Meshes are
  built once and drawn whole, as few calls per frame as possible: terrain in
  chunks, each building as one mesh, props merged per chunk.
- **No textures.** Colour comes from vertex colours and lighting: a sky and
  ground hemisphere, the sun or moon, four point lights (lamps, fires,
  lanterns) and linear fog. Glass, water, ghosts and the HUD use alpha
  blending.
- **24-bit colour and a z-buffer.** The HUD is drawn in 2D with Hershey
  stroke fonts, which look like XGL's own stroke text. Inventory icons are the
  items' 3D models drawn in small viewports.
- **Sound is software FM,** two-operator voices mixed by the CPU into a
  buffer. This is the same approach as xglbench's cgsixdemo, and it needs
  nothing from the sound hardware but a DAC.

The Graphics settings scale the world for the machine: detail 0-3, view
distance, flora density, fog and render scale. At detail 0 a person is about
200 triangles, and a scene of a few thousand triangles stays playable on the
SS10.

## Language

C++98 with no standard library, exceptions, RTTI, `new` or global
constructors. This builds with g++ 4.x on Solaris and with clang for
WebAssembly. Memory comes from three arenas:

- **perm:** the database, fonts and sounds.
- **world:** one island, freed whole when the game ends.
- **frame:** scratch, reset every frame.

Data structures are plain structs and `Array<T>`. Randomness is a seeded
`Rng` with named streams, so a change to how one part of the generator uses
random numbers doesn't disturb the others.

## Platform interface

`common/src/rv_plat.h` is the only contact with a platform. It covers:

- mesh creation and drawing with flags (unlit, blended, no depth, two-sided,
  no fog, additive);
- lights, camera and viewport;
- key-value storage for saves and settings;
- file export and import;
- opening a URL;
- logging and entropy.

The platform calls back into the core through `rv_boot`, `rv_frame`, the input
events and `rv_audio` (fill the sound buffer).

`web/revenant.js` implements it with WebGL 1, WebAudio and `localStorage`.
`web/wasm_glue.cpp` holds the few compiler intrinsics a freestanding
WebAssembly build needs.

## Generation, from seed to story

1. **Terrain** (`rv_terrain`): an island mask from layered noise and a
   coastline shape, then hills, marsh, woods, streams, ponds and beaches.
   Islands come in three sizes (about 190, 240 and 300 m across the radius,
   give or take a tenth), three reliefs (low, rolling, high) and four forms:
   round, long and narrow, twin (two unequal lobes joined by a neck, each with
   its own hill) and bay (a round island bitten by a sheltered bay, turned
   away from the cliffs). A wetness setting tips the land toward marsh or
   dry heath. Larger islands carry more places and more things to find.
2. **Places** (`rv_world`, `rv_build`): the theme and region choose which
   places the island needs and which it may have. Each place is set where the
   land suits it (a lighthouse on a headland, a fisher's hut by a pond), then
   paths join them. Buildings are made from boxes, prisms, gables, spires,
   cylinders and arches, at a detail set by the settings. Each place carries
   hotspots, the things you can act on: doors, graves, altars, mechanisms,
   containers, spots to search or dig, water and fires.
   Every opening in a wall at floor level is a doorway. Furniture and outdoor
   props are moved out of the space in front of and behind each doorway, and
   every prop that should stop the player has a collider. The path finder
   walks the 1 m grid outdoors and within a building, and goes in and out of
   buildings through their doorways, square through the middle.
3. **Story** (`rv_story`): the theme supplies a premise, the goals (escape,
   a lover among the dead, laying a ghost to rest, a bargain, resurrection,
   staying as keeper) and roles. The character generator casts people in
   those roles from the name lists of the region's cultures. Each goal is
   worked backwards into steps. A locked boat needs a key, the key lies in a
   tomb, the tomb opens to a code, and the code is written in a note, which
   must itself be found. Depth and the kinds of puzzle depend on the
   difficulty.
   The generator plays each layout through, taking everything free before
   using anything, and rejects layouts that need more than 8 quest items
   carried at once. So there is always an order of play that never holds
   more than 8. The bag itself holds up to 64 things, quest items, trinkets
   and notes alike, and scrolls with the wheel or its arrows. A player who
   gathers for every storyline at once can end up holding more than 8 quest
   items (the test reports the worst case, 9 in 80 islands). Once the story
   is done with a key or tool, it is left behind.
   A spring or font used to fill a vessel can serve several fillings, but is
   never given a lock or used for anything else.
   Only one goal is known at the start. An opening (`openings.txt`) gives it:
   a person waiting where the player comes ashore, a paper, or an object
   lying at their feet. The tracker reads "Investigate the ..." until the
   player talks to the person, reads the paper or examines the object. The
   other goals are found on the island.
4. **Check** (`tools/rvtest`): every story is solved by search before it is
   played, and the test plays the escape through with the game's own actions,
   starting with the opening.

## Play

`rv_game` runs the island:

- movement and collision, people's movement and moods, combat;
- the verbs (look, take, open, search, read, use, talk, pray, attack);
- the story steps, score and endings, and the clock and catastrophe;
- dialogue: each question is put to each person once. Asking for help comes
  back only when there is something new in it: another matter, a riddle to
  try again, or a refusal they might now take back. A threat comes back
  when it would now work.

Walking to something stops once it is in reach from the side it is on; a
thing set into a wall belongs to the room it faces, and nothing is reached
through a wall. Indoors the camera comes closer and looks down more steeply.
Walls between the camera and the player, and the roofs of buildings the
player is in or behind, fade to a faint outline so the player stays in view.
Things lying in the open glint with a few small winking stars, seen from up
to 48 m away and fading in from 32 m.

`rv_hud` draws the clock, tracker, inventory, dialogue and pop-ups, and turns
the mouse into actions. `rv_app` holds the menus, the character designer and
settings. `rv_save` holds the save files.

A save records the seed and settings that made the island, along with what
has changed since: where things are, what is open, solved or taken, people's
states and regard, and the clock. Loading builds the island again from the
seed and then applies those changes. Each save carries a version number;
when a change to the generator would build a different island from the same
seed, the version goes up and older saves are refused rather than loaded onto
the wrong island.

## Reputation

Your actions add to hidden measures: curiosity, kindness, cruelty,
cleverness, courage, honesty, stealth, strength, piety and charm. Each person
weighs those measures by their own tastes, adds what your dealings with them
have earned, and becomes hostile, neutral, friendly or affectionate. Help,
trades, secrets and some endings depend on that attitude.
