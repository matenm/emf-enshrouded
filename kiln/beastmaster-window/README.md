# Beastmaster Window

A small C# mod for Kiln that draws Beastmaster's Beasts window in the game's look. It only draws: Beastmaster (the Lua
mod in `mods/beastmaster`) sends it the window's contents and gets the clicks back, over Kiln's bridge between Lua and
C# mods (`emf.libraries`). Beastmaster works without it and then shows its plain window.

- `beastmaster-window:ui.show` v1 takes `{opening, model}` (no model: close) and answers `{ok}`.
- `beastmaster-window:ui.action` v1 tells `{opening, kind = "click" | "rename" | "closed", key, text}`.
- The model is `W:model` in `mods/beastmaster/beasts_window.lua`; the Lua end is `kiln_screen.lua`.

Build: put `Kiln.Api` and `Kiln.Sdk` (the .nupkg files of the Kiln release named in the .csproj) in `build\kiln-sdk`,
then `dotnet build -c Release` here. The mod is `bin\Release\net10.0` (`kiln.mod.json` and the DLL); it goes in
`<game>\kiln\mods\beastmaster-window`. `scripts\package_mod.ps1 -Mod beastmaster -Kiln <that folder>` puts it in
Beastmaster's download.

It uses Kiln's game-look kit, which Kiln marks experimental (KILNX033): rebuild it against a new Kiln when that kit
changes.
