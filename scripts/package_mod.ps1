# One Lua mod as a download of its own (Beastmaster's own Nexus page), with the prebuilt creature packs it uses:
#   package_mod.ps1 -Mod <id> [-Packs <pack folder>[,<pack folder>...]] [-Out build\package]
# The zip <Name>-<version>.zip (the mod.json's name and version) holds, in a top folder of the same name, emf\mods\<id>\
# (the mod's folder from mods\<id>\), mods\<pack>\ for each pack (named one by one, each with mod.json and
# src\mod.lua, as in package_packs.ps1) and README.txt: what is in it, what it needs and how to install it. That is
# the layout EMF.exe's "Install a downloaded file" installs part by part, each as an install of its own.
# A C++ mod is refused: its DLL is built with EMF and ships in EMF's own zips.
param(
    [Parameter(Mandatory = $true)][string]$Mod,
    [string[]]$Packs = @(),
    [string]$Out = ""
)
$ErrorActionPreference = "Stop"
$repo = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..")).Path
if (-not $Out) { $Out = Join-Path $repo "build\package" }

if ($Mod -notmatch '^[a-z0-9_]+$') { throw "-Mod: '$Mod' is not a mod id (lower-case letters, digits and _)" }
$modDir = Join-Path $repo "mods\$Mod"
$manifest = Join-Path $modDir "mod.json"
if (-not (Test-Path -LiteralPath $manifest -PathType Leaf)) { throw "-Mod: there is no mod $Mod (mods\$Mod\mod.json)" }
$m = Get-Content -Raw -Encoding UTF8 -LiteralPath $manifest | ConvertFrom-Json
if (-not $m.main -or "$($m.main)" -notmatch '\.lua$') {
    throw "-Mod: $Mod is not a Lua mod (no ""main"" .lua file in its mod.json); a C++ mod's DLL ships in EMF's own zips"
}
$version = "$($m.version)"
if ($version -notmatch '^\d+\.\d+\.\d+$') { throw "-Mod: $Mod's version must be three numbers x.y.z, not '$version'" }
$title = if ($m.name) { "$($m.name)" } else { $Mod }
$by = (@($m.authors) | Where-Object { $_ }) -join ", "
if (-not $by) { $by = "EMF contributors" }
$emfVersion = "$(Get-Content -LiteralPath (Join-Path $repo "VERSION") -TotalCount 1)".Trim()

$found = @()
foreach ($pack in @($Packs | ForEach-Object { $_ -split "," })) {  # powershell -File passes a list as one string
    if (-not $pack) { continue }
    if (-not (Test-Path -LiteralPath $pack -PathType Container)) { throw "-Packs: there is no folder $pack" }
    $p = Get-Item -LiteralPath $pack
    if (-not (Test-Path -LiteralPath (Join-Path $p.FullName "mod.json"))) {
        throw "-Packs: $($p.FullName) has no mod.json (not an EML content pack: name the pack's own folder)"
    }
    if (-not (Test-Path -LiteralPath (Join-Path $p.FullName "src\mod.lua"))) {
        throw "-Packs: $($p.Name) has no src\mod.lua (EML and EMF.exe would not see it as a pack)"
    }
    $found += $p
}

