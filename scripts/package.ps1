param([string]$Version='0.8.2-alpha',[switch]$StageOnly)
$ErrorActionPreference='Stop'
if($Version -notmatch '^[0-9A-Za-z.-]+$'){throw 'Invalid version'}
$repo=Split-Path $PSScriptRoot -Parent
$stage=Join-Path $repo ('out\release-stage-'+[guid]::NewGuid().ToString('N'))
$plugins=Join-Path $stage 'Data\FOSE\Plugins'
New-Item -ItemType Directory -Path $plugins -Force | Out-Null
Copy-Item -LiteralPath (Join-Path $repo 'out\package\Data\FOSE\Plugins\FalloutProceduralAnimation.dll') -Destination $plugins
Copy-Item -LiteralPath (Join-Path $repo 'config\FalloutProceduralAnimation.ini') -Destination $plugins
$documentation=Join-Path $stage 'docs'
New-Item -ItemType Directory -Path $documentation -Force | Out-Null
foreach($document in @('whole-body-test.md','locomotion-v04.md','animation-timing-v05.md','procedural-v06.md','world-ground-query.md','validation-v06.md','adaptive-gait-v07.md','continuous-gait-v08.md')) {
    Copy-Item -LiteralPath (Join-Path (Join-Path $repo 'docs') $document) -Destination $documentation
}
@'
# Fallout 3 Procedural Animation

Experimental 0.8 continuous procedural gait preview; visual acceptance remains under test.

Requires Fallout 3 GOTY runtime 1.7.0.3 and an installed, working FOSE 1.2 beta 2.
Copy this package's Data directory into the game directory, or install through a
mod manager preserving Data/FOSE/Plugins. Launch through FOSE. No ESP activation,
new save or animation asset installation is required.

Read [installation, controls, testing and removal](docs/whole-body-test.md) before
testing. F8 toggles the movement/body passes; F9 disables procedural legs for diagnosis. F6 is a separate calf diagnostic.

- [Current procedural gait implementation and limitations](docs/continuous-gait-v08.md)

- [Current implementation and limitations](docs/procedural-v06.md)
- [Terrain query verification](docs/world-ground-query.md)
- [Earlier locomotion research](docs/locomotion-v04.md)
- [Earlier animation timing research](docs/animation-timing-v05.md)

Game binaries, FOSE, third-party research sources and saves are not included.
SHA256SUMS.txt lists hashes for the packaged files.
'@ | Set-Content -LiteralPath (Join-Path $stage 'README.md') -Encoding UTF8
$manifest=Get-ChildItem -LiteralPath $stage -File -Recurse | Sort-Object FullName | ForEach-Object {
    $relative=$_.FullName.Substring($stage.Length+1).Replace('\','/')
    '{0}  {1}' -f (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash,$relative
}
[IO.File]::WriteAllLines((Join-Path $stage 'SHA256SUMS.txt'),$manifest)
if($StageOnly){Write-Output $stage;return}
$archive=Join-Path $repo "out\FalloutProceduralAnimation-$Version.zip"
Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $archive -Force
Get-FileHash -LiteralPath $archive -Algorithm SHA256
