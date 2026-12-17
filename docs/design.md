# Revenant Risen: design notes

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
  no fog, additive, depth only);
- lights, camera, viewport, a scissor box and the front-face winding (the
  last two for drawing the world reflected in a looking-glass);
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
   Islands come in three sizes (about 160, 200 and 250 m across the radius,
   give or take a tenth), three heights (low, rolling, high) and four forms:
   round, long and narrow, twin (two unequal lobes joined by a neck, each with
   its own hill) and bay (a round island bitten by a sheltered bay, turned
   away from the cliffs). Inside the coast the land rises in one of five
   ways: one hill in the middle, a spine of high ground, two to four hills
   apart, a flat-topped upland with a steeper edge, or low and rolling
   ground. The tops are heather, open turf or a wooded crown; steep banks are
   bracken and heather or rough turf, and only cliffs show bare rock. Stony
   ground comes in patches, low or high, where the soil is thin and dry:
   olive turf with gorse and heather, a rock now and then and very seldom a
   boulder. Gardens are hedged from stone pier to stone pier, with a pair
   of ball-topped piers at the way in; a churchyard wall has a pier at each
   corner and at its gate. A wetness
   setting tips the land toward marsh or dry heath. Larger islands carry more
   places and more things to find. A place with no fixed neighbour leans
   toward open ground, so no corner is left empty, and the player comes
   ashore at whichever beach, wreck or quay has the most of the island in
   sight of it, with gulls and crows (or bats, after dark) about the landing.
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
   The inn's tables run from front to back with chairs along their sides,
   leaving an aisle from the door to the bar and room to walk round each.
   An inn's sign is painted after its name has been chosen
   (`paint_inn_signs`): its words pick a picture (a ship, a crown, a bell, a
   dolphin, a black dog, a rising sun, grapes, crossed keys, and so on; a
   name with none falls back to a tankard or an anchor) on a board of one of
   six colours, drawn on both faces from flat shapes.
   Windows stand in rows and columns: each upper window is over a lower one
   (over the door, above), and a column goes without only where something is
   in the way, such as the inn's stairs up its east end. A wall's faces are
   built on a grid cut at every opening's edges (`wall_grid`), so each piece
   meets its neighbours corner to corner and the wall reads as one surface;
   the bands above and below a storey, and the gable over them, are cut at
   the same places.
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
   is done with a tool, it is left behind. A key stays in the bag: it opens
   its own door or box, and can lock it again; a key is never put inside
   what it opens. Each objective in the tracker carries the reason for it,
   taken from what it serves ("Find a coil of rope, to reach up to the
   chimney breast"; "Find the poem ...; it tells where a pot of pitch is
   hidden"), and learning a goal prints its first objectives at once.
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

### Europe or America, and how each builds

Every island lies on one side of the ocean, by a draw of its own from the
seed: three in five off the coasts of Europe, two in five off North America
(or as the New Island page says). A region is then drawn on that side, and
the region's `build` line names the manner its people build in:

| Manner | Where | What it looks like |
| --- | --- | --- |
| british | Cornwall, Devon, Pembroke, Mann | whitewash, rubble or ashlar; slate or thatch; sash windows; half-timbered houses |
| celtic | the Hebrides, Orkney, Connemara | grey stone or harled walls, slate, thatch or turf, crow-stepped gables |
| french | the Channel Islands, Brittany, Normandy | granite or cream limestone, half-timbering, casements with painted shutters |
| lowland | Frisia, Heligoland, Denmark | brick with white dressings, red pantiles, stepped gables, tarred boards |
| nordic | Norway, Sweden | red or ochre boarding with white corner boards, log walls, turf and shingle roofs |
| american | Maine, Nantucket, Nova Scotia, the Great Lakes | clapboard and grey shingles, corner boards, shutters, verandas |

`style_section()` in `rv_build.cpp` gives each part of a building its walls,
roof and dressings from the manner and from what the building is (a humble
cottage, a house, a great house, a church or a shed). The plan, the doors
and the furniture of a building are the same in every manner; what changes
is what it is built of and how it is finished. Where the manner asks for
more than that, the builder has its own forms:

- **Cottage:** thatched, slated, turfed or shingled; in America a
  gambrel-roofed or dormered Cape house.
- **Inn:** stone, plaster, brick, half-timber or clapboard; American inns
  are often gambrel-roofed.
- **Great house:** one plan, eight forms. Georgian or Gothic in England; a
  baronial tower house with crow steps and corner turrets in the Celtic
  lands; a château with four round towers and a steep hipped roof in
  France; a brick house with stepped gables in the Low Countries; a painted
  timber manor in the North; and in America a Queen Anne house with a corner
  turret, a veranda and a cross gable, or a Second Empire house with a
  mansard roof, dormers and an entrance tower.
- **Church:** stone, with pointed windows of stained glass, a pointed
  doorway, buttresses between the windows and a tower with battlements and
  pinnacles, a spire or a low cap. In the North it may be whitewashed with
  stepped gables, or boarded; in America it is most often a white boarded
  meeting house with clear glass and a belfry under a slender spire, less
  often fieldstone or brownstone Gothic. Ruins are always stone.
- **Windmill:** a round stone tower mill, or where they build in wood or
  brick an eight-sided boarded smock mill on a low base.
- **Castle:** the stone of the country, with a gate between two drum
  towers. America has no castles: there it is an old fort of the colonial
  wars, lower, with a blockhouse where the keep would be, and the abbey is
  the ruin of a mission (`castle.america` and `abbey.america` in
  `places.txt` hold their names and descriptions).

A theme with a `continent` line is told only on that side (the Bleeding Nun
keeps to Europe).

### Levels of detail

The Detail setting has five levels, and every one is a whole game: the
walls, floors, colliders, doors, windows, furniture and hotspots of a
building are the same at all of them, so nothing about play depends on it.

A change on the Graphics page (detail, view distance, trees and plants)
takes effect at once. With a game in progress the island is made again at
the new quality (`game_regrade`: a save to memory and a load at a forced
quality, which keeps the player, the story and the message log), and a
"Keep these settings?" panel counts down five seconds. Accept (or Enter)
keeps them; Reject, Escape or the count running out puts the old settings
back and makes the island again as it was. The trees and plants, whose
number is one of those settings, grow last (`World::finish`), once the story
has laid out its things and its people; no tree or stone stands on a
hotspot, where the player wakes or where anyone lives, and nothing the
story placed ever stepped round a plant, so it is the same story at every
setting.

| Level | Adds | A great house, outside |
| --- | --- | --- |
| 0 Lowest (Sun ZX) | the bare shell: walls, openings, roofs, chimneys | about 2,000-2,300 triangles |
| 1 Low | glazing bars and sills, half-timber frames, thatch with thickness, dormers | about 3,500 |
| 2 Medium | dressings: surrounds, shutters, door cases, quoins, cornices, string courses, bargeboards, steps | about 5,300 |
| 3 High | fine ornament: mouldings, brackets, cresting, louvres, a clock, roof courses, chimney pots | about 7,000 |
| 4 Finest (Elite3D) | the same, rounder and finer, and seen from farther off | about 7,000-17,000 triangles |

Curved things (arches, round towers, spires) take more segments as the
level rises. The fine ornament of levels 3 and 4 is kept in meshes of its
own ("trim": one for each wall, one for each roof, one for a building's
outer parts) and is drawn only within 52 m at level 3 and 70 m at level 4,
so the far side of the island costs no more than at level 2. Ornament makes
its random choices from a generator of its own, so that an island is the
same island at every level.

Roofs are laid as planes that pass through the tops of the walls they
stand on, and a wall that ends against another building part is carried on
into it, so no level leaves a gap to see daylight through.
`tools/bldview` checks this: it casts rays out of every roofed room in all
directions and reports any that reach the sky (see the README).

### Seasons

The season is chosen first, before anything else is made, from a hash of
the seed with its own salt (`season_of_seed` in `rv_base`): autumn two times
in five, spring, summer and winter one each. It draws nothing from any Rng
the rest of generation shares, so the terrain, places and people are the
same island in every season; the New Island page can override it (kept in
`NewGame.season`, so in saves). A winter island also has a depth of snow
from the seed (`season_snow`): snow lying on about three in five, a hard
frost on the rest. `plan_story` sets `Story.season`, `Story.snow`, a month
of the season and its feast (`seasons.txt`), and the globals `g_season` and
`g_snow`, which the builders read as they make the world:

- **Props** (`rv_props`): the broad-leaved trees, hedges, brambles, ferns
  and grass take the season's colours (fresh green and blossom on hawthorn
  and apple in spring; dark green in summer, with a few green apples;
  russet, gold, orange, brown and scarlet in autumn, chosen per tree, with
  ripe apples and windfalls; bare limbs in winter, with a few haws and holly
  berries). Each variation is chosen by a hash of the prop's seed
  (`phash`), never by an extra draw, so a prop keeps its shape in every
  season. Evergreens (yew, pine, fir, cypress, holly) stay green. Two plants,
  meadow flowers and wood flowers, are primroses and bluebells in spring,
  poppies and foxgloves in summer, harebells, heather and lords-and-ladies'
  berries in autumn, and snowdrops in winter.
