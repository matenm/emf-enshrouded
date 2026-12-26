# Beastmaster

Tame the wild animals of Enshrouded and take them with you. They fight beside you, learn talents, carry you and your
things, live in a stable you build, and have young ones. Everything is kept with your world.

**Your first beast, in five minutes**

1. Find a wolf, a boar or another beast on its own, and beat it below a quarter of its health.
2. Hold **F3** (the beast wheel) and choose **Tame**. Stay within 8 m for 3 seconds. Or feed it instead: **Feed**, three
   times, with its bait in your bag (raw lean meat for a wolf or a boar).
3. It is yours. Hold **F3** again and choose **Call Wolf**; next time too, wherever you are.
4. It guards you by itself. **Attack** on the wheel sends it at what you look at; **Mode** changes how it fights.
5. Fight together and its loyalty grows: at loyalty 2 it earns its first talent point, at 3 you can ride the big ones.

If it falls it rests for a minute and comes back. You cannot lose it.

**Then, when you like**

| Build (at the Workbench) | What it gives |
|---|---|
| **Stable** | choose which beasts are active, and spend their talent points (press E at it) |
| **Large Stable** | the same, and the beasts you left at home live there: they stroll, sleep and can be petted |
| **Training Grounds** | a beast at home learns while you are away |
| **Breeding Den** | two beasts of one family have a young one, with their nature and sometimes a coat of its own |

**What you need:** Kiln 1.0 or newer. Add the zip in the Kiln Launcher (**Add mods**), leave Beastmaster and its three
packs switched on, and press Play: Kiln applies the packs when the game starts. You do not need EMF. Without the packs
the mod works, but the buildings, the bear, the aurochs, the snakes and most rare animals are not there; a message tells
the host once what is missing (not the bear pack: that cannot be seen from the mod). On a server, Beastmaster has to be on the server; players who have it too get the
wheel and the window, the others use chat commands.

**Coming from EMF?** Your beasts and stables are in the world save and stay. Kiln takes over Beastmaster's settings at its
first start.

Every number below can be changed in Kiln's settings (Settings, Beastmaster).

## How it goes

1. **Tame a beast**, in one of two ways:
   - **By defeat:** bring it under **25 %** health and choose **Tame** (wheel) or type `/beastmaster tame` with it
     within 8 m: the beast under your crosshair, else the nearest beaten-down one (in a fight it is often at your side).
     It calms down for those 3 s: it stops fighting and is held where it is (one that still runs off is put back),
     and your beasts leave it alone. Stay within 8 m. If it dies or you walk away, taming stops and it turns wild
     again. A beast someone else is taming or feeding is theirs to finish.
   - **By bait:** choose **Feed** 3 times within 10 s (the beast you look at, else the nearest within 8 m). Each feed
     takes one bait from your bag, one that suits the beast and when you meet it: raw lean meat (goats, hophares and
     rats drop it) for wolves, boars and snakes; the game's animal baits from the Farmer for the rest: dog bait for
     hounds, cat bait for sabretooths, goat bait for aurochs; red berries for bears and rats; for the rare snakes game meat
     (crimson), turkey bait (golden king) and yak bait (albino).
   - **Your first beast** (1.34.0): until you have had a beast of your own (a pack beast does not count), a beast that
     can be tamed by defeat and is within 12 m of you cannot fall under 5 % of its health. When you have beaten one
     down that far, a message tells you to choose Tame: for 12 s it cannot fall and does not fight you, then it can fall
     like any other. After that no other beast is held for you for a minute, so its pack can be beaten off. Never a boss,
     a legend or a rat, and another player's hit on the beast ends it. Your feeding window is three times as long
     (30 s). **Help with a player's first beast** (`first_tame`) turns it off for the world.
2. A tamed beast becomes your ally, guards you, and joins your collection with a name: "Wolf", "Wolf 2", "Boar"... For its first
   5 s it cannot fall (a swing it began as a wild beast can land on itself).
3. **Call a beast** from your collection: **Call <name>** on the wheel, or `/beastmaster call <name or number>`. It costs
   15 % of your maximum mana, with 10 s between calls. As many are out at once as you have **active slots** (see The
   stable), of any kinds: with two slots, two wolves.
4. **Fight together:** they defend you on their own. **Attack** (wheel) or `/beastmaster attack` sends every beast that is
   out at once: at the creature you look at (an animal too), up to 40 m away; looking at no creature, at the nearest
   monster in the direction you look (within 30 degrees; never one the game keeps peaceful toward you); else at the
   creature that hit you in the last 10 s. They go
   for it for 20 s or until it falls. When a beast's hit leaves a foe at 25 % health or less, you land the killing blow, so the XP and loot are
   yours.
5. **They stay close.** A beast that chases something more than 45 m from you drops the chase and runs back; one more
   than 60 m away for 3 s, or 120 m away at once, comes back beside you. One the game took out of the world behind you
   (a long glide, a fast travel) comes back beside you by itself (1.20.0).
6. **Modes**, for all your beasts at once: **Mode** on the wheel steps through them, or `/beastmaster mode <mode>`;
   the line at the bottom left shows it ("Beasts (passive): ...").
   - **Defending** (the first): they fight what attacks you or them, and what you send them at with Attack.
   - **Passive:** they ignore fights and keep following you; Attack still sends them at a creature (for 20 s, or until
     it falls, turns friendly or they drop the chase: then they are calm again at once).
   - **Assist:** they hold back, and draw no monsters, until you hit something; then they all go for it, and for the
     next thing you hit. A beast that is bitten defends itself. Good for sneaking, hunting together and picking one
     foe at a time (use Passive to weaken an animal you want to tame).
   - **Aggressive:** they also go after hostile creatures within 25 m of you (never wildlife, farm animals, bosses or
     players).
   - In every mode they leave alone creatures the game keeps peaceful toward you, such as the Vukah after the game's
     Vukah Language skill or wild beasts near you after its Elf skill (1.20.0). A creature you hit loses its peace and
     is a foe again; to send your beasts at a peaceful one, look right at it and use Attack.
   - **One beast its own way** (1.34.0): the **Mode** button on its card in the Beasts window, or `/beastmaster mode Fang
     passive`, gives one beast a mode of its own, whatever the others do: a bear that goes at everything, a wolf that
     holds back. The line at the bottom left names it ("Wolf (out, passive)"); clicking on to "as the others", or
     `/beastmaster mode Fang pack`, ends it. A beast you give away loses it. On a wheel with rings, look at the beast:
     the **Mode** ring is then that beast's own.
   - **Sneak together** (1.34.0): while you sneak your beasts start no fight, on Aggressive and Assist too, and the line at
     the bottom left says "Wolf (quiet)". When you strike a creature, one hits you, or you give Attack, they fight as
     their mode says; 10 s after the last hit they are quiet again if you still sneak. A beast that is bitten defends
     itself, and one on Guard keeps guarding its spot. **Beasts hold back while you sneak** (`sneak_quiet`) turns it off.
   - **Whistle** (1.34.0; NumpadMultiply, **Whistle** on the wheel, or `/beastmaster whistle`): the beasts that follow you
     come to your side at once. Attack ends, one on a chase turns back, and for 5 s they go after nothing unless you give
     Attack; one farther than 30 m is put beside you. Beasts on Stay or Guard keep their spots. The key is its own because a
     tap of the wheel key already opens the wheel for a click.
7. **A beast that falls** rests for 60 seconds, then comes back beside you by itself, free (the line at the bottom left
   and `/beastmaster list` show "rests 0:40, then comes back"). It keeps its active slot meanwhile: **Dismiss** it (the
   wheel shows "Dismiss Wolf (rests 0:40)") to leave it at home and call another. With **A fallen beast comes back by
   itself after its rest** (`back_after_rest`) off it waits at home after its rest until you call it. Its body is gone
   a second after, so our own beasts never drop loot. A beast that leaves you for another reason says why in a message
   or in the line at the bottom left, and what brings it back; "Wolf (on its way)" (1.34.0) is out, but not in the world
   just now: it is brought to you again every second.
8. **Dismiss** a beast to send it home: **Dismiss <name>** on the wheel (one for each beast that is out), **Dismiss
   all** (with two or more out), or `/beastmaster dismiss <name or number>`; `/beastmaster dismiss` alone sends every
   beast home. A dismissed beast waits at home: call it again whenever you like. Beasts that are out stay out when you
   reload the world, and they come back beside you, free of mana.
