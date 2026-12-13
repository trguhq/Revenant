# Revenant data format

Everything the generators draw on lives in plain text files under
`common/data/`, shared by the WebGL build and the later XGL build. The C core
reads them at start-up; `common/data/manifest.txt` lists the files to load,
one per line, in load order.

## The file format

- **ASCII only.** The game draws text with Hershey stroke fonts, which have
  ASCII 32-126 and nothing else. Write `e` for `é`, `ue` for `ü`, `--` for an
  em dash, and straight quotes `'` and `"`.
- A line starting with `#` is a comment. Blank lines are ignored.
- `@type id` starts a record. `id` is lower case letters, digits, `_` and `.`.
- Inside a record each line is `key: value`. A key may repeat. Every
  repetition is kept, in order, and the game usually picks one at random
  (deterministically, from the world seed).
- `@list id` starts a list. Every following non-blank, non-comment line up to
  the next `@` line is one entry. A list can be extended by another `@list`
  with the same id later in the same or another file.
- Keep a line under 400 characters. In a value, `\n` is a line break.
- A later record with the same type and id replaces the earlier one, so a mod
  file loaded last can override stock entries.

## Template text

Text values are templates. `{...}` is replaced when the text is used:

| Form | Meaning |
| --- | --- |
| `{a\|b\|c}` | One of the alternatives, chosen from the seed. |
| `{list:id}` | A random entry of the list `id`, or of `id.<season>` (below). |
| `{seasonal:id}` | An entry of `id.<season>` alone, for the island's season; `id` if it has none. |
| `{role.field}` | A field of a character in a story role (below). |
| `{name}` | A global or context value (below). |

When the first letter inside the braces is upper case (`{Lover.he}`,
`{Island}`), the first letter of the result is capitalized.

**The season.** Each island is made in a season (spring, summer, autumn or
winter). Wherever a record's lines are drawn for a key (`look`, `intro`,
`remark.night` ...), lines under `key.<season>` (`look.winter`,
`remark.night.autumn`) are drawn among them in that season, and count twice;
a record may have only seasonal lines for a key if the plain key has some
elsewhere in its fallbacks. In the same way a list `id.<season>` (`@list
look.pond.winter`) joins the list `id` wherever `{list:id}` or the game
draws from it. The lists of `seasons.txt` give each month's feast and a
paragraph on arriving in each season.

### Roles

`player` (the player's character), `lover` (the player's beloved, often
dead), `helper` (the person needed to leave the island: ferryman, boatwright,
lighthouse keeper, engineer), `witch`, `villain`, `ghost` (the principal ghost
when it is not the lover), `elder` (keeper of the island's lore: vicar, old
woman, scholar), `child`, `founder` (the long-dead builder or lord of the
island), `dead` (whoever lies in the grave being described), `speaker` (the
character speaking), `subject` (the character being spoken about).

### Fields of a role

| Field | Example |
| --- | --- |
| `name` | Miss Eliza Thorne (title, first, last) |
| `first`, `last`, `full` | Eliza / Thorne / Eliza Thorne |
| `title` | Mr., Mrs., Miss, Rev., Dr., Captain, Sister, Brother, Lady, Sir |
| `he`, `him`, `his`, `hers`, `himself` | she / her / her / hers / herself |
| `man`, `boy`, `sir`, `lord` | woman / girl / madam / lady |
| `husband`, `son`, `brother`, `fiance`, `widower` | wife / daughter / sister / fiancee / widow |
| `age`, `born`, `died` | 27 / 1821 / 1848 |
| `job` | lighthouse keeper |
| `home` | the name of the place the character lives |
| `eyes`, `hair` | grey / auburn |

Pronoun and gendered fields are always written in their male form
(`{lover.he}`, `{helper.husband}`); the game substitutes the right word.

### Globals

`{island}` the island's name, `{region}` e.g. "the Cornish coast", `{sea}` the
sea around it, `{town}` the mainland port, `{year}` the current year,
`{season}` ("autumn"), `{month}` ("October"), `{feast}` the feast or holy
day of the month ("All Hallows' Eve"; also `{season_feast}`), `{snow}`
"snow" where snow lies in winter, else "frost", `{church}` the church's name, `{village}` the
village's name, `{saint}` the island's patron saint, `{menace}` what is in the
water ("the sharks"), `{ship}` the name of the wrecked ship, `{hour}` the
time of day in words ("a little after eleven").