- **Snow** (`MB::snow`): a mesh builder with snow set whitens every face
  whose world normal points up, the more the flatter; chunk props, roofs and
  the outsides of buildings are built so in winter (snow lying, or a lighter
  hoar frost).
- **Ground** (`rv_terrain`): each grid point's colour is turned for the
  season (`season_ground`): bright in spring, yellowing and going to hay in
  summer, tawny in autumn with fallen leaves painted under every
  broad-leaved tree (`Terrain::drop_leaves`), dun in winter, then snow or
  frost on what faces the sky above the tide, trodden to slush on the paths.
  The pond freezes in winter; the sea is greyer in autumn and leaden in
  winter.
- **Flora** (`rv_world`): the scatter is drawn as before, and then some
  ferns become wood flowers or toadstools and some grass meadow flowers, by
  the plant's own seed and the season. Bare winter trees cast a thin shade.
- **Sky** (`Sky::set_season`): sunrise and sunset about 6 and 19.30 in
  spring, 4.30 and 21.30 in summer, 7 and 17.30 in autumn, 8 and 16 in
  winter; the sun climbs high in summer and stays low in the south in
  winter. The game's weather roll (one draw, as before) is read by season:
  spring is bright with showers that come and go, summer mostly fair with a
  thundery spell now and then, autumn rain, fog and gales, winter hard frost,
  grey skies, snow and the odd blizzard. What falls is drawn about the camera
  (`Sky::draw_fall`): rain as streaks, snow as flakes. People's night and
  dusk (`night()`, `dusk()` in `rv_life`) and the clock's sun and moon follow
  the season's hours. Catastrophes may darken the sky into a blizzard, a
  great frost or a gale.
