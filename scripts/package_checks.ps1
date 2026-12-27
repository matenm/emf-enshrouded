# Checks package_mod.ps1 and package_packs.ps1 share (dot-sourced).

# Throws when `$dir` (what the zip will hold) has a file no player needs, or one that names a folder of the PC it was made on.
# The message names the file, never the folder in it. A drive's path is looked for in texts only: in a picture's or a mesh's
# bytes three such letters turn up by chance; C:\Users\ is looked for in every file.
function Assert-PlayerFiles([string]$dir) {
    foreach ($f in Get-ChildItem -LiteralPath $dir -Recurse -File -Force) {
        $shown = $f.FullName.Substring($dir.Length).TrimStart("\")
        if ($f.Name -match '(?i)(\.(bak|orig|rej|log|tmp|pdb|py|pyc|blend\d?|glb|swp)|~)$|^\.') { throw "$shown is not a file for players: take it out of its folder" }
        $text = [System.Text.Encoding]::GetEncoding(28591).GetString([System.IO.File]::ReadAllBytes($f.FullName)).Replace("`0", "")
        $drive = $f.Extension -match '(?i)^\.(lua|json|md|txt|ini)$' -and $text -match '(?<![A-Za-z0-9])[A-Za-z]:[\\/]+[A-Za-z_]'
        if ($drive -or $text -match '(?i)[a-z]:[\\/]+Users[\\/]') { throw "$shown has a folder of this PC in it" }
    }
}
