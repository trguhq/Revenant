# Revenant Risen

A procedurally generated, open-world island escape in the Victorian gothic
manner. Every island is made from a seed. The same seed always makes the same
island, the same people and the same story.

You come ashore on an island that you cannot swim away from: something in the
water sees to that. You have to find your own way off it. There is always a way
to leave, but leaving is not the only way for the story to end. You might lay a
ghost to rest, strike a bargain with a witch, bring the dead back, or take the
lighthouse keeper's place. You might also fail: you can kill the one person who
could have got you off.

The game is written for 1990s 3D hardware. The real target is Sun XGL on a
60 MHz SPARCstation 10 with ZX graphics, following what
[XGLQuake](https://github.com/trguhq/XGLQuake) learned about it. The first build
runs in the browser with WebGL from the same C++ sources. There is no texture
mapping: everything is flat or smooth-shaded 24-bit colour, z-buffered and
alpha-blended (glass, water and ghosts), with modest polygon counts.

**Play:** https://trguhq.github.io/Revenant/web/ (published from `main` by the
workflow in `.github/workflows/pages.yml`).

## What is in it

- **Islands:** coastline, hills, marsh, woods, ponds, streams and paths come
  from the seed. Places are worked into the landscape, among them a church, a
  ruined church, an abbey, a cemetery, a crypt, a sea cave, a fairy ring, a stone circle, a
  witch's hut, a mansion, a village and inn, docks, a lighthouse, a shipwreck,
  castle ruins, a windmill, and a fisher's hut by a pond (39 kinds in all).
  Buildings are put together from basic shapes; the mansion and the inn have
  an upper storey, reached by their stairs. Every island lies off Europe or
  off North America (from its seed, or as you choose), and builds in the
  manner of its region: Cornish granite and slate, Breton half-timber, Frisian
  brick and stepped gables, red Norwegian boarding, New England clapboard and
  shingle. A great house may be Georgian, a baronial tower house, a château,
  or in America a Queen Anne house with a turret or a mansard-roofed Second
  Empire house; an American church is a white meeting house with a steeple,
  and where Europe has a castle America has an old fort.
- **Detail:** five levels, from a bare shell for a Sun ZX to full ornament
  for an Elite3D. The walls, doors and rooms are the same at every level. A
  change to the graphics settings shows at once, on the island you are on
  too, with five seconds to accept it before the old settings come back. Each inn's sign is painted to
  match its name (a ship, a bell, a dolphin, a black dog). Everything that
  stands on the ground or the floor casts a soft round shadow; ghosts cast
  none.
- **Seasons:** each island is made in a season, from its seed: autumn two
  times in five, spring, summer and winter once each (or as you choose on
  the New Island page). The trees blossom, grow dark green, turn russet and
  gold and drop their leaves, or stand bare; evergreens keep their green.
  The grass is fresh, going to hay, tawny or dun; winter brings snow or a
  hoar frost on the ground, the roofs and the stones, and ice on the pond.
  Days are long in summer and short in winter (light from about 8 to 4), and
  the weather is the season's: spring showers, summer thunder, autumn rain,
  fog and gales, winter snow and blizzards, drawn falling. The flowers,
  fruit, animals and birdsong change with it. So does the story: the month
  and its feast, the themes most likely (the Wild Hunt at Yule, the seance
  at Hallowtide, witches on May Eve, fairies at Midsummer), what people say,
  and the catastrophe that ends the island.