- **Life**: an animal's `season:` line scales its numbers (no toads or bats
  in winter, fewer crows and gulls; more gulls in summer, more hares in
  spring). The ambient calls add a cuckoo in spring, more gulls in summer and
  geese in autumn, and drop some birds in winter; crickets sing on summer and
  autumn nights.
- **Story**: themes are weighted by season (`season:` in `themes.txt`), none
  excluded; intros and motives have `.<season>` variants. The catastrophe is
  chosen again, after the theme's choice, by a stream of its own
  (`season_doom`), favouring the season's own (`season:` and `only:` in
  `doom.txt`). The intro and the journal's "Why you came" give a paragraph
  of the season and month (`arrive.*` in `seasons.txt`). Text can say
  `{season}`, `{month}`, `{feast}` and `{snow}`; a record's `key.<season>`
  lines and a list's `id.<season>` list join the plain ones in that season,
  counting twice, so people remark on the snow, the long winter nights or
  the autumn gales, and the pond and the sea look as the season has them.

## Play

`rv_game` runs the island:

- movement and collision, people's movement and moods, combat;
- the verbs (look, examine, take, open, search, read, use, talk, pray, attack);
- the story steps, score and endings, and the clock and catastrophe;
- dialogue: each question is put to each person once. Asking for help comes
  back only when there is something new in it: another matter, a riddle to
  try again, or a refusal they might now take back. A threat comes back
  when it would now work.

Looking at or examining something works from across the room (about 3.5 m),
so a painting over a hearth needs no path to its foot. Things made standing
up that lie down when set down (books, letters, keys, knives, a spade) lie
flat on their backs on a table or the ground. Everything on the ground or a
floor (trees, rocks, furniture, people, animals, things lying about, the
walls of buildings) casts a soft round shadow, fading as it rises off the
ground; ghosts and the grim cast none.

Walking to something stops once it is in reach from the side it is on; a
thing set into a wall belongs to the room it faces, and nothing is reached
through a wall or a ceiling. Indoors the camera comes closer and looks down
more steeply. Walls between the camera and the player, and the roofs of
buildings the player is in or behind, fade to a faint outline so the player
stays in view. A building's outer parts (a wreck's hull, a pier, a tower, a
porch) fade only when one of its solid parts truly stands between the camera
and the player, never just because the player stands beside it, and never
while the player stands on the building itself (a lighthouse's gallery, a
deck). Out on a high gallery the camera keeps low and near, under the cap.

