# Necromancer (`necromancer`, a Lua mod)

A Necromancer class for Enshrouded. Raise skeleton warriors that stay with you, follow you and fight, raise a lich, a
bone golem and bone wolves with the **undead pack**, and cast raging spirits: flaming skulls that rush your foe for a few seconds.
Their kills are yours: XP and loot.

It needs the `lua` mod 1.9 or newer (in the EMF zip). It is installed **switched off**: switch it on in the Mods tab
(the key under Esc) or in EMF.exe, then restart the game. It works next to **Beastmaster**: with both installed, one
summoning wheel holds your undead and your beasts. The lich, the bone golem and the bone wolf come in the **EMF creature packs**
download: install it with EMF.exe and EMF builds it when the game starts, no EML needed (below).

## How it goes

1. **Raise Skeleton** (the wheel's **Raise ...**, or `/necromancer raise`): a skeleton warrior rises beside you for 25 % of your maximum
   mana, 1 s apart. At most 3 at a time. It is your ally at your level, guards you and follows you.
   **Raise Lich** (wheel, or `/necromancer raise lich`; needs the undead pack, below): a robed sorcerer that casts
   bolts, for 40 % of your maximum mana. At most 1. It has 1.5x a skeleton mage's health and 1.3x its damage.
   **Raise Bone Golem** (wheel, or `/necromancer raise golem`; the undead pack): a 3 m brute of fused bones that
   fights with the moves of the game's Vukah elite (hunched, long arms, fists), with twice its health, for 60 % of
   your maximum mana.
   At most 1.
   **Raise Bone Wolf** (wheel, or `/necromancer raise wolf`; the undead pack): a wolf's skeleton with a horned skull
   that runs and bites with the game wolf's moves, with 1.5x its health, for 35 % of your maximum mana. At most 2.
   **Ten more undead** (wheel, or `/necromancer raise <kind>`; the undead pack 1.2.0), each on a game creature's
   body and moves:

   | Kind (`raise` word) | Fights like | Mana | At most | Health |
   |---|---|---|---|---|
   | Grave Hulk (`hulk`), Barrow Giant (`barrow`) | the Vukah elite (fists) | 60 % | 1 each | 2x |
   | Ghoul (`ghoul`) | the scavenger bully | 30 % | 2 | 1.5x |
   | Draugr (`draugr`) | the scavenger bully | 35 % | 2 | 1.5x |
   | Mummy (`mummy`), Revenant (`revenant`) | the scavenger bully | 40 % | 1 each | 1.5x |
   | Death Knight (`deathknight`), Grave Warden (`warden`) | the heavy skeleton knight (greatsword) | 70 % | 1 each | the knight's |
   | Banshee (`banshee`), Grave Hag (`hag`) | the skeleton mage (spells) | 40 % | 1 each | 1.5x |
   On a Kiln whose wheel has rings, **Raise** and **Dismiss** are one entry each: pointing at it opens a ring with
   the kinds (no second wheel).
2. **Your undead stay** until they fall. A fallen one is gone (raise a new one); its body goes a second later, so our
   own minions never drop loot. When you reload the world, the undead you had come back beside you, free of mana.
3. **Raging Spirits** (wheel, or `/necromancer spirits`): two flaming skulls for 8 % of your maximum mana. They rush
   the creature you look at (within 30 m), else the nearest foe within 12 m; with no foe they guard you. Foes are
   monsters and wild animals only: never players, allies, farm animals, or your base's dummies and mines. Each lasts
   6 s, at most 10 at a time (the oldest go first). Spirits are never saved.
4. **Attack** sends your undead at the creature you look at (within 40 m), or at what hit you in the last 10 s.
   **Gather** calls them to you.
5. **Dismiss:** **Dismiss Skeleton** (or another kind; behind **Dismiss ...** with more than three kinds out) on the
   wheel returns one of that kind to the ground, the newest; **Dismiss all** (with two or more) returns every one. In the chat: `/necromancer dismiss skeleton` (or
   `lich`, `golem`, `wolf`) and `/necromancer dismiss` for all. A dismissed one is gone: raise a new one when you need it.
6. **Kills:** when a minion's or a spirit's hit leaves a foe at 25 % health or less, you land the killing blow (XP and
   loot are yours). Never on bosses, mini-bosses or players.
7. **They stay close:** a minion more than 40 m from you comes back after 3 s; more than 80 m at once.
8. **Building:** the game most likely does not let you build or place things next to a creature that runs the enemy
   AI (that is what its code suggests; not yet seen in game), and your undead are such creatures. So while you, or
   another player within 20 m of them, hold something to build or place, your undead **step aside**: they leave for a
   moment and come back beside you, free, a few seconds after the building stops (the first time a note says so).
   **Undead step aside while someone builds next to them** (`make_room`) turns this off. `/necromancer aside` sends
   them away by hand, for example when they stand where you want to work; **Come back** on the wheel (it takes Gather's
   place meanwhile), Gather, `/necromancer aside` again, raising one, or dismissing them all ends it.
9. **In the air:** while you are on the glider (or falling for more than 1.5 s, not a jump) your undead step aside
   too, and come back beside you, free, a second after you land (the first time a note says so). Before 1.3.0 one far
   from you was brought to your side while you glided, in the air, and fell.

**The wheel (hold F2):** **Raise ...**, Raging Spirits, Gather (**Come back** while they stepped aside by
`/necromancer aside`), Attack and, with undead out, **Dismiss ...**. Raise ... opens a second wheel with every kind
you can raise, "Skeleton (n/3)", "Lich (n/1)" and so on (8 items a page: Left/Right or the mouse wheel turn the
pages): click one. Dismiss ... opens one with the kinds you have and **All**. With three kinds or fewer to raise (set
a kind's "at most" to 0 to take it off) or to dismiss, their items are on the first wheel itself: **Raise Skeleton
(n/3)**, **Dismiss Lich**, **Dismiss all**. With Beastmaster installed and **One wheel** on in both mods, F2 and F3 open
the same "Summons" wheel: "Undead: ..." and "Beasts: ..." items. Turn **One wheel** off in a mod to give it its own
wheel again. A line at the bottom left: "Undead: Skeletons 2/3, Liches 1/1, Spirits 2", and "Undead (aside): ..."
while they step aside.

## Commands

All of these work from the game's chat for every player (`/necromancer <word>`) and in the console
(`necromancer.<word>`). Without a word, `/necromancer` lists them.

| Command | What |
|---|---|
| `/necromancer raise` | raise a skeleton warrior beside you |
| `/necromancer raise lich` | raise a lich beside you (the undead pack) |
| `/necromancer raise golem` | raise a bone golem beside you (the undead pack) |
| `/necromancer raise wolf` | raise a bone wolf beside you (the undead pack) |
| `/necromancer raise hulk` (or `barrow`, `ghoul`, `draugr`, `mummy`, `revenant`, `deathknight`, `warden`, `banshee`, `hag`) | raise that undead beside you (the undead pack 1.2.0) |
| `/necromancer spirits` | raging spirits at what you look at (else the nearest foe) |
| `/necromancer attack` | your undead attack what you look at (else what hit you) |
| `/necromancer gather` | your undead come to you |
| `/necromancer dismiss skeleton` (or any other kind's word) | one undead of that kind returns to the ground (the newest) |
| `/necromancer dismiss` (or `dismiss all`) | all your undead return to the ground |
| `/necromancer list` | how many undead of each kind you have |
| `/necromancer aside` | your undead step aside (leave for now), or come back; they do it on their own while someone builds next to them |

## Settings (Mods tab, EMF.exe, or `set necromancer <key> <value>`)

| Setting | Default | What it does |
|---|---|---|
| Summoning wheel (`wheel_key`) | F2 | hold it for the wheel (any key the game does not use; V is its crafting key) |
| One wheel with Beastmaster's beasts (`shared_wheel`) | on | off: this mod's own wheel |
| Mana to raise a skeleton (`raise_mana_pct`) | 25 % | of your maximum mana; 0 = free |
| Skeletons at once (`skeleton_cap`) | 3 | 1-8 |
| Seconds between raises (`raise_cooldown_s`) | 1 | |
| Liches at once (`lich_cap`) | 1 | 0-3; 0 = none |
| Mana to raise a lich (`lich_mana_pct`) | 40 % | |
| Bone golems at once (`golem_cap`) | 1 | 0-2; 0 = none |
| Mana to raise a bone golem (`golem_mana_pct`) | 60 % | |
| Bone wolves at once (`wolf_cap`) | 2 | 0-4; 0 = none |
| Mana to raise a bone wolf (`wolf_mana_pct`) | 35 % | |
| At once, for each of the ten more undead (`hulk_cap`, `barrow_cap`, `ghoul_cap`, `draugr_cap`, `mummy_cap`, `revenant_cap`, `deathknight_cap`, `warden_cap`, `banshee_cap`, `hag_cap`) | 1 (ghoul, draugr: 2) | 0 = none: the kind leaves the wheel |
| Mana to raise each (`hulk_mana_pct`, ... `hag_mana_pct`) | as in the table above | 0-90 % |
| Mana for raging spirits (`spirit_mana_pct`) | 8 % | |
| Spirits per cast (`spirits_per_cast`), A spirit lasts (`spirit_life_s`) | 2, 6 s | |
| Spirits at once (`spirit_cap`) | 10 | the oldest go first |
| Minions come back from (`leash_m`), At once from (`leash_far_m`) | 40 m, 80 m | |
| You get your minions' kills (`xp_credit`) | on | |
| Undead step aside while someone builds next to them (`make_room`) | on | while you, or a player within 20 m of them, hold something to build or place, your undead leave and come back after |

## The undead pack (`emf_necromancer_undead`)

An EML data patch that adds new undead, made with Meshy and fitted to game skeletons, so they move and fight with
those creatures' animations and AI:
- the Lich, `Necromancer_Lich` (template `c4e1a7d2-6b3f-4d8e-9a10-5f2b7c3d9e02`), on the skeleton mage;
- the Bone Golem, `Necromancer_BoneGolem` (template `e7b3c9d1-2a4f-4e6b-8c15-9d2f4a6b8e02`), on the Vukah elite
  (`Enemy_Vukah_Melee_Elite_Armored`), as tall as it (3 m);
- the Bone Wolf, `Necromancer_BoneWolf` (template `a6cec2a9-fc9e-4e40-8ea5-bef4aa716603`), on the game wolf
  (`Enemy_Wildbeast_wolf_earlygame`): a copy of the wolf's skeleton fitted to the bone wolf's own proportions, with
  the wolf's animations made for it;
- since 1.2.0 ten undead on game bodies: the Grave Hulk and the Barrow Giant on the Vukah elite, the Ghoul, the
  Draugr, the Mummy and the Revenant on the scavenger bully (`Enemy_Scavenger_Melee_Bully`), the Death Knight and the
  Grave Warden on the heavy skeleton knight (`Enemy_Skeleton_Heavy_Hero_Dungeon`, with its greatsword), the Banshee
  and the Grave Hag on the skeleton mage.

It is in the **EMF creature packs** download on EMF's Nexus page. Install it with EMF.exe ("Install a downloaded
file") or put its folder in the `mods` folder next to the game; EMF builds it when the game starts (it is EML content:
EML or ShroudForge can apply it too).
The lich's template sets
the damage (DamageMod multiplier x1.3); its health (x1.5) comes from Necromancer when it raises a lich, the golem's
(x2) when it raises a golem and the bone wolf's (x1.5) when it raises a bone wolf.

Without the pack (or when its content was not built), Raise Lich, Raise Bone Golem and Raise Bone Wolf say that they come with the
EMF creature packs and how to install them, and nothing else changes. Undead saved in a world stay saved while the pack is missing
(one note when you load) and come back once it loads.

To rebuild it from its sources (for modders; the sources are not in the repository): `python -I
tools/models/make_mod.py tools/models/packs/necromancer_undead.json`. The pack holds the new model and its texture, plus
instructions that copy and change the game's skeleton mage, Vukah elite and wolf at load time; no game files are copied into it.

## Good to know

- It runs where the world runs: the host or a dedicated server. Without the undead pack, players who join need nothing:
  they use `/necromancer` in the chat, and each player has their own undead, kept with the world
  (`emf\config\necromancer\<world slot>.txt`; the game's saves are never changed). **With the undead pack, everyone
  needs it:** the host (or the server) and every player who joins, because it changes the game's data (an EML patch).
  The wheel and the line on screen are the host's.
- The bodies are the game's own: skeleton warriors (`Enemy_Skeleton_Melee01`) made your allies, and the flying skull
  the game's skull summons use (`Player_Companion_FlyingSkull`); the lich, the golem and the bone wolf are the undead pack's.
- Your undead are taken out of the world while their owner is away, and come back when they return.
- Old saves (version 1.0) load as they were: their skeletons come back as skeleton warriors.
- Raising and casting work with the wheel or the chat command; there are no spell items for them. The undead you can
  raise are the skeleton warrior, the lich, the bone golem, the bone wolf and the ten undead in the table above.
