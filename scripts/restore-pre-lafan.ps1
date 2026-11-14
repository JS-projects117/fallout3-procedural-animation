param([string]$GameDirectory='C:\Program Files (x86)\Steam\steamapps\common\Fallout 3 goty')
$ErrorActionPreference='Stop'
$repo=Split-Path $PSScriptRoot -Parent
$baseline=Join-Path $repo 'out\baselines\pre-lafan-movement'
$manifest=Get-Content -LiteralPath (Join-Path $baseline 'manifest.json') -Raw | ConvertFrom-Json
if(Get-Process Fallout3 -ErrorAction SilentlyContinue){throw 'Exit Fallout 3 before restoring its animation plugin.'}
$plugins=Join-Path $GameDirectory 'Data\FOSE\Plugins'
$runtime=Join-Path $plugins 'mesquida-runtime'
foreach($entry in $manifest.files){
 $source=Join-Path $baseline $entry.path
 if((Get-FileHash -LiteralPath $source).Hash -ne $entry.sha256){throw "Baseline integrity check failed: $($entry.path)"}
}
$backup=Join-Path $repo ('out\backups\before-pre-lafan-restore-'+(Get-Date -Format 'yyyyMMdd-HHmmss'))
New-Item -ItemType Directory -Path $backup | Out-Null
Copy-Item -LiteralPath (Join-Path $plugins 'FalloutMesquida.dll') -Destination $backup
Copy-Item -LiteralPath $runtime -Destination $backup -Recurse
$listener=Get-NetUDPEndpoint -LocalPort 5182 -ErrorAction SilentlyContinue
if($listener){
 $owner=Get-CimInstance Win32_Process -Filter "ProcessId=$($listener[0].OwningProcess)"
 if(!$owner.CommandLine.Contains((Join-Path $runtime 'game-bridge.mjs')) -and !$owner.CommandLine.Contains((Join-Path $runtime 'full-controller.exe'))){throw 'Unrelated process owns the helper port.'}
 Stop-Process -Id $owner.ProcessId
}
foreach($entry in $manifest.files){
 Copy-Item -LiteralPath (Join-Path $baseline $entry.path) -Destination (Join-Path $plugins $entry.path)
 if((Get-FileHash -LiteralPath (Join-Path $plugins $entry.path)).Hash -ne $entry.sha256){throw "Restore verification failed: $($entry.path)"}
}
Write-Output "Restored verified pre-LAFAN movement. Replaced installation backed up in $backup"