The mansion and the inn have two storeys (`Building::storey`). Each wall is
built in two bands, one a storey; the upper band, the upper floor and what
stands on it are their own groups (`inner_up`, `glass_up`), hidden while the
player is downstairs, so the rooms below are seen from above. Inner walls
(`Building::scr`) have doorways and fade on their own when they stand in the
way. A flight of stairs (`stair_flight`) climbs to a landing through a hole
in the upper floor, railed on its open sides; the path finder goes up and
down by it (`World::upper_path`), and only what is on the player's storey
can be picked or used. The church's door has a carved stone panel above it.
Space jumps, over a fallen stone or a low wall; the boulders in ruins are
small and stand against the walls.
People are solid to one another and to the player (`people_push`): someone
walking into another steps round them to the right, and stops short of a
spot someone else already has. The player shoves people gently aside rather
than being stuck behind them. Ghosts pass through everyone, and creatures on
the ground keep out from under people's feet.
Things lying in the open glint with a few small winking stars, seen from up
to 48 m away and fading in from 32 m. They lie still; the glint is what
draws the eye.

Things are left where someone would have left them. The builder records the
flat tops of its furniture as surfaces (`World::surfs`): desks, tables,
dressers, mantelpieces, altars, lecterns and washstands indoors; benches,
chest tombs, barrels and crates outdoors. A thing to be found is laid on
one that suits it: papers (letters, diaries, books) on a desk, a table, a
lectern or a dresser, or put away in an unlocked desk, dresser, cabinet,
wardrobe or sea chest (two in five, a "search the desk" step); holy things
most often on an altar; anything long (an oar, a boathook, a sabre) only on
a table or larger. Some are lost or thrown down outside instead: about one
paper in ten, three things in ten, and more of the herbs, flowers and
things of the sea, on the ground about a place or on a bench or a tomb.
Nothing lies on a floor under a roof. `rvtest -v` counts where things lie.

`rv_hud` draws the clock, tracker, inventory, dialogue and pop-ups, and turns
the mouse into actions. `rv_app` holds the menus, the character designer and
settings. `rv_save` holds the save files.

The character, inventory, journal and map windows are kept in a back-to-front
order; a click brings one to the front, and its top strip drags it. The
tracker drags the same way but always stays under the windows. Every window
is held wholly on the screen. Only the window under the pointer takes the
mouse, and panels drawn over all of them (the dialogue, the verb menu, the
buttons) are noted each frame so that a click on them never reaches a window
beneath. Where each window was put, and the inventory window's filter and
order, are kept in the browser under `ui`; Settings can put them back.

The bar along the bottom holds twelve places. A thing picked up takes the
first empty one; one dragged from the inventory window onto a place takes it,
and what was there moves to an empty place, or off the bar into the bag.
Dragging works between the bar, the inventory window, the character window's
places and the world (a thing dropped in the world is used there). The bar's
contents are saved with the game.

Each item carries one or more classes (`class:` in `items.txt`), and the
inventory window's filter groups them: keys, tools and parts, lights,
papers and books, food and drink, clothes and jewels, weapons, keepsakes and
toys, trinkets and treasure, gifts and flowers, holy things, witchery, physic
and poison, and what an open task still wants. Groups with nothing in them
are stepped over.

The interface's sounds (a soft tock for a button, a page for a tab, a rustle
for a window opening, a faint tick for the pointer passing over things) are
made by the same FM synthesis as everything else, in their own group with
their own volume. While a window or the menu holds the mouse, the world
beneath it makes no interface sounds.

A save records the seed and settings that made the island, along with what
has changed since: where things are, what is open, solved or taken, people's
states and regard, and the clock. Loading builds the island again from the
seed and then applies those changes. Each save carries a version number;
when a change to the generator would build a different island from the same
seed, the version goes up and older saves are refused rather than loaded onto
the wrong island.

## What the player wears and carries ready

The character window (C) shows the player full length between six places:
the clothes they came in (a hat and spectacles come off and go back on, and
the model changes with them), a weapon in hand (the first weapon found goes
to hand; fists otherwise), a light (any carried light that burns; it can be
shuttered, which gives no light but lets the player go unseen further at
night, since a lit lamp shows them from 14 m against 8 m), and a charm worn
(anything tagged `wear`: a holy one halves the blows of ghosts and the dead,
and turns death at their hands aside once, and is then spent). Holding a
thing and clicking its place puts it there; clicking a place takes it off
or puts it away. The inventory window (I) is a grid of everything carried,
with the same clicks as the bar. Both can be open at once, and the message
log moves aside for them. Every island has a weapon or two lying about.

## Examining things in place, and the paintings

Anything that cannot be taken can be examined from the right-click menu
(Look stays as it was). Examine opens a window that shows the thing where it
stands, drawn from in front of it with the room solid around it, beside
what the player makes of it, with buttons for whatever else can be done to
it. A painting opens as the picture itself in its gilt frame and brass
plate, with "Step back" to see it on its wall.

