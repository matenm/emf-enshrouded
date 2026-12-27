# Beastmaster: for modders

How to add beasts of your own, what other mods can use, what the packs are made of, and what happens inside. Players need
none of this: see [README.md](README.md) and [MANUAL.md](MANUAL.md).

- [Your own beasts: `species_extra.lua`](#your-own-beasts-species_extralua)
- [What other mods can use](#what-other-mods-can-use)
- [The content packs](#the-content-packs)
- [Where the numbers are](#where-the-numbers-are)
- [Translating](#translating)
- [How it works inside](#how-it-works-inside)
- [What changed when](#what-changed-when)

## Your own beasts: `species_extra.lua`

A file `species_extra.lua` in Beastmaster's folder (beside `species.lua`) adds beasts: a creature of your own, or one from a
content pack you cannot share. It returns a list of entries like the ones in `species.lua`:

```lua
return {
	{ id = "troll", name = "Troll", plural = "trolls",
		template = "<GUID of the template a call spawns>",
		graph = "<GUID of the animation graph the creature runs>",
		factions = { [3] = true },  -- optional: only creatures of these factions (3: Vukah)
		health_mul = 3,             -- optional: times the game's base health
		bait = "Food_T2_Dog_Bait",  -- optional: the item it is fed; without one it is tamed only by beating it down
		pack = "my content pack" }, -- optional: it also comes as a rare wild beast, like the packs' beasts
}
```

Each entry needs `id`, `name`, `template` and `graph`. The id is saved with every such beast: letters, digits, `_` and `-`
only, and never change it later. A name has at most 20 characters; a longer one is cut.

**`like`** saves most of the rest: the beast plays like the one it names (role, health, tank, sleeping, ability, pack tactic and bait),
and runs its graph unless the entry has one. Whatever the entry gives itself counts first.

```lua
return {
	{ id = "direwolf", name = "Dire wolf", plural = "dire wolves", like = "wolf",
		template = "<GUID>",
		min_scale = 1.5 },          -- on the wolf's graph: a wild wolf of this size or bigger is a dire wolf
}
```

A beast on another's graph needs `min_scale`, `max_scale` or `factions` to be told apart in the wild. Without them it can be
given and called, but a wild one is taken for the other beast (the log says so). Beastmaster's own beasts come first. Among
the game's wild animals (faction 6) only the wolf's graph has room, from `min_scale = 1.3`: on the sabretooth's everything
from 1.3 is the bear, on the boar's everything from 1.2 the aurochs. Give a beast on those a graph of its own.

More fields, all optional:

| Field | What it does |
|---|---|
| `role_health`, `role_damage` | a tamed one's health and damage against a wild one's (1: the same) |
| `tank = true` | it draws the enemies to itself |
| `sleeps = true` | it lies down while you stand still (its graph needs sleep states) |
| `stays = false` | it is never held still while you stand still, it only turns |
| `scale` | the size in its template's ScaleComponent |
| `ability` | `hamstring`, `pin`, `rend`, `venom`, `sunder`, `frost`, `fire` or `poison` |
| `breath = { "fire", 1.0, 0.8 }` | a breath (`frost`, `fire`, `poison`) and where its mouth is: metres ahead of its feet and over them |
| `colour_of = "wolf"` | another coat of that beast: the same page in the journal, and they can breed |
| `young` | the template of its young one |
| `armoured = { [1] = "<GUID>" }` | the templates it is spawned from while it wears hide (1), bone (2) or metal (3) armour: the same creature on the same graph and at the same scale, with the armour on it |

Beastmaster checks every entry. One it cannot use is skipped, and the log says which field is wrong; a field it does not know
(a typing mistake) is named too. The log also lists the beasts added, and says when the file does not load.

Beastmaster does not ship this file. Keep a copy of yours, because an update may replace Beastmaster's folder. A beast added
here has no picture on its card (the pictures are listed in Beastmaster's `mod.json`).

`beastmaster.species <graph guid> <faction> [scale]` in the console says which beast a creature is, by the animation graph
its template runs, its faction number and its scale.

**The ids** (for `beastmaster.give`, `beastmaster.spawn`, `like` and `colour_of`):

- the game's: `wolf`, `boar`, `sabretooth`, `hound`, `rat`
- the bear pack: `bear`; the beasts pack: `aurochs`, `snake`, `crimson_snake`, `golden_snake`, `albino_snake`
- the wilds pack: `fox`, `arctic_fox`, `silver_fox`, `sand_fox`, `white_wolf`, `black_wolf`, `red_wolf`, `brown_bear`,
  `black_bear`, `snow_bear`, `cinnamon_bear`, `wilds_panther`, `black_panther`, `jaguar`, `snow_leopard`, `tiger`, `lynx`,
  `snow_lynx`, `dark_lynx`, `red_lynx`, `hyena`, `brown_hyena`, `pale_hyena`, `jackal`, `dark_jackal`, `silver_jackal`,
  `lion`, `white_lion`, `dark_lion`, `lioness`, `white_lioness`, `dark_lioness`
- only born: `frost_wolf`, `shadow_fox`, `honey_bear`, `smoke_panther`, `gold_lynx`, `ink_hyena`, `copper_jackal`,
  `silver_lion`, `silver_lioness`
- legends: `stormcrest`, `mossback`, `sunmane`, `thornveil`
- pack beasts: `packllama`, `packcamel`, `packmule` (`give` only, never wild, and not for `like`)

## What other mods can use

Beastmaster has no functions for other mods to call. What works together with it:

- **`species_extra.lua`** (above) adds beasts.
- **The "summons" wheel:** Beastmaster puts its entries on the shared wheel group `summons` (`emf.wheel_section`). A mod that
  uses the same group gets a section on the same wheel, as Necromancer does. The setting `shared_wheel` off takes
  Beastmaster's section off it.
- **Move orders:** a beast that another mod walks somewhere (EMF move orders) is left alone until that walk ends. One that is
  out is not brought back to its owner meanwhile; one at home in a Large Stable is not put back on its spot until after the
  walk. A beast out that such a walk takes out of the world (too far away) comes back beside its owner.
- **Two small C# mods for Kiln** belong to it, over Kiln's bridge to C# mods (`emf.libraries`). Without them, or on a loader
  without the bridge, the rest works.
  - *Beastmaster Window* (`kiln\mods\beastmaster-window`) draws the Beasts window in the game's look:
    `beastmaster-window:ui.show` v1 takes the window's model, `beastmaster-window:ui.action` v1 tells what was clicked. It only
    draws; every rule is Beastmaster's. It is built on Kiln's game-look kit, which Kiln still marks experimental: a new Kiln
    may need a new Beastmaster Window (the plain window opens instead). On Kiln 1.0 the loader draws the same window itself
    (`emf.window` with `look = "game"`), without this mod, and for joined players too.
  - *Beastmaster Rides* holds the rider and steers the beast: `beastmaster-rides:ride.begin` v1 and `ride.end` v1 are asked,
    `ride.changed` v1 tells.
- **The channel `beastmaster/ui`** between a server's Beastmaster and a joined player's is its own; its messages can change.

## The content packs

The four packs are EML data patches in Beastmaster's download. Kiln applies them when the game starts. They hold our models
and textures, plus instructions that copy and change the game's creatures at load time; no game files are copied into them.
With a pack, everyone in the world needs it, because it changes the game's data. Each template GUID is fixed for good.

To rebuild one (the sources are not in the repository):
`python -I tools/models/make_mod.py tools/models/packs/beastmaster_bear.json`, or `beastmaster_beasts.json`,
`beastmaster_wilds.json` or `beastmaster_armour.json`.

### The bear pack (`emf_beastmaster_bear`)

One creature, `Beastmaster_Bear` (template `b3a7c2e1-5f4d-4c8b-9e21-7a0d4b6e2f02`). Since 3.0 it is the wilds pack's broad
brown bear, made in the game's style and fitted straight onto the game sabretooth, so it moves and fights with the
sabretooth's own animations and AI. The earlier bear, on a skeleton of its own, is gone; bears tamed before come as this one,
with the same name, loyalty and talents. The template sets the size (`ScaleComponent` 1.4, which is also how Beastmaster
tells a bear from a sabretooth). The health (x2.5) comes from Beastmaster when it spawns a bear.

### The beasts pack (`emf_beastmaster_beasts`)

- **The Aurochs**, `Beastmaster_Aurochs` (template `d5f2b8e3-7c4a-4e9f-8b21-6a3c8d4e0f02`), made with Meshy and fitted to the
  boar's skeleton (its animations and AI): size (`ScaleComponent`) 1.3, damage x1.4, walk x1.1; the health (x3) comes from
  Beastmaster. Its tail follows its hips. A creature made slower in `Movement` needs its `ClientLocomotion` `runSpeed` down by
  as much: the game plays the run only from 0.99 x that speed on, below it the creature walks at a run's speed.
- **The Snake**, `Beastmaster_Snake` (template `d4c87337-8c53-41df-8488-8079046e1502`): a heavy 5 m snake, its body, skin,
  spine and animations made for this mod from nothing, played by a copy of the wolf's animation graph (the wolf's AI); damage
  x1.3, walk 1.6 and run 4.5 m/s; the health (x2) comes from Beastmaster. Older packs had other snakes.
- **The rare snakes**, `Beastmaster_CrimsonSnake`, `Beastmaster_GoldenKingSnake` and `Beastmaster_AlbinoSnake` (templates
  `d4c87337-8c53-41df-8488-8079046e1512`, `...1522`, `...1532`): the same body, each with a skin pattern of its own and its own
  copy of the skeleton and graph; sizes 1.15, 1.25 and 1.35, damage x1.6, x1.8 and x2.0; the health (x3, x4, x5) comes from
  Beastmaster. With an older beasts pack that lacks them, a wild snake is always a plain one.
- **The Stable**, `Prop_Beastmaster_Stable` (template `96a057d5-a1d9-4fc1-b313-9b923e9302fe`, pack 2.1.0): a small open stable
  with a thatched roof (its shape made with Meshy, its thatch and planks the game's own materials), 4.5 m wide, 3 m deep and
  3.4 m high, on a copy of the game's large animal bed without the parts farm animals and villagers use. Beastmaster knows it
  by its render model. You walk on its plank floor and not through its back and left walls or the low rail on the right.
  Monsters neither target nor break it (the animal bed's parts for that are taken off, as furniture has none). Like every
  placed object it is saved only inside a base, and removing the pack removes placed Stables from the world when it next loads.
- **The Large Stable**, `Prop_Beastmaster_Large_Stable` (template `c110e001-4b38-462f-a317-3a6b0d627511`, pack 2.2.0): the
  Stable 1.6 times as big (7.2 m wide, 4.7 m deep, 5.5 m high), its thatch and planks as big as on the Stable, its own model,
  its floor, walls and rail solid like the Stable's; saved and removed like the Stable.
- **The Training Grounds**, `Prop_Beastmaster_Training_Grounds` (template `e8992a73-e950-42a7-89f6-06113a049f2c`, pack 2.3.0),
  and **the Breeding Den**, `Prop_Beastmaster_Breeding_Den` (template `fdcc17b5-5e79-4ea4-b862-b9347b2aa05b`, pack 2.4.0): made
  the same way, each with a model of its own.

Without the pack (or when its content was not built) an aurochs or snake in a collection stays at home: calling it says that
it comes with Beastmaster's creature packs and how to install them, and one that was out when the world was saved goes home
with one note at the load.

### The wilds pack (`emf_beastmaster_wilds`)

76 animals in all their coats, made in the game's style, each fitted straight onto a game animal's skeleton, so it moves with
that animal's own animations and AI: the fox, hyena, jackal and the coloured wolves on the wolf's; the bear, panther, lion,
lioness and lynx on the sabretooth's; the goat, ibex, ram, deer and elk on the goat's; the Wild Ox, bison and musk ox on the
yak's; the antelope and mule on the wild cat-deer's; the monitor lizard on the amphibious crocodile's; and the pack llama, camel
and mule on the game's cat-deer companion. It also adds the Llama Harness, the Camel Saddle and the Mule Harness to the
Workbench (the pack mule and its harness from 1.1.0). 1.2.0 added the nine coats that are only born and a young body for each
coat of the foxes, wolves, bears, big cats, lynxes, hyenas, jackals and lions; 1.4.0 the four legends.

How its animals come into the world (`replace.lua`, the pools in `species_wilds.lua`):

- The goat's, ram's, deer's, elk's, ox's, antelope's and mule's kinds keep the game's wildlife AI, which cannot fight, so they
  are never tamed. The game's no-combat crocodile looks the same to Beastmaster as the fighting one, so it can become a
  lizard that fights.
- The server world has no render models for creatures. On a game somebody hosts, the host's own client world tells a snow
  sabretooth or a mountain goat by its model. A dedicated server cannot.
- Beastmaster knows these animals by its list of the ones it put into the world, because nothing else on the server tells a
  fox from a wolf. After a script reload the ones already about cannot be tamed until the next world load.
- The first spawn the game refuses (no pack) turns the replacing off until the next world load, with one line in the log, and
  takes nothing out.

### The armour pack (`emf_beastmaster_armour`)

Thirty creatures: the wilds pack's four coloured wolves and five bears, and the bear pack's bear, each in hide, bone and metal
armour, the same body in the same coat, on the same skeleton, graph and scale, with the armour as a second material. `armoured` in
`species_wilds.lua` and `species.lua` names their templates. It is a pack of its own so that an armour set is a small
download. A beast whose tier has no body in the game shows the next lower one there is (pack 1.0.0 has hide only), or its
plain body without the pack, with one line in the log for each body that is missing. A Beastmaster older than 1.36.0 does
not use the pack, 1.36.0 only its hide.

## Where the numbers are

What is not a setting stands in a table at the top of its file: talents in `talents.lua`, natures and quirks in `nature.lua`,
abilities in `abilities.lua`, pack tactics in `tactics.lua`, treats and armour in `care.lua`, the bodies in armour in `look.lua`, milestones in `milestones.lua`, deeds and titles in `deeds.lua`, trials in `trials.lua` (the trial of the day in `trial_day.lua`), finds in `finds.lua`, breeding in
`breeding.lua`, the roles of the beasts in `species.lua` and `species_wilds.lua`. The head of every file says what it does. What
is kept with the world is described at the top of `roster.lua`.

## Translating

The mod shows its texts in the language the game is set to, where it has a file for it. It has no translations yet. A
language is one plain text file in the folder `languages` beside `main.lua`, saved as UTF-8: `de.txt`, `pl.txt`; for one
country's variety `pt_br.txt`, which goes before `pt.txt`.

**To start:** copy `languages/template.txt` to your language's code. It has every text of the mod, about 1100, grouped by where
each is shown, with an empty line to write in. Do as many as you like: the rest stays English. The most seen ones are the
groups "a choice on the beast wheel", "the line of your beasts", "messages about beasts out" and "the Beasts window". The
file is read when Beastmaster loads: start the game again, or save `main.lua` once while it runs.

```
# a line for yourself
en: You are riding {name}.
to: Du reitest auf {name}.

en: You whistle: {names} comes to you.
en: You whistle: {names} come to you.
one: Du pfeifst: {names} kommt zu dir.
many: Du pfeifst: {names} kommen zu dir.
```

- Leave the `en:` lines as they are; write after `to:`, or after `one:` and `many:` where the English has two forms.
  Polish, Czech, Russian, Ukrainian and Romanian have `few:` too; Chinese, Japanese and Korean have only `many:`.
- What stands in `{ }` is filled in by the mod. Put it where your language wants it, in any order, and do not translate it.
  All of a text's `{ }` must be there (only `one:` may do without `{n}`): with one missing or misspelt the text is shown in
  English. `\n` is a new row.
- A text that is missing, empty or has a mistake is shown in English; the log names the lines that were not used. Nothing in
  a language file can stop the mod.
- The names of the kinds ("Wolf", "wolves") stand in sentences as you write them: English makes them small there, a
  translation stays as it is. Where your language needs another form, word the sentence so that the plain name fits. Use the
  game's own words for its items ("Lean Meat").
- A beast's own name is the player's: one tamed in English keeps "Wolf 2".
- Stay as short as the English on buttons, on the wheel and in the beast line.
- Commands are typed in English in every language, also "stay", "defending" or "hunt" after them; talents, titles, kinds and
  the guide's topics are found by their translated names too. The help of the commands, the settings, and what the commands for
  tests answer (`give`, `loyalty`, `nature`, `spawn`, `as`, `perf`, `threat`, `home`, `idle`, `air`) are English.
- `python tools/beastmaster_texts.py de` (in the source repository) lists what is missing, and with `--add` puts it into the
  file, ready to be filled in: use it when a new version of the mod has new texts.
- For those who change the mod: `python tools/beastmaster_texts.py --template` makes `template.txt` anew after any change of a
  text (a test compares it). The notes come from the tool's list of files, or from a comment `-- texts: ...` in the code.
- The loader's own fonts have the letters of western and central European languages and Cyrillic. Not among them: `„ “`, long
  dashes and Romanian's `ș ț`. The tool names such letters: look in the game whether they are drawn.
- Each player who joined reads their own game's language: their game says which one it is when they come in, when it is
  changed in the game's settings and once a minute, and the server writes their messages, window, wheel and signs in it. So the language file
  must be on the server (for the few texts of the player's own game, on theirs too). It needs Beastmaster 1.37.0 on both
  sides and a loader that knows the game's language (`emf.language`, Lua 1.21); else, or without a file, they read English.
  What is told to a player while they are away is written in the language they had last: it is kept in the world's save
  (`lg <account> <code>`, for players with beasts).

## How it works inside

**Calling and building**

- Beasts are ordinary game creatures with the enemy AI: they guard you as the game's companions do, and sometimes take their
  own path to a foe. There are no spell items to call them.
- That the game blocks building next to creatures that run the enemy AI is what its code suggests; it has not been seen in the
  game. Each time beasts step aside and come back the server's log has a line that says why.
- A beast that is out is taken out of the world while its owner is away, and comes back when they return.
- The game draws a creature at the size it is made with, so a new loyalty's size shows only at the next call.
- The bear's and the aurochs' health boost needs Beastmaster to spawn them: one made another way (the loader's `spawn` console
  command) has the health of the game animal it was made from.
- "In a narrow place" is asked of the game's path finder, so the mod knows only ground the owner walked over lately.

**Stables and servers**

- Render models are only on the game's client side. A dedicated server knows a built stable through the games of the players
  with Beastmaster, or by an admin's mark. The host's own game finds a new one within seconds.
- A stable's prompt is on the stable's entity in the world the host or the server runs. Beastmaster offers it again at every
  search of the world (every 30 s), so one the game dropped (the bed streamed out of view) comes back. With EMF's Lua 1.15 it
  also sees when the loader dropped it (`emf.offered`): the E key opens the window there meanwhile. A marked prop with an E use
  of its own, or one without a collider, never has the prompt.
- A joined player's game shows a window the server opens only at a stable it shows (whatever key or controller they use; not
  again within 3 s of closing one) or within 5 s after they pressed E or their stable key, so a server cannot keep opening it
  on them. While it is open their game counts its rests down itself (with 1.15.0 on their side they move every 15 s).
  `beastmaster.as #2 open` shows the window on that player's game under the same rules.

**Fights**

- A monster picked for a beast is held on it: Beastmaster writes the beast into the monster's `SelectedTargets` every server
  step, with its target switches (`DynamicAggro.allowTargetSwitches`) off. The game's threat event alone does not move a
  monster. One picked for the player is left to the game, which picks for it; it counts for the 1 in 4. The game gets its pick
  back when the fight ends for that monster, the beast falls, the owner leaves, they switch to passive mode, or the setting
  `threat` is turned off.
- Second Wind and Guard work through the game's minimum health of the beast, as the 5 s after a taming do. In those 5 s a swing
  the beast began as a wild one can land on itself. Swiftness works through its Movement multiplier, the one value
  `SPEED_ENTRIES` in `talents.lua` names. Second Wind's 5 minutes are not kept with the world.
- Which beast a wild creature is: the bear runs the sabretooth's graph at 1.4x, the aurochs the boar's at 1.3x, the snake and
  each rare snake a copy of the wolf's graph of its own. The bear pack 1 and 2's bears ran the wolf's graph, or a copy of it,
  at 1.4x.

**Lying down**

- A beast stays put through the game's own sleep: Beastmaster switches the Sleep feature on in the beast's AI
  (`DynamicEnemy01BehaviorState`: the Sleep bit in `enabledFeatures`, state Sleep, `sleepEndTime` 2 minutes ahead and renewed
  every 5 s, the game's own sleep check pushed far ahead). The game plays the sleep animation of a graph that has one: the
  wolf's, which the hound, foxes, hyenas and jackals run too. A beast whose graph has none stands there; so does the bear since
  it runs the sabretooth's graph (bear pack 2's copy of the wolf's graph had the bear's lying idle). If Beastmaster stops
  (an error), a lying beast gets up by itself within about two minutes.
- A turn is the game's teleport in place with a yaw. While a turned beast stays, its AI's own turning (Rotate,
  RotateWhileStanding, IdleTurn in `disabledFeatures`) is off, and back as it was when it gets up.
- Lua is not given the game's time: Beastmaster takes it from a called beast's `SpawnTime`, or from an AI's state change. A
  beast tamed in this session and not called since waits for that before it lies down.
- A player-side creature left with the Sleep bit (after a reload of the mod, for example) is woken at the next search of the
  world.

**Big worlds**

- Beastmaster finds players and creatures a slice of the world per step (1500 entities a step, a whole pass in a second or two in
  the biggest bases), not the whole world at once. A creature that just came into a big world counts for taming and attacks
  within a few seconds.
- The loader pauses a Lua mod whose call runs longer than 250 ms until its files change. Kiln's log (`kiln\logs\kiln.log` in the
  game folder) then says "ran longer than 250 ms", with the file and line. `beastmaster.perf` times Beastmaster's parts.

**Pictures**

- The turning picture on a beast's card is drawn from the player's own game files when the game starts (the `portraits` list in
  `mod.json`; EMF 0.5.2 or newer). The first start after installing shows a short splash while it draws. Nothing of the game's
  art ships with the mod. A pack beast's picture is drawn when its pack is installed at that start; with a pack added later it
  comes at the next start (with EMF 0.5.2 itself only after the next game or EMF update: that version does not try a failed
  picture again before then). Until a picture is there the card shows the rest as before.

**What parts need of the loader**

- The pack beast's bag needs EMF's Lua 1.42, the markers' health bar EMF 0.6.19 (Lua 1.40) in the player's game. The markers
  also hide while EMF's console is open.

## What changed when

For reports from older versions.

| Version | Before it |
|---|---|
| 1.15.0 | players who joined had no window or wheel |
| 1.16.1 | a beast being tamed went on fighting you; a bleed could kill it after taming; one brought back from far away kept its chase |
| 1.18.0 | a beast far from you was brought to your side while you glided, in the air, and fell to its death |
| 1.20.0 | beast health and beast damage were 100 %; a beast the game took out of the world did not come back by itself; beasts attacked creatures the game keeps peaceful |
| 1.20.1 | the beast health setting did not reach the beasts at home |
| 1.21.0 | no Training Grounds, no wilds pack; beasts fought the rats of houses and ruins |
| 1.23.0 | beasts came 2 m east of you, sometimes in the way of your blows and the foe's; they took fall damage; they stepped aside for a player building within 20 m, and for a building item held only for a moment; every entity of a big world was looked at in one step, which could run past 250 ms, and then beasts could not be called or petted and the windows did not open, also after a relog |
| 1.24.0 | no wheel with rings |
| 1.25.0 | no Stay, Guard and Follow, no Inspect |
| 1.26.0 | no window in the game's look |
| 1.27.0 | no natures and quirks |
| 1.28.0 | no treats and armour |
| 1.29.0 | no abilities |
| 1.30.0 | no breeding, no Track; beasts at home did not defend their stable |
| 1.31.0 | no riding, finds, gifts, alphas, breaths, Go there or effects |
| 1.32.0 | no journal, no legends |
| 1.33.0 | no choice of what a beast brings, no message about home |
| 1.34.0 | no help with the first beast, whistle, sharing, guide, milestones, limits, breeding chances, a mode for one beast, quiet beasts while you sneak or beasts that go out of your way; a treat did not shorten a rest; players who joined had a wheel without rings; an animal bed was a stable as soon as it stood in a base |
| 1.35.0 | no pack tactics, no trials; no Orders page, so a controller could not use the wheel; a passive beast took all of the damage; beasts at home had no place of their own and greeted nobody; the first pack beast came by chat only; one long message took the place of another before you could read it |
| 1.36.0 | no deeds and titles; armour could not be seen on a beast; a pair's treats were lost when its Breeding Den was taken down; no translations; far more work for the server in big worlds and with many beasts |
| 1.37.0 | bone and metal armour could not be seen on a beast; a beast called, or changed to its armoured look, a moment before the script loaded anew stayed in the world as an extra creature; when several beasts were sent home at once some of the messages were never shown; /beastmaster list showed ids; players who joined a server read English, whatever language their own game was in |
| 1.37.1 | your beasts kept biting an animal you tamed after Attack, and bit back at one you fed; an animal you tamed or fed while the script loaded anew stood still for good; a beast's damage could drift after its level changed or its taming broke off; a beast that was sent home at the moment it died did not rest; an animal could die of its own bite as you began to tame it; a beast's page did not open at all once the text shown at its deeds was too long |
