# Beastmaster Rides

A small C# mod for Kiln that lets players ride their Beastmaster beasts. Beastmaster (the Lua mod) decides who may ride
which beast and where the saddle sits (`mods/beastmaster/riding.lua`); this mod holds the rider with Kiln's ride seat,
has them sit and move with its chest, and steers the beast like a horse: forward and back, left and right to turn, Sprint
to gallop. Jump makes it attack (the attack is the one Beastmaster names). Hold Sneak for a second to get off.

A player who joins needs it too, in the same version. Without it Beastmaster works as before, and nobody rides.

Build: put `Kiln.Api` and `Kiln.Sdk` (the `.nupkg` files of a Kiln release) in `build\kiln-sdk`, then
`dotnet build -c Release`. `BeastmasterRides.dll` and `kiln.mod.json` from `bin\Release\net10.0` go in
`<game>\kiln\mods\beastmaster-rides`.