Every painting has a subject, chosen with the island (`make_paintings`):

- **portraits** of the people who matter most: the one the player came to
  find, the ghosts, the founder, the dead of the churchyard, then the
  living. The sitter is drawn by the character generator, in the dress of
  their day and at their age when painted, and the plate gives their name
  and the year. The portrait of the one the player came to find tells them
  so, and a ghost's portrait shows the player who the ghost was in life.
- **views** of places on the island, by day, at dusk, by moonlight or in a
  storm, drawn from a viewpoint the painter could have stood on;
- **sea pieces**: the wreck when there is one (once only), or the island
  from the sea;
- **still lifes** of things from the item database (a skull and an
  hourglass, bread and a bottle, flowers in a glass).

A four-figure lock may take its code from the year on a portrait in the same
building: the year the sitter was painted, in Roman numerals on hard. The
hints for such a lock point to the sitter by name. A painting that hides
something behind it hangs askew.

## Looking-glasses

There are wall mirrors (in the mansion hall and bedrooms, and over the inn's
washstand), tall cheval glasses on swing-stands, and hand mirrors, one of
which is laid in a dresser on most islands that have looking-glasses.

**Reflections.** A looking-glass really reflects what is in front of it,
the player and the people included. Each frame the game picks the one glass
that matters most: in the player's own building and storey, within 14 m,
seen from in front, and largest on the screen. It draws the world a second
time, reflected in the glass's plane (with the near plane bent to the glass,
so nothing behind it shows), clipped to the glass's outline on the screen,
out to 70 m. Then it seals the glass in the depth buffer and draws the world
as usual. Other glasses show a dim sheen. That is one extra pass of the
scene, within the budget of the Sun target, and it can be turned off under
Settings, Graphics, "Reflections in mirrors". Examining a glass shows the
player standing before it, lit by a candle; looking into a hand mirror shows
the player's own face over their shoulder.

**Ghosts in the glass.** Each ghost behaves in its own way before a glass:
- most show in it as they show in the room;
- some cast no reflection at all, so the room behind the player is empty;
- some show only in the glass, standing behind the player.

Catching a ghost either way tells the player what they are dealing with
(the people list in the journal says "ghost" from then on), for a few
points.

**Veils.** In a house of mourning, as in the doppelganger stories, the
glasses are draped in black crape; where the story is about a portrait or
morbid devotion they are turned to the wall. Uncover puts them right, and the
first glass uncovered shows a ghost's face for a moment. On the doom's second
warning, when it speaks of mirrors, every glass on the island cracks.

**The dare.** In the dark, with a lit lamp, the right-click menu of a clear
glass offers "Say the name". That is the old dare said three times into a
glass by candlelight, best known as Bloody Mary. The name is that of a dead
woman of the island whom the player knows, else the rhyme's "Mary". If the
island has such a woman and she can come, she appears behind the player.
- If she is hostile, she is furious at being called like a servant.
- If she is friendly, she speaks.
- Otherwise she looks past the player, which shows the next step.

With no one to answer, the glass mists with breath, the candle gutters, or
the glass cracks. Each glass answers once.

**Backwards writing.** On about two islands in three with a glass, one
note, preferably a clue the story leans on, is written backwards, right to
left, every letter turned about. In the note window and the journal it is
drawn mirrored, and can be puzzled out that way. Holding a hand mirror, or
standing at a clear looking-glass, it reads the right way round and earns a
few points the first time.

## The journal

The journal (J, or its button) has four tabs, each a list on the left and
the chosen entry on the right:

- **Quests:** the first task from the shore and every quest learned of,
  marked done when done; for each, the steps done so far (with their points)
  and what is still to do along each of its needs, as the tracker has it.
- **Places:** every place visited, with a still 3D likeness of it, its
  description and who keeps to it. The likeness is the world drawn again
  into the panel (`game_draw_place`) by a fixed fair afternoon, from a
  vantage chosen once per place: around the side its entrance faces, the
  view least hidden by trees, the ground and other buildings. A place below
  ground is seen from where one comes in, by lamplight.
- **Lore:** why the player came, the island's past (the part everyone knows
  and each piece the islanders have told since, with a reminder when there
  is more to hear), and every note read, in its own hand.
- **People:** everyone spoken with (a still portrait, the same as the
  dialogue's but holding one pose), then everyone only heard named (no
  portrait). For each: their name if known, their calling, their age, a
  ghost or the dead as such (a ghost that passes for one of the living only
  once found out), how they stand towards the player, and where they keep.