- **Stories:** 23 themes, among them the drowned bride, the resurrectionist,
  the witch of the hollow, the seance, the ghost ship and the unfading
  portrait. A theme casts the island's living, dead and undead in roles, then
  builds the puzzles that stand between you and each goal. The puzzles are of
  the point-and-click kind: keys and locks, combinations hidden in clues,
  sequences, riddles, trades, things to combine, fill, light, dig up or lay
  down. Each objective says why it is wanted ("Find a spade, to dig at the
  grave of Hannah Ryan"), from what you have learned. A key opens its own
  door or box, and you keep it to lock that again. You never need to carry
  more than eight quest items at once. Good and evil are left ambiguous.
- **Endings:** escape alone, escape with someone, reunion with the dead,
  release, rest, a bargain, resurrection, staying as keeper, the catastrophe
  that ends the island when its time runs out, death, and murder. Each island
  allows from 2 to 8 hours of real time, chosen by the seed or by you.
- **People:** a character generator makes everyone on the island, and you
  design your own character, who is kept between games. Your calling gives
  ten points among nine traits (Strength, Nimbleness, Stealth, Intellect,
  Guile, Charm, Kindness, Valour, Piety) and you add five of your own; a few more
  (curiosity, honesty, mercy, loyalty, light fingers) are kept hidden. Traits
  run up to 50, grow or wither with what you do, and are shown in words, from
  little to exceptional. They are tried in dialogue (talking someone round,
  a trick, a threat, standing your ground) and in the world (forcing a lock
  bare-handed, a climb, a slip of the hand), and people weigh them: a known
  trickster is trusted less. Men, women, the dead, witches, the fair folk,
  beasts and the wild each come to regard you somewhere from enemy to ally;
  so does every person, and the journal says where you stand with each. A
  change of word is announced as it happens.
- **Love:** any grown man or woman on the island, living or dead, may grow
  fond of you, be courted, love you back, be betrothed and come away with you
  when you leave, which is an ending of its own. Most are drawn to the other
  sex; about one in ten to their own, and such a love must be kept secret, as
  the age demanded: seen, it is talked of. Children are never courted. The
  dialogue panel, the journal and the character sheet show each person's
  regard and any love between you, but whether someone could be courted at
  all stays hidden until you have asked, or have seen it in their face.
- **Visitors:** on about a third of islands someone comes over from the
  mainland partway through your stay: a police constable, an inspector of
  the detective branch, a private inquiry agent, the coroner or an officer of
  the revenue. They land at the docks, ask about, and come looking for you.
  If the island has seen you kill, you may go quietly, talk your way clear,
  or run (they are faster than your walk, slower than your run); lesser
  wrongs earn a caution, and a clean name a word of help, or a passage back
  to the mainland, which is an ending of its own. Dialogue opens in pop-up panels
  with numbered choices, beneath a 3D portrait of whoever is speaking.
  Fighting is possible but rarely wise; striking a ghost is usually the last
  thing you do.
- **Island life:** people go about their day (and night) between their
  haunts, found indoors, about their grounds or at their doors, and on most
  islands an old sailor, a farmhand or a pedlar drinks at the inn of an
  evening. They greet, confront or watch you, grow annoyed, and remark on things.
  Those who like you nudge you on; those who don't lie to you, more as time
  runs out. What you are seen doing, good or bad, gets talked about. Their
  remarks are comic-book speech bubbles that don't stop you; a suspicious
  stranger may come over and demand an answer.
- **Looking-glasses:** wall mirrors, cheval glasses and hand mirrors
  really reflect the room, you and the people in it (one at a time, and it
  can be turned off in Settings). Some ghosts cast no reflection and some
  show only in the glass. A house in mourning drapes its glasses, and the old
  dare can be said into one in the dark. Now and then a note is written
  backwards, to be read in a glass.
- **Ghosts:** each shows itself in its own way: a body shining with its own
  light, a body barely there, a drifting light with no body, a faint light
  you might walk past, one that passes for the living but for a flicker now
  and then, or one that is only a faint light most of the time.
- **Animals:** crows, a black cat, bats, rats, owls, gulls, sheep, dogs,
  hares, toads, swans and worse, each with its own habits. The messenger crow
  and the black cat may bring you things, lead you to hidden ones, and, in
  the right circumstances, talk. Cats and dogs can be petted or fed; a shy
  one runs off until you have given it something it likes.
- **Interface:** an old clock face showing the island's time, with the score
  beneath it and no label. A quest tracker you can hide with T, where the ?
  beside each line gives three hints, each plainer than the last. An
  inventory bar of turning 3D models, where you examine, use and combine
  things, and windows for everything you carry (I), for your character (C),
  with the clothes you came in, a weapon in hand, a light that can be
  shuttered, and a charm worn, for your journal (J) and for the map (M).
  The windows and the tracker can be dragged by their tops, overlap, and come
  to the front when clicked; Settings puts them back. The inventory window
  filters what you carry by sort (keys, tools, papers, food and drink, holy
  things, witchery, things wanted for a task...) and orders it by when found,
  name, kind or worth. Things drag between the bar and the inventory window,
  onto your character, onto each other to combine, and into the world to use
  them there. A menu with New, Load, Save, Character, Settings, Help and
  About. Games save in the browser, and you can export them to a file and
  import them again; Settings can clear the settings, the saved games, your
  traveller, or everything the game keeps in the browser.
- **Sound:** software FM synthesis, as in xglbench's cgsixdemo. There are 145
  sound effects, 37 instruments, 28 songs (public-domain hymns, ballads and
  airs, as well as ambient pieces) and 20 ambient beds, with separate volumes
  for music, effects, and the soft clicks and rustles of the buttons and
  windows. The sea comes in in waves, now and then a set of
  bigger ones, and the wind in gusts; in a storm both are at full, all the
  time.

## Controls

| | |
| --- | --- |
| Click | walk there, or do the obvious thing with what you point at |
| Right-click | everything you could do with it, including Examine for a closer look in place |
| W S / A D | walk forward and back / step sideways; Shift runs, Z creeps, Space jumps |
| Q E, right-drag | turn the view (drag up and down to tilt it); the wheel zooms |
| F | the obvious thing with whatever or whoever is nearest |
| 1-9 | choose in a conversation |
| C / I | your character (what you wear and have ready) / everything you carry |
| J | your journal: quests, places you have been, what you have learned, people you have met |
| T / M / Esc | tracker / map / menu |

## Building

```
make            # web/revenant.wasm (clang with the wasm32 target, and wasm-ld)
make test       # makes 25 islands and plays each one to an ending, headless
make serve      # http://localhost:8000/web/
make meshview   # renders models, props and people to PNG files
make tools/bldview  # renders buildings to PNG files and checks them for gaps
make audiotest  # renders every sound and song to WAV files in build/audio
```

`tools/rvtest -n 150 -p` is the full check. For each seed it builds the
island and story and confirms the story can be solved. It plays the escape
through, using the game's own actions. It saves and loads in the middle of the
game and compares the state. It also checks that the mouse can pick what is on
screen. `tools/rvtest -n 20 -d` walks through every door of every building,
clicks to walk to every spot inside, climbs every stair, and checks that the
player wakes somewhere clear. `make test` runs both.

`tools/bldview -d4 -rmaine -s3 out.png mansion church` draws those buildings
front and back as that region builds them, at detail 0-4, and counts their
triangles. It also casts rays out of every roofed room and reports any that
reach daylight; `-g` does only that check. `make test` runs it over every
kind of building in four regions.

## Version

The version is shown in the corner of the title screen. It is kept in
`common/src/rv_version.h` and goes up by one with every push of the code:
0.1.0, 0.1.1 ... 0.1.99, then 0.2.0 ... 0.99.99, then 1.0.0, and so on.
Run `tools/bump_version.py` before each push (`--show` prints the current
version without changing it).

## Layout

| Path | |
| --- | --- |
| `common/src/` | the game: C++98 with no standard library, exceptions or RTTI, shared by every platform |
| `common/data/` | the database as plain text: themes, places, people, names, items and models, notes, riddles, quotations, endings, sounds and music |
| `web/` | the WebGL/WebAudio platform layer and the page that is published |
| `tools/` | headless tests and viewers |
| `docs/` | the [data format](docs/data-format.md) and the [design](docs/design.md) |

The core talks to a platform only through `common/src/rv_plat.h`: meshes,
lights, camera, draw calls, storage and audio. An XGL port supplies the same
functions with Sun's XGL and audio device, and builds the same sources with
g++ 4.x.

## About

By trguhq, https://github.com/trguhq/Revenant. Free software under the GNU
General Public License, version 3 or later (see LICENSE). The quotations and
songs are from public-domain works. The stroke fonts are the public-domain
Hershey fonts.
