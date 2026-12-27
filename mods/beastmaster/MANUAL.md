# Beastmaster: the manual

Everything Beastmaster does, to look things up in. New here? Read [README.md](README.md) first: it takes five minutes.
How to add beasts of your own, and what happens inside, is in [MODDING.md](MODDING.md).

The numbers are the defaults of version 1.37.2. Many of them are settings: see [Settings](#settings). "The wheel" is the
beast wheel (hold **F3**). A word like `/beastmaster call` is typed in the chat, and works for every player.

## Contents

- **Your beasts:** [Taming](#taming) - [Calling and sending home](#calling-and-sending-home) -
  [Following you](#following-you) - [Orders](#orders) - [Modes](#modes) - [Monsters and your beasts](#monsters-and-your-beasts)
- **Growing stronger:** [Strength and healing](#strength-and-healing) - [Loyalty](#loyalty) - [Talents](#talents) -
  [Deeds and titles](#deeds-and-titles) - [Nature and quirks](#nature-and-quirks) - [Abilities](#abilities) -
  [Pack tactics](#pack-tactics) - [Treats and armour](#treats-and-armour)
- **What you see:** [The wheel](#the-wheel) - [Playing with a controller](#playing-with-a-controller) -
  [The Beasts window](#the-beasts-window) - [Messages and the beast line](#messages-and-the-beast-line) -
  [Inspect](#inspect) - [Track](#track) - [Markers](#markers) - [Journal and milestones](#journal-and-milestones)
- **At home:** [Active slots and the stable](#active-slots-and-the-stable) - [The Large Stable](#the-large-stable) -
  [The Training Grounds](#the-training-grounds) - [Trials](#trials) - [The Breeding Den](#the-breeding-den)
- **More to do:** [Riding](#riding) - [Pack beasts](#pack-beasts) - [Sharing and gifts](#sharing-and-gifts) -
  [Beasts in the wild](#beasts-in-the-wild)
- **Together:** [Playing on a server](#playing-on-a-server) - [For server owners](#for-server-owners)
- **Tables:** [Commands](#commands) - [Settings](#settings)

## Taming

There are two ways. A beast that someone else is taming or feeding is theirs to finish.

**By defeat.** Bring the beast under **25 %** health and choose **Tame** within 8 m of it. It takes the beast under your
crosshair, else the nearest beaten-down one. Stay within 8 m for 3 seconds. Meanwhile the beast stops fighting and is held
where it is, and your beasts leave it alone. If it dies or you walk away, taming stops and it turns wild again.

**By food.** Choose **Feed** 3 times within 10 seconds, at the beast you look at, else the nearest within 8 m. Your beasts
leave it alone meanwhile, unless you give Attack. Each time takes one bait from your bag:

| Beast | Bait | Where from |
|---|---|---|
| Wolves, boars, snakes, foxes, hyenas, jackals | raw lean meat | goats, hophares and rats |
| Bears, rats | red berries | |
| Hounds | dog bait | the Farmer |
| Sabretooths, panthers, lions, lionesses, lynxes | cat bait | the Farmer |
| Aurochs | goat bait | the Farmer |
| Crimson snake | game meat | |
| Golden king snake | turkey bait | the Farmer |
| Albino snake | yak bait | the Farmer |

A **legend** can only be won over with food. It takes twice as much, and you have twice as long (see
[Beasts in the wild](#beasts-in-the-wild)).

**Your first beast.** Until you have had a beast of your own (a pack beast does not count), the mod helps you:

- A beast within 12 m of you that can be tamed by defeat cannot fall under 5 % of its health.
- When you have beaten one down that far, a message tells you to choose Tame. For 12 seconds it cannot fall and does not
  fight you. Then it can fall like any other.
- After that no other beast is held for you for a minute, so you can beat its pack off.
- You have three times as long to feed a beast (30 seconds).
- It never keeps a boss, a legend or a rat from falling. A hit on the beast by another creature, or by a player who has had a
  beast already, ends the help for that beast.

The setting **Help with a player's first beast** turns this off for the world.

**After taming** the beast is your ally, guards you, and joins your collection with a name: "Wolf", "Wolf 2", "Boar". It
cannot fall while you tame it by defeat, nor for 5 seconds after. If your slots are full it goes home; if your stable is full too you cannot tame
another.

Beasts of these kinds can be tamed: wolf, hound, boar, sabretooth and rat from the game; bear, aurochs and snakes from the
bear pack and the beasts pack; and foxes, jackals, hyenas, more bears, panthers, lynxes, lions and coloured wolves from the
wilds pack.

## Calling and sending home

**Call.** Choose **Call** on the wheel, or type `/beastmaster call <name or number>`, wherever you are. It costs 15 % of
your maximum mana, with 10 seconds between calls. You can have as many beasts out as you have
[active slots](#active-slots-and-the-stable), of any kinds: with two slots, two wolves. **Call all** brings as many as you
have free slots.

**Where they come.** A beast comes behind you: to ground you walked over a moment before, 2.5 to 6 m back, unless your
camera looks there; else 2.5 m behind you. More beasts stand 1.5 m to either side.

**Dismiss.** Choose **Dismiss** on the wheel, or type `/beastmaster dismiss <name or number>`; `/beastmaster dismiss`
alone sends every beast home. A beast at home waits there. Call it again whenever you like.

**When you leave the world** your beasts leave it with you. Those that were out come back beside you when you return, free
of mana.

**When a beast falls** it rests for 60 seconds, then comes back beside you by itself, free. You cannot lose it. Its body is
gone a second later, so beasts never drop loot. It keeps its active slot while it rests: **Dismiss** it to leave it at home
and call another. A treat shortens the rest (see [Treats and armour](#treats-and-armour)). With **A fallen beast comes back
by itself after its rest** off, it waits at home until you call it.

**Let it go for good:** **Release** in the Beasts window (click twice within 5 seconds), or `/beastmaster release` within
10 m of a stable (type it twice within 10 seconds). It is gone, with its talents.

**Rename it** in the Beasts window or with `/beastmaster rename <name or number> <new name>`: 1 to 20 characters, and not a
name another of your beasts has.

## Following you

**They stay close.** A beast that chases something more than 45 m from you drops the chase and runs back. One more than
60 m away for 3 seconds, or 120 m away at once, is brought to you. One that the game took out of the world (after a long
glide or a fast travel) comes back beside you by itself.
A slow beast (a snake, or one that is Stubborn) that follows you from more than 12 m behind runs faster, as fast as a
wolf, until it is within 8 m. A beast on a stroll of its own ends it when you are more than 12 m away, and follows you.

**Whistle.** Press **NumpadMultiply**, choose **Whistle** on the wheel, or type `/beastmaster whistle`: the beasts that
follow you come to your side at once.

- Attack ends, and a beast on a chase turns back. For 5 seconds they go after nothing unless you give Attack.
- One farther than 30 m is put beside you.
- Beasts on Stay or Guard keep their spots. Beasts you sent aside by command come back.
- You can whistle every 2 seconds. The whistle has its own key because a tap of the wheel key opens the wheel.

**Out of your way.** A beast that stands close in front of you (1.5 m) while you want to walk goes behind you. If it is
still in the way 1.5 seconds later it is put there. A beast on Stay or Guard moves only when you push against it for a
moment and get nowhere, and goes back to its spot after. This does not happen in a fight or to a beast you ride, and at
most once every 5 seconds for each beast. The setting **Beasts go out of your way** turns it off.

**While you build.** The game most likely does not let you build next to creatures like your beasts. So when you hold
something to build or place for a second, your beasts **step aside**: they leave the world, and come back behind you, free,
a few seconds after you stop. It also happens when another player builds within 10 m of you or of them. Only scrolling past
a building item on the hotbar does not count. The setting **Beasts step aside while someone builds next to them** turns it
off.

**By hand.** `/beastmaster aside` sends them away, for example when they stand where you want to work. **Come back** on the
wheel, `/beastmaster aside` again, the whistle, calling or taming a beast, or sending the last one home ends it.

**In the air.** Beasts cannot glide. When you glide for half a second, or fall for more than 1.5 seconds and 6 m (not a
jump), they step aside, and come back behind you, free, a second after you land.

**Falls.** Your beasts take no fall damage, so one that jumps after you off a cliff lands unhurt. The setting **Beasts take
fall damage** turns the damage on.

### When you stand still

When you have stood still for 10 seconds (moved less than 1 m), out of a fight and not building, your beasts pass the time. A beast takes part while it follows you within 15 m and is not busy, falling or in water; one that wanders farther joins again
when it is back. Each does something of its own, and picks again every
30 to 60 seconds. Only wolves, hounds, foxes, hyenas and jackals can lie down; the other beasts stand.

- **Settle:** one that can lie down lies down where it is.
- **By the fire:** with a campfire, a fireplace or a flame altar within 15 m, it turns to the fire and stays there.
- **Watching:** with a villager within 15 m, it turns to them and stays there.
- **Night watch:** at night (18:00 to 06:00), with two or more beasts, one that cannot lie down keeps watch, facing away
  from you, while those that can lie down do so.
- **Sniffing about:** it wanders around you, as it does anyway.

They all get up and follow you the moment you are 2 m from where you stood, a fight starts, you call, dismiss, store or
send a beast, or you start building. They start again after another 10 seconds of standing still, and 10 seconds after the
last hit of a fight. Each player's beasts watch only that player. In a narrow place you came through (a door, or a corridor
under 2 m wide) a beast does not lie down or stay. The settings **Beasts pass the time while you stand still** and
**They start when you stood still for** change this.

## Orders

**Attack** (on the wheel, or `/beastmaster attack`) sends every beast that is out and follows you at one creature, up to
40 m away:

1. the creature you look at, also an animal;
2. else the nearest monster in the direction you look (within 30 degrees), never one the game keeps peaceful toward you;
3. else the creature that hit you in the last 10 seconds.

They go at once, also from a walk of their own or their sleep, and fight it for 20 seconds or until it falls.

**Stay, Guard here, Go there, Follow.** A beast that is out can keep a spot instead of following you. Look at one of your
beasts and choose the order on the wheel, or type it with a name or number. With no name and no beast under your crosshair
the order is for every beast that is out.

- **Stay:** it stays where it stands, lying down if its kind can, and fights only what hits it, for 10 seconds after a hit.
- **Guard here:** it keeps to its spot, wanders up to about 10 m around it, and goes at monsters that come within 15 m of
  the spot, whatever your mode. It drops one that leads it more than twice that far away.
- **Go there** (`/beastmaster go`): your beasts walk to the ground you look at, up to 30 m away, and guard that spot. On
  the wheel only when it has rings.
- **Follow:** it comes along again. Dismissing it or riding it ends its order too.

A beast on Stay or Guard keeps its active slot, and Attack and the aggressive mode leave it on its spot. It goes home by
itself when you are more than 100 m from the spot. It is back beside you, following, after it fell or after you left the
world and came back. While you build next to it, it steps aside like the others and is back on its spot after.
`/beastmaster list` says how far from its spot it is.

## Modes

A mode says how your beasts fight. **Mode** on the wheel or `/beastmaster mode <mode>` sets it for all of them.

- **Defending** (at the start): they fight what attacks you or them, and what you send them at with Attack. When a
  creature within 40 m hits you, those not in a fight yet go for it at once (on Aggressive too).
- **Passive:** they ignore fights and keep following you. As they do not bite back, they take only half the damage. Attack
  still sends them at a creature, for 20 seconds or until it falls or they drop the chase; then they are calm again. Good
  for weakening an animal you want to tame.
- **Assist:** they hold back, and draw no monsters, until you hit something. Then they all go for it, and for the next thing
  you hit. A beast that is bitten defends itself. Good for sneaking, and for one foe at a time.
- **Aggressive:** they also go after hostile creatures within 25 m of you. Never wildlife, farm animals, bosses or players.

**One beast its own way.** The **Mode** button on a beast's card, or `/beastmaster mode Fang passive`, gives one beast a
mode of its own, whatever the others do. "As the others" on the button, or `/beastmaster mode Fang pack`, ends it. On a
wheel with rings, look at the beast: the **Mode** ring is then that beast's own. A beast you give away loses it.

**Peaceful creatures.** In every mode your beasts leave alone creatures the game keeps peaceful toward you, such as the
Vukah after the game's Vukah Language skill, or wild beasts near you after its Elf skill. A creature you hit loses its peace
and is a foe again. To send your beasts at a peaceful one, look right at it and use Attack.

**Rats.** Your beasts leave the rats of houses and ruins alone, unless one bites you or a beast (then for 30 seconds).
Attack on a rat still works. The setting **Beasts leave small critters (rats) alone unless one bites** turns this off.

**Sneaking.** While you sneak your beasts start no fight, on Aggressive and Assist too. When you strike a creature, one hits
you, or you give Attack, they fight as their mode says. 10 seconds after the last hit they are quiet again if you still
sneak. A beast that is bitten defends itself, and one on Guard keeps guarding. The setting **Beasts hold back while you
sneak** turns this off.

## Monsters and your beasts

**Kills.** When a beast's hit leaves a foe at 25 % health or less, you land the killing blow, so the XP and the loot are
yours. Never on a boss or mini-boss. The setting **You get your beasts' kills** turns this off.

**Who the monsters go for.** Monsters in a fight with you or your beasts split between you and the beasts that are out.
Each beast draws a share of them:

| Beasts | Draws | With Menace (3 points) |
|---|---|---|
| Tanks: boar, aurochs and bears | 50 % | 80 % |
| All other beasts | 20 % | 50 % |

The shares of several beasts add up, and you keep the rest. Your beasts draw at most 90 % of the monsters in all, and at
most 35 % of a boss or mini-boss, also when they stand much nearer to it than you. The beast's card says what it draws.

- **Choosing:** when a monster joins the fight it picks between you and your beasts within 30 m of it by those shares.
  Nearer beasts count more. A monster that goes for another player or their beast is theirs.
- **Some always stay on you:** from two monsters on, at least 1 in 4, rounded up (1 of 2, 2 of 5, 3 of 9). A single monster
  can go to a beast.
- **They keep their target** for at least 8 seconds, then pick again. They pick at once when their beast falls, goes home or
  is out of reach. When none of your beasts is left near, the game decides again.
- **A boss** in the middle of an attack keeps its target until the attack ends.
- **Taunt** (a talent) turns the monsters near a beast on it for 6 seconds when one of them hits you.
- **Passive beasts** draw no monsters. One beast with Passive as its own mode draws none, while the others still do.
- **The fight ends** for a monster after 16 seconds with no hit between it and you or your beasts, or when it goes home,
  flees or stands idle.

The setting **Beasts draw monsters to them** turns all of this off.

## Strength and healing

A beast that is out is always at your level, also when you level up. It has the health and damage a wild one of its kind has
at that level, changed by its role, its loyalty, its talents and nature, and two settings (**Beast health**, 150 %, and
**Beast damage**, 125 %).

| Kind | Role | Health | Damage |
|---|---|---|---|
| Wolf | fast hunter | x1.2 | x1.15 |
| Hound | like the wolf, a bit sturdier | x1.3 | x1.1 |
| Rat | a small friend from houses and ruins, fights as a rat does | x1.1 | x1 |
| Sabretooth | the striker | x1.15 | x1.25 |
| Snake | quick biter | x1.2 | x1.15 |
| Crimson, golden king, albino snake | their bites are strong already | x1.2 | x1, x0.95, x0.9 |
| Boar | tank | x1.7 | x0.9 |
| Aurochs | charging tank | x2.0 | x1.0 |
| Bear (the bear pack's) | heavy tank | x2.2 | x1.1 |

The wilds pack's beasts have roles of their own: health from x1.0 (lynx) to x2.2 (the coloured bears), damage from x1.1
(brown bear) to x1.6 (the coloured lionesses). A colour version is about 10 % stronger than the plain animal.

**Healing.** From 5 seconds after its last hit, a beast heals 5 % of its health a second.

## Loyalty

Loyalty goes from 1 to 10 and grows with the fights a beast takes part in. It earns a point for each hostile creature it hit
that dies within 30 seconds. Wildlife and farm animals give none. It takes 10 points to loyalty 2, 20 more to loyalty 3 and
so on, 450 in all to loyalty 10. The setting **Loyalty grows** changes the pace.

- Each loyalty above 1 gives a [talent point](#talents).
- Each makes it a little stronger and bigger: at loyalty 10 it has 20 % more health and damage and is 1.25 times its size.
  The strength comes at once, the size the next time you call it.
- From loyalty 2 it uses its [ability](#abilities), from loyalty 3 the big beasts carry you, from loyalty 5 it can have
  young ones.

A beast also earns loyalty at the [Training Grounds](#the-training-grounds), from a won [trial](#trials), and once a game day
when you pet it at a [Large Stable](#the-large-stable).

## Talents

A beast has a talent point for each loyalty above 1: 9 at loyalty 10. Spend them with the **+** buttons on its card in the
Beasts window, or with `/beastmaster talent <name or number> <talent>` within 10 m of a stable.

| Talent | Per point | Most points | What it does |
|---|---|---|---|
| Strength | +4 % damage | 5 | |
| Toughness | +5 % health | 5 | |
| Swiftness | +4 % speed | 3 | |
| Second Wind | | 1 | a killing blow leaves it at 20 % health instead; then 5 minutes before it works again |
| Ambush | +50 % | 2 | its first hit on a foe in a fight deals that much more; if that kills, the kill is yours |
| Guard | 3 s, 5 s with 2 points | 2 | it takes no damage for the first seconds of a fight, at most once every 30 seconds |
| Menace | +10 % of the monsters | 3 | it draws more of the monsters in a fight |
| Taunt | | 2 | when a monster hits you within 10 m of it, it roars: the monsters of the fight within 10 m of it turn on it for 6 seconds; then 45 seconds before the next roar, 30 with 2 points |

- A fight starts with the first hit to or from the beast after 10 seconds without any. With Guard, that first hit is healed
  back.
- Ambush and Guard work from the beast's next fight, the other talents at once. Talents act only while the beast is out.
- A roar that turns no monster is not spent.
- After you reload the world Second Wind is ready again.
- **Reset talents** on the card, or `/beastmaster talents <name or number> reset` at a stable, gives every point back, free.
- A beast with more points spent than its loyalty gives keeps them ("2 too many: reset to choose again"). It can spend no
  new point until a reset.
- A rename keeps the talents, a release forgets them.

## Deeds and titles

At loyalty 10 a beast is as strong as it gets. Its story goes on: **Deeds** on its card says what it did beside you, and
deeds earn it titles, at any loyalty. A title makes it no stronger. It stands behind its name: **Fang the Guardian**.

| Title | How a beast earns it |
|---|---|
| the Champion | it wins the Champion [trial](#trials) and still stands at the end |
| the Elder | it has 3 [young ones](#the-breeding-den) |
| the Slayer | it helps to beat 5 bosses or mini-bosses |
| the Guardian | it beats 10 foes within 30 m of you while you are under a quarter of your health |
| the Unfallen | it helps to beat 100 foes without a fall |
| the Mighty | it helps to beat 500 foes |
| the Renowned | it earns 4 of the other titles |

- The first title is worn at once. After that you choose: the **Title** button on its card goes round the ones it earned, and
  none. In the chat: `/beastmaster title Fang` shows its deeds and what is still open, `/beastmaster title Fang guardian`
  chooses.
- You see the title on its card, in `/beastmaster list` and on its [marker](#markers). Others read it when they inspect it.
- A foe counts as it does for loyalty: the beast hit it, and it dies within 30 seconds. Wildlife and the animals of a trial
  do not count. A fall in a trial is a fall.
- Once earned, a title stays, also after a fall. A beast you give away keeps its deeds and its titles.
- Its card also says how many game days you are together. For a beast you had before 1.36.0 it says "at least", and its other
  deeds start at 0 then: older saves did not write them down.
- Pack beasts have none: they never fight.

## Nature and quirks

Every beast you tame has a **nature**, one of nine, each as likely as the others:

| Nature | More | Less |
|---|---|---|
| Fierce | +10 % damage | -10 % health |
| Reckless | +10 % damage | -10 % speed |
| Sturdy | +10 % health | -10 % damage |
| Stubborn | +10 % health | -10 % speed |
| Swift | +10 % speed | -10 % health |
| Skittish | +10 % speed | -10 % damage |
| Calm, Loyal, Curious | | |

About four in ten also have a **quirk**, a few of them two:

| Quirk | What it does |
|---|---|
| Brave / Timid | draws 10 % more / fewer of the monsters in a fight |
| Night-eyed | +10 % damage at night (18:00 to 06:00 by the game's clock) |
| Hunter | +10 % damage to wild animals that can be tamed |
| Quick learner / Lazy | loyalty grows about 15 % faster / it trains 15 % slower at a Training Grounds |
| Hardy / Glutton | rests 25 % shorter / longer after it falls |

Both are on the beast's card. **Retrain** on the card (click twice), or `/beastmaster retrain <name or number>` at a stable
(type it twice), gives a beast another nature. It costs one loyalty, needs loyalty 2 or more, and works once in 24 hours of
real time. Its quirks stay. Pack beasts have neither. Beasts from an older version get theirs when the world loads. The
setting **Beasts have a nature and quirks** turns all of it off.

## Abilities

From loyalty 2 on, a beast's bite does something more to a foe. It works by itself and then rests 15 seconds: there is no
button and no talent point to spend. The beast's card names it.

| Beasts | Ability | What it does |
|---|---|---|
| Wolves, hound, foxes, hyenas, jackals | Hamstring | the foe is slowed for 6 seconds |
| Sabretooth, panthers, lynxes, lions | Rend | the foe bleeds for 5 seconds: 60 % of the bite's damage |
| Boar, aurochs | Pin | the foe cannot walk for 2.5 seconds; not a boss |
| Bears | Sunder | the foe takes 20 % more damage from all beasts for 5 seconds |
| Snake, rat | Venom | the foe is poisoned for 6 seconds: 60 % of the bite's damage |

Some coats and all legends have a **breath** instead. It reaches the foe and up to 2 more within 4 m of it, who share its
damage:

| Beasts | Breath | What it does |
|---|---|---|
| Frost wolf, snow bear, snow leopard, snow lynx, Stormcrest | Frost Breath | they are slowed for 4 seconds |
| Crimson snake, cinnamon bear, copper jackal, Sunmane | Fire Breath | they burn for 5 seconds: 60 % of the bite's damage |
| Golden king snake, albino snake, Mossback, Thornveil | Poison Breath | they are poisoned for 6 seconds: 60 % of the bite's damage |

Pack beasts have none, and players and their beasts are never hit by one. The setting **Beasts use their kind's ability**
turns them off.

## Pack tactics

Which beasts you take together matters. Two or more of one group, out within 30 m of you, help each other. It works by
itself:

| Group | Tactic | What it does |
|---|---|---|
| Wolves, hounds, foxes, hyenas, jackals | Pack hunt | a foe that one of them bites takes 10 % more damage from the others for 5 seconds |
| Boars, aurochs | Side by side | each takes 10 % less damage while another is within 8 m of it |
| Sabretooths, panthers, lynxes, lions | Pounce | a foe that goes for another of your beasts takes 15 % more from a cat, for 6 seconds from the cat's first bite; again after 10 seconds without a bite |
| Bears | Shared rage | when one is hit, the others deal 10 % more for 5 seconds |
| Snakes, rats | Slow poison | their poison (Venom or Poison Breath) lasts 2 seconds longer |
| A boar, aurochs or bear with any other fighter | Hold and bite | a foe that the boar, aurochs or bear bites takes 5 % more from your beasts that are none of these for 5 seconds |

- **No piling up:** a third beast of a group does not raise the numbers, and all tactics together add at most 15 % to a bite.
  Rare and bred coats and legends count as their animal does. Without company a beast is as strong as ever.
- **Yours only:** another player's beasts do not count, nor do pack beasts, or a beast that keeps a spot farther than 30 m
  from you.
- **Where you see it:** the beast's card says "Pack hunt: with Grey" while they are together and "Pack hunt: when out with
  Grey" when Grey is active but not beside you. At the stable, point at **Make active** to read what the selected beast would have with your active
  ones. In the chat: `/beastmaster list` and `/beastmaster talents <name>`.

The setting **Beasts out together help each other** turns them off.

## Treats and armour

Nothing here ever makes a beast weaker than it is without it. All of it is paid from your bag. Pack beasts take neither.

**Treat** (on the beast's card, **Feed** while you look at your own beast, or `/beastmaster treat <name or number>`) costs
one of the food its kind is tamed with, Lean Meat for a kind without a bait. It heals the beast 25 % and makes it **happy**
for 30 minutes of play, longer with [milestones](#journal-and-milestones): +5 % damage and health. Another treat starts the
time again. A beast that is not happy is content: as strong as ever.

A treat for a beast that rests after a fall also halves the rest that is left, at most twice for each fall.

**Armour** takes hits before the beast's health does, until it is worn through. **Repair** makes it whole for a part of the
price, by how worn it is. A blow bigger than the beast's health still fells it. Armour stays on when the beast falls.

With the armour pack (Beastmaster Armour, an optional download on Beastmaster's page; `emf_beastmaster_armour`) you see hide, bone and metal armour on the wilds pack's coloured wolves and on all bears, each in its own coat.
An older armour pack has hide only: bone and metal look like hide then. Every other beast looks plain, and its armour works all the same. Broken armour stays on it for all to see: its card says when it needs a repair. A beast that is out changes its look a few
seconds after a fight, once it has healed, and not while you ride it. The setting **Show beast armour** turns the look off.

| Armour | Takes | Price | Repair, at most |
|---|---|---|---|
| Hide | 15 % of its health | 10 Dried Fur | 3 |
| Bone | 25 % of its health | 20 Bones | 6 |
| Metal | 35 % of its health | 10 Iron Bars | 3 |

The settings **Beasts can be happy (treats)** and **Beasts can wear armour** turn each off.

## The wheel

Hold **F3**. The wheel with rings comes with Kiln 1.0. Until then the wheel is flat: it has most of the same choices, on
pages (see "A loader without rings" below). With rings, point at an entry to open its ring, then click the choice or let go
of F3 on it. Tame is always there, the others only when they can be used: until you have a beast of your own you see just
Tame and, while your world uses no stable, what to build.

| Entry | What is in it |
|---|---|
| **Tame** | Tame, Feed, Inspect, Track |
| **Attack** | with a beast of your own that fights (a pack beast does not) |
| **Mode** | the same; Passive, Assist, Defending, Aggressive; the one in use says "now" |
| **Stable: Workbench** or **Stable: animal bed** | while your world uses no stable: says what to build, or to press E at the bed you have |
| **Come back** | while your beasts stepped aside by command |
| **Ride** or **Get off** | with a beast out that can carry you, or a shared one beside you |
| **Orders** | Stay, Guard here (not for a pack beast alone), Go there, Follow, Whistle |
| **Trial** or **End the trial** | at a Training Grounds with your beasts out: the [trials](#trials) open to you; while one runs, its end |
| **Call** | every beast you can call, and All |
| **Live here** | in your base: up to 12 beasts at home; the one you pick lives where you stand. Not there when seven entries stand before it: the Orders page (`/beastmaster orders`) has it then |
| **Dismiss** | every beast that is out, and All |

With one beast to call or to dismiss there is no ring, only "Call Wolf". A beast that rests shows its time left.

**One ring instead:** switch "Wheel rings" off in the Kiln Launcher's settings. The same choices then show as
"Call: Wolf".

**A loader without rings** has a flat wheel with pages of 8 entries; the mouse wheel turns the page. There **Mode** steps
through the modes, one entry gives the next order (Stay, then Guard here, then Follow), **Call** shows at most 6 beasts, and in your base the last page
has "Wolf lives here" for at most 6, those without a place of their own first.

**With Necromancer installed too,** F3 and F2 open one "Summons" wheel with "Beasts: ..." and "Undead: ..." items. Turn
**One wheel with Necromancer's undead** off to keep Beastmaster's own wheel.

## Playing with a controller

The wheel follows the mouse only. The **Orders page** has the same choices as a list: move with the D-pad or the left stick,
**A** chooses, **B** closes. It works with the arrow keys and the mouse too.

- **What it is for** is what you looked at when you opened it: a creature to attack, tame, feed or inspect, a beast of yours, the
  ground for **Go there**. The page names the creature.
- **The most useful choice comes first:** Attack with a beast out, Tame for a weak animal, Ride or Stay for the beast you look at,
  Call when none is out.
- **It closes** after a choice. Inspect and the modes leave it open and show the answer.

**Open it with a button.** Key settings of a mod like this one take a keyboard key only (Page Down for this page). So either:

- switch on **Beastmaster Controller**, the small extra mod in the same download: **LB + Back** opens the page. In Kiln's menu
  under **Keys**, in the Controller column, you can choose another button, and one for the whistle and for riding. The server you
  play on needs Kiln too; or
- let Steam's controller layout for the game press **Page Down** with a button of your choice. Whistle, Ride and Inspect have
  keys for that too.

`/beastmaster orders` in the chat opens the page as well. Closed three times without a choice, it then stays shut for a minute
for the chat and the extra mod when you play on someone else's game; the key always opens it.

Stables, the beasts at home and the other buildings use the game's own prompt, so your usual button works there.

## The Beasts window

Press **E** at the "E Open" prompt of any stable, Training Grounds or Breeding Den. Where a stable has no prompt, look at it
within 4 m and press E. E or Esc closes the window. Every player with Beastmaster in their own game gets it; the others get
the stable's chat commands instead.

- **Stable:** your active slots (a beast, an empty slot, or the level that opens a locked one), your pack
  beast (or, with a harness or saddle in your bag, **Call** for your first one), and the beasts in the stable. Click a beast
  to select it.
- **The beast's card:** the beast, slowly turning; its kind, level, loyalty and the kills to the next; what everything
  together makes of its health, damage and speed; what it draws in a fight; where it is; ability,
  [pack tactics](#pack-tactics), nature, quirks, origin, parents, mood and armour; and its talents with a **+** each.
- **Buttons on the card,** the daily ones first: Treat and Repair, its own Mode, what it brings from home, Shared, Pair or
  End pair, better armour than it wears, Retrain and Reset talents. Under the card: Make active (into a free slot, so it can
  be called), Store (out of its slot; a beast that is out goes home), Train or End training, and Release. What cannot be
  undone asks for a second click. Point at a button to read what it does.
- **Journal:** every kind you have had, and your [milestones](#journal-and-milestones).
- **Guide:** how everything works in short lines, with the numbers of your settings. In the chat: `/beastmaster guide` names
  the topics, `/beastmaster guide tame` tells one.

**How it looks.** Until Kiln 1.0 it is a plain window with the same rules. Kiln 1.0 brings the game's own look: your beasts in
a list on the left, the selected beast's card on the right, with a box to **rename** it. `/beastmaster rename` works on every
Kiln.

## Messages and the beast line

**The beast line** at the bottom left lists your beasts: "Beasts (defending): Wolf (out), Bear (rests 1:20)". What the words
in brackets mean:

| Words | Meaning |
|---|---|
| out | it is with you |
| on its way | it is out, but not in the world just now: it is brought to you again every second |
| rests 1:20 | it fell, and comes back after that time |
| aside, building / a player builds near / in the air | it stepped aside, and comes back when that ends |
| stays, guards | it keeps a spot |
| quiet | you sneak, and it starts no fight |
| passive, assist, defending, aggressive | its own mode |

The line also says who is happy. When a beast leaves you for another reason, a message or this line says why, and what
brings it back.

**Messages** show in a box over that line for 5 to 14 seconds, by their length. The setting **Messages** moves them to one
line at the top of the screen. Answers and what happens now come at once. News that can wait (the list below, finds, young
ones, milestones) comes one long message at a time, each when the one before was read.

- **How things stand at home:** about 10 seconds after you come into the world one message says which finds wait, which
  pairs and young ones there are and how many hours they need, and who is training. `/beastmaster news` says it any time.
- **Tips for new players:** each told once to a player in a world: how to tame, when you have no beast and one is within
  25 m; what to do with your first beast, when it was out 30 seconds; and that a beast lets you ride it.
- **What is not installed:** the host is told once which of the packs (beasts, wilds) or the Rides mod is missing, and what
  it would give. On a dedicated server the first player there is told. The bear pack cannot be seen from the mod, so it is
  not named.
- **While you were away:** if somebody took your beasts' Training Grounds or Breeding Den down, you are told when you come
  back.

## Inspect

Look at a creature within 40 m and choose **Inspect** on the wheel, press **Home**, or type `/beastmaster inspect`. A note
says what it is, whether you can tame it, below what health, with what bait, and its health now. On your own beast it says
its loyalty and whether it follows, stays or guards. The key works in the host's game; a player who joined uses the wheel or
the command.

## Track

Choose **Track** on the wheel or type `/beastmaster track [kind]`, with a beast of yours out. The beast nearest you smells out a wild animal you could
tame and turns to it. The animal gets a marker, on the map too, until you are within 10 m of it, or for 3 minutes.

It picks the rarest there: legends first, then a coat or a rare snake, then the packs' animals, then the game's. With a kind
(`track fox`) it looks only for that one. A beast smells 60 m far at loyalty 1, and 10 m more for each loyalty. Wait
30 seconds between two tries. The setting **Beasts can track** switches it off.

## Markers

With **beast markers** on, each beast you have out shows its name, how far it is and its health over its head, an arrow at
the edge of the screen when you do not see it, and a marker on the map. With **stable markers** on, the world's stables show
on the map and, within 200 m, in the world. Both are **off** at the start.

- The settings are the world's. Each player can choose for themselves: `/beastmaster markers on` or `off`, and
  `/beastmaster stable_markers on` or `off`. The choice is kept with the world.
- You see only your own beasts. The stables are everyone's.
- A player who joined needs Kiln in their own game for this, not Beastmaster.
- The markers hide while a menu or the map is open.

## Journal and milestones

The **Journal** (a tab of the Beasts window, or `/beastmaster journal`) counts every kind of beast you have had. Each coat is
a kind of its own, and a kind stays when the beast is gone. Pack beasts are not in it.

**Milestones** are ten goals for a collector. Each is reached once and kept for good. The rewards make life with many beasts
a little easier; none makes a beast stronger. The last one you reached in this list is your title in the Journal.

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
| Trial Champion | win all three [trials](#trials) | a treat's happy time is 10 min longer |
| Beastmaster | have had every kind | 1 more place in your stable |

- All ten together: 4 more places, a happy time of 70 minutes, and two game days of rest from pairing in place of three.
- The goals from 15 kinds on, the alpha and the legend need the wilds pack.
- A beast another player gave you counts for the kinds, not for Alpha Tamer, Breeder or Sworn Friend.
- After an update from an older version you get what your save still proves, some seconds after you come into the world. A
  beast you let go before counts only as a kind.
- Each player has their own, kept with the world, also on a server.

The setting **Milestones give rewards** turns the rewards off, and three more set their sizes. With fewer places than beasts
nothing is lost: the stable only takes no more.

## Active slots and the stable

**Active slots** are how many beasts you can have out. You start with one. Slot 2 opens at character level 10, slot 3 at
20, slot 4 at 30. `/beastmaster slots` tells you yours and when the next one opens. A pack beast has a slot of its own.

**Before your world has a stable** you can call any beast of your collection, as many as you have slots. To swap, dismiss one
and call another.

**A stable** is one of these, built in your base (within 80 m of a flame altar):

| Building | Made at the Workbench from | A stable |
|---|---|---|
| **Stable**, 4.5 m wide | 6 wood logs, 8 plant fibre, 2 animal fur | at once |
| **Large Stable**, 7.2 m wide | 12 wood logs, 16 plant fibre, 4 animal fur | at once |
| **Training Grounds**, 5 m wide | 10 wood logs, 12 plant fibre, 3 animal fur | once somebody uses it as one |
| **Breeding Den**, 6.1 m wide | 14 wood logs, 20 plant fibre, 4 animal fur | once somebody uses it as one |
| the game's **animal bed**, small or large | (the game's own) | once somebody uses it as one |
| a prop the host marks with `beastmaster.stable mark` while looking at it | | at once |

The first four come with the beasts pack; the Workbench lists them after the crude chair. In a game you host, a new one counts
within seconds. "Uses it as one" means: a player
opens the Beasts window at it, or uses `/beastmaster active` or `/beastmaster store` beside it, or the host marks it. So a
farm alone changes nothing, and a bed that is a stable keeps working for your farm animals.

**Once your world has a stable** (it stays so, and every player there is told once):

- Only **active** beasts can be called, and the wheel lists only those. The others wait in the stable. Make one active at a
  stable first.
- When it begins, each player's beasts that are out become active, then the first of their list, up to their slots.
- A beast you tame takes a free active slot. With none free it goes to your stable.
- The stable holds **8** beasts besides the active ones, more with milestones. Before a stable that is your whole
  collection. A full stable takes no beast you store.

By chat within 10 m of a stable: `/beastmaster active`, `store` and `release`, each with a name or number.

**Building notes.** Monsters neither attack nor break these stables. You can walk on the Stable's floor, but not through its
back and left walls or the low rail on the right. **Pick the pack's buildings up before you remove the beasts pack:** without
the pack they are gone from the world at the next load.

## The Large Stable

While you are within 50 m of a Large Stable, your beasts that are not out live in it. They stroll about for a while, then
rest, facing out of the open side: those that can lie down do so, the others stand. At night they rest the whole night and
get up one by one in the morning. They have the health they have when you call them.

- **Pet them:** each has the game's **E Pet** prompt. It turns to you and settles for 20 seconds. Your first pet of each game
  day gives your beast a loyalty point; later pets that day only please it. A new day starts at dawn, and when the world is
  loaded.
- **Room:** 4 beasts, all players together. More need another Large Stable.
- **They leave** when you call them, when you are more than 70 m away, and while someone builds within 20 m of the stable
  (back 5 seconds after). The small Stable and the animal beds stay empty.
- **Off:** the setting **Beasts at home live in a Large Stable**.

**They find things for you.** At each dawn, while you are in the world, up to four of your beasts at home find something. Each
keeps up to three finds until you pet one of your beasts there: that pet hands you everything all of them found. So does
`/beastmaster finds` within 30 m of the stable, which helps when none of yours has room in it. What does not fit in your bag
drops at your feet. A note tells you when something waits. A find is two of a thing, three from a happy beast:

| Job | What it brings | Best at it |
|---|---|---|
| hunt | meat, fur or bones | meat eaters |
| forage | berries, honey or mushrooms | berry eaters (bears, rats) |
| gather | twigs, resin or wood | the others, the rare snakes too |

Choose what a beast brings with the button on its card or `/beastmaster job <beast> hunt`. Away from what its kind is best at
it brings one less a find. The setting **Beasts at home find things for you** turns finds off.

**They defend their stable.** They start no fight. When a monster hits one of them, or a player within 20 m of the stable,
they go at it, then at the next one within 25 m, until none is left or 20 seconds pass without a hit. You get no loyalty from
it. When a boss or a player hits, they go inside instead and come back 30 seconds after the last hit. Between fights they heal
every second. One that falls is back a minute later, and you lose nothing. With **Beasts at home defend the Large Stable** off
they always go inside.

**A place of its own.** Stand where a beast shall live, by the fire, at the gate or in the yard, and type
`/beastmaster live <beast>`, or pick **Live here** on the wheel. It lives there from then on, whenever it is at home.

- The place must be in your base, within 80 m of a flame altar, on the ground, a step away from another beast's place, and not
  in a door or another narrow way.
- It works without a Large Stable, and does not take one of its 4 spots.
- It strolls round the place, rests there, can be petted, and defends the base there as in the stable. It keeps its place when
  the world is loaded again.
- `/beastmaster live <beast> stable`, or **Back to the stable** on its card, ends it. `/beastmaster live` alone lists the places.
- When the flame altar is taken down and no other is within 80 m, the beast goes back to the stable once a player was
  near for a minute and a half.
- Finds still wait at a Large Stable. A pack beast cannot have a place, and a beast you give away leaves its place.

**They keep each other company, and you.**

- When you were away for 5 minutes or more, up to four of your beasts come to you as you come home, and stay for a quarter of a
  minute.
- One that is up greets a player who comes near, yours or a friend, at most once in 3 minutes.
- Two of one family rest side by side.
- A parent rests by the Breeding Den while its young one lives there, when the Den is within 25 m of its home.
- They go home when you walk on, and never wait in a door.
- The setting **Beasts at home greet you and keep each other company** turns all of this off.

## The Training Grounds

A round wooden platform with a training dummy. Open the Beasts window at it, select a beast and choose **Train**, or type
`/beastmaster train <name>`. **End training** or `/beastmaster untrain <name>` brings it back.

- The beast must be at home, and you within 50 m of a Training Grounds with room.
- It earns **loyalty** by the game's clock: 3 points a game day. That counts while you are in the world, also when you are
  out exploring, and not while you are away from the world. At loyalty 10 it earns nothing more.
- A Training Grounds holds **2 beasts**, all players together. One more is refused until a beast comes back or you build
  another.
- Within 50 m you see them on the platform: they swing at the dummy, rest, sniff about, or settle by the hay, the bowl, the
  rope or the bones. At night they rest. Nothing breaks.
- Calling a beast ends its training. When a Training Grounds is taken down its beasts go back to the stable.
- `/beastmaster train` alone says where your beasts train and how far they are to the next point.

The settings **Training gives** and **Beasts a Training Grounds holds** change the numbers. With 0 points a beast only trains
for the look.

## Trials

A fight for the beasts you have out, at a Training Grounds. Stand within 20 m of it and choose **Trial** on the wheel, or type
`/beastmaster trial 1`. Waves of wild animals at your level come at your beasts from the open ground round it.

| Trial | Waves | Animals for each beast | Time | Each beast earns |
|---|---|---|---|---|
| 1. Novice | 2 | 1, then 1.5 (with one beast: 1, then 1, with a quarter less health) | 3 min | 3 loyalty points |
| 2. Veteran | 3 | 1, 1.5, then 1.5 | 4 min | 6 loyalty points |
| 3. Champion | 3 | 1, 1.5, then 0.5 and a huge leader with x1.7 health | 5 min | 9 loyalty points |

- Winning one opens the next. Part animals count as whole ones: two beasts meet 2, 3 and 3 in Veteran. No wave is empty, and
  Champion always has its leader. Between two waves your beasts have 10 seconds to heal.
- Your beasts fight by themselves, whatever their mode. Those on Stay or Guard when it begins keep their spots and are not
  part of it. You and your friends may help. Beasts at home stay out of it, unless one of the animals bites them.
- **Won:** every wave is beaten. Each beast that began it, bit something and still stands earns its points, once in 24 game
  hours. Your best time is kept: `/beastmaster trial` shows it. Winning all three is a [milestone](#journal-and-milestones).
- **Lost:** all the beasts that began it have fallen or gone home, you fall, you stay more than 40 m away, or the time is up.
  A fallen beast rests as always; nothing else is lost.
- The animals are only there for the trial: beaten ones are gone at once, with a burst of blood (unless the setting **Show effects** is off), no loot and no experience, and none can be
  tamed.
- They need open, level ground 14 m from the platform. With roofs, water or steep slopes all round there is no trial; build
  the Training Grounds nearer the edge of your base. They come from the side away from the flame altar and near your beasts, and one that runs more than 25 m from
  the platform is put back. So is one that vanished before anything hit it, once.
- One trial at a time at a Training Grounds. Beasts in training there are inside until it is over. When yours ends while
  another player stands there with beasts out, it is their turn for 30 seconds.

**The trial of the day.** Once you have won Novice there is one more trial, another one each morning and the same for everybody in
the world: on the wheel it has "(today)" behind its name, or type `/beastmaster trial day`. It is as strong as the highest trial you
have won and gives a third more points (at least 1). A beast still has one trial's reward in 24 game hours, whichever trial it was,
and there is no best time. The days go round in this order:

| Today | What is different |
|---|---|
| Wolf pack | only wolves come |
| Giants | half as many animals (at least one), bigger and with x2 health (x1.4 where only one comes on other days too) |
| One alone | one beast against one animal a wave, each with more health than the last (up to x1.4 in Champion), no leader: leave the others at home or on Stay. If another beast of yours bites (not one on Stay), there is no extra |
| No rest | 2 seconds between two waves, not 10 |
| Boar herd | only boars come |
| Hands off | you do not strike: if you hit an animal, there is no extra. Friends may help |

The settings **Trials at a Training Grounds** and **A won trial gives** turn them off and change the reward.

## The Breeding Den

Two of your beasts can have a young one here. Open the Beasts window at it, select a beast, click **Pair**, then its partner.
Or type `/beastmaster pair Rex with Luna` within 50 m of the Den.

- **Who:** two beasts of one family (a wolf and a white wolf, not a wolf and a fox), both at loyalty 5 or more and at home.
  It costs 3 treats for each. There is no male or female.
- **When:** the young one is born after a game day (24 game hours) with you in the world, wherever you are. The pair stays
  at the Den until then and cannot be called. **End pair** (click twice) ends it, and the treats are gone.
- **Room:** a Den holds one pair and two young ones, all players together.
- **It needs a place** in your stable like any other beast. With none free you cannot pair; if the stable fills up later, the
  young one waits.
- **After it** the parents rest from pairing for three game days, less with milestones.

**What a young one gets:**

- the kind and coat of one parent, half and half, and 1 time in 20 another coat of the family;
- a parent's nature 7 times in 10, else a new one;
- each quirk of its parents half the time, two at most, a good one before a bad one.

**Coats that are only born:** when the parents wear two different coats, 1 birth in 12 has one that no wild animal has: Frost
wolf, Shadow fox, Honey bear, Smoke panther, Gold lynx, Ink hyena, Copper jackal, Silver lion and Silver lioness. They are as
strong as the other coats. A lion and a lioness are one family. A legend's young one has its family's plain coat.

**See the chances first:** after a click on Pair, point at a partner. You read the kinds and coats their young one can have,
its nature and its quirks, each with its chance. `/beastmaster pair Rex with Luna odds` tells the same anywhere, without a
Den and before they are ready, and why they cannot pair now. Asking costs nothing. (In a joined player's window, with very
many partners, the last ones may show no chances: ask with `odds`.)

**Breeding for something:** two parents of one nature pass it on 73 times in 100 (**Retrain** gives a parent another one).
A quirk both parents have comes along 3 times in 4.

**It grows** at the Den for two game days: half size at first, then bigger in steps. You can pet it and give it treats, not
call it. Grown, it starts at loyalty 2 and is a beast like the others. Young foxes, wolves, bears, big cats, lynxes, hyenas,
jackals and lions have a cub's body; the others are a smaller one of their kind. Its card names its parents; point at them
for its grandparents.

When a Den is taken down its pair ends and you get their treats back (when you were away, once you are in the world again).
Its young ones grow up in the stable. The settings **Beasts can breed**, **A young one is born after** and **It is grown
after** change this. The coats that are only born and the cubs' bodies need the wilds pack 1.2.0 or newer.

## Riding

Stand within 6 m of a beast that is out and press **End**, choose **Ride** on the wheel, or type
`/beastmaster ride [name or number]`. This needs Kiln and the **Beastmaster Rides** mod from the download, in the game of
every player who joins too.

- **Which:** wolves, hounds, boars, sabretooths, bears, aurochs, panthers and lions, in every coat, from loyalty 3. Pack beasts
  from the start. Smaller animals and young ones do not carry you.
- **Steering:** like a horse. Forward and back go where it faces, left and right turn it, and Sprint makes it gallop.
- **Getting off:** hold **Sneak** for a second, choose **Get off**, or press End again.
- **Attacking:** press **Jump** and it attacks what is in front of it with its own lunge, at most every 2.5 seconds. Pack
  beasts have no attack.
- While you ride, it picks no fights of its own and does not wander, and your other beasts follow.
- You are drawn at the beast's size: on a big one you are bigger too.

## Pack beasts

A llama, a camel or a mule that carries your things. It follows you like your beasts but never fights, and monsters are never
drawn to it. It has a slot of its own and does not count in your collection or your stable. You can have one.

**Getting one:** craft one of these at the Workbench (with the wilds pack). With it in your bag, the Beasts window shows a
**Pack beast** part: choose **Call** there, or type `/beastmaster pack`. That takes the item from your bag, and your pack beast
comes. The call costs mana like any other; when the beast cannot come just then, it is yours and waits at home. With several
items the first in this list is taken.

| Item | Made from |
|---|---|
| **Llama Harness** | 4 Animal Fur, 6 Plant Fibre, 2 String |
| **Camel Saddle** | 6 Animal Fur, 6 Plant Fibre, 4 String |
| **Mule Harness** (wilds pack 1.1.0 or newer) | 4 Animal Fur, 8 Plant Fibre, 2 String |

- **Call it** with `/beastmaster pack` (again: it goes home), on the wheel, or in the Beasts window's **Pack beast** row.
- **Its bag:** **E Open** at the beast shows the game's own chest screen, 16 slots. Only its owner can open it; anyone else is told
  whose bag it is. It is not
  offered while another player stands within 8 m, because the game would open it for them too.
- **Nothing is lost:** what is in the bag is kept with the world and is there when the beast comes again. Gear keeps its level
  and rarity, and its wear is mended.
- **Let it go** with Release at a stable, for example to get another kind. What it carried goes into your inventory, the rest
  drops at your feet.
- **If the game ends without saving** (a crash, Alt+F4) right after you put things into the bag, they may be both in the bag
  and in your inventory. The bag is kept at once, your character only when the game saves.
- It takes the orders Stay and Follow. Told to guard, it stays.

All three work the same. A mule you meet in the wild is another creature and stays wild.

## Sharing and gifts

**Share a beast.** `/beastmaster share <beast>`, or the **Shared** button on its card, lets every other player in the world
ride it and tell it to Stay or to Follow. `/beastmaster share <beast> off` ends that, and a friend on it gets off. It is off
at the start, for each beast by itself.

- **Riding:** your friend stands beside it and rides as you do, by the same rules. A beast of their own comes first, unless
  they look at yours. You get a note who rides it.
- **When they get off** within 60 m of you it goes to you. Farther off it waits where it stands. It comes back to you once
  they are more than 100 m from it, or leave the world. Until then it waits, also when your other beasts step aside.
  A ride ends its Stay or Guard: when they get off beside you it follows you.
- **Orders:** Stay and Follow for the shared beast they look at, or for the one beside them (within 8 m) when none of their own
  is out, or by name within 40 m. Follow sends it back to you.
- **It stays yours:** only you call it, dismiss it, send it at a monster, give it away or change anything about it. Its
  kills count as yours, also when a friend rides it. A pack beast can be shared too: its bag still opens only for you.
- To have it back at once, dismiss it and call it. When you leave the world it leaves with you, also from under a friend.

**Give a beast away.** `/beastmaster gift <name or number>` offers it to the player beside you (within 8 m). It is theirs, with
its loyalty, talents and quirks, when they type `/beastmaster accept` within a minute and have room. You cannot give away a
pack beast, or one that rests, trains or is at a Breeding Den.

## Beasts in the wild

**Bears, aurochs and snakes** (the bear pack and the beasts pack). About every 30 minutes of play, when there is no wild one
yet, one of them appears 50 to 70 m from a player who is out in the open, at that player's level. Never within 40 m of a
flame altar.

- **Bear:** 1.4 times the size of a sabretooth, with 2.5 times its health.
- **Aurochs:** a huge horned wild bull that charges like a boar. 1.3 times a boar's size, 3 times its health, 1.4 times its
  damage.
- **Snake:** 5 m long. It slithers, rears up like a cobra and strikes. Twice a wolf's health, 1.3 times its damage, a little
  slower.

**Rare snakes.** Now and then a wild snake is a rare one, bigger and tougher. Whoever slays it (the last player to hit it, else
the nearest within 60 m) gets a bonus in their bag: runes, by chance a tier-2 rune, and by chance a weapon at their level.

| Kind | Of the wild snakes | Size | Health / damage (x a wolf's) | Runes | Tier-2 rune | Weapon |
|---|---|---|---|---|---|---|
| Crimson snake | 1 % | 1.15x | 3x / 1.6x | 3-5 | 15 % | 5 %, epic |
| Golden king snake | 0.4 % | 1.25x | 4x / 1.8x | 4-6 | 25 % | 10 %, epic |
| Albino snake | 0.25 % | 1.35x | 5x / 2.0x | 6-10 | 50 % | 25 %, legendary |

**The wilds pack's animals.** Now and then a wild creature of the game that turns up is one of ours instead: 15 % of them, and
4 % are a colour version with a quarter more health and damage. The game creature decides where each one lives. Each has the
level and the loot of the creature it replaced.

| In place of | Animals | Colour versions |
|---|---|---|
| Wolf | fox, jackal | arctic, silver and sand fox; white, black and red wolf; dark and silver jackal |
| Sabretooth | bear, panther, lynx | black and cinnamon bear; black panther, jaguar, tiger; dark and red lynx |
| Snow sabretooth (Cold Heights) | bear, lynx | snow bear, snow leopard, snow lynx |
| Desert scorpion | lion, lioness, hyena | white and dark lion and lioness; brown and pale hyena |
| Goat | goat, deer, ibex | black and piebald goat; dark and fallow deer; white and dark ibex |
| Mountain goat | ram, elk | chamois; black and golden ram, mouflon; white, dark and grey elk; white deer |
| Yak | Wild Ox, bison, musk ox | white, black and red ox; white and black bison; white and dark musk ox |
| Wild cat-deer | antelope, mule | sable and white antelope; grey and black mule |
| Amphibious crocodile | monitor lizard | green, sand and black lizard |

- **You can tame** those in the first four rows. The grazing animals cannot fight and stay wild. The monitor lizard fights as
  the crocodile does, but stays wild too.
- **Never changed:** a creature within 25 m of a player, within 40 m of a flame altar, that is hurt, or that was there when
  the world loaded.
- **On a dedicated server** there are no snow sabretooths and mountain goats to tell apart: they get the sabretooth's and the
  goat's animals.

**Alphas.** One in ten of the beasts among them is an alpha: a fifth bigger, with half as much health and damage again. You are
told when one is within 60 m, and Inspect names it. Tamed, it stays that much bigger and has one good quirk for sure. In
health and damage it is then like others of its kind.

**Legends** (wilds pack 1.4.0 or newer). About one in thirty of our animals in place of wolves, sabretooths and scorpions is one
of four with a name and a look of its own:

- **Stormcrest**, a wolf with ice crystals on its neck;
- **Mossback**, a bear with moss and mushrooms on its back;
- **Sunmane**, a lion with ram's horns;
- **Thornveil**, a black panther with red thorns.

You are told when one is within 60 m, and there is never a second one of it in the wild. You cannot beat it into friendship:
only food wins it over, twice as much as for others. Each has a breath (see [Abilities](#abilities)). In a fight it is as
strong as its kind's best coat, and it never has young like itself.

**Without a pack** none of its animals come. An aurochs, snake or other pack animal you already have stays at home, and calling
it says which pack it needs.

## Playing on a server

Beastmaster runs where the world runs: on the host's game or on a dedicated server. Your collection is kept with the world,
for each player by their Steam account.

**With Kiln and Beastmaster in their own game** a player who joins gets nearly everything the host gets: the Beasts window,
the wheel, the beast line, the keys (their own, except the Inspect key) and the news as notes. The server decides
everything: their game only shows what the server sends and passes clicks back. Both sides should have the same version; 1.15
is the oldest that works.

**Without it** they play with `/beastmaster` in the chat, and the news comes as chat lines.

**The packs are for everyone.** With one of the packs on the server, every player needs Kiln and the same packs, because the
creatures are part of the game's data. The simplest way is that everyone installs the same download. Without the packs,
players who join need nothing.

## For server owners

**Putting it on a dedicated server.** Kiln's launcher puts the creature packs on a server, but not Beastmaster itself. Put
it there by hand, with the server stopped and Kiln installed on it:

1. Copy the folder `emf/mods/beastmaster` from the download into the server's folder, so that
   `<server>/emf/mods/beastmaster/mod.json` is there.
2. If they are not there yet, copy the folders in the download's `mods` (the packs) into `<server>/mods`, and the folder
   `kiln/mods/beastmaster-rides` into `<server>/kiln/mods`, so that players can ride.
3. Make the file `<server>/kiln/config/emf/beastmaster.ini` with these two lines or, if it is there already, change its
   `enabled=0` to `enabled=1` (Beastmaster is off without that):

   ```
   [beastmaster]
   enabled=1
   ```
4. Start the server. `<server>/kiln/logs/kiln.log` then says `[emf:beastmaster] running (main.lua)`.

Use the same version on the server and in every player's game. For an update, replace the folder; the ini stays.

**Stables.** A dedicated server cannot see buildings' looks. The games of players with Beastmaster tell it where the stables
are that they see (within 80 m of a flame altar). Those stables count for everyone, are kept with the world, and stop
counting when a player's game near one no longer sees it. The Large Stable's beasts at home show up there too. An admin can
also type `/beastmaster.stable mark` in the chat while looking at a prop. Any player's game can report a stable, so a player
could make a prop count as one; a stable only opens the window and holds the beasts at home.

The first stable makes the world one where only active beasts can be called. Players without Beastmaster then choose theirs
with the chat commands at a stable.

**Limits on beasts out.** Two settings in the group Server, both off (0) at the start, take effect at once:

- **Beasts out per player** counts on top of the active slots: the lower of the two holds. A pack beast is not counted.
- **Beasts out in the whole world** counts the beasts of all players who are in the world, pack beasts too. Beasts at home in
  a Large Stable, in training or at a Den are not out.

What a limit does:

- A call over it is refused and says why. Call all brings as many as fit. A beast you tame over it is yours and goes home.
- A beast that rests after a fall, or stepped aside, keeps its place and comes back by itself.
- A player who leaves gives their places up. If the world is full when they come back, their beasts wait at home.
- Lower a limit while beasts are out and those over it go home, with a note to their owner: the last in a player's list, or,
  for the whole world, one after another from whoever has most out, pack beasts last. A ridden beast stays until its rider is
  off.
- Going home costs nothing: loyalty, talents and what is in a pack beast's bag are kept.

`/beastmaster slots` says what the limits are.

**Testing.** The console of a dedicated server has no player of its own: `beastmaster.as #2 give wolf` runs a word as the
second player. See the table below.

**A server where Beastmaster stops answering:** type `beastmaster.perf on` in the console, wait a minute, then
`beastmaster.perf`: it says how long each part takes. Send that with your report. Kiln pauses a mod whose step takes longer
than 250 ms, and writes "ran longer than 250 ms" with the file and line to `kiln\logs\kiln.log` in the game folder.

## Commands

For every player, in the chat. `[...]` can be left out. A beast's number is the one in `/beastmaster list`. "At a stable"
means within 10 m of one.

| Command | What it does |
|---|---|
| `/beastmaster guide [topic]` | how it all works, in short: the topics, or one of them (`guide tame`) |
| `/beastmaster list` | your beasts, their loyalty and where they are, and the pack tactics at work |
| `/beastmaster tame` | tame the beast you look at, else the nearest beaten-down one (under 25 % health, within 8 m) |
| `/beastmaster feed` | feed the beast you look at, else the nearest, its bait: 3 times to tame it; your own beast gets a treat |
| `/beastmaster inspect` | what the creature you look at is, whether it can be tamed and with what bait |
| `/beastmaster track [kind]` | your beast finds the rarest animal near you that can be tamed, or one of that kind, and it gets a marker |
| `/beastmaster call <name, number or all>` | call a beast; `all`: as many as you have free slots |
| `/beastmaster dismiss [name, number or all]` | send that beast home; nothing or `all`: every beast that is out |
| `/beastmaster whistle` | your beasts come to your side at once and stop fighting; those on Stay or Guard keep their spots |
| `/beastmaster orders` | opens the Orders page: the wheel's choices as a list, for a controller, the arrow keys or the mouse |
| `/beastmaster attack` | your beasts attack the creature you look at, else the nearest monster where you look, else what hit you last |
| `/beastmaster mode [name or number] [passive, assist, defending, aggressive or pack]` | how your beasts fight, or only the one you name; `pack`, after a name: as the others again; without a mode, how they fight now |
| `/beastmaster stay [name or number]` | the beast you look at, or the one named, else every beast out, stays where it is |
| `/beastmaster guard [name or number]` | it stays, and goes at monsters that come near its spot |
| `/beastmaster go [name or number]` | your beasts out, or the one named, go to the ground you look at, up to 30 m away, and guard it |
| `/beastmaster follow [name or number]` | it follows you again |
| `/beastmaster aside` | your beasts leave for now, or come back |
| `/beastmaster ride [name or number]` | ride a beast that is out, within 6 m; again: get off |
| `/beastmaster pack` | call your pack beast, or dismiss it; with none, a harness or saddle from your bag makes one, and it comes |
| `/beastmaster share <name or number> [on or off]` | other players may ride that beast and tell it to stay or follow; `off`: only you |
| `/beastmaster gift <name or number>` | offer a beast to the player beside you (within 8 m) |
| `/beastmaster accept` | take the beast a player beside you offers, within a minute |
| `/beastmaster rename <name or number> <new name>` | rename a beast (1 to 20 characters) |
| `/beastmaster slots` | your active slots, the level that opens the next one, and the server's limits |
| `/beastmaster active <name or number>` | at a stable: put a beast into a free active slot, so it can be called |
| `/beastmaster store <name or number>` | at a stable: put a beast into the stable (one that is out goes home) |
| `/beastmaster release <name or number>` | at a stable: let a beast go for good (type it again within 10 seconds) |
| `/beastmaster talents <name or number> [reset]` | a beast's talents and points, nature, quirks, mood, armour and pack tactics; `reset`, at a stable: every point back, free |
| `/beastmaster talent <name or number> <talent>` | at a stable: spend a point on strength, toughness, swiftness, second wind, ambush, guard, menace or taunt |
| `/beastmaster title <name or number> [title or none]` | what that beast did, the titles it earned and what the others need; with a title, it wears that one |
| `/beastmaster retrain <name or number>` | at a stable, typed twice: another nature for one loyalty, once in 24 hours |
| `/beastmaster treat <name or number>` | a treat from your bag: it heals and is happy for 30 minutes; after a fall it halves the rest that is left |
| `/beastmaster armour <hide, bone or metal> <name or number>` | armour for materials from your bag |
| `/beastmaster repair <name or number>` | makes its armour whole |
| `/beastmaster news` | how things stand at home: finds that wait, pairs, young ones, who is training |
| `/beastmaster live [name or number] [stable]` | that beast lives where you stand in your base; `stable`: it goes back to the stable; no name: the list of places |
| `/beastmaster finds` | within 30 m of a Large Stable: take what your beasts at home found |
| `/beastmaster job <name or number> [hunt, forage or gather]` | what your beast brings when it is at home; without a word, what it brings now |
| `/beastmaster train [name or number]` | send a beast that is at home to the nearest Training Grounds with room; no name: where your beasts train |
| `/beastmaster trial [1, 2, 3, day or stop]` | begin a [trial](#trials) at the Training Grounds beside you with your beasts out; `day`: today's; `stop` ends it; nothing: the trials and your best times |
| `/beastmaster untrain <name or number>` | bring a beast in training back to the stable |
| `/beastmaster pair [<name> with <name>] [odds]` | pair two beasts at a Breeding Den within 50 m; `odds`: only tells what their young one can be; no names: your pairs and young ones |
| `/beastmaster part <name or number>` | end the pair a beast is in (its treats are gone) |
| `/beastmaster journal [kind or milestones]` | the kinds you have had and how far your milestones are; with a kind (`journal wolf`) all its coats, and which are only born; `journal milestones`: every goal and its reward |
| `/beastmaster markers <on or off>` | markers over your beasts, for you |
| `/beastmaster stable_markers <on or off>` | the stables on your map and nearby, for you |

For hosts, admins and tests. "Console" means the console of the host's game or of the server, not the chat.

| Command | What it does |
|---|---|
| `beastmaster.stable [mark, unmark or list]` | **host or admins:** `mark`: the prop you look at is a stable (when the camera is not known, the one within 3 m of you); `unmark`: the marked prop nearest you, within 8 m, is none any more; `list`: this world's stables |
| `beastmaster.give <species>` | **console only:** add a beast to your collection, or a pack beast (`packllama`, `packcamel`, `packmule`), without taming it; a wrong name lists them all ([MODDING.md](MODDING.md) has the list too) |
| `beastmaster.loyalty <name or number> <1-10>` | **console only:** set a beast's loyalty |
| `beastmaster.nature <name or number> <nature> [quirk] [quirk]` | **console only:** set a beast's nature and quirks |
| `beastmaster.spawn <species>` | **console only:** put a wild beast of that species 5 m in front of you, to try taming it |
| `beastmaster.as <#k or player entity> <word> [...]` | **console only:** run a word as that player (`#2`: the second player, lowest entity id first): `give`, `loyalty`, `open [name]` (the Beasts window on that player's game, on that beast's card), or any `/beastmaster` word |
| `beastmaster.wild_swap <entity> [roll 0-1]` | a wild creature of a kind the wilds pack replaces becomes one of our animals now; a low roll gives a colour version, the lowest tenth of either share an alpha |
| `beastmaster.threat` | the monsters held on you or your beasts now, and for how long |
| `beastmaster.idle` | what your beasts do while you stand still, or how long you have stood still |
| `beastmaster.home` | where your beasts at home are in a Large Stable, and what they do |
| `beastmaster.air` | each player's movement as this world sees it, and whether their beasts count them as in the air |
| `beastmaster.perf [on or off]` | how long each part of Beastmaster's work takes since `on`: the worst and the average, in ms |
| `beastmaster.species <graph guid> <faction> [scale]` | for modders: which beast a creature is (see [MODDING.md](MODDING.md)) |

## Settings

Change them in Kiln's menu in the game (Settings, Beastmaster), in the launcher, or with
`emf.set beastmaster <key> <value>` in the console. The word in brackets is the key. All take effect at once. Except for the
keys, they are the world's: on a server, the server's.

### Controls

| Setting | Default | Range | What it does |
|---|---|---|---|
| Beast wheel (hold) (`wheel_key`) | F3 | a key | any key the game does not use (B is its backpack key) |
| Orders page (the wheel as a list) (`orders_key`) | PageDown | a key | a keyboard key only; for a controller see [Playing with a controller](#playing-with-a-controller) |
| Beasts window (at a stable without the E prompt) (`stable_key`) | E | a key | opens the window only at a stable without the game's prompt, under your crosshair within 4 m; elsewhere E does what the game does |
| Ride the beast beside you, or get off (`ride_key`) | End | a key | as Ride on the wheel; for players who joined too |
| Whistle: your beasts come to you (`whistle_key`) | NumpadMultiply | a key | as Whistle on the wheel; for players who joined too |
| Inspect the creature you look at (`inspect_key`) | Home | a key | a note about the creature under your crosshair; the host's game only |
| One wheel with Necromancer's undead (when both are installed) (`shared_wheel`) | on | on, off | off: Beastmaster's own wheel |

### Calling

| Setting | Default | Range | What it does |
|---|---|---|---|
| Mana to call a beast (% of max) (`call_mana_pct`) | 15 | 0 to 50 | 0: free |
| Seconds between calls (`call_cooldown_s`) | 10 | 0 to 60 |  |
| Rest after a beast falls (s) (`rest_s`) | 60 | 0 to 600 |  |
| A fallen beast comes back by itself after its rest (`back_after_rest`) | on | on, off | free, beside you, until you dismiss it; it keeps its active slot while it rests. Off: it waits at home after its rest |
| Beasts in the stable (besides the active ones) (`collection_max`) | 8 | 1 to 16 | before your world has a stable: the whole collection. Milestones add places |

### Following

| Setting | Default | Range | What it does |
|---|---|---|---|
| Beasts run back to you from (m) (`leash_m`) | 60 | 15 to 100 | after 3 seconds that far away; also how near you a friend may leave a shared beast without it waiting there |
| Beasts are put beside you from (m) (`leash_far_m`) | 120 | 30 to 300 |  |
| Beasts give up a chase at (m) (`chase_m`) | 45 | 10 to 100 | they turn from the fight and run back |
| A beast on Guard attacks enemies within (m) of its spot (`guard_m`) | 15 | 5 to 30 |  |
| A beast on Stay or Guard goes home when you are (m) away (`post_far_m`) | 100 | 40 to 200 | also when a shared beast that waits comes back to you |
| Beasts step aside while someone builds next to them (`make_room`) | on | on, off | off: they stay when you, or a player within 10 m, build |
| Beasts go out of your way (`out_of_way`) | on | on, off | also keeps them from lying down in a narrow way you came through |
| Beasts take fall damage (`fall_damage`) | off | on, off | off: a beast that jumps after you off a cliff lands unhurt |
| Beasts pass the time while you stand still (`idle`) | on | on, off | off: they keep following you while you stand still |
| They start when you stood still for (s) (`idle_s`) | 10 | 5 to 60 |  |
| Beasts can track (find animals to tame) (`track`) | on | on, off | off: no Track |

### Fighting

| Setting | Default | Range | What it does |
|---|---|---|---|
| Aggressive beasts attack enemies within (m) (`aggro_m`) | 25 | 5 to 40 |  |
| Beast health (% of their kind's) (`beast_health`) | 150 | 100 to 300 | on top of role, loyalty and talents; also for the beasts at home, at once |
| Beast damage (% of their kind's) (`beast_damage`) | 125 | 50 to 300 | the same for the damage they deal |
| Loyalty grows (x the normal pace) (`loyalty_pace`) | 1 | 0.25 to 4 | 2: half the kills for each loyalty |
| Beasts use their kind's ability (`abilities`) | on | on, off | off: none of it, and it is not shown |
| Beasts out together help each other (`tactics`) | on | on, off | off: no pack tactics, and they are not shown |
| You get your beasts' kills (XP and loot) (`xp_credit`) | on | on, off | when a beast leaves a foe at 25 % health or less, you land the killing blow; never on a boss or mini-boss |
| Beasts leave small critters (rats) alone unless one bites (`spare_critters`) | on | on, off | one that bites you or a beast is a foe for 30 seconds; Attack on one still works |
| Beasts hold back while you sneak (`sneak_quiet`) | on | on, off | off: they fight as their mode says while you sneak too |

### Taming

| Setting | Default | Range | What it does |
|---|---|---|---|
| Tame by defeat below (% health) (`tame_health_pct`) | 25 | 5 to 100 |  |
| Taming takes (s) (`tame_channel_s`) | 3 | 1 to 10 |  |
| Taming range (m) (`tame_range_m`) | 8 | 3 to 20 |  |
| Baits to tame by feeding (`feed_count`) | 3 | 1 to 10 | a legend takes twice as many |
| Feeding window (s) (`feed_window_s`) | 10 | 5 to 60 |  |
| Help with a player's first beast (`first_tame`) | on | on, off | until they have had one: a beaten beast near them cannot fall for 12 seconds, and the feeding window is three times as long |

### Stable

| Setting | Default | Range | What it does |
|---|---|---|---|
| Active slot 2 at level (0: never) (`slot2_level`) | 10 | 0 to 50 |  |
| Active slot 3 at level (0: never) (`slot3_level`) | 20 | 0 to 50 |  |
| Active slot 4 at level (0: never) (`slot4_level`) | 30 | 0 to 50 |  |
| Beasts at home live in a Large Stable (the beasts pack's) (`home_beasts`) | on | on, off | off: the Large Stable stays empty, like the Stable |
| Beasts at home find things for you (`home_finds`) | on | on, off | needs a Large Stable |
| Beasts at home defend the Large Stable (`home_guards`) | on | on, off | off: they go inside when one of them, or you near it, is hit |
| Beasts at home greet you and keep each other company (`home_scenes`) | on | on, off | off: they only stroll and rest |

### Beast care

| Setting | Default | Range | What it does |
|---|---|---|---|
| Beasts have a nature and quirks (`natures`) | on | on, off | off: they change nothing and are not shown; what a beast has is kept |
| Beasts can be happy (treats) (`happiness`) | on | on, off | off: no treats, and nothing of it is shown |
| Beasts can wear armour (`armour`) | on | on, off | off: armour does nothing and is not shown; what a beast wears is kept |
| Show beast armour (`armour_shows`) | on | on, off | off: every beast looks plain; its armour works as before |

### Training

| Setting | Default | Range | What it does |
|---|---|---|---|
| Training gives (loyalty points a game day) (`training_points`) | 3 | 0 to 12 | 0: it only trains for the look |
| Beasts a Training Grounds holds (`training_room`) | 2 | 1 to 4 | all players together |
| Trials at a Training Grounds (`trials`) | on | on, off | off: none begins, and one under way ends |
| A won trial gives (loyalty points a beast) (`trial_points`) | 3 | 0 to 10 | the Novice trial's; Veteran gives twice, Champion three times as much |

### Breeding

| Setting | Default | Range | What it does |
|---|---|---|---|
| Beasts can breed (at a Breeding Den) (`breeding`) | on | on, off | off: no new pairs; what has begun goes on |
| A young one is born after (game hours) (`breeding_hours`) | 24 | 1 to 96 |  |
| It is grown after (game hours) (`growing_hours`) | 48 | 1 to 192 |  |

### Milestones

| Setting | Default | Range | What it does |
|---|---|---|---|
| Milestones give rewards (`milestone_rewards`) | on | on, off | off: the goals stay in the Journal and give nothing |
| Places in the stable, from each of 4 milestones (`milestone_places`) | 1 | 0 to 2 |  |
| Longer happy time from a treat, from each of 4 milestones (minutes) (`milestone_treat_min`) | 10 | 0 to 30 |  |
| Shorter rest from pairing, from each of 2 milestones (game hours) (`milestone_rest_h`) | 12 | 0 to 24 |  |

### World

| Setting | Default | Range | What it does |
|---|---|---|---|
| Rare wild bears, aurochs and snakes (needs their content pack) (`wild_bears`) | on | on, off | needs the bear pack or the beasts pack |
| One of them comes about every (minutes) (`wild_bear_minutes`) | 30 | 5 to 120 |  |
| Beastmaster's animals in place of the game's wild ones (%; needs the wilds pack) (`wild_replace_pct`) | 15 | 0 to 50 | 0: none |
| Rare colour versions of them (%) (`wild_coat_pct`) | 4 | 0 to 20 | needs the wilds pack |
| Alphas among them (%): bigger, tougher, a good quirk (`wild_alpha_pct`) | 10 | 0 to 100 | needs the wilds pack; of the animals and colour versions above that are beasts |
| Legends among them (%): rare, named, won over with food (`wild_legend_pct`) | 3 | 0 to 100 | needs the wilds pack 1.4.0 or newer; 0: none |
| Rare colours are stronger (% health and damage) (`wild_coat_strength`) | 125 | 100 to 200 |  |

### Monsters

| Setting | Default | Range | What it does |
|---|---|---|---|
| Beasts draw monsters to them (`threat`) | on | on, off | off: monsters pick their targets as the game does |
| A monster keeps its target at least (s) (`threat_hold_s`) | 8 | 3 to 30 |  |
| A tank (boar, bear, aurochs) draws (% of the monsters) (`tank_share_pct`) | 50 | 0 to 90 | before Menace |
| Another beast draws (% of the monsters) (`damage_share_pct`) | 20 | 0 to 90 | before Menace |
| All your beasts draw at most (%) (`beasts_share_max_pct`) | 90 | 0 to 90 |  |
| Of a boss, your beasts draw at most (%) (`boss_share_max_pct`) | 35 | 0 to 90 |  |

### On screen

| Setting | Default | Range | What it does |
|---|---|---|---|
| Messages (`notes_at`) | `box` | box, top | `box`: over the beasts' line at the bottom left, wrapped, for 5 to 14 seconds; `top`: one line at the top of the screen for a few seconds |
| Tips for new players (`tips`) | on | on, off | three short notes, each told once to a player in a world, and one for the host about what is not installed |
| Tell how things stand at home when you come into the world (`welcome`) | on | on, off | one message about 10 seconds after you came; none when there is nothing to say. What happened to your beasts while you were away is told either way |
| Show effects for bleeding, poison and a beast's joy (`effects`) | on | on, off | the game's own effects: blood and poison at each hit of a wound, blood where a trial's animal is beaten, and a glow on a beast you tame, treat or pet for its point, and at a new loyalty |
| Markers over your beasts (and on the map) (`beast_markers`) | off | on, off | each player can choose: `/beastmaster markers` |
| Stables on the map (and nearby in the world) (`stable_markers`) | off | on, off | each player can choose: `/beastmaster stable_markers` |

### Server

| Setting | Default | Range | What it does |
|---|---|---|---|
| Beasts out per player, at most (0: no limit) (`player_beasts_max`) | 0 | 0 to 4 | on top of the active slots; a pack beast is not counted |
| Beasts out in the whole world, at most (0: no limit) (`server_beasts_max`) | 0 | 0 to 64 | all players together, pack beasts too |

### Baits

The item a beast is fed, by its debug name (`items meat` in the console finds them). The wilds pack's beasts have fixed baits.

| Setting | Default | Which is |
|---|---|---|
| Bait for wolves (`bait_wolf`) | `Food_T1_raw_bad_meat_LeanMeat` | Lean Meat |
| Bait for hounds (`bait_hound`) | `Food_T2_Dog_Bait` | Dog Bait |
| Bait for boars (`bait_boar`) | `Food_T1_raw_bad_meat_LeanMeat` | Lean Meat |
| Bait for sabretooths (`bait_sabretooth`) | `Food_T2_Cat_Bait` | Cat Bait |
| Bait for bears (`bait_bear`) | `Food_T1_raw_fruit_Red_Berries` | Red Berries |
| Bait for aurochs (`bait_aurochs`) | `Food_T1_Goat_Bait` | Goat Bait |
| Bait for snakes (`bait_snake`) | `Food_T1_raw_bad_meat_LeanMeat` | Lean Meat |
| Bait for crimson snakes (`bait_crimson_snake`) | `Food_T2_raw_bad_meat_Game` | Game meat |
| Bait for golden king snakes (`bait_golden_snake`) | `Food_T3_Turkey_Bait` | Turkey Bait |
| Bait for albino snakes (`bait_albino_snake`) | `Food_T5_Yak_Bait` | Yak Bait |
| Bait for rats (`bait_rat`) | `Food_T1_raw_fruit_Red_Berries` | Red Berries |