9. **Building:** the game most likely does not let you build or place things next to a creature that runs the enemy
   AI (that is what its code suggests; not yet seen in game), and your beasts are such creatures. So while you, or
   another player within 10 m of you or of them (20 m before 1.23.0), hold something to build or place for a second,
   your beasts that are out **step aside**: they leave for a moment and come back behind you, free, a few seconds after
   the building stops (the first time a note says so). Holding a building item only for a moment, such as scrolling
   past one on the hotbar, does not count (1.23.0). **Beasts step aside while someone builds next to them**
   (`make_room`) turns this off. `/beastmaster aside` sends them away by hand, for example when they stand where you
   want to work; **Come back** on the wheel, `/beastmaster aside` again, calling or taming a beast, or sending the
   last one home ends it. `/beastmaster list` shows them as "aside"; the line at the bottom left says why ("Wolf
   (aside, building)", "(aside, a player builds near)", "(aside, in the air)"), and the server's log has a line each
   time they go and come back (1.23.0).
10. **In the air:** beasts cannot glide, so while you are on the glider for half a second (or falling for more than
    1.5 s, not a jump) your beasts step aside too, and come back behind you, free, a second after you land (the first
    time a note says so). A fall counts once you dropped 6 m, a glide while your height changes. Before 1.18.0 a beast
    far from you was brought to your side while you glided, in the air, and fell to its death.
11. **Where they come to you (1.23.0):** a called beast, one that comes back after stepping aside or after its rest,
    and one the leash brings back stand **behind you**: on ground you walked over a moment before, 2.5 to 6 m back,
    unless that lies where your camera looks; else 2.5 m behind you, opposite your camera. A second, third or fourth
    beast stands 1.5 m to either side of the first. Before 1.23.0 they came 2 m east of you, which was sometimes in
    front of you, in the way of your blows and the foe's.
12. **Falls (1.23.0):** your beasts out take no fall damage, so a beast that jumps after you off a cliff lands unhurt.
    **Beasts take fall damage** (`fall_damage`) turns the game's fall damage back on.

## The stable

**Active slots.** You start with one: one beast out at a time. Slot 2 opens at character level 10, slot 3 at 20, slot 4
at 30 (settings; 0 turns a slot off). `/beastmaster slots` tells you yours and when the next one opens.

**Before your world has a stable**, you tame and call as before: any beast of your collection, as many out as your slots
(dismiss one on the wheel and call another to swap). A beast you tame while your slots are full goes home.

**The stable** is a prop Beastmaster knows: the **Stable** of the beasts pack (crafted at the Workbench from 6 wood
logs, 8 plant fibre and 2 animal fur, listed after the crude chair; a small open stable with a thatched roof, 4.5 m
wide), its **Large Stable** (12 wood logs, 16 plant fibre and 4 animal fur; the same stable 1.6 times as big, 7.2 m
wide, where your beasts at home live: see below),
or the game's **animal bed** (the straw
bed for farm animals, large or small), built in your base, within 80 m of a flame altar (on the host a new one counts
within seconds), or any prop the host
marks with `beastmaster.stable mark` while looking at it (on a dedicated server a stable counts once a player's game
with Beastmaster sees it, see Playing on a server; an admin can still type `/beastmaster.stable mark` in the chat). An animal bed your farm animals already use can be one too; it keeps working for them. **An animal bed is a stable
only once somebody uses it as one** (1.34.0): the first time a player opens the Beasts window at it (its E prompt), uses
`/beastmaster active` or `store` beside it, or the host marks it. A farm alone changes nothing. The Training Grounds and
the Breeding Den are the same; the beasts pack's Stable and Large Stable and a marked prop count at once. Every player
there is told once when it begins, and a world where it began before stays as it is. Once your world has a stable (it
stays so, kept with the world):
- only **active** beasts can be called, and the wheel lists only those; the others wait in the stable. Calling one in
  the stable says to make it active at a stable;
- at the first stable, each player's beasts that are out become active, then the first of their list, up to their
  slots;
- a beast you tame takes a free active slot; with none free it goes to your stable.

**Beasts at home in the Large Stable.** While you are within 50 m of a Large Stable, the beasts of your collection that
are not out with you (active or in the stable) show up in it: each on a spot of its own on its floor, facing out of its
open side. They stroll about near it for a while, then rest: wolves, hounds and bears lie down, the others stand still.
One that wanders off is put back on its spot. At night they sleep the whole night (no strolls) and get up one by one in
the morning. Each has the game's **E Pet** prompt: a pet turns it to you and settles it for 20 s, and your own beast
earns a loyalty point from your first pet of each game day (a day starts at each dawn while the world runs, and when it is loaded; the next
pet that day only makes it happy). **They find things for you** (1.31.0, setting `home_finds`): at each dawn up to
four of your beasts at home find something, and each keeps up to three finds until you pet one of your beasts there; that
pet hands you everything they found (so does `/beastmaster finds` near the stable, when none of yours has room in it). Meat eaters bring meat, fur or bones, berry eaters berries, honey or mushrooms, the
others twigs, resin or wood: two of a thing per find, three from a happy beast. **You choose what each brings** (1.33.0): the
button on its card, or `/beastmaster job <beast> hunt`, `forage` or `gather`; away from what its kind is best at it brings one less a find. A note tells you when something waits. They start no fight, but they defend
their stable (1.30.0): when a monster hits one of them, or a player within 20 m of the stable, they go at it, then at the
next one within 25 m, until none is left or 20 s pass without a hit. You get no loyalty from it. When a boss
or a player hits, or with the setting `home_guards` off, they go inside out of sight instead and come back 30 s after the
last hit. They have the health they have when you call them and are healed every second outside a fight; one that dies anyway comes back a minute later, and you lose nothing. A Large Stable has room for 4 beasts, all players
together (the beasts shown stay; then by player and list order); more beasts need another Large Stable. They leave when
you call them (the called one comes to your side as always), go farther than 70 m away, someone builds within 20 m of
the stable (with the setting `make_room`; back 5 s after the building stops: the game blocks building next to
creatures), or the setting `home_beasts` is off. The small Stable and the animal beds stay empty. `beastmaster.home` (console) says where yours
are and what they do.

**The Beasts window in the game's look (1.26.0):** with **Beastmaster Window** installed (a small second mod in the
same download, `kiln\mods\beastmaster-window`), the host and a single player get the window as a game screen: your
beasts as a list on the left (the active slots first, then the pack beast and the stable, each with its portrait and
where it is), the selected beast's card on the right (its turning portrait, loyalty, strength, talents with a **+**
each, a box to **rename** it, and Make active, Store, Release and Train), and what the last click did at
the bottom. It only draws: every rule is Beastmaster's own, so both windows do the same. On Kiln 1.0 the
loader draws the same window itself, without that second mod, and players who joined get it too. Where neither can
show it, the window below is used. It is built on Kiln's game-look kit, which
Kiln still marks experimental: a new Kiln may need a new Beastmaster Window (the plain window then opens instead).

**The Beasts window:** every stable shows the game's own **E Open** prompt; press E there (the host). Where a stable has
no prompt (a marked prop with an E use of its own, a prop without a collider, or one whose prompt the game dropped
until the next search), E opens the window too, looking at it within 4 m. It has two tabs at the top: **Stable**
and the selected beast's name (the open one lit). The Stable tab shows your active slots (a beast and its loyalty, an
empty slot, or a locked one with the level that opens it; an active beast that rests shows its time under them) and
the stable: the beasts not in a slot, with their kind, loyalty and whether they are at home or resting. The stable holds
8 beasts besides the active ones (setting `collection_max`, more with milestones; before your world has a stable, that is your whole
collection): a full stable takes no beast you store, and a beast you tame then needs a free active slot. Click a beast (or a slot) to select it: its own tab opens (see Talents); the
**Stable** tab brings you back, the beast still selected. On both tabs:
- **Make active**: into a free slot (it can be called);
- **Store**: out of its slot (a beast that is out goes home);
- **Release**: it leaves your collection for good (a beast that is out leaves the world); click it twice within 5 s.

E or Esc closes the window. **Players who joined** with Beastmaster switched on in their own game get the same window
(see Playing on a server). The others get the stable's commands in the chat when they press E at its prompt, and use
them within 10 m of a stable: `/beastmaster active <name or
number>`, `/beastmaster store <name or number>` and `/beastmaster release <name or number>` (the same command again
within 10 s lets the beast go). `/beastmaster list` shows which beasts are active. Rename a beast with `/beastmaster rename <name or number> <new name>`.

**Your beasts' strength.** A beast out is always at your level (also when you level up while it is out), with the
health and damage a wild one of its kind has at that level, changed by its role:

| Kind | Role | Health | Damage |
|---|---|---|---|
| Wolf | fast hunter | x1.2 | x1.15 |
| Hound | like the wolf, a bit sturdier | x1.3 | x1.1 |
| Rat | a small friend from houses and ruins (it fights as a rat does) | x1.1 | x1 |
| Sabretooth | the striker | x1.15 | x1.25 |
| Snake | quick biter | x1.2 | x1.15 |
| Crimson, golden king, albino snake | (their bites are strong already) | x1.2 | x1, x0.95, x0.9 |
| Boar | tank | x1.7 | x0.9 |
| Aurochs | charging tank | x2.0 | x1.0 |
| Bear | heavy tank | x2.2 | x1.1 |

Between fights it heals: 5 s after its last hit, 5 % of its health a second.

**Loyalty** (1 to 10) grows with the fights a beast takes part in: a point for each hostile creature it hit that dies
within 30 s (wildlife and farm animals give none); 10 points to loyalty 2, 20 more to 3, and so on (450 to loyalty 10;
the **Loyalty grows** setting changes the pace). Each loyalty makes it a little stronger and bigger: at loyalty 10 it
has 20 % more health and damage and is 1.25x its size. The strength comes at once; the size the next time you call it
(the game draws a creature at the size it is made with). `/beastmaster list` shows it; a new loyalty is told to you,
with the talent point it brings.

## The Training Grounds (1.21.0, with the beasts pack 2.3.0)

The beasts pack's **Training Grounds** (crafted at the Workbench, placed in your base like the Stable) is a round
wooden platform with a training dummy in the middle. At it, as at a stable, E opens the Beasts window: select a beast
and **Train** (or `/beastmaster train <name>`; **Back** or `/beastmaster untrain <name>`
brings it back).

- A beast in training earns **loyalty** by the game's clock: 3 points a game day by default (the **Training gives**
  setting; 0 = it only trains for the look). It counts while you are in the world, also when you are out exploring,
  and not while you are not in the world. At loyalty 10 it earns nothing more.
- Each Training Grounds holds **2 beasts** (the **Beasts a Training Grounds holds** setting, 1 to 4), all players
  together; one more is refused until a beast comes back or you build another.
- While you are within 50 m, your beasts in training show up on the platform and pass the time: they go for the dummy
  and swing at it, rest facing it, sniff about, and lie down by the hay, the bowl, the rope or the bones. At night they
  rest. Nothing breaks and they never fight there.
- Calling a beast in training ends its training (it comes to you as usual). A Training Grounds taken down sends its
  beasts back to the stable.
- `/beastmaster train` with no name says where your beasts train and how far they are to the next point.

## Breeding and the Breeding Den (1.30.0, with the beasts pack 2.4.0)

The beasts pack's **Breeding Den** (crafted at the Workbench, placed in your base like the Stable) is where two of your
beasts can have a young one. E at it opens the Beasts window: select a beast, click **Pair**, then its partner (or
`/beastmaster pair Rex with Luna`).

- **Who:** two beasts of one family (a wolf and a white wolf, not a wolf and a fox), both at loyalty 5 or more and at
  home, for 3 treats each. There is no male or female.
- **When:** the young one is born after a game day (24 game hours) with you in the world, wherever you are. The pair
  stays at the Den until then; **Part** ends the pair, the treats are gone. A Den holds one pair and two young ones.
- **It needs a place** in your stable like any other beast; with none free it waits. Its parents then rest from pairing
  for three game days (less with milestones).