### Context values

Some records are used in a context that supplies more values: `{item}` (an
item's name), `{item.a}` (with "a"/"an"/"the"), `{target}` (what an item is
used on), `{place}` (a location's name), `{spot}` (a hiding place's name),
`{spotm}` (a metaphor for that hiding place), `{code}` (a combination),
`{seq}` (a described sequence), `{want}` (what a character wants), `{tool}`,
`{answer}`. Each record type below says which it has.

## Record types

### Names: `names.txt`

`@list first.male.<culture>`, `@list first.female.<culture>`,
`@list last.<culture>`. Cultures: `english`, `scottish`, `irish`, `welsh`,
`cornish`, `manx`, `french`, `breton`, `german`, `dutch`, `norse`, `yankee`
(New England), `canadian`, `italian`, `portuguese`, `romani`, `jewish`,
`african` (19th-century Black British and American naming), `medieval` (for
old ghosts; `last.medieval` holds bynames such as "of Ely" or "atte Wode").

Also `@list saint.<region>` (patron saints for churches), `@list ship`
(ship names), and any helper lists the region and place templates use.

### Regions: `regions.txt`

```
@region cornwall
name: Cornwall
coast: the Cornish coast
sea: the Celtic Sea
town: Penzance
town: Falmouth
culture: cornish 5
culture: english 4
culture: irish 1
island: St. {saint}'s Isle
island: {list:isle.cornish}
years: 1837 1899
continent: europe
build: british
flora: oak gorse heather hawthorn
menace: sharks
menace: drowned
```

`culture` lines are a culture and a weight. `years` is the range of years a
story there can be set in. `continent` is `europe` or `america` (an island's
side of the ocean is drawn first, then a region on it). `build` is the
manner its buildings are made in: `british celtic french lowland nordic
american`. `flora` lists tree and plant kinds the terrain
generator may use (`oak yew pine fir birch willow hawthorn apple cypress
gorse heather bramble fern reed`). `menace` lists what can be in the water
(`sharks drowned serpent kelpie sirens orca eels`).

### Places: `places.txt`

One record per location type the world generator knows. The ids are fixed by
the code: `church ruined_church chapel abbey cemetery crypt mausoleum mansion
witch_hut village cottage inn docks boathouse shipwreck castle stone_circle
standing_stone fairy_circle fisher_hut pond lighthouse well windmill folly
orangery hermitage holy_well gibbet wayside_cross bridge cave beach cliffs
woods marsh hill garden orchard`.

```
@place church
name: St. {saint}'s Church
name: the Church of St. {saint}
look: A squat granite church, its tower leaning a little toward the sea.
night: Lamplight shows faintly through the east window.
enter: The door groans. Inside smells of tallow and damp hymnals.
```

`name` templates, `look` (seen from outside, by day), `night` (by night),
`enter` (first time inside or arriving). Context: none beyond globals.

A record named `<id>.america` takes the place of `<id>` on an American
island: `castle.america` is an old fort and `abbey.america` a ruined
mission.

### Themes: `themes.txt`

A theme sets the story. Fields:

| Field | Meaning |
| --- | --- |
| `title` | Shown on the title card and in the journal. |
| `mood` | `tragic romantic horror melancholy philosophical macabre whimsical` |
| `lover` | The beloved's state: `ghost cursed missing alive none` |
| `witch` | `good evil ambiguous dead none` |
| `ghost` | An archetype id for the principal ghost, or `none` |
| `villain` | An archetype id, or `none` |
| `endings` | Space-separated ending ids this theme offers (see endings). |
| `places` | Space-separated place ids the story wants on the island. |
| `continent` | `europe` or `america`: the theme is told only on that side of the ocean. Leave it out for a story at home on both. |
| `season` | How likely the theme is in each season: `winter 5 autumn 3`; a season not named counts 2 (1-9). |
| `motive` | Why the player came (one sentence). Several; `motive.<season>` lines join them in that season. |
| `intro` | Opening narration, 2-4 sentences. Several; and `intro.<season>`. |
| `backstory` | The island's tragedy, told in notes. Several. |
| `secret` | The late twist, ambiguous. Several. |
| `lover_line`, `ghost_line`, `witch_line`, `villain_line` | Lines those characters say. Several each. |
| `epitaph` | Text on the key grave. |
| `doom` | Preferred catastrophe ids. |
| `music` | Preferred song or ambient tags. |
| `quote` | A quote id from `quotes.txt`. |

