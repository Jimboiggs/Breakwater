# Fetches CC0 photo-scanned textures through the public Poly Haven API. Powered by Poly Haven (polyhaven.com).
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$agent = 'Breakwater-Setup/1.0 (personal Unreal Engine project; one-time texture download)'
$target = Join-Path (Split-Path $PSScriptRoot -Parent) 'SourceArt\Scans'
New-Item -ItemType Directory -Force -Path $target | Out-Null

# Poly Haven asset -> texture set it replaces
$sets = [ordered]@{ 'concrete_floor_worn_001' = 'T_Concrete'; 'rusty_metal_04' = 'T_Rust' }
# how the file name ends on Poly Haven -> end of the file name here (arm = occlusion, roughness, metal)
$maps = [ordered]@{ '_(diff|diffuse|col)[^/]*_2k\.jpg$' = '_BC'; '_nor_dx_2k\.jpg$' = '_N'; '_arm_2k\.jpg$' = '_ORM' }

$whole = 0
foreach ($id in $sets.Keys) {
    $name = $sets[$id]
    $ready = @()
    try {
        $files = Invoke-RestMethod -Uri "https://api.polyhaven.com/files/$id" -UserAgent $agent
        $leaves = foreach ($map in $files.PSObject.Properties) {
            $res = $map.Value.PSObject.Properties['2k']
            if ($res) { $jpg = $res.Value.PSObject.Properties['jpg']; if ($jpg) { $jpg.Value } }
        }
        foreach ($end in $maps.Keys) {
            $leaf = $leaves | Where-Object { $_.url -match $end } | Select-Object -First 1
            if (-not $leaf) { throw "no file matching $end" }
            if (([Uri]$leaf.url).Scheme -ne 'https' -or ([Uri]$leaf.url).Host -notlike '*.polyhaven.org') { throw "unexpected download address $($leaf.url)" }
            $part = Join-Path $target ($name + $maps[$end] + '.part')
            Invoke-WebRequest -Uri $leaf.url -UserAgent $agent -OutFile $part -UseBasicParsing
            if ((Get-FileHash $part -Algorithm MD5).Hash -ne $leaf.md5) { throw "$($leaf.url) arrived damaged" }
            $ready += $part
        }
        # only swap a set in when all three of its maps arrived
        foreach ($part in $ready) { Move-Item -Force $part ($part -replace '\.part$', '.jpg') }
        Write-Host "OK      $id"
        $whole++
    }
    catch {
        Write-Host "SKIPPED $id : $($_.Exception.Message)"
        Get-ChildItem $target -Filter "$name*.part" -ErrorAction SilentlyContinue | Remove-Item -Force
    }
}
Write-Host ""
if ($whole -eq $sets.Count) { Write-Host "Done. Now run 2_BuildContent.bat." }
else { Write-Host "$whole of $($sets.Count) sets downloaded. The bundled textures are used for the rest, so you can carry on." }