It holds nothing of its own: everything comes from what the game already
keeps and saves. Windows do not overlap: the journal sits between the
character and inventory windows when there is room, and when there is not,
whichever was opened last stays. The map and the journal close each other.
Lists and long entries scroll, cut off at the panel's edge by drawing them
in a viewport of their own (`Draw2D::clip`), which XGL can do as well.

## People's lives and the animals

`rv_life` keeps the island going around the player.

- **A day for everyone:** each person has haunts from their archetype (home,
  work, a grave they visit, a walk) and goes between them through the day
  and night. Many are about at night: it is that kind of island. At each
  haunt they idle, look about, work, kneel, mourn or sit. Home is a spot in
  one of the house's rooms, out about its grounds, or by its door, chosen by
  the seed. A chair taken for someone's hour is not given to another.
- **Regulars at the inn:** on about two islands in three, one or two of an
  old sailor, a farmhand and a pedlar (who lodges there) are cast; their days
  end at the inn's tables, and an island with them always has an inn. They
  play no part of their own, but talk, gossip and notice like anyone else,
  and a puzzle may use them.
- **Meeting the player:** a person's manner decides whether they greet,
  confront or just watch the player. Their patience decides how long they
  put up with being crowded, insulted or threatened before they grow
  annoyed and sulk. Now and then they remark on things aloud.
- **Counsel:** someone who likes the player nudges them towards their next
  step, more often when they have been idle a while or time is running out.
  Someone who dislikes them lies: a wrong place, a wrong code, a false
  warning. They lie more as the island's time runs down. A lie is found out
  when the player goes where it sent them and finds nothing, or tries the
  code and it fails. The player is told who lied, and the liar has
  something to say about it when next spoken to. A false warning of danger
  can cost the player a fall.
- **Deeds and gossip:** theft, grave-robbing, desecration, breaking in,
  violence, murder and witchcraft are seen by anyone near enough to see, and
  so are prayer and kindness. Witnesses react on the spot, and each person
  judges a deed by their own tastes. Word spreads when people meet and, more
  slowly, across the island. Being found in someone's home counts as
  trespass at night, or when whoever finds the player is already wary.
- **Animals:** crows, the black cat, bats, rats, owls, gulls, sheep, dogs,
  hares, toads, swans and, as an omen, the grim. Each kind keeps to its own
  ground and behaves in its own way: crows startle, perch and mob; owls
  watch; bats circle; swans hiss; dogs follow their owner; the grim watches
  and is gone; rats leave for the shore near the end.
- **The messenger crow and the black cat:** one crow and one cat matter. If
  they take to the player, or are fed (the crow is also partial to bright
  things), they bring things lying in the open (what the next step wants, if
  it is out there), put down where the player can reach them (on the floor
  they stand on and their side of any wall), and lead the player to graves,
  hiding places and dig spots. The crow flies there in short hops; the cat
  goes by ways the player can walk after it, round walls and water, never
  through the sea, and waits at a shut door for the player to open it. The
  crow talks at dusk and at night, when fed, or to a curious player. The cat
  talks only when fed, and then only at night, on an island with a witch, or
  once it likes the player well.
