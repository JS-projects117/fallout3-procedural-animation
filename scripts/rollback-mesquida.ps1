$ErrorActionPreference='Stop'
if(Get-Process Fallout3 -ErrorAction SilentlyContinue){throw 'Exit Fallout 3 before restoring the previous baseline.'}
$repo=Split-Path $PSScriptRoot -Parent
$manifest=Get-Content -LiteralPath (Join-Path $repo 'out\mesquida-baseline.json') -Raw | ConvertFrom-Json
$plugins=Join-Path $manifest.game 'Data\FOSE\Plugins'
$oldDll=Join-Path $manifest.backup 'FalloutProceduralAnimation.dll'
if((Get-FileHash -LiteralPath $oldDll).Hash -ne $manifest.oldDllHash){throw 'Previous DLL backup hash mismatch.'}
foreach($name in @('FalloutProceduralAnimation.dll','FalloutProceduralAnimation.ini','ZZ_FalloutPoseCapture.dll')){
    if(!(Test-Path -LiteralPath (Join-Path $manifest.backup $name))){throw "Missing backup: $name"}
}
$newDll=Join-Path $plugins 'FalloutMesquida.dll'
if(Test-Path -LiteralPath $newDll){Move-Item -LiteralPath $newDll -Destination ($newDll+'.disabled-'+(Get-Date -Format 'yyyyMMdd-HHmmss'))}
foreach($name in @('FalloutProceduralAnimation.dll','FalloutProceduralAnimation.ini','ZZ_FalloutPoseCapture.dll')){
    Copy-Item -LiteralPath (Join-Path $manifest.backup $name) -Destination (Join-Path $plugins $name)
}
Write-Output 'Previous combined-animation baseline restored. Launch with the normal FOSE launcher.'