- **What it inherits:** the kind and coat of one parent, half and half, and 1 time in 20 another coat of the family. Its
  nature is a parent's 7 times in 10. Each quirk of its parents comes along half the time, two at most, and a good one
  before a bad one.
- **Coats that are only born:** when the parents wear two different coats, 1 birth in 12 has one that no wild animal has:
  Frost wolf, Shadow fox, Honey bear, Smoke panther, Gold lynx, Ink hyena, Copper jackal, Silver lion and lioness (the
  wilds pack 1.2.0). They are as strong as the other coats. A lion and a lioness are one family.
- **You see it before (1.34.0):** after a click on Pair, point at a partner: its tooltip tells the kinds and coats their
  young one can have, its nature and its quirks, each with its chance, and whether a coat that is only born can come.
  `/beastmaster pair Rex with Luna odds` tells the same anywhere, without a Den and before they are ready, and why they
  cannot pair now. The chances are counted from the rules the birth itself uses. Nothing is paid for asking.
  In the window of a player who joined, with very many partners, the last ones may show no forecast: ask with `odds`.
- **Breeding for something:** two parents of one nature pass it on 73 times in 100 (**Retrain** gives a parent another
  one), a quirk both have comes along 3 times in 4, and a legend's young one has its family's plain coat.
- **It grows** at the Den for two game days: half size at first, then bigger in steps. You can pet it and give it treats,
  not call it. Grown, it starts at loyalty 2 and is a beast like the others.
  With the wilds pack 1.2.0 foxes, wolves, bears, big cats, lynxes, hyenas, jackals and lions have a cub's body until
  then; the others are a smaller one of their kind.
- Its card names its parents; point at them for its grandparents.
- A Den taken down ends its pair, and its young ones grow up in the stable.

The settings **Beasts can breed**, **A young one is born after** and **It is grown after** are in the group Breeding.

## The pack beasts: llama, camel and mule (with the wilds pack and EMF's Lua 1.42)

A llama (or a camel, or a mule) that carries your things. It follows you like your beasts but never fights: it is
never sent at a monster, the game's fights are taken off it at once, and monsters are never drawn to it. It has a slot
of its own: it comes whatever your active slots, one per player, and it is not counted in your collection or your
stable.

- **Call it** with `/beastmaster pack` (again: it goes home), the wheel's **Call Pack llama**, or **Call** in the Beasts
  window's **Pack beast** row.
- **Its bag:** **E Open** at the llama shows the game's own chest screen, 16 slots. Only its owner opens it; anyone
  else is told whose bag it is.
- **Nothing is lost:** what is in the bag is kept with the world (second by second, and when it goes home, steps aside
  or you leave) and goes back in when it comes again. Gear keeps its level and rarity; its wear is mended.
- **Let go for good** (Release at a stable): what it carried goes into your inventory, the rest drops at your feet.
- **Another player near it:** the bag is not offered while they stand at the llama (the game's chest screen would open
  for them too); it comes back when they leave.
- **If the game ends without saving** (a crash, Alt+F4) right after you put things into the bag, they may be both in the
  bag and in your inventory: the bag is kept at once, your character only when the game saves.
- **Getting one:** craft a **Llama Harness** (4 Animal Fur, 6 Plant Fibre, 2 String), a **Camel Saddle** (6 Animal
  Fur, 6 Plant Fibre, 4 String) or a **Mule Harness** (4 Animal Fur, 8 Plant Fibre, 2 String) at the Workbench, then
  `/beastmaster pack` (or the Beasts window's **Pack beast** row): with no pack beast yet it takes one from your bag (the
  Llama Harness first, then the Camel Saddle, then the Mule Harness) and gives you that pack beast. One pack beast per
  player: release yours at a stable for another kind. The host can also give one (`beastmaster.give packllama`,
  `packcamel` or `packmule`). The pack mule and its Mule Harness need the wilds pack 1.1.0 or newer.
- The pack camel and the pack mule are a camel and a mule on the same companion as the llama, with the same 16-slot
  bag; everything above holds for them. The mule in the wild (with the antelope, in place of a wild cat-deer) is
  another creature and stays wild.

## Talents

Each loyalty above 1 gives a beast a **talent point** (9 at loyalty 10). Spend them at a stable: on the beast's tab of
the Beasts window (its **+** buttons), or `/beastmaster talent <name or number> <talent>` within 10 m of a stable.

