param([string]$GameDirectory='C:\Program Files (x86)\Steam\steamapps\common\Fallout 3 goty')
$ErrorActionPreference='Stop'
if(Get-Process Fallout3 -ErrorAction SilentlyContinue){throw 'Exit Fallout 3 before restoring the checkpoint.'}
$repo=Split-Path $PSScriptRoot -Parent
$backup=(Get-Content -LiteralPath (Join-Path $repo 'out\weapon-research\pre-sprint-camera-backup.txt') -Raw).Trim()
$baselineRoot=[IO.Path]::GetFullPath((Join-Path $repo 'out\baselines'))+'\'
$resolved=[IO.Path]::GetFullPath($backup)
if(!$resolved.StartsWith($baselineRoot,[StringComparison]::OrdinalIgnoreCase)){throw 'Backup is outside the baseline directory.'}
$plugins=Join-Path $GameDirectory 'Data\FOSE\Plugins'
foreach($file in @('FalloutMesquida.dll','FalloutMesquidaMotion.ini')){
 Copy-Item -LiteralPath (Join-Path $resolved ('Plugins\'+$file)) -Destination (Join-Path $plugins $file)
}
Copy-Item -LiteralPath (Join-Path $resolved 'current-playtest.json') -Destination (Join-Path $repo 'out\weapon-research\current-playtest.json')
Write-Output 'Restored the pre-sprint DLL and camera/movement configuration. Saves and other plugins unchanged.'