- **Cats and dogs:** any can be petted (from arm's length) or fed. About
  half the cats and a third of the dogs are shy, and run off when reached
  for until they have been given something they eat. A dog whose owner
  dislikes the player growls. Every island lays out bread, cheese, apples,
  cake, honey or herring in its kitchens and stalls, so there is always
  something to give.

## Ghosts

Each ghost shows itself in one of six ways, picked by the seed from those its
archetype allows (`ghost:` in `archetypes.txt`), in its own colour (`glow:`):

- **glow:** a translucent body, lit from within, with a halo, that lights the
  ground and walls about it (it takes one of the four point lights, before a
  lamp as far off). It can be seen, and lights the way, in the dark below.
- **faint:** a body so faint it is barely there, coming and going.
- **light:** no body, only a drifting light at the height of a face, which
  lights what is near.
- **unseen:** no body, only a faint light, much dimmer than a ghost of light,
  that wavers at the height of a face and is lost from about 45 m off. Close
  by there is now and then a whisper or a breath. It is hovered and clicked
  like a ghost of light ("a faint light"). One with a part in the story
  speaks first, the first time the player comes by, and the dialogue opens
  by itself.
- **seeming:** solid as the living, with nothing to tell them apart but a
  flicker every minute or two, when for a moment you can see through them.
  Prayer is not offered for them until then.
- **fitful:** a faint light like the unseen, but every few minutes there, as
  plain as anyone, for half a minute or more (longer at night), and always
  while being spoken with.

The portrait shows the ghost as it shows itself: tinted, faint, a light that
brightens as it speaks, bright or faint.

## Dialogue and speech

There are two ways people speak. Remarks, greetings, challenges and asides
are comic-book speech bubbles over their heads, with a tail to the speaker,
and do not stop the player: plain speech has an ink edge, a shout or
challenge bristles, a whisper or confidence has a broken edge, and a ghost's
wavers. Bubbles stand aside from one another, the nearest speaker's lowest.

The dialogue window is for conversation: numbered choices, and the speaker's
portrait above it, their 3D model framed from the shoulders up, lit warm (or
cold, for a ghost), gesturing as they talk, with a mouth that opens and
shuts for as long as the line takes to say. Most dialogue is begun by the
player. Someone may begin it when they demand an answer: a suspicious
stranger, or someone hostile, who comes over after their challenge (at most
once in ten minutes each), and an unseen ghost speaking first.

The player arrives a stranger, so the choices only speak of people the
player has heard of. The game keeps a record (`Game::known`, saved): a
person is heard of when anything shown to the player names them (a line
spoken in dialogue, a bubble said within earshot, 22 m, a note, the
introduction, the opening, the tracker, a hint), or when they give their
name. The text expander reports each person a template names by name
(`{x.name}`, `.first`, `.last`, `.full`, not merely "she"); it is off while
the island is made and for the player's own lines. "Ask about" is offered
only for people heard of, and a "come with me" speaks a name only once it
is known. Asked about the island, anyone not hostile also names one of its
people the player has not yet heard of, so a stranger can always learn
whom to ask about. `rvtest -p` fails if a choice names anyone unheard of.

## Reputation

The player has fourteen traits (`Metric`, 0..50; `rv_karma.cpp`). Nine are
shown, in words, body first, then mind, manner, heart and soul: Strength,
Nimbleness, Stealth, Intellect, Guile, Charm, Kindness, Valour and Piety. Five are hidden: curiosity, honesty, mercy,
loyalty and light fingers. The words are little (0-2), some (3-7), moderate
(8-15), ample (16-29) and exceptional (30-50).

**At the start** each calling (gentleman, scholar, doctor, cleric, artist,
sailor, spiritualist, widow) gives ten points among the shown traits, and
leans on some hidden ones; the player spends five more in the character
designer (`Character::spend`, kept with the character). Points not spent are
put where the calling leans.

**As you play** deeds move them: puzzles solved by thought raise Intellect,
tricks Guile (and lower honesty), climbs Nimbleness, forcing Strength,
prayer Piety, kindness to the grieving Kindness and mercy, a killing mercy
greatly down, a theft light fingers, and so on.

**Standing.** Seven kinds of being keep their own regard of the player
(`Game::stand`, -50..50): men, women, the dead, witches, the fair folk, beasts
and the wild. Violence, murder, robbing graves, cruelty to animals, cutting
and burning the wild, and iron at a fairy ring lower it with the kind
wronged; kindness, prayer for the dead, gifts left in a fairy ring, feeding
animals and doing what people ask raise it. A person's regard adds their own
tastes weighed against your traits, what your dealings with them have earned,
and part of their kind's standing; it reads as enemy, hostile, suspicious,
neutral, cordial, friendly or allies, and decides help, trades, secrets and
some endings. Someone who has caught you in a trick, or simply knows you for
guileful and values honesty, trusts you less.

**Checks.** `trait_check` rolls a trait against a difficulty: the chance is
0.5 + 0.05 for each point above it (from 5% to 95%). The roll is fixed by the
seed, the trait's word and the difficulty, so trying again at the same level
gives the same answer; raising the trait to the next word earns a new try.
Dialogue offers at most two checks at once, tagged with the trait and the
odds ("[Charm, likely]"): talking round (Charm) someone who holds back help,
a trick (Guile), a threat (Strength), standing your ground (Valour) against
the hostile, bidding the dead be calm (Piety), and pressing a liar (Intellect).
Flirting, comfort and prayer are checks too. In the world: forcing a lock
bare-handed (Strength) or reaching what needs a ladder (Nimbleness) once the
trait is at least moderate; a slip of the hand under watching eyes (light
fingers); hearing a lie for what it is (Intellect); calming a shy cat or dog
(Kindness); and a prayer against a ghost's second blow (Piety).

**Words announced.** Whenever a shown trait, a kind's standing or a met
person's regard crosses to a new word it is said in the message log ("Your
Charm is now ample.", "The dead now regard you as cordial."). Of the people,
two are named at once and the rest counted in a line of their own; and no
more is said at once than the log has lines free, so that the first of a
great change is not pushed off unread by the rest: what does not fit is
said when a line comes free.

## Love

`rv_love.cpp`. Any grown person (18 or over, not a child's ghost, not a nun's
or monk's ghost) may come to love the player. `Npc::drawn` says whom they could
love: 0 the other sex, 1 their own, set for about one grown person in ten by a
hash of its own (so the rest of the island is unchanged); the story's beloved
is always made for the player. Children are never offered courtship and show
no love at all.

**Stages** (`NpcRt::love`, saved): none, fond (they are taken with the
player: reached at the warmest regard, once the player is within 8 m or in
talk with them to see it in their face, and lost again if it cools),
courting, sweethearts, betrothed; estranged (it was, and is no more) and
declined (the player's suit was turned away). Love adds to regard: courting
+8, sweethearts +22, betrothed +32, estranged -15.

**What is shown.** Whether someone could love the player at all is hidden
until it is learned. The journal, the dialogue panel and the character sheet
say nothing of a person's heart until the player has spoken a word of
courtship and had an answer ("Not yet won", "Courting", "Not to be courted")
or has seen that they are taken with the player. Nothing is shown from afar.

**Talk.** The first word of courtship is offered to the friendly and to the
fond, as a Charm check (a ghost and a wary person are harder; the story's
beloved and the fond are easier). Won, they are courting; lost, it is not
offered again until the player's Charm rises to its next word. Then come a
declaration of love (a Charm check, easy at the warmest regard), a proposal
(or, for two of a sex, a vow made without a church), and, from a living
sweetheart, asking them to come away. Insults cost a sweetheart's regard; a
blow, or regard turned hostile, ends it. A new love declared estranges any
other sweetheart. Leaving the island with a sweetheart or betrothed who
follows is the ending "escape_beloved" ("escape_beloved_secret" for a love
the age forbade), worth 250, unless the story's own beloved comes too.

**Shame.** A love between two men or two women is shown as "in secret". Said
where anyone else can see (`life_eyes`), the person begs the player to hush,
thinks a little less of them, and it is a deed, "scandal", that witnesses
remark on and gossip carries: most people mind it (the pious twice over),
those so made themselves do not, and it costs the player standing with men
and women. Courting someone of one's own sex who is not so made is turned
aside with shock, and is talked of the same way.

**Shown.** The dialogue panel names the person's regard and any love at its
top right; the journal's People tab gives a Love line for every grown person;
the character sheet's Nature tab names the player's sweetheart or betrothed.

## Visitors

`rv_visit.cpp`. On about a third of islands (a roll of its own, salt
"visitor", so islands without one are unchanged) the cast gets one more
person who is not there at the start: a constable (twice as likely), an
inspector, a private inquiry agent, the coroner, or a revenue officer
(`archetypes.txt`, "visitors"). `Npc::visitor` keeps them out of every part
in the story (trades, gifts, riddles, portraits), and `Story::visit_at` (a
share of the time limit, 0.25 to 0.55) and `visit_stay` (25 to 40 minutes)
say when they come and how long they stay.

**Landing.** At their hour they appear at the docks, with a message and the
ship's bell, and learn what the people near the landing know of the player
(`life_inquire`); every few seconds after, they ask whoever is within 10 m.
After 40 seconds, or at once if they know of murder, they come looking for
the player and open the talk when close.

**The meeting** (`visit.meet.<deed>` lines; defaults in `life.txt`, and each
visitor has their own). What they have heard is the worst deed known to them
(`life_worst_known`), and the verdict follows the law of the day:

- *murder*: arrest. The talk is then only of that: go quietly (the ending
  "arrested"), deny it (Guile, hard; an inspector harder still), plead
  (Charm, hard), or run. Walking away from an arrest is running.
- *violence, the graves, holy things, theft, broken locks*: a caution, to be
  owned up to (honesty, and their regard) or lied about (Guile).
- *trespass, cruelty, witchcraft, scandal, or nothing*: a word of help with
  the next step the tracker shows (a hint without its cost; an inspector gives
  two), and from some a passage back to the mainland (the endings
  "taken_off", 60, and "fetched_home", 50, for the inquiry agent sent by the
  player's family). Worse news heard later brings them back to have it out.

**Running.** A fugitive is chased (`life_chase`: 3.6 m/s, between the
player's walk of 2.7 and run of 5.2), shoving bystanders aside as the player
does, and caught within 1.5 m on level ground.
They give up after two minutes, at 70 m, or 40 seconds after the player has
gone indoors or below, and leave soon after; seen again within 8 m, the chase
is on again. When their stay is up they go as they came. All of it is saved
(save version 10).

