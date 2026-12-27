# One Lua mod as a download of its own (Beastmaster's own Nexus page), with the prebuilt creature packs it uses:
#   package_mod.ps1 -Mod <id> [-Packs <pack folder>[,<pack folder>...]] [-Kiln <built mod folder>[,...]] [-Out build\package]
# The zip <Name>-<version>.zip (the mod.json's name and version) holds, in a top folder of the same name, emf\mods\<id>\
# (the mod's folder from mods\<id>\), mods\<pack>\ for each pack (named one by one, each with mod.json and
# src\mod.lua, as in package_packs.ps1) and README.txt: what is in it, what it needs and how to install it with Kiln.
# -Kiln: a built C# mod for Kiln that goes with it (the folder with its kiln.mod.json and DLL, as dotnet build leaves it
# in bin\Release\net10.0): kiln\mods\<its id>\ in the zip, without the .pdb.
# Kiln's launcher (Add mods) imports that layout as one entry per part; so did EMF.exe's "Install a downloaded file".
# A C++ mod is refused: its DLL is built with EMF and ships in EMF's own zips.
param(
    [Parameter(Mandatory = $true)][string]$Mod,
    [string[]]$Packs = @(),
    [string[]]$Kiln = @(),
    [string]$Out = ""
)
$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "package_checks.ps1")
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
$kilnMin = "0.2.0-dev.33.38"  # the Kiln the README asks for: kiln.nexus's "Install with Kiln" and Kiln's own Lua host (EMF's 1.43.0)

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

$kilnMods = @()
foreach ($k in @($Kiln | ForEach-Object { $_ -split "," })) {
    if (-not $k) { continue }
    $km = Join-Path $k "kiln.mod.json"
    if (-not (Test-Path -LiteralPath $km -PathType Leaf)) { throw "-Kiln: $k has no kiln.mod.json (name the built mod's folder)" }
    $kj = Get-Content -Raw -Encoding UTF8 -LiteralPath $km | ConvertFrom-Json
    if ("$($kj.id)" -notmatch '^[a-z0-9][a-z0-9._-]{0,63}$') { throw "-Kiln: $km has no usable id" }
    foreach ($f in Get-ChildItem -LiteralPath $k -Recurse -File | Where-Object { $_.Extension -ne ".pdb" }) {
        $text = [System.Text.Encoding]::GetEncoding(28591).GetString([System.IO.File]::ReadAllBytes($f.FullName)).Replace("`0", "")
        if ($text -match '(?i)[a-z]:[\\/]+Users[\\/]') {
            throw "-Kiln: $($f.Name) has the path of a user's folder in it (build it with PathMap set, or without its .pdb path)"
        }
    }
    $kilnMods += [pscustomobject]@{ Dir = (Get-Item -LiteralPath $k).FullName; Id = "$($kj.id)"; Name = "$($kj.name)"; Version = "$($kj.version)"; About = "$($kj.description)".Trim().TrimEnd(".") }
}

$name = (($title -replace '[^A-Za-z0-9]+', '-').Trim('-')) + "-$version"
$stage = Join-Path ([System.IO.Path]::GetTempPath()) ("emf_mod_" + [guid]::NewGuid().ToString("N"))
$root = Join-Path $stage $name
New-Item -ItemType Directory -Force -Path (Join-Path $root "emf\mods") | Out-Null
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$zip = Join-Path $Out "$name.zip"
try {
    Copy-Item -LiteralPath $modDir -Destination (Join-Path $root "emf\mods\$Mod") -Recurse
    $lines = @("$title $version", "", "A mod for Enshrouded that runs on Kiln (https://kiln.nexus). What it does: emf\mods\$Mod\README.md.", "",
               "It needs Kiln $kilnMin or newer. Kiln runs it itself, with the Lua host it needs built in: you do not need EMF")
    $needs = @()
    if ($m.depends) {
        foreach ($d in $m.depends.PSObject.Properties) {
            if ($d.Name -ne "lua") { $needs += "$($d.Name) $($d.Value)" }  # lua: the host Kiln bundles
        }
    }
    if ($needs) { $lines[-1] += ". It also needs these mods: " + ($needs -join ", ") + "." } else { $lines[-1] += "." }
    $lines += @("", "In this download:", "- $title $version (emf\mods\$Mod)")
    foreach ($p in $found) {
        New-Item -ItemType Directory -Force -Path (Join-Path $root "mods") | Out-Null
        Copy-Item -LiteralPath $p.FullName -Destination (Join-Path $root "mods\$($p.Name)") -Recurse
        $pm = Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $p.FullName "mod.json") | ConvertFrom-Json
        $pt = if ($pm.name) { $pm.name } else { $p.Name }
        $pv = if ($pm.version) { " $($pm.version)" } else { "" }
        $lines += "- $pt$pv (mods\$($p.Name)): a creature pack, which Kiln applies when the game starts"
    }
    foreach ($k in $kilnMods) {
        $dest = Join-Path $root "kiln\mods\$($k.Id)"
        New-Item -ItemType Directory -Force -Path $dest | Out-Null
        Get-ChildItem -LiteralPath $k.Dir | Copy-Item -Destination $dest -Recurse  # its folders too (blocks\ of a mod of data)
        Get-ChildItem -LiteralPath $dest -Recurse -File | Where-Object { $_.Extension -eq ".pdb" } | Remove-Item -Force
        $about = if ($k.About) { $k.About } else { "a mod for Kiln that goes with it" }
        $lines += "- $($k.Name) $($k.Version) (kiln\mods\$($k.Id)): $about. $title works without it"
    }
    $parts = if ($found.Count -eq 1) { "$title and its creature pack" } elseif ($found) { "$title and its $($found.Count) creature packs" } else { $title }
    if ($kilnMods) { $parts += ", and " + (@($kilnMods | ForEach-Object { $_.Name }) -join ", ") }
    $shown = if ($found -or $kilnMods) { "$($found.Count + $kilnMods.Count + 1) entries appear: $parts." } else { "$title appears as one entry." }
    $lines += @("", "Install with Kiln:",
                "- From kiln.nexus: press ""Install with Kiln"" on $title's page. The Kiln Launcher opens and adds $parts.",
                "- From this zip: in the Kiln Launcher, on the Play page, press ""Add mods"" and pick the zip (do not unpack",
                "  it), or drop the zip on the launcher window. $shown",
                "Leave $(if ($found -or $kilnMods) { 'them' } else { 'it' }) switched on and press Play.")
    if ($found) { $lines += "Every player in a world that uses these creatures needs the same packs: the simplest way is that everyone installs the same version." }
    $lines += @("", "Settings: Kiln's menu in the game (Settings, $title) or the launcher.",
                "Update: install the new version the same way.",
                "Uninstall: switch the entries off, or remove them, in the launcher.",
                "Coming from EMF: install $title with Kiln as above. What you made with it is in your world save and stays, and",
                "Kiln takes $title's settings from EMF's at its first start.", "",
                "Licence and credits:",
                "- $title is by $by, under the MIT licence (LICENSE.txt), as EMF itself.")
    if ($found) {
        $lines += @("- The creature models and textures in the packs are by EMF contributors: most made with Meshy",
                    "  (meshy.ai), the others our own. They are licensed under CC BY 4.0",
                    "  (https://creativecommons.org/licenses/by/4.0/): you may share and adapt them, also in your own mods, with the credit ""EMF contributors, made with Meshy"".",
                    "- The packs contain no game files: they reuse the skeletons and animations of your installed game.")
    }
    Assert-PlayerFiles $root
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
