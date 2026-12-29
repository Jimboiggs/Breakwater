# Puts the packaged game, its credits and its terms into one zip to give to people. Optional_MakeExe.bat runs this at the end.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem

$root = Split-Path $PSScriptRoot -Parent
$game = Join-Path $root 'Packaged\Windows'
if (-not (Test-Path -LiteralPath (Join-Path $game 'Breakwater.exe'))) { Write-Host 'There is no packaged game to zip.'; exit 1 }

$line = Select-String -LiteralPath (Join-Path $root 'Config\DefaultGame.ini') -Pattern '^ProjectVersion=(\S+)' | Select-Object -First 1
if (-not $line) { Write-Host 'Config\DefaultGame.ini has no ProjectVersion.'; exit 1 }
$name = 'Breakwater-' + $line.Matches[0].Groups[1].Value

# These go beside the game as well, so handing somebody the folder is as good as the zip.
Copy-Item -LiteralPath (Join-Path $root 'Docs\TERMS.txt') -Destination (Join-Path $game 'Terms.txt') -Force
Copy-Item -LiteralPath (Join-Path $root 'CREDITS.md') -Destination (Join-Path $game 'Credits.md') -Force
$licences = Join-Path $game 'Licences'
New-Item -ItemType Directory -Force -Path $licences | Out-Null
Get-ChildItem -LiteralPath (Join-Path $root 'Licences') -File | Copy-Item -Destination $licences -Force

# Everything but the packager's own lists and the files that only help find crashes.
$files = @(Get-ChildItem -LiteralPath $game -Recurse -File | Where-Object { $_.Extension -ne '.pdb' -and $_.Name -notlike 'Manifest_*.txt' })
$zip = Join-Path $root ('Packaged\' + $name + '.zip')
$part = $zip + '.part'
$start = (Get-Item -LiteralPath $game).FullName.Length + 1
Write-Host "Zipping $($files.Count) files into Packaged\$name.zip. This can take a few minutes."
try {
    if (Test-Path -LiteralPath $part) { Remove-Item -LiteralPath $part -Force }
    $archive = [IO.Compression.ZipFile]::Open($part, [IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($file in $files) {
            $inside = $name + '/' + $file.FullName.Substring($start).Replace('\', '/')
            [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, $file.FullName, $inside, [IO.Compression.CompressionLevel]::Fastest) | Out-Null
        }
    }
    finally { $archive.Dispose() }
    Move-Item -LiteralPath $part -Destination $zip -Force
}
catch {
    Write-Host "The zip could not be made: $($_.Exception.Message)"
    if (Test-Path -LiteralPath $part) { Remove-Item -LiteralPath $part -Force -ErrorAction SilentlyContinue }
    exit 1
}

$size = (Get-Item -LiteralPath $zip).Length
Write-Host ('Done: Packaged\{0}.zip, {1:N2} GiB' -f $name, ($size / 1GB))
if ($size -ge 2GB) { Write-Host 'That is over the 2 GiB GitHub allows for one file in a release. Split it with 7-Zip (Add to archive > Split to volumes > 1900M) before uploading.' }
exit 0