### Openings: `openings.txt`

`@opening <id>`: what meets the player where they come ashore, and gives the
first quest. Fields:

| Field | Meaning |
| --- | --- |
| `goal` | The quest it gives: `escape lover rest bargain resurrect keeper`. |
| `by` | `npc <role>` (that person waits on the shore), `note` (a paper lies at the player's feet) or `thing <item ids>` (one of those objects lies there). |
| `needs` | Roles that must be in the story. |
| `escapes` | Only for these ways off (`escapes.txt` ids). |
| `intro` | The last paragraph of the opening page: what the player sees. |
| `task` | The tracker line until it is dealt with: "Investigate the ...", naming what can be seen, not who it is. |
| `line` | (npc) What they say when first spoken to. Several. |
| `kind`, `font`, `title`, `text` | (note) As for notes. (thing) `text` only: the first line plain, the rest in italics. |

Extra globals here: `{vehicle}` (the way off, e.g. "the cutter Mary Rose"),
`{vehicle_place}` (where it lies), `{landing}` (where the player came ashore),
and `{item}` for a thing opening's object. The player always comes ashore
from the sea, so theme intros should not have someone else meet them.

### Character archetypes: `archetypes.txt`

`@npc <id>` with:

| Field | Meaning |
| --- | --- |
| `title`, `job` | "the vicar", "vicar" |
| `sex` | `m`, `f` or `any` |
| `age` | `min max` |
| `state` | `living ghost witch undead` |
| `ghost` | For a ghost, how it may show itself, with weights: `glow` (a shining body that lights what is near), `faint` (barely there), `light` (a light, no body), `unseen` (no body, only a faint light; heard now and then), `seeming` (solid as the living, but for a flicker now and then), `fitful` (a faint light, but now and then there as plainly as anyone). The seed picks one. If omitted, any form may be picked |
| `glow` | For a ghost, the colour of its light, as `rrggbb`. If omitted, the seed picks a cold colour |
| `era` | `victorian georgian medieval ancient` |
| `dress` | One of `frock_coat cassock fisher sailor dress mourning nightgown apron servant gentleman lady witch_robe monk_robe nun_habit knight child rags doctor keeper workman cloak` |
| `hat` | One of `none top bowler cap bonnet veil witch hood souwester helm tricorn wimple`; several lines for a choice |
| `home` | Place ids the character lives at |
| `like` | Reputation weights: `like: kindness 2 piety 1 strength -1` (from -2 to 2) |
| `aggressive` | 1 if the character attacks when hostile |
| `hp` | 1 to 10 |
| `manner` | `warm reserved suspicious shy`: how they greet and talk (see Life) |
| `patience` | 1 (very short) to 5 (saintly): how much pestering they bear |
| `haunt` | The day's routine, 2-5 lines of `<from>-<to> <activity> <where>` (below) |
| `dislike` | Deeds they mind, with weights 1-3: `dislike: grave 3 theft 2` |
| `approve` | Deeds they like, with weights 1-3: `approve: piety 2 kindness 2` |
| `greet.hostile`, `greet.neutral`, `greet.friendly`, `greet.affection` | Greetings by attitude |
| `intro` | Who they are |
| `island` | What they say of the island |
| `gossip` | What they say of `{subject}` |
| `want` | Asking for `{want}` |
| `thanks` | On being given something |
| `refuse` | Refusing to help |
| `attacked` | When struck |
| `theft` | When they catch the player stealing |
| `bark` | Idle muttering |
| `bye` | Farewells |

Reputation metrics are `curiosity kindness intellect stealth strength wit
charm piety courage honesty`.

A `haunt` line gives hours in 24-hour time (`6-12`, or `22-2` past
midnight), an activity from Life below, and where: `home` (their own place),
a place id, `grave` (a loved one's grave in the churchyard), `altar`,
`shore`, `water`, `wander` (about their own place) or `island` (walking the
island). A place the island lacks, and any hour no line covers, falls back to
home. Nobody sleeps on the island: `rest` is sitting up awake, and most
people have something to do after dark.

A record may also carry any Life key (`doing.<activity>`, `hail.<manner>`,
`observe`, `annoyed`, `saw.<deed>`, `nudge.1` ...), which is used before
the `@life` records.

### Player dialogue: `dialog.txt`

`@talk <topic>` with one key per tone: `plain kind rude charm wit pious honest
lie threat`. Topics: `greet ask_who ask_island ask_about ask_help ask_item
give_item flirt comfort insult threaten pray bye`. Context: `{subject}`,
`{item}`, `{want}`.

`@react <tone>` with keys `pleased annoyed amused moved` for how characters
answer a tone.

### Life: `life.txt`

What people say as they go about their day and watch the player. A line
for a key comes from the person's own `@npc` record first, then the `@life`
record for their state (`ghost`, `undead`, `witch`) or their manner (`warm`,
`reserved`, `suspicious`, `shy`), and last `@life default`, which has every
key. Lines are spoken, one remark each, without quote marks.

| Key | Meaning |
| --- | --- |
| `doing.<activity>` | Muttered while busy, as the player comes near. Activities: `pray mourn tend work fish watch read drink rest wander lamp haunt dig sweep brood study` (`haunt` a ghost lingering, `brood` dark muttering, `lamp` tending a lamp or light, `watch` the sea or a view, `rest` sitting up awake) |
| `hail.warm`, `hail.reserved`, `hail.suspicious`, `hail.shy` | As the player comes near: a wave, a nod, a challenge, a startled word |
| `demand` | A suspicious or hostile person who has come over to the player: the dialogue opens on this, and the player must answer or walk away |
| `observe` | Half to themselves, watching the player; `{place}` |
| `remark.night`, `.dawn`, `.dusk`, `.rain`, `.fog`, `.snow` | On the hour (by the season's sunrise and sunset) and the weather; `remark.snow` only while snow falls. Seasonal lines (`remark.night.winter`, `observe.autumn`) join these in their season |
| `remark.wet`, `.hurt`, `.carry`, `.late` | The player soaked, wounded, holding `{item}`; the end near (`{menace}`) |
| `annoyed`, `annoyed.leave` | Patience wearing thin; the last straw, after which they will not talk for a while |
| `saw.<deed>` | Seeing the player do it; for `violence` and `murder`, `{subject}` is the victim |
| `heard.<deed>` | Told of it later; `{subject}` is the teller, or the victim for `violence` and `murder` |
| `nudge.1`, `nudge.2`, `nudge.idle`, `nudge.late` | A friend's hints toward the next goal: vague (`{place}` at most), plain (`{place}`, `{spot}`), chivvying, urgent |
| `lie.place`, `lie.warn`, `lie.code`, `lie.danger`, `lie.caught` | An enemy's lies: a wrong `{place}`; keep away from `{place}` (the right one); a wrong `{code}`; go to a perilous `{place}`; found out |
| `gossip.tell` | Snatches overheard as one person passes news to another |

Deeds: `theft grave break violence murder cruelty witchcraft trespass
desecrate`, and the good `piety kindness`. Context: `{subject}`, `{place}`,
`{spot}`, `{item}`, `{code}` as above. `{menace}` may be one or many ("the
kelpie", "the sharks"), so give it a verb that suits both ("will", "came").

### Animals: `animals.txt`

`@animal <kind>`. Kinds are fixed by the code: `crow cat bat rat owl gull
sheep dog hare toad swan grim`.

| Field | Meaning |
| --- | --- |
| `where` | Place ids or terrain (`shore field wood marsh water`) where they are found, or `any` |
| `when` | `day night dusk any` |
| `group` | How many together, least and most |
| `chance` | 0-1: how likely an island is to have them at each such place |
| `most` | The most on one island |
| `shy` | Metres the player may come before they move off |
| `sound` | An sfx id, then least and most seconds between calls (`- 0 0` for none) |
| `season` | Their numbers in a season, as a share of `chance` and `most`: `winter 0` for none, `summer 1.5` for more |
| `look` | What the player sees on looking (third person, present tense) |

Crows and the cat sometimes talk: `talk.greet`, `talk.idle`, `talk.hint`
(`{place}`, `{spot}`, `{item}`), `talk.late` (`{menace}`), `talk.thanks`
(given food or something shiny), and the cat's `talk.scorn`. Narrated game
messages, in the second person: `bring` (drops `{item.a}` at the player's
feet), `lead` (goes a little way and looks back), the crows' `mob` (after one
is hurt) and `scold`, the cat's `hiss`, `rub` and `nine` (back, unharmed,
after the player killed it), the owl's `hoot`, the grim's `seen` (an omen),
the rats' `flee` (to the sea as the end nears) and the dog's `bark`, `wag`
and `growl`.

### Notes: `notes.txt`

`@note <id>` with `kind` (`diary letter sermon ledger will prayer recipe log
poem notice clipping inscription`), `use` (`lore clue_code clue_spot
clue_sequence clue_lover clue_witch warning`), `font` (`script roman
gothic`), `title`, `author` (a role, e.g. `lover`), and `text` lines, one per
paragraph. Clue notes use `{code}`, `{spot}`, `{spotm}`, `{place}`, `{item}`
or `{seq}`, which the puzzle generator fills. A `continent` line (`europe`
or `america`) keeps a note to islands on that side of the ocean.

### Epitaphs: `epitaphs.txt`

`@list epitaph` with templates using `{dead.full}`, `{dead.born}`,
`{dead.died}`, `{dead.age}`; `@list epitaph.verse` short verses.

### Riddles: `riddles.txt`

`@riddle <id>` with `q` lines (the riddle), `a` (the answer), `w` lines (two
or three wrong answers), and `source`.

### Quotes: `quotes.txt`

`@quote <id>` with `text` lines, `by` and `tags`. Public domain only.

### Hints: `hints.txt`

`@hint <puzzle>` with `h1` (oblique: irony, metaphor, analogy), `h2` (names
the place or thing), `h3` (says exactly what to do). Puzzle ids: `found
hidden container_key container_code door_key force dig dark combine trade
persuade fish reach sequence riddle give_ghost cut fill burn summon pay
assemble signal`. Context: `{item}`, `{target}`, `{place}`, `{spot}`,
`{spotm}`, `{tool}`, `{want}`, `{subject}`.

### Hiding places: `spots.txt`

`@spot <id>` with `name`, `look`, `metaphor` (several), `where` (place ids).
Ids are fixed by the code: `hollow_tree loose_stone floorboard behind_painting
well_bucket birds_nest under_altar organ_pipe bell_frame chimney clock_case
coffin urn hearth bookshelf mattress boat_hull lobster_pot rafter grave_vase
statue_base drain beehive rabbit_hole tide_pool`.

### Catastrophes: `doom.txt`

`@doom <id>` with `title`, `warn1` (at three quarters of the time), `warn2`
(nine tenths), `warn3` (the last minutes), `end` (final narration), `sky`
(`storm fire flood fog eclipse bloodmoon quake plague dead ship snow frost
gale`), `sfx`, `season` (how much likelier it is in a season, `winter 3`;
a doom the theme names counts 2 besides) and `only` (the seasons it can
happen in at all, `only: winter`).

### Seasons: `seasons.txt`

Lists only. `feast.<month>` (`feast.january` .. `feast.december`): the
feasts and holy days of each month, one chosen by the seed as `{feast}`.
`arrive.<season>` and `arrive.<month>`: a paragraph on the time of year on
the island, one chosen from both lists, shown after the intro on the opening
page and in the journal's "Why you came". The month is one of the season's
three (spring March to May, summer June to August, autumn September to
November, winter December to February).

### Endings: `endings.txt`

`@ending <id>` with `title` and `text` lines. Ids: `escape escape_with
reunion release rest bargain resurrection keeper catastrophe death murderer`.

### Items: `items.txt`

`@item <id>` with `name`, `kind` (`quest tool trinket treasure gift weapon
food note`), `model`, `desc` (one line), `examine` (looking closer),
`points`, `tags`, `verbs` (what it does to things: `open force dig light cut
fill fish reach pay burn`), `damage` (as a weapon: anything of kind `weapon`,
or with `damage` 2 or more, can be taken in hand). Some tags mean something to
the game: `wear` (can be worn as a charm; one also tagged `holy` blunts the
blows of ghosts and the dead and turns death aside once), `light` with `fire`
(a light, which can be shuttered), `key`, `holy`, `love`.
`@combine a b = c` lines in a `@list combine` (`keep` after the result keeps
an ingredient).

`class` sorts an item for the inventory window's filter, and an item may have
several: `key tool part light paper book food drink clothing jewellery weapon
keepsake toy trinket treasure money gift flower holy magic remedy poison`. An
item without a `class` line takes one from its `kind`. The game adds two of its
own as it plays: "wanted for a task" for a thing an open task still needs, and
"paper" for any thing that carries a note.

### Models: `models.txt`

`@model <id>` with one line per primitive (see `common/src/rv_model.cpp`).

### Sound: `sfx.txt`, `instruments.txt`, `music.txt`, `ambient.txt`

All sound is two-operator FM synthesis made on the processor, as in
xglbench's cgsixdemo: a carrier sine whose phase is pushed by a modulator
sine (Chowning, 1973), plus an optional noise source.

A **layer** is one FM voice, written as `key=value` pairs on a `layer:` line:

| Key | Default | Meaning |
| --- | --- | --- |
| `freq` | 440 | Base frequency in Hz (sound effects only). |
| `freq2` | freq | Frequency it glides to (sound effects only). |
| `glide` | 0 | Milliseconds the glide takes. |
| `bend` | 0 | Semitones above pitch at the start, falling to 0 over `glide` (instruments). |
| `fmul` | 1 | Multiplier on the base or note frequency, for layered sounds. |
| `detune` | 0 | Cents. |
| `ratio` | 1 | Modulator frequency as a multiple of the carrier's. |
| `modhz` | 0 | A fixed modulator frequency in Hz instead of `ratio`. |
| `index` | 0 | Modulation index (radians of phase push) at the start, 0 to 25. |
| `index2` | index | Index it moves to over `idecay`. |
| `idecay` | 0 | Milliseconds. |
| `fb` | 0 | Modulator self-feedback 0 to 7, as on Yamaha OPL chips; 6-7 is noisy. |
| `wave`, `mwave` | 0 | Carrier and modulator waveform: 0 sine, 1 half sine, 2 absolute sine, 3 quarter sine. |
| `a`, `d`, `s`, `r` | 5, 100, 0.7, 100 | Attack ms, decay ms, sustain level 0-1, release ms. |
| `len` | 200 | Milliseconds held before release (sound effects only). |
| `vol` | 1 | Layer level 0-1. |
| `noise` | 0 | 0-1 share of noise in place of the FM tone. |
| `ncolor` | 0 | 0-0.99: darkens the noise (one-pole low-pass). |
| `nhz` | 0 | If set, the noise is held at this rate in Hz, which gives it a pitch. |
| `vib`, `vibhz` | 0, 5 | Vibrato depth in cents and rate. |
| `trem`, `tremhz` | 0, 4 | Tremolo depth 0-1 and rate. |
| `delay` | 0 | Milliseconds before the layer starts. |

**`@sfx <id>`**: one or more `layer:` lines, then optional `repeat` (times
played), `every` (ms between repeats), `jitter` (random cents of pitch for
each play), `vjitter` (random level 0-1), `loop: 1` (holds until stopped,
for wind and surf), `gain` (0-1) and `pan` (-1 to 1).

**`@instrument <id>`**: `layer:` lines without `freq`, `freq2` or `len`;
the note sets the pitch and length.

**`@song <id>`**: `title`, `source` (composer or "traditional", with date;
public domain only), `use` (tags: `title church mansion village cemetery
fairy witch docks cave crypt castle lighthouse night day love danger
ending_good ending_sad ending_dark`), `tempo` (quarter notes a minute), `tpb`
(ticks a quarter note, default 4), then `part:` lines (`inst=organ vol=0.6
oct=0 pan=0 gate=0.9`), each followed by `notes:` lines.

Notes: a pitch (`C4`, `F#3`, `Bb5`; A4 is 440 Hz), `R` for a rest, or a chord
`[C4 E4 G4]`, then `:ticks` for its length. A note without `:ticks` takes the
last length. `|` is ignored and can mark bars. Every part loops with the song.

**`@ambient <id>`**: procedural music. `use` tags, `tempo`, `root` (MIDI note
number), `scale` (semitones above the root), and optional `drone:`, `pad:`,
`melody:` and `bell:` lines of `key=value` pairs: `inst` and `vol` for each;
`every` (beats between pad chords), `density` (0-1, notes per beat of the
melody), `chance` (0-1, a bell each beat).