| Talent | Per point | Most | What it does |
|---|---|---|---|
| Strength | +4 % damage | 5 | on top of its role and loyalty |
| Toughness | +5 % health | 5 | on top of its role and loyalty |
| Swiftness | +4 % speed | 3 | it moves faster |
| Second Wind | | 1 | a killing blow leaves it at 20 % health instead; then 5 minutes before it works again |
| Ambush | +50 % | 2 | its first hit on a foe in a fight deals that much more (a bonus that kills is your kill: XP and loot, with You get your beasts' kills on) |
| Guard | 3 s, 5 s with 2 points | 2 | it takes no damage for the first seconds of a fight (the hit that starts it is healed back), once every 30 s |
| Menace | +10 % of the monsters | 3 | it draws more of the monsters in a fight (see Monsters and your beasts) |
| Taunt | | 2 | when a monster hits you within 10 m of it, it roars: the monsters of the fight within 10 m of it turn on it for 6 s; then 45 s before it roars again (30 s with 2 points) |

A fight starts with the first hit to or from the beast after 10 s without any. A beast that is out gets Strength,
Toughness, Swiftness, Second Wind, Menace and Taunt at once, Ambush and Guard from its next fight. Talents act only
while the beast is out. **Reset talents** (on its tab, or `/beastmaster talents <name or number> reset` at a stable)
gives every point back, free, at once. When a beast has more points spent than its loyalty gives (its loyalty was set
lower, or the Loyalty grows setting turned down), it keeps them, but no new point can be spent until a reset ("2 too
many: reset to choose again"). A release forgets a beast's talents; a rename keeps them. The numbers are in one table at
the top of `talents.lua`.

## Nature and quirks (1.27.0)

Every beast you tame has a **nature**, one of nine, each as likely as the others: Fierce (+10 % damage, -10 % health),
Reckless (+10 % damage, -10 % speed), Sturdy (+10 % health, -10 % damage), Stubborn (+10 % health, -10 % speed), Swift
(+10 % speed, -10 % health), Skittish (+10 % speed, -10 % damage), or Calm, Loyal or Curious, which change nothing. It
goes on top of the beast's role, loyalty and talents. About four in ten also have a **quirk**, a few of them two:

| Quirk | What it does |
|---|---|
| Brave / Timid | draws 10 % more / fewer of the monsters in a fight |
| Night-eyed | +10 % damage at night (18 to 6 by the game's clock) |
| Hunter | +10 % damage while it goes for a wild animal |
| Quick learner / Lazy | loyalty grows about 15 % faster / it trains 15 % slower at a Training Grounds |
| Hardy / Glutton | rests 25 % shorter / longer after it falls |

Both are on the beast's card in the Beasts window. Beasts you had before get theirs when the world loads. **Retrain**
on the card (or `/beastmaster retrain <name or number>` at a stable), clicked twice, gives a beast another nature for one
loyalty, at most once a day; its quirks stay. Pack beasts have neither. The setting **Beasts have a nature and quirks**
turns all of it off. The numbers are in two tables at the top of `nature.lua`.

## Abilities (1.29.0)

From loyalty 2 on, a beast's bite does something more to a foe, by its kind. It works by itself and then rests 15 s:
there is no button and no talent point to spend. The beast's card names it.

| Kinds | Ability | What it does |
|---|---|---|
| Wolves, hound, foxes, hyenas, jackals | Hamstring | the foe is slowed for 6 s |
| Sabretooth, panthers, lynxes, lions and the other cats | Rend | the foe bleeds for 5 s: 60 % of the bite's damage |
| Boar, aurochs | Pin | the foe cannot walk for 2.5 s; not a boss |
| Bears | Sunder | the foe takes 20 % more damage from all beasts for 5 s |
| Snakes, rat | Venom | the foe is poisoned for 6 s: 60 % of the bite's damage |
| Frost wolf, snow bear, snow leopard, snow lynx | Frost Breath (1.31.0) | the foe and up to 2 more within 4 m are slowed for 4 s |
| Crimson snake, cinnamon bear, copper jackal | Fire Breath (1.31.0) | the same reach; they burn for 5 s: 60 % of the bite's damage, shared between them |
| Golden king snake, albino snake | Poison Breath (1.31.0) | the same reach; poisoned for 6 s: 60 % of the bite's damage, shared between them |

Pack beasts have none, and players and their beasts are never hit by one. The setting **Beasts use their kind's ability**
turns them off. The numbers are at the top of `abilities.lua`.

## Treats, happiness and armour (1.28.0)

Nothing here ever makes a beast weaker than it is without it.

- **Treat** on a beast's card (or Feed while you look at your own beast, or `/beastmaster treat <name or number>`) costs
  one of the food its kind is tamed with, Lean Meat for a kind without a bait. It heals the beast 25 % and makes it
  **happy** for 30 minutes of play (longer with milestones): +5 % damage and health. Another treat starts the time again. The beast line says
  who is happy. A beast that is not happy is content: as strong as ever.
  Given to a beast that rests after a fall, a treat also halves the rest that is left, twice a fall (1.34.0).
- **Armour** takes hits before the beast's health does, until it is worn through; **Repair** makes it whole for a part of
  the price, by how worn it is. A blow bigger than the beast's health still kills it. It stays on when the beast falls.
  It does not show on the beast yet.

| Armour | Takes | Price | Repair, at most |
|---|---|---|---|
| Hide | 15 % of its health | 10 Dried Fur | 3 |
| Bone | 25 % | 20 Bones | 6 |
| Metal | 35 % | 10 Iron Bars | 3 |

All of it is paid from your bag. Pack beasts take neither. The settings **Beasts can be happy (treats)** and **Beasts can
wear armour** turn each off. The numbers are at the top of `care.lua`.

**The beast's tab** shows the beast under its name, slowly turning (a picture EMF draws from your own game, see Good to
know), then its kind and level (yours), its loyalty and the kills to the next, what its role, loyalty and
talents make of its health, damage and speed ("Health x1.32, damage x1.27, speed x1.08"), whether it is out, at home or
resting and active or in the stable, then "Talents: 3 points (1 left)", a row per talent with its points ("Strength 2/5:
+8 % damage") and a **+** (off when the talent is full or no point is left; Second Wind says "ready" or when it works
again while the beast is out), **Reset talents**, and Make active, Store and Release.

**The wheel (hold F3):** Tame, Feed, Attack, **Mode** (steps defending, aggressive, passive, assist), **Stable: animal bed** (with the beasts pack: **Stable: Workbench**) while your world uses no stable (it says what to build, or to press E at the bed you have), **Come back** while your beasts stepped aside by `/beastmaster aside`,
**Dismiss <name>** for each beast that is out (and **Dismiss all** with two or more out), then **Call all** (as many as you have free
slots, with two or more to come) and **Call <name>** for up to 6 beasts that are at home or resting (once your world has a stable: the active ones); a resting one shows its time
left. The labels are short so they fit the
wheel; the mouse wheel turns the page when there are more than 8 items.

**On a Kiln whose wheel has rings (1.24.0):** the wheel is shorter. **Tame** opens a ring with Tame, Feed and Inspect
(1.25.0), **Mode** opens a ring with Passive, Defending and
Aggressive (the one in use says "now"), **Call** a ring with every beast you can call (no limit of 6), and **Dismiss**
a ring with the beasts that are out and **All**. With one beast to call or to dismiss it stays a single entry
("Call Wolf"). Point at an entry to open its ring, then click the choice or let go of F3 on it. If you prefer one
ring, switch "Wheel rings" off in the Kiln Launcher's Settings: the same choices show as "Call: Wolf". On a Kiln
without rings the wheel is the one described above. With **Necromancer** installed too, F3 and F2
open one "Summons" wheel with "Beasts: ..." and "Undead: ..." items; turn **One wheel** (`shared_wheel`) off to keep
Beastmaster's own wheel. A line at the bottom left lists your beasts that are out, aside or resting: "Beasts: Wolf
(out), Bear (rests 1:20)".

**Stay, Guard here and Follow (1.25.0):** a beast that is out can keep a spot instead of following you. Look at one of
your beasts and choose the order on the wheel, or type `/beastmaster stay`, `/beastmaster guard` or
`/beastmaster follow` (with a name or number for one beast; with nothing and no beast under your crosshair, every
beast that is out).
- **Stay:** it stays where it stands, lying down if its kind can, and fights only what hits it (for 10 s after a
  hit).
- **Guard here:** it keeps to its spot, wandering up to about 10 m around it, and goes at monsters that come within
  15 m of the spot (`guard_m`), whatever your mode; it drops one that leads it more than twice that far away.
- **Go there (1.31.0):** your beasts walk to the ground you look at, up to 30 m away, and guard that spot. On the wheel
  under **Orders** (a wheel with rings), or `/beastmaster go`.
- **Follow:** it comes along again. Calling it, or sending it home, ends its order too.

A beast on Stay or Guard keeps its active slot, and Attack and the aggressive mode leave it on its spot. It goes home
by itself when you are more than 100 m from the spot (`post_far_m`), and comes back beside you after it fell or after
you left the world and came back. While you build next to it it steps aside like the others and is back on its spot
after. The line at the bottom left says "Wolf (stays)" or "Wolf (guards)", and `/beastmaster list` how far from its
spot it is now. On a wheel with rings the orders are
a ring under **Orders**; on a wheel without, one entry names the next order (Stay, then Guard here, then Follow).

**Track (1.30.0):** choose **Track** on the wheel (under **Tame** on a wheel with rings) or type `/beastmaster track
[kind]`: the beast nearest you smells out a wild animal you could tame and turns to it, and the animal has a marker (on
the map too) until you are near it, or for 3 minutes. It picks the rarest there: a coat or a rare snake, then the packs'
animals, then the game's; with a kind (`track fox`) only that one. A beast smells 60 m far at loyalty 1 and 10 m more a
level. 30 seconds between two tries. The setting `track` switches it off.

**Ride (1.31.0, needs Kiln and the Beastmaster Rides mod):** stand within 6 m of a beast that is out and press **End**
(`ride_key`), choose **Ride** on the wheel, or type `/beastmaster ride [name or number]`. You steer it like a horse:
forward and back go where it faces, left and right turn it, and Sprint makes it gallop. Hold Sneak for a second to get
off, or choose **Get off**. Wolves, hounds, boars, sabretooths, bears, aurochs and the big cats carry you from loyalty
3, pack beasts from the start; smaller animals and young ones do not. Press **Jump** and the beast you ride attacks what
is in front of it with its own lunge (pack beasts have none), at most every 2.5 seconds. It picks no fights of its own
and does not wander, and your other beasts follow. You are drawn at the beast's size: on a big one you are bigger too.
Every player who joins needs the Rides mod as well.

**Lend a beast to friends (1.34.0):** `/beastmaster share <beast>`, or the **Shared** button on its card, lets every other
player in the world ride it and tell it to Stay or to Follow; `share <beast> off` ends that (a friend on it gets off).
Off at the start, for each beast by itself.
- **Riding:** your friend stands beside it and uses the ride key, **Ride** on their wheel or `/beastmaster ride [name]`, with
  the rules you have (loyalty 3, a kind big enough; they need the Rides mod). A beast of their own comes first, unless
  they look at yours. You get a note who rides it.
- **When they get off** near you (`leash_m`, 60 m) it goes to you. Farther off it waits for them where it stands, and
  comes back to you once they are more than `post_far_m` (100 m) from it or leave the world.
- **Orders:** Stay and Follow for the shared beast they look at, or the one beside them when none of their own is out
  (within 8 m), or by name within 40 m. Follow sends it back to you.
- **It stays yours:** only you call it, send it home, send it at a monster, give it away or change anything about it. Its kills
  count as yours, also when a friend rides it. A pack beast can be lent too: its bag still opens only for you.
- Send it home and call it to have it back at once. When you leave the world it leaves with you, also from under a friend.

**Inspect (1.25.0):** look at a creature and press Home (`inspect_key`), choose **Inspect** on the wheel (under
**Tame** when the wheel has rings), or type
`/beastmaster inspect`: a note says what it is, whether you can tame it, at what health and with what bait, and its
health now. On one of your own beasts it says its loyalty and whether it follows, stays or guards. (The key works on
the host's game; a player who joined uses the wheel or the command.)

**Wild bears, aurochs and snakes (with their packs):** about every 30 minutes of play, when there is no wild one yet, one of
them (at random, from the packs you have) appears 50-70 m from a player who is out in the open, at that player's level;
never within 40 m of a flame altar. Beat it down or feed it its bait to tame it.
- **Bear** (bear pack): 1.4x a wolf's size, 2.5x its health, 1.5x its damage, a little slower.
- **Aurochs** (beasts pack): a huge horned wild bull on the boar's skeleton, it charges like a boar: 1.3x a boar's
  size, 3x its health, 1.4x its damage, a little slower.
- **Snake** (beasts pack): a 5 m snake from a 3D scan of a pit viper, on a spine and animations of its own: it
  slithers, rears up like a cobra and strikes; 2x a wolf's health, 1.3x its damage, a little slower.
- **Rare snakes** (beasts pack): now and then a wild snake is a rare one, bigger and tougher. Whoever slays it (the
  last player to hit it, else the nearest player within 60 m) gets a bonus in their bag: runes, by chance a tier-2
  rune, and by chance a weapon of that rarity at their level.

  | Kind | Of the wild snakes | Size | Health / damage (x a wolf's) | Runes | Tier-2 rune | Weapon |
  |---|---|---|---|---|---|---|
  | Crimson snake | 1 % | 1.15x | 3x / 1.6x | 3-5 | 15 % | 5 %, epic |
  | Golden king snake | 0.4 % | 1.25x | 4x / 1.8x | 4-6 | 25 % | 10 %, epic |
  | Albino snake | 0.25 % | 1.35x | 5x / 2.0x | 6-10 | 50 % | 25 %, legendary |

## Monsters and your beasts

Monsters in a fight with you or your beasts split between you and the beasts that are out. Each beast draws a share of
them:

| Beasts | Draws | With Menace (3 points) |
|---|---|---|
| Tanks: boar, bear, aurochs | 50 % | 80 % |
| The others: wolf, hound, rat, sabretooth, snakes | 20 % | 50 % |

The shares of several beasts add up; you keep the rest. Your beasts draw at most 90 % of the monsters in all, and of a
boss (or a mini-boss) at most 35 %, also when they stand much nearer to it than you do. The beast's tab says what it
draws ("Draws 50 % of the monsters in a fight").

- **Who a monster goes for:** when it joins a fight with you or your beasts (it hits you or a beast, you or a beast hit
  it, or it goes for you or a beast), it picks between you and your beasts within 30 m of it by those shares, the nearer
  of your beasts weighing more. A monster that goes for another player or another player's beast is theirs.
- **Groups split:** at least 1 in 4 of the monsters in a fight stay on you, from 2 monsters on and rounded up (1 of 2,
  2 of 5, 3 of 9), however high the shares; a single monster can go to a beast.
- **No flip-flopping:** a monster keeps its target at least 8 s, then picks again. It picks again at once when its beast
  falls, is sent home or is out of its reach; when none of your beasts is left near it, it is the game's again.
- **Taunt** (a talent) sends the monsters near a beast at it for 6 s when one of them hits you; a boss in the middle of
  an attack turns when the attack ends. A roar that turns no monster is not spent.
- **Passive mode:** your beasts draw no monsters; the game decides alone. One beast with Passive as its own mode draws
  none, while the others still do.

A monster picked for a beast is held on it: Beastmaster writes the beast as its pick (the game's own target choice).
One picked for you is left to the game, which picks for it (it counts for the 1 in 4). A boss in the middle of an
attack keeps its target until the attack ends. The game gets its pick back when the fight ends for that monster (no hit
between it and you or your beasts for twice the hold, 16 s, or it goes home, flees or stands idle), the beast falls, you
leave, you switch to passive mode or turn **Beasts draw monsters** off. `beastmaster.threat` (console) lists the
monsters in your fights now and who they are on.

## When you stand still

When you have stood still (moved less than 1 m) for 10 s, out of a fight (no hit to or from you or your beasts for
10 s, no monster held in your fight) and not building, your beasts pass the time, each in a scene of its own, and pick
a new one every 30 to 60 s. A beast takes part while it follows you within 15 m and is not busy (no Attack order, not
falling, in water or fighting); one that wanders farther, or that the game moves on, drops out alone and joins again
when it is back. The wolf, the hound and the bear can lie down; the other beasts stand still where a scene keeps them.

- **Settle:** a wolf, a hound or a bear lies down where it is. The other beasts do not settle.
- **By the fire:** with a campfire, a fireplace or a base's flame altar within 15 m of it, the beast turns to face the
  nearest and stays there (a wolf, a hound or a bear lies down facing it).
- **Watching:** with a villager within 15 m of it, it turns to face them and stays there (a wolf, a hound or a bear
  lies down facing them).
- **Night watch:** at night (18:00 to 06:00) with two or more beasts taking part, one that is not a wolf, a hound or a
  bear keeps watch, standing and facing away from you, while the wolves, hounds and bears settle. With only wolves,
  hounds and bears, all of them settle. A lone wolf, hound or bear settles; another lone beast picks as by day.
- **Sniffing about:** it wanders around you, as it does anyway.

A beast that turned keeps facing that way while it stays. They all get up and follow you the moment you are 2 m from
where you stood, a fight starts (a hit to or from you or one of them, or a monster joins a fight with you), you call,
dismiss or store a beast or send them with Attack, or you start building; then they wait for another 10 s of
stillness. Each player's beasts follow only that player's stillness. **Beasts pass the time while you stand still**
(`idle`) turns it off; **After you stand still for** (`idle_s`) sets the 10 s. `beastmaster.idle` (console) says what
each beast does now.

In a narrow place you came through (a door, a corridor under 2 m wide) a beast does not lie down or stay: it wanders on
(1.34.0). The mod asks the game's path finder for that, so it knows only ground you walked over lately.

## Out of your way (1.34.0)

A beast that stands close in front of you (1.5 m) while you want to walk goes behind you, to ground you came over. If it
is still in the way 1.5 s later it is put there. A beast on Stay or Guard moves only when you push against it for a
moment and get nowhere, and goes back to its spot after. Not in a fight, not a beast you ride, and at most once every
5 s for each beast. **Beasts go out of your way** (`out_of_way`) turns this and the narrow places off.

## Playing on a server

Beastmaster runs where the world runs (the host, or a dedicated server). A player who joins:

- **with Kiln and Beastmaster switched on in their own game** gets everything the host gets, drawn on their own screen:
  the Beasts window (E at a stable), the beast wheel (hold F3, their own key; with rings where the host has them, 1.34.0), the beast line at the bottom left, and
  the news as notes at the top of the screen. The beast's turning picture is drawn from their own game. The server
  decides everything: their game only shows what the server sends and passes clicks back, so nothing can happen that
  the server did not allow. It needs the same Beastmaster version on both sides (1.15 or newer). Their game shows a
  Beasts window the server opens only at a stable it shows (the game's E prompt, whatever key or controller they use;
  not again within 3 s of closing one) or within 5 s after they pressed E or their stable key, so a server cannot keep
  opening it on them; while it is open, their game counts its rests down itself (with 1.15.0 on their side they move
  every 15 s).
- **without it** plays as before: the stable's commands and everything else with `/beastmaster` in the chat, the news
  as chat lines. (A server with the creature packs needs every player to have Kiln and the same packs: the creatures
  are game content that all players' games must have.)

**For server owners:** a dedicated server has no models to see a stable by, so the games of players with Beastmaster
tell it where the stables they see are (a Stable, a Large Stable or an animal bed within 80 m of a flame altar). Those
stables count for everyone, are kept with the world, and stop counting when a player's game near one no longer sees
it. Marking stables (`/beastmaster.stable mark`) still works. The Large Stable's beasts at home show up there too. The
first stable a world gets (a bed: once a player uses it as one, see The stable) makes it one where only active beasts can be called (as in a game someone hosts): players
without EMF then choose their active beasts with the chat commands at a stable. Any player's game can report a stable,
so a player could make a prop count as one; a stable only opens the window and holds the beasts at home.

**Limits on beasts out (1.34.0):** two settings in the group Server, both off (0) at the start, take effect at once:
- **Beasts out per player** (`player_beasts_max`) counts on top of the active slots: the lower of the two holds. A pack
  beast is not counted.
- **Beasts out in the whole world** (`server_beasts_max`) counts the beasts of all players who are in the world, pack
  beasts too. Beasts at home in a Large Stable, in training or at a Den are not out.

A call over a limit is refused and says why; so does Call all, which brings as many as fit. A beast you tame over it is
yours and goes home. A beast that rests after a fall, or stepped aside, keeps its place and comes back by itself. A
player who leaves gives their places up: when they come back and the world is full, their beasts wait at home. Lower a
limit while beasts are out and those over it go home, with a note to their owner: the last in a player's list, or, for
the whole world, one after another from whoever has most out, pack beasts last. A ridden beast stays until its rider is
off. Going home costs nothing: loyalty, talents and what is in a pack beast's bag are kept. `/beastmaster slots` says
what the limits are.

`beastmaster.as #2 give wolf`, `beastmaster.as #2 open` and the like (console only) run a word as another player, for
testing on a dedicated server, where the console has no player of its own. `open` shows the window on that player's
game once without a key press; after that, only at a stable or within 5 s after they pressed E or their stable key.

## Markers

With **Beast markers** on, every beast you have out shows its name, how far it is and its health (a bar, with EMF
0.6.19 or newer on your game) over its head, an arrow at the
edge of the screen when it is behind you or off screen, and a marker on the map (M). With **Stable markers** on, the
world's stables show on the map and, within 200 m, in the world. Both are **off** at the start.

- The settings are the world's (the host's or the server's). Each player can choose for themselves:
  `/beastmaster markers on|off` and `/beastmaster stable_markers on|off` (kept with the world for that player).
- You see only your own beasts; the stables are everyone's.
- Players who joined need Kiln on their own game (it draws the markers there); Beastmaster on their game is not needed.
- The markers hide while a menu or the map shows its own screen, and while EMF's console is open.

## The Guide (1.34.0)

The **Guide** tab of the Beasts window tells how everything works in short lines, with your own settings' numbers: taming,
calling, fighting, loyalty, the stable, care, training, breeding, riding. In the chat: `/beastmaster guide` names the
topics, `/beastmaster guide tame` tells one.

## Journal and milestones

The **Journal** (its tab in the Beasts window, or `/beastmaster journal`) counts every kind of beast you have had, each coat
a kind of its own, also when the beast is gone (1.32.0).

**Milestones** (1.34.0) are nine goals for a collector. Each is reached once and kept for good, and most make life with many
beasts a little easier; none makes a beast stronger. The Journal shows how far you are, and the last one you reached in this
list is your title there.

| Milestone | Goal | Reward |
|---|---|---|
| Beast Friend | have had 5 kinds | a treat's happy time is 10 min longer |
| Alpha Tamer | tame an alpha | a treat's happy time is 10 min longer |
| Collector | have had 15 kinds | 1 more place in your stable |
| Breeder | breed a young one | parents rest 12 game hours less from pairing |
| Sworn Friend | bring a beast of your own to loyalty 10 | a treat's happy time is 10 min longer |
| Beast Keeper | have had 30 kinds | 1 more place in your stable |
| Legend Seeker | have had a legendary beast | 1 more place in your stable |
| Bloodline | have had every coat of one family (of three coats or more) | parents rest 12 game hours less from pairing |
| Beastmaster | have had every kind | 1 more place in your stable |

All nine together: 4 places, a happy time of 60 minutes, and one day of rest from pairing in place of three. The goals from 15
kinds on, the alpha and the legend need the wilds pack. A beast another player gave you counts for the kinds, not for Alpha
Tamer, Breeder or Sworn Friend. If you update from an older version, you get what your save still proves some seconds after you
come into the world, in one message; a beast you let go before counts only as a kind. Each player has their own, kept with
the world, also on a server. The setting **Milestones give rewards** turns the rewards off, and the sizes are settings beside
it (group Milestones). With fewer places than beasts nothing is lost: the stable only takes no more.

## Commands


| Command | What |
|---|---|
| `/beastmaster guide [topic]` | how it all works, in short: the topics, or one of them (`guide tame`) (1.34.0) |
| `/beastmaster list` | your beasts and their loyalty: "1. Wolf - wolf, loyalty 3, out, active", "2. Bear - bear, loyalty 1, rests 0:40" (", active" once your world has a stable) |
| `/beastmaster journal [kind or milestones]` | (1.32.0) the kinds of beast you have had, by family, and how far your milestones are; with a kind (`journal wolf`) all its coats, and which are only born; `journal milestones`: every goal and its reward (1.34.0) |
| `/beastmaster slots` | your active slots and the level that opens the next one |
| `/beastmaster journal [kind]` | (1.32.0) the kinds of beast you have had, by family; with a kind (`journal wolf`) all its coats, and which are only born |
| `/beastmaster slots` | your active slots, the level that opens the next one, and the server's limits |
| `/beastmaster active <name or number>` | within 10 m of a stable: make a beast active (into a free slot) |
| `/beastmaster store <name or number>` | within 10 m of a stable: put a beast into the stable (one that is out goes home) |
| `/beastmaster finds` | near a Large Stable: take what your beasts at home found (1.31.0) |
| `/beastmaster job <name or number> [hunt, forage or gather]` | what your beast brings when it is at home (1.33.0): meat and hides, berries and honey, or wood and resin; no word: what it brings now |
| `/beastmaster news` | how things stand at home (1.33.0): finds that wait, young ones and pairs with their hours, who is training |
| `/beastmaster gift <name or number>`, `/beastmaster accept` | offer a beast to the player beside you (within 8 m); it is theirs, with its loyalty, talents and quirks, when they type `/beastmaster accept` within a minute and have room. Not a pack beast, nor one that rests, trains or is at a Breeding Den (1.31.0) |
| `/beastmaster release <name or number>` | within 10 m of a stable: let a beast go for good (the same command again within 10 s) |
| `/beastmaster talents <name or number>` | a beast's talents: its points and each talent's |
| `/beastmaster talent <name or number> <talent>` | within 10 m of a stable: spend a talent point (strength, toughness, swiftness, second wind, ambush, guard, menace or taunt) |
| `/beastmaster talents <name or number> reset` | within 10 m of a stable: every talent point back, free |
| `/beastmaster treat <name or number>` | a treat from your bag: it heals and is happy for 30 min (longer with milestones); after a fall it halves the rest left (1.34.0) |
| `/beastmaster whistle` | your beasts out come to your side at once and stop fighting; those on Stay or Guard keep their spots (1.34.0) |
| `/beastmaster armour <hide, bone or metal> <name or number>` | armour for materials from your bag |
| `/beastmaster repair <name or number>` | makes its armour whole |
| `/beastmaster retrain <name or number>` | within 10 m of a stable, typed twice: another nature for one loyalty, once a day |
| `/beastmaster rename <name or number> <new name>` | rename a beast (1-20 characters, not a name your collection has) |
| `/beastmaster pair <name> with <name>` | pair two beasts at a Breeding Den within 50 m; no names: your pairs and young ones |
| `/beastmaster pair <name> with <name> odds` | only tells what their young one can be, with the chances (1.34.0) |
| `/beastmaster part <name or number>` | end the pair a beast is in (its treats are gone) |
| `/beastmaster train <name or number>` | send a beast that is not out to the nearest Training Grounds with room; no name: where your beasts train |
| `/beastmaster untrain <name or number>` | bring a beast in training back to the stable |
| `/beastmaster tame` | tame the beast you look at, else the nearest beaten-down one (under 25 % health, within 8 m) |
| `/beastmaster markers on\|off` | markers over your beasts, for you (see Markers) |
| `/beastmaster stable_markers on\|off` | the stables on your map and nearby, for you |
| `/beastmaster feed` | feed the beast you look at (else the nearest) its bait: 3 times to tame it |
| `/beastmaster call <name, number or all>` | call a beast from your collection; `all`: as many as you have free slots |
| `/beastmaster dismiss <name or number>` | send that beast home |
| `/beastmaster dismiss` (or `dismiss all`) | send every beast that is out home |
| `/beastmaster attack` | your beasts that are out attack the creature you look at at once (else the nearest monster where you look, else what hit you last) |
| `/beastmaster stay [name or number]` | the beast you look at (or the one named, else every beast out) stays where it is |
| `/beastmaster guard [name or number]` | it stays and goes at monsters that come near its spot |
| `/beastmaster go [name or number]` | your beasts out (or the one named) go to the ground you look at, up to 30 m away, and guard it (1.31.0) |
| `/beastmaster follow [name or number]` | it follows you again |
| `/beastmaster track [kind]` | your beast finds the rarest animal near you that can be tamed (or one of that kind) and it gets a marker |
| `/beastmaster ride [name or number]` | ride a beast that is out, within 6 m; again: get off |
| `/beastmaster share <name or number> [on\|off]` | other players may ride that beast and tell it to stay or follow; off: only you (1.34.0) |
| `/beastmaster inspect` | what the creature you look at is, whether it can be tamed and with what bait |
| `/beastmaster aside` | your beasts that are out step aside (leave for now), or come back; they do it on their own while someone builds next to them |
| `/beastmaster pack` | call your pack beast (llama, camel or mule), or send it home when it is with you; with none, a harness or saddle from your bag makes one |
| `/beastmaster mode [passive, assist, defending or aggressive]` | how all your beasts fight; without a word, the mode now |
| `/beastmaster mode <name or number> [passive, assist, defending, aggressive or pack]` | how that one fights, whatever the others do (1.34.0); pack: as the others again; without a word, how it fights now |
| `beastmaster.stable mark`, `unmark`, `list` | **host or admins:** the prop you look at (no camera data: the one within 3 m of you) is a stable; the marked prop nearest you (within 8 m) is no stable; this world's stables |
| `beastmaster.threat` | **console:** the monsters held on you or your beasts now, and for how long |
| `beastmaster.idle` | **console:** what your beasts do while you stand still now (their scenes), or how long you have stood still |
| `beastmaster.home` | **console:** where your beasts at home are (in a Large Stable) and whether they stroll or rest |
| `beastmaster.perf [on\|off]` | **console:** how long each part of Beastmaster's world step takes (the worst call and the average, in ms) since `on`; for a world where Beastmaster stops answering (1.23.0) |
| `beastmaster.air` | **console:** each player's movement state as this world sees it, and whether their beasts count them in the air (on a dedicated server: whether a joined player's glide reaches the server) |
| `beastmaster.spawn <species>` | **console, admin:** puts a wild beast of that species 5 m in front of you, to try taming it. Since 1.16.1 a beast being tamed stops fighting you, a tamed beast loses its debuffs (a bleed no longer kills it after taming), and a beast brought back from far away drops its chase and follows you again |
| `beastmaster.loyalty <name or number> <1-10>` | **host console only:** set a beast's loyalty (tests); the reply says its talent points |
| `beastmaster.give <species>` | **host console only:** add a beast to your collection without taming it (wolf, boar, sabretooth, hound, bear, aurochs, snake, crimson_snake, golden_snake, albino_snake; with the wilds pack fox, arctic_fox, silver_fox, sand_fox, white_wolf, black_wolf, red_wolf, brown_bear, black_bear, snow_bear, cinnamon_bear, wilds_panther, black_panther, jaguar, snow_leopard, tiger, lynx, snow_lynx, dark_lynx, red_lynx) |
| `beastmaster.wild_swap <entity> [roll 0-1]` | **console:** a wild wolf, sabretooth, goat, yak, cat-deer, crocodile or desert scorpion becomes one of the wilds pack's animals now (a roll under `wild_coat_pct`: a colour version; the lowest tenth of either share: an alpha), for checks in game (1.21.0) |
| `beastmaster.as <#k or player entity> <word> [...]` | **host or server console only:** run a word as that player (#2: the second player, lowest entity id first): `give`, `loyalty`, `open [name]` (their Beasts window, on that beast's tab), or any `/beastmaster` word; for tests on a dedicated server |
| `beastmaster.species <graph guid> <faction> [scale]` | for modders: which beast a creature is, by the animation graph its template runs, its faction number and its scale (render models are not on the server world; the bear its own copy of the wolf's graph at 1.4x (the bear pack 1.0's: the wolf's graph at 1.4x), the aurochs the boar's at 1.3x, the snake and each rare snake its own copy of the wolf's graph) |

## Settings (Kiln's menu in the game, the launcher, or `emf.set beastmaster <key> <value>`)

| Setting | Default | What it does |
|---|---|---|
| Beast wheel (`wheel_key`) | F3 | hold it for the wheel (any key the game does not use; B is its backpack key) |
| Whistle: your beasts come to you (`whistle_key`) | NumpadMultiply | as Whistle on the wheel; for players who joined too (1.34.0) |
| Ride the beast beside you, or get off (`ride_key`) | End | as Ride on the wheel; for players who joined too (1.31.0) |
| Inspect the creature you look at (`inspect_key`) | Home | a note about the creature under your crosshair (the host's game) |
| Beasts window (at a stable without the prompt) (`stable_key`) | E | a stable has the game's E Open prompt; this key opens the window only at a stable without the prompt (a marked prop with its own E use or no collider, a prompt the game or EMF dropped), under your crosshair within 4 m; elsewhere E does what the game does |
| Active slot 2, 3, 4 at level (`slot2_level`, `slot3_level`, `slot4_level`) | 10, 20, 30 | 0: that slot never opens |
| Beasts out per player, at most (`player_beasts_max`) | 0 | 0-4, on top of the active slots; 0: no limit; a pack beast is not counted (1.34.0, see Playing on a server) |
| Beasts out in the whole world, at most (`server_beasts_max`) | 0 | 0-64, all players together, pack beasts too; 0: no limit (1.34.0) |
| Beasts at home defend the Large Stable (`home_guards`) | on | off: they go inside when a monster comes (1.30.0) |
| Beasts at home find things for you (`home_finds`) | on | needs a Large Stable (1.31.0) |
| Beasts at home live in a Large Stable (`home_beasts`) | on | off: the Large Stable stays empty, like the Stable |
| One wheel with Necromancer's undead (`shared_wheel`) | on | off: Beastmaster's own wheel |
| Mana to call a beast (`call_mana_pct`) | 15 % | of your maximum mana; 0 = free |
| Seconds between calls (`call_cooldown_s`) | 10 | |
| Rest after a beast falls (`rest_s`) | 60 s | |
| A fallen beast comes back by itself after its rest (`back_after_rest`) | on | free, beside you, until you dismiss it; it keeps its active slot while it rests. Off: it waits at home after its rest |
| Beasts in the stable, besides the active ones (`collection_max`; before a stable, the whole collection) | 8 | 1-16 |
| Milestones give rewards (`milestone_rewards`) | on | off: the goals stay in the Journal and give nothing (1.34.0) |
| Places in the stable, from each of 4 milestones (`milestone_places`) | 1 | 0-2 (1.34.0) |
| Longer happy time from a treat, from each of 3 milestones (`milestone_treat_min`) | 10 min | 0-30 (1.34.0) |
| Shorter rest from pairing, from each of 2 milestones (`milestone_rest_h`) | 12 game hours | 0-24 (1.34.0) |
| Tame by defeat below (`tame_health_pct`) | 25 % | |
| Taming takes (`tame_channel_s`) | 3 s | |
| Taming range (`tame_range_m`) | 8 m | |
| Baits to tame by feeding (`feed_count`), Feeding window (`feed_window_s`) | 3, 10 s | |
| Help with a player's first beast (`first_tame`) | on | until they have had one: a beast beaten down near them cannot fall for 12 s, and the feeding window is three times as long (1.34.0) |
| Bait for wolves, hounds, boars, sabretooths, bears, aurochs, snakes, the rare snakes (`bait_<kind>`) | see above | an item's debug name (`items meat` in the console) |
| Beasts drop a chase at (`chase_m`) | 45 m | they turn from the fight and run back |
| Beast health (`beast_health`) | 150 % | every beast's health against its kind's own (its role, loyalty and talents on top); applies at once to the beasts out and (1.20.1) the beasts at home (1.20.0; before: 100 %) |
| Beast damage (`beast_damage`) | 125 % | the same for the damage they deal (1.20.0; before: 100 %) |
| Beasts have a nature and quirks (`natures`) | on | off: they change nothing and are not shown; what a beast has is kept (1.27.0) |
| Messages (`notes_at`) | box | where Beastmaster's messages show: `box`, over the beasts' line at the bottom left, wrapped and there for 5 to 14 s by their length; or `top`, one line at the top of the screen for a few seconds |
| How things stand at home, when you come into the world (`welcome`) | on | one message about 10 s after you came: finds that wait, young ones and pairs with their hours, who is training; none when there is nothing to say (1.33.0). What happened to your beasts on a server while you were away (somebody took their Training Grounds or Breeding Den down) is told either way |
| Tips for new players (`tips`) | on | three short notes, each told once to a player in a world: how to tame, when they have no beast and one is within 25 m; what to do with it, when their first was out 30 s; and that a beast lets them ride it, the first time one does |
| Show effects for bleeding, poison and a beast's joy (`effects`) | on | the game's own effects: blood and poison at each hit of a wound, a glow on a beast you tame, treat, or pet for its point, and at a new loyalty (1.31.0) |
| Beasts use their kind's ability (`abilities`) | on | off: none of it, and it is not shown (1.29.0) |
| Beasts can be happy (`happiness`) | on | off: no treats, nothing of it is shown (1.28.0) |
| Beasts can wear armour (`armour`) | on | off: armour does nothing and is not shown; what a beast wears is kept (1.28.0) |
| Loyalty grows (`loyalty_pace`) | 1x | 2x: half the kills per loyalty |
| Training gives (`training_points`) | 3 | loyalty points a game day for a beast at a Training Grounds (0-12) |
| Beasts a Training Grounds holds (`training_room`) | 2 | 1-4, all players together |
| Beasts can track (`track`) | on | off: no Track (1.30.0) |
| Beasts can breed (`breeding`) | on | off: no new pairs; what has begun goes on (1.30.0) |
| A young one is born after (`breeding_hours`), It is grown after (`growing_hours`) | 24, 48 game hours | 1-96, 1-192 (1.30.0) |
| Beasts come back from (`leash_m`), At once from (`leash_far_m`) | 60 m, 120 m | |
| Aggressive beasts go at foes within (`aggro_m`) | 25 m | |
| A beast on Guard goes at foes within of its spot (`guard_m`) | 15 m | |
| A beast on Stay or Guard goes home when you are away (`post_far_m`) | 100 m | |
| You get your beasts' kills (`xp_credit`) | on | XP and loot for the owner |
| Beasts leave small critters alone (`spare_critters`) | on | rats in houses and ruins: beasts neither go after them nor fight them, unless one bites you or a beast (then for 30 s); Attack on one is still your call (1.21.0). A rat can also be tamed as a beast with red berries |
| Beasts step aside while someone builds next to them (`make_room`) | on | while you, or a player within 10 m of you or them, hold something to build or place, your beasts leave and come back after (1.23.0; before: 20 m) |
| Beasts go out of your way (`out_of_way`) | on | one that stands in front of you while you want to walk goes behind you, and none lies down in a narrow way you came through (1.34.0) |
| Beasts hold back while you sneak (`sneak_quiet`) | on | they start no fight until you strike, are hit or give Attack (1.34.0) |
| Beasts take fall damage (`fall_damage`) | off | off: a beast that jumps after you off a cliff lands unhurt (1.23.0) |
| Beasts pass the time while you stand still (`idle`) | on | off: they keep following you as before (see When you stand still) |
| After you stand still for (`idle_s`) | 10 s | 5-60 |
| Beasts draw monsters to them (`threat`) | on | off: monsters pick their targets as the game does |
| A monster keeps its target at least (`threat_hold_s`) | 8 s | |
| A tank (boar, bear, aurochs) draws, Another beast draws (`tank_share_pct`, `damage_share_pct`) | 50 %, 20 % | of the monsters in a fight, before Menace |
| All your beasts draw at most (`beasts_share_max_pct`), Of a boss (`boss_share_max_pct`) | 90 %, 35 % | |
| Rare wild bears, aurochs and snakes (`wild_bears`), About every (`wild_bear_minutes`) | on, 30 min | needs their pack |
| Our animals in place of the game's wild creatures (`wild_replace_pct`), Rare colour versions of them (`wild_coat_pct`), Rare colours are stronger (`wild_coat_strength`) | 15 %, 4 %, 125 % | needs the wilds pack; 0-50 %, 0-20 %, 100-200 % health and damage (1.21.0) |
| Alphas among our wild animals (`wild_alpha_pct`) | 10 % | needs the wilds pack; of the animals and colour versions above (1.31.0) |
| Legends among our wild animals (`wild_legend_pct`) | 3 % | needs the wilds pack 1.4.0; 0: none (1.32.0) |
| Markers over your beasts (`beast_markers`) | off | each player can choose: `/beastmaster markers on\|off` |
| Stables on the map (`stable_markers`) | off | each player can choose: `/beastmaster stable_markers on\|off` |

## The bear pack (`emf_beastmaster_bear`)

An EML data patch that adds one new creature, `Beastmaster_Bear` (template `b3a7c2e1-5f4d-4c8b-9e21-7a0d4b6e2f02`). Since
3.0 it is the wilds pack's broad brown bear, made in the game's style and fitted straight onto the game sabretooth, so
it moves and fights with the sabretooth's own animations and AI; the earlier bear (on a skeleton of its own) is gone,
and the bears you tamed come as this one, with the same name, loyalty and talents. It is in Beastmaster's download and
installs with it; Kiln applies it when the game starts (it is EML content). The template sets the size (`ScaleComponent` 1.4, which is also how Beastmaster tells a
bear from a sabretooth). The health (x2.5) comes from Beastmaster when it spawns a bear.

To rebuild it from its sources (for modders; the sources are not in the repository): `python -I
tools/models/make_mod.py tools/models/packs/beastmaster_bear.json`. The pack holds the new model and its texture, plus
instructions that copy and change the game's sabretooth at load time; no game files are copied into it.

## The beasts pack (`emf_beastmaster_beasts`)

An EML data patch with new beasts:
- the Aurochs, `Beastmaster_Aurochs` (template `d5f2b8e3-7c4a-4e9f-8b21-6a3c8d4e0f02`), made with Meshy and fitted to
  the boar's skeleton (its animations and AI): size (`ScaleComponent`) 1.3, damage x1.4, speeds x0.9; the health (x3)
  comes from Beastmaster. Its tail follows its hips.
- the Snake, `Beastmaster_Snake` (template `d4c87337-8c53-41df-8488-8079046e1502`), on a spine and animations of
  its own: "CC0 Japanese Pit Viper" by ffish.asia / floraZia.com (CC0), a 3D scan scaled to 5 m, its slither, rearing,
  strikes and death made for it, played by a copy of the wolf's animation graph (the wolf's AI); damage x1.3, walk
  1.6 and run 4.5 m/s; the health (x2) comes from Beastmaster. Pack 1.0's snake was a cartoon snake.
- the rare snakes, `Beastmaster_CrimsonSnake`, `Beastmaster_GoldenKingSnake` and `Beastmaster_AlbinoSnake` (templates
  `d4c87337-8c53-41df-8488-8079046e1512`, `...1522`, `...1532`): the snake with the scan's skin recoloured, each
  its own copy of the skeleton and graph; sizes 1.15, 1.25 and 1.35, damage x1.6, x1.8 and x2.0; the health (x3, x4,
  x5) comes from Beastmaster. With an older beasts pack that lacks them, a wild snake is always a plain one.
- the Stable, `Prop_Beastmaster_Stable` (template `96a057d5-a1d9-4fc1-b313-9b923e9302fe`, pack 2.1.0): a small open
  stable with a thatched roof (its shape made with Meshy, its thatch and planks the game's own materials), 4.5 m wide,
  3 m deep and 3.4 m high, on a copy of the game's large animal bed without the parts farm animals and villagers use;
  its model is its own (Beastmaster knows the Stable by it), and you walk on its plank floor and not through its back
  and left walls or the low rail on the right. Monsters neither target nor break it (the animal bed's parts for that are
  taken off, as furniture has none). Crafted at the Workbench. Like every
  placed object it is saved only inside a base, and removing the pack removes placed Stables from the world when it
  next loads (pick them up first).
- the Large Stable, `Prop_Beastmaster_Large_Stable` (template `c110e001-4b38-462f-a317-3a6b0d627511`, pack 2.2.0): the
  Stable 1.6 times as big (7.2 m wide, 4.7 m deep, 5.5 m high), its thatch and planks as big as on the Stable, its own
  model (Beastmaster shows your beasts at home in it), its floor, walls and rail solid like the Stable's. Crafted at the
  Workbench; saved and removed like the Stable.

Installed and rebuilt like the bear pack (`tools/models/packs/beastmaster_beasts.json`). Without the pack (or when its
content was not built), an aurochs or snake in your collection stays at home: calling it says that it comes with
Beastmaster's creature packs and how to install them, and one that was out when you saved goes home with one note when you
load.

## Our animals in the wild: the wilds pack (`emf_beastmaster_wilds`, 1.21.0)

An EML data patch with 76 animals made in the game's style, each fitted straight onto a game animal's skeleton, so it
moves with that animal's own animations and AI: the fox, hyena, jackal and the coloured wolves on the wolf's; the bear,
panther, lion, lioness and lynx on the sabretooth's (the lions and hyenas live in the desert, in place of scorpions); the goat, ibex, ram, deer and elk on the goat's; the Wild Ox, bison and
musk ox on the yak's; the antelope and mule on the wild cat-deer's; the monitor lizard on the amphibious crocodile's;
and the pack llama, camel and mule ("The pack beasts" above). It also adds the Llama Harness, the Camel Saddle and the
Mule Harness to the Workbench. With it installed:
- **In the wild:** a game wolf, sabretooth, goat, yak, wild cat-deer, amphibious crocodile or desert scorpion that turns
  up is now and then one of these instead (15 %), and more rarely a colour version (4 %) with more health and damage
  (125 %). A wolf can be a fox or jackal, or an arctic, silver or sand fox, a white, black or red wolf, or a dark or
  silver jackal. A sabretooth can be a bear, panther or lynx, or a black or cinnamon bear, a black panther, jaguar or
  tiger, or a dark or red lynx. A snow sabretooth of the Cold Heights can be a bear or lynx, or a snow bear, snow leopard
  or snow lynx. A desert scorpion can be a lion, lioness or hyena, or a white or dark lion or lioness, or a brown or
  pale hyena: they live where the desert's creatures do. A goat can be a goat, deer or ibex (a black or piebald goat, a dark or fallow
  deer, a white or dark ibex);
  a mountain goat a ram or elk (a chamois, a black or golden ram, a mouflon, a white, dark or grey elk, a white deer);
  a yak a Wild Ox, bison or musk ox (a white, black or red ox, a white or black bison, a white or dark musk ox); a wild
  cat-deer an antelope or mule (a sable or white antelope, a grey or black mule); an amphibious crocodile a monitor
  lizard (a green, sand or black one). The goat's, ram's, deer's, elk's, ox's, antelope's and mule's kinds keep the
  game's wild animal mind, so they are never tamed; the monitor lizard fights as the crocodile does but is not tamed
  either (the game's no-combat crocodile looks the same to Beastmaster, so it can become a lizard that fights). The game
  creature decides where each one lives: a lion comes where scorpions live, a snow leopard where snow sabretooths do.
  Each has the level of the creature it replaced and that creature's loot.
- Never a creature within 25 m of a player (nothing changes in front of you), within 40 m of a flame altar, hurt, or
  one that was there when the world loaded.
- The server world has no render models for creatures; on a game you host your own game's world tells a snow
  sabretooth or a mountain goat by its model. A dedicated server cannot: there they get the sabretooth's or the goat's
  animals.
- **Alphas** (1.31.0): one in ten of the beasts among them (`wild_alpha_pct`) is an alpha: a fifth bigger, with half
  as much health and damage again. You are told when one is within 60 m, and Inspect names it. Tamed, it stays that
  much bigger and has one good quirk for sure; in health and damage it is then like others of its kind.
- **Legends** (1.32.0, wilds pack 1.4.0): about one in thirty of our animals is one of four with a name and a look of its own: **Stormcrest**, a wolf with
  ice crystals on its neck; **Mossback**, a bear with moss and mushrooms on its back; **Sunmane**, a lion with ram's horns;
  **Thornveil**, a black panther with red thorns. You are told when one is within 60 m, and there is never a second one
  of it in the wild. It cannot be beaten into friendship: only food wins it over, twice as much as for others. Each has a
  breath. In a fight it is as strong as its kind's best coat, and it never has young like itself.
- **Taming:** the foxes, hyenas, jackals, coloured wolves, bears, panthers, lions, lionesses and lynxes are tamed like any beast
  (beaten down, or fed: lean meat for foxes, hyenas, jackals and wolves, red berries for bears, cat bait for panthers,
  lions, lionesses and lynxes) and called from your collection; a colour version is about 10 % stronger than its animal. The
  wildlife AI's animals cannot fight, so they are never tamed.
- Beastmaster knows these animals by its list of the ones it put into the world (nothing else on the server tells a fox
  from a wolf): after a script reload the ones already about cannot be tamed until the next world load.
- Without the pack nothing is replaced: the first spawn the game refuses turns this off until the next world load, with
  one line in the log, and takes nothing out.

## More beasts: `species_extra.lua` (for modders)

A file `species_extra.lua` in Beastmaster's folder (beside `species.lua`) adds beasts: a creature of your own, or one
from a content pack you cannot share. It returns a list of entries like the ones in `species.lua`:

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

Each entry needs `id`, `name`, `template` and `graph`. The id is saved with every such beast: letters, digits, `_` and
`-` only, and never change it later.

**`like`** saves most of the rest: the beast plays like the one it names (role, health, tank, sleeping, ability and
bait), and runs its graph unless the entry has one. Whatever the entry gives itself counts first.

```lua
return {
	{ id = "direwolf", name = "Dire wolf", plural = "dire wolves", like = "wolf",
		template = "<GUID>",
		min_scale = 1.5 },          -- on the wolf's graph: a wild wolf of this size or bigger is a dire wolf
}
```

A beast on another's graph needs `min_scale`, `max_scale` or `factions` to be told apart in the wild. Without them it
can be given and called, but a wild one is taken for the other beast (the log says so). Beastmaster's own beasts come
first. Among the game's wild animals (faction 6) only the wolf's graph has room, from `min_scale = 1.3`: on the
sabretooth's everything from 1.3 is the bear, on the boar's everything from 1.2 the aurochs. Give a beast on those a
graph of its own.

More fields, all optional:

| Field | What it does |
|---|---|
| `role_health`, `role_damage` | a tamed one's health and damage against a wild one's (1: the same) |
| `tank = true` | it draws the enemies to itself |
| `sleeps = true` | it lies down while you stand still (its graph needs sleep states) |
| `scale` | the size in its template's ScaleComponent |
| `ability` | `hamstring`, `pin`, `rend`, `venom`, `sunder`, `frost`, `fire` or `poison` |
| `breath = { "fire", 1.0, 0.8 }` | a breath (`frost`, `fire`, `poison`) and where its mouth is: metres ahead of its feet and over them |
| `colour_of = "wolf"` | another coat of that beast: the same page in the journal, and they can breed |
| `young` | the template of its young one |

Beastmaster checks every entry. One it cannot use is skipped, and the log says which field is wrong; a field it does not
know (a typing mistake) is named too. The log also lists the beasts added, and says when the file does not load.
Beastmaster does not ship this file; keep a copy of yours, because an update may replace Beastmaster's folder. A beast added here has no picture on its tab (the pictures are listed in Beastmaster's
`mod.json`).

## Good to know

- It runs where the world runs: the host or a dedicated server. Without the packs, players who join need nothing:
  they see the beasts and use `/beastmaster` in the chat (with Beastmaster switched on in their own game, the window,
  the wheel and the line too: see Playing on a server). **With a pack, everyone needs it:** the host (or the server)
  and every player who joins, because it changes the game's data (an EML patch).
- Render models are only on the game's client side: a dedicated server sees a built stable through the games of the
  players with Beastmaster (they report it), or an admin marks it (`/beastmaster.stable mark`).
- A stable's prompt is on the stable's entity in the world the host or the server runs; Beastmaster offers it again at
  every search of the world (every 30 s), so one the game dropped (the bed streamed out of view) comes back. With
  EMF's Lua 1.15 it also sees when EMF dropped it (`emf.offered`): the E key opens the window there meanwhile.
- **Big worlds (1.23.0):** Beastmaster finds players and creatures a slice of the world per step (1500 entities a step since 1.34.0, 3000 before; a whole pass in a second or two in the biggest bases), not the whole world at once. Before 1.23.0 it looked at every entity of the world in one step in several places, and in a big world (a large base, a long-played server) one such step could run past the 250 ms a Lua mod may take: Kiln (and EMF) then pause the whole mod until its files change, so beasts could no longer be called or petted and the stable and Training Grounds windows did not open, also after a relog. Kiln's log (`kiln\logs\kiln.log` in the game folder) says "ran longer than 250 ms" then, with the file and line. A creature that just came into a big world counts for taming and attacks within a few seconds. Since 1.34.0 the other searches (stables and flame altars, fires and villagers, wild animals) use the same list of the world instead of copying it again, and whoever looks for a creature near a place (aggressive beasts, a beast on guard, the monsters of a fight) reads only the ones near it: the busiest step costs about a tenth of what it did. The world's data is written at most once a step.
- Your collection is kept with the world, per player (by Steam account).
- The picture on a beast's tab: EMF draws one of each kind from your own game files when the game starts (the
  `portraits` list in `mod.json`; EMF 0.5.2 or newer). The first start after installing shows a short splash while it
  draws. Nothing of the game's art ships with the mod. A pack beast's picture is drawn when its pack is installed at
  that start; with a pack added later it comes at the next start (with EMF 0.5.2 itself only after the next game or EMF
  update: that version does not try a failed picture again before then). Until a picture is there, or with an older
  EMF, the tab shows the rest as before.
- A beast that is out is taken out of the world while its owner is away, and comes back when they return.
- A beast another mod walks somewhere (EMF move orders) is left alone until that walk ends: one out is not brought back
  to you meanwhile, one at home in a Large Stable is not put back on its spot (it is after the walk). A beast out that
  such a walk takes out of the world (too far away) comes back beside you.
- Beasts are ordinary game creatures with the enemy AI: they guard you as the game's companions do, and sometimes take
  their own path to a foe.
- The bear's and the aurochs' health boost needs Beastmaster to spawn them: one made another way (the `spawn` console
  command) has a wolf's or a boar's health.
- Beasts are called with the wheel or the chat command; there are no spell items for it. The species are the ones
  listed above.
- Second Wind and Guard work through the game's minimum health of the beast (as the 5 s after a taming do); Swiftness
  through its Movement multiplier, the one value `SPEED_ENTRIES` in `talents.lua` names.
- A monster's target is held through its `SelectedTargets` pick, written every server step with its target switches
  (`DynamicAggro.allowTargetSwitches`) off; the game's threat event alone does not move a monster. A `species_extra.lua`
  beast is a tank with `tank = true` in its entry.
- Second Wind's 5 minutes are not kept with the world: after a reload it is ready again.
- A beast stays put through the game's own sleep: Beastmaster switches the Sleep feature on in the beast's AI
  (`DynamicEnemy01BehaviorState`: the Sleep bit in `enabledFeatures`, state Sleep, `sleepEndTime` 2 minutes ahead and
  renewed every 5 s, the game's own sleep check pushed far ahead), and the game plays the sleep animation of a graph
  that has one (the wolf's, which the hound runs too, and the bear pack's copy of it, whose sleep clips are the bear's
  lying idle); a beast whose graph has none stands there. If Beastmaster stops (an error), a lying beast gets up by
  itself within about two minutes. A turn is the game's teleport in place with a yaw; while a turned beast stays, its
  AI's own turning (Rotate, RotateWhileStanding, IdleTurn in `disabledFeatures`) is off, and back as it was when it
  gets up. Lua is not given the game's time: Beastmaster takes it from a called beast's `SpawnTime`, or from an AI's
  state change; a beast tamed in this session and not called since waits for that before it lies down. A player-side
  creature left with the Sleep bit (after a reload of the mod, for example) is woken at the next search of the world.
  A `species_extra.lua` beast lies down with `sleeps = true` in its entry; `stays = false` keeps a kind out of the Sleep
  state (it only turns).