$name = (($title -replace '[^A-Za-z0-9]+', '-').Trim('-')) + "-$version"
$stage = Join-Path ([System.IO.Path]::GetTempPath()) ("emf_mod_" + [guid]::NewGuid().ToString("N"))
$root = Join-Path $stage $name
New-Item -ItemType Directory -Force -Path (Join-Path $root "emf\mods") | Out-Null
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$zip = Join-Path $Out "$name.zip"
try {
    Copy-Item -LiteralPath $modDir -Destination (Join-Path $root "emf\mods\$Mod") -Recurse
    $lines = @("$title $version", "", "An EMF mod (Enshrouded Modding Framework). What it does: emf\mods\$Mod\README.md.", "",
               "It needs EMF in the game folder (it was made with EMF $emfVersion)")
    $needs = @()
    if ($m.depends) {
        foreach ($d in $m.depends.PSObject.Properties) {
            $needs += if ($d.Name -eq "lua") { "lua $($d.Value) (EMF's Lua mod, in EMF's own download)" } else { "$($d.Name) $($d.Value)" }
        }
    }
    if ($needs) { $lines[-1] += ", and these EMF mods: " + ($needs -join ", ") + "." } else { $lines[-1] += "." }
    $lines += @("", "In this download:", "- $title $version (emf\mods\$Mod)")
    foreach ($p in $found) {
        New-Item -ItemType Directory -Force -Path (Join-Path $root "mods") | Out-Null
        Copy-Item -LiteralPath $p.FullName -Destination (Join-Path $root "mods\$($p.Name)") -Recurse
        $pm = Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $p.FullName "mod.json") | ConvertFrom-Json
        $pt = if ($pm.name) { $pm.name } else { $p.Name }
        $pv = if ($pm.version) { " $($pm.version)" } else { "" }
        $lines += "- $pt$pv (mods\$($p.Name)): an EML content pack, which EMF builds at the game's start (EML or ShroudForge too)"
    }
    $lines += @("", "Install:",
                "- With EMF.exe: Mods tab, ""Install a downloaded file"", pick this zip. $title goes to emf\mods\$Mod next to the game")
    if ($found) { $lines += "  and each creature pack to the mods folder next to the game; each one is an install of its own." }
    $lines += @("  Then switch $title on (EMF.exe's Mods tab or the in-game Mods list) if it is off.",
                "- By hand: copy emf\mods\$Mod into the emf\mods folder next to enshrouded.exe. On Linux or a Steam Deck this",
                "  is the way.")
    if ($found) {
        $lines += @("  Copy the folders inside mods\ into the mods folder next to enshrouded.exe (not into emf\mods), and start",
                    "  the game: EMF builds them.",
                    "Every player in a world that uses these creatures needs the same packs.")
    }
    $lines += @("", "Uninstall: Uninstall in EMF.exe's Mods tab, or delete the folders.", "",
                "Licence and credits:",
                "- $title is by $by, under the MIT licence (LICENSE.txt), as EMF itself.")
    if ($found) {
        $lines += @("- The creature models and textures in the packs are by EMF contributors, made with Meshy (meshy.ai),",
                    "  and are licensed under CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/): you may share and adapt",
                    "  them, also in your own mods, with the credit ""EMF contributors, made with Meshy"".",
                    "- The packs contain no game files: they reuse the skeletons and animations of your installed game.")
    }
    [System.IO.File]::WriteAllText((Join-Path $root "README.txt"), ($lines -join "`r`n") + "`r`n")
    Copy-Item -LiteralPath (Join-Path $repo "LICENSE") -Destination (Join-Path $root "LICENSE.txt")  # MIT: its notice goes with every copy
    if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip -Force }

    # '/' in entry names (see package.ps1): written one by one
    Add-Type -AssemblyName System.IO.Compression
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $stream = [System.IO.File]::Open($zip, [System.IO.FileMode]::CreateNew)
    $archive = New-Object System.IO.Compression.ZipArchive($stream, [System.IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($f in Get-ChildItem -LiteralPath $root -Recurse -File) {
            $entry = $name + "/" + $f.FullName.Substring($root.Length + 1).Replace("\", "/")
            [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, $f.FullName, $entry,
                [System.IO.Compression.CompressionLevel]::Optimal) | Out-Null
        }
    } finally {
        $archive.Dispose()
        $stream.Dispose()
    }
    $mb = [math]::Round((Get-Item -LiteralPath $zip).Length / 1MB, 1)
    "package_mod: $zip ($title $version, $($found.Count) pack(s), $mb MB)"
} finally {
    Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue
}
