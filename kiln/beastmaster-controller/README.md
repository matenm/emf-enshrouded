# Beastmaster Controller

Controller buttons for Beastmaster, as a mod of data only for Kiln (no code, nothing to build). A Lua mod's key setting
takes one keyboard key; Kiln's own key bindings take controller buttons, and a mod of data can declare them. Each one here
runs a `/beastmaster` word as the player who pressed it, on the server they play on (Kiln's `commandTarget: "server"`, Kiln
1.0; the server needs Kiln too):

| Binding | Button at the start | Word |
|---|---|---|
| Orders page | LB + Back | `/beastmaster orders` |
| Whistle | none | `/beastmaster whistle` |
| Ride, or get off | none | `/beastmaster ride` |

The player changes them in Kiln's menu: Keys, the group of this mod, the Controller column. It is for the player's own game;
Beastmaster works without it. `scripts\package_mod.ps1 -Mod beastmaster -Kiln <this folder>` puts it in Beastmaster's download;
by hand, `kiln.mod.json` and `blocks` go in `<game>\kiln\mods\beastmaster-controller`.
