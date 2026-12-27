# Prebuilt creature packs that go with a mod as an optional download of their own (Beastmaster's armour pack), for Kiln:
#   package_packs.ps1 -Name "Beastmaster Armour" -For Beastmaster -Packs <pack folder>[,<pack folder>...] -Version <x.y.z> [-Out build\package]
# Each pack is named by its own folder, with mod.json and src\mod.lua (never a folder of packs: it would ship every test
# pack in it). The zip <Name>-<version>.zip holds, in a top folder of the same name, mods\<pack>\..., the layout Kiln's
# launcher (Add mods) takes, and README.txt: what is in it, what it needs, how to add and remove it. -For: the mod the packs
# are for, which works without them. -Version: the release's, the packs keep their own numbers inside.
param(
    [Parameter(Mandatory = $true)][string]$Name,
    [Parameter(Mandatory = $true)][string]$For,
    [Parameter(Mandatory = $true)][string[]]$Packs,
    [Parameter(Mandatory = $true)][string]$Version,
    [string]$Out = ""
)
$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "package_checks.ps1")
$repo = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..")).Path
if (-not $Out) { $Out = Join-Path $repo "build\package" }
if ($Version -notmatch '^\d+\.\d+\.\d+$') { throw "-Version must be three numbers x.y.z (for example 1.0.0), not '$Version'" }

$found = @()
foreach ($pack in @($Packs | ForEach-Object { $_ -split "," })) {  # powershell -File passes a list as one string
    if (-not $pack) { continue }
    if (-not (Test-Path -LiteralPath $pack -PathType Container)) { throw "-Packs: there is no folder $pack" }
    $p = Get-Item -LiteralPath $pack
    if (-not (Test-Path -LiteralPath (Join-Path $p.FullName "mod.json"))) {
        throw "-Packs: $($p.FullName) has no mod.json (not a creature pack: name the pack's own folder)"
    }
    if (-not (Test-Path -LiteralPath (Join-Path $p.FullName "src\mod.lua"))) {
        throw "-Packs: $($p.Name) has no src\mod.lua (Kiln would not see it as a pack)"
    }
    $found += $p
}
if (-not $found) { throw "-Packs: no pack named" }

$kilnMin = "0.2.0-dev.33.38"  # as in package_mod.ps1
$file = (($Name -replace '[^A-Za-z0-9]+', '-').Trim('-')) + "-$Version"  # not $name: PowerShell takes it for $Name
$stage = Join-Path ([System.IO.Path]::GetTempPath()) ("emf_packs_" + [guid]::NewGuid().ToString("N"))
$root = Join-Path $stage $name
New-Item -ItemType Directory -Force -Path (Join-Path $root "mods") | Out-Null
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$zip = Join-Path $Out "$file.zip"
try {
    $entries = if ($found.Count -eq 1) { "One entry appears" } else { "$($found.Count) entries appear" }
    $lines = @("$Name $Version", "", "An optional addition to $For, a mod for Enshrouded. $For works without it.", "",
               "It needs $For, in the version of the same release or newer, and Kiln $kilnMin or newer (https://kiln.nexus).", "", "In this download:")
    foreach ($p in $found) {
        Copy-Item -LiteralPath $p.FullName -Destination (Join-Path $root "mods\$($p.Name)") -Recurse
        $m = Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $p.FullName "mod.json") | ConvertFrom-Json
        $title = if ($m.name) { $m.name } else { $p.Name }
        $ver = if ($m.version) { " $($m.version)" } else { "" }
        $lines += "- $title$ver (mods\$($p.Name))"
        if ($m.description) { $lines += "  $($m.description)" }
    }
    $lines += @("", "Install:",
                "- In the Kiln Launcher, on the Play page, press ""Add mods"" and pick this zip (do not unpack it), or drop it on",
                "  the launcher window. $entries. Leave $(if ($found.Count -eq 1) { 'it' } else { 'them' }) switched on beside $For and press Play.",
                "- On a server, the server and every player need it.",
                "Update: install the new version the same way.",
                "Remove: switch it off, or remove it, in the launcher. Your world keeps everything.", "",
                "Licence and credits:",
                "- The models and textures are by EMF contributors: the animals made with Meshy (meshy.ai), the rest our own. They",
                "  are licensed under CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/): you may share and adapt them, also",
                "  in your own mods, with the credit ""EMF contributors, made with Meshy"".",
                "- There are no game files in it: it reuses the skeletons and animations of your installed game.")
    Assert-PlayerFiles $root
    [System.IO.File]::WriteAllText((Join-Path $root "README.txt"), ($lines -join "`r`n") + "`r`n")
    if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip -Force }

    # '/' in entry names (see package.ps1): written one by one
    Add-Type -AssemblyName System.IO.Compression
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $stream = [System.IO.File]::Open($zip, [System.IO.FileMode]::CreateNew)
    $archive = New-Object System.IO.Compression.ZipArchive($stream, [System.IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($f in Get-ChildItem -LiteralPath $root -Recurse -File) {
            $entry = $file + "/" + $f.FullName.Substring($root.Length + 1).Replace("\", "/")
            [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, $f.FullName, $entry,
                [System.IO.Compression.CompressionLevel]::Optimal) | Out-Null
        }
    } finally {
        $archive.Dispose()
        $stream.Dispose()
    }
    $mb = [math]::Round((Get-Item -LiteralPath $zip).Length / 1MB, 1)
    "package_packs: $zip ($($found.Count) pack(s), $mb MB)"
} finally {
    Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue
}
