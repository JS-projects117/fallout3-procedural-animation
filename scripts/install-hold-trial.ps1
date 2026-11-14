param([string]$GameDirectory='C:\Program Files (x86)\Steam\steamapps\common\Fallout 3 goty',[switch]$Learned)
$ErrorActionPreference='Stop'
if(Get-Process Fallout3 -ErrorAction SilentlyContinue){throw 'Close Fallout 3 before changing the controller.'}
$project=Split-Path $PSScriptRoot
$baseline=Join-Path $project 'out\baselines\accepted-learned-walk'
$manifest=Get-Content (Join-Path $baseline 'manifest.json') -Raw | ConvertFrom-Json
foreach($file in $manifest.files){if((Get-FileHash -LiteralPath (Join-Path $baseline $file.path) -Algorithm SHA256).Hash -ne $file.sha256){throw "Baseline backup verification failed: $($file.path)"}}
$runtime=Join-Path $GameDirectory 'Data\FOSE\Plugins\mesquida-runtime'
$trial=Join-Path $project 'out\distributable-trials\hold'
if($Learned){
    $validation=Get-Content (Join-Path $trial 'resources\model-validation.json') -Raw | ConvertFrom-Json
    if(!$validation.passed){throw 'HOLD learned controller has not passed validation.'}
    foreach($entry in $validation.hashes.PSObject.Properties){
        if((Get-FileHash -LiteralPath (Join-Path $trial "resources\$($entry.Name)") -Algorithm SHA256).Hash.ToLowerInvariant() -ne $entry.Value){throw "Validated HOLD artifact changed: $($entry.Name)"}
    }
    if((Get-FileHash -LiteralPath (Join-Path $trial 'build\Release\hold-controller.exe') -Algorithm SHA256).Hash.ToLowerInvariant() -ne $validation.runtime_sha256){throw 'Validated HOLD executable changed.'}
    if((Get-FileHash -LiteralPath (Join-Path $project 'build\win32\Release\FalloutMesquida.dll') -Algorithm SHA256).Hash.ToLowerInvariant() -ne $validation.bridge_sha256){throw 'Validated Fallout bridge changed.'}
}
$listener=Get-NetUDPEndpoint -LocalPort 5182 -ErrorAction SilentlyContinue
if($listener){
    $owner=Get-CimInstance Win32_Process -Filter "ProcessId=$($listener[0].OwningProcess)"
    $allowed=@((Join-Path $runtime 'full-controller.exe'),(Join-Path $runtime '100style\style-controller.exe'),(Join-Path $runtime 'hold\hold-controller.exe'))
    if($owner.ExecutablePath -notin $allowed){throw 'An unrelated process owns the controller port.'}
    Stop-Process -Id $owner.ProcessId
}
$destination=Join-Path $runtime 'hold'
New-Item -ItemType Directory -Force (Join-Path $destination 'resources') | Out-Null
Copy-Item -LiteralPath (Join-Path $trial 'build\Release\hold-controller.exe') -Destination $destination
Copy-Item -LiteralPath (Join-Path $trial 'resources\database.bin') -Destination (Join-Path $destination 'resources\database.bin')
Copy-Item -LiteralPath (Join-Path $trial 'resources\provenance.json') -Destination $destination
if($Learned){foreach($name in @('decompressor.bin','stepper.bin','projector.bin','model-validation.json','training-inputs.json','projector-augmentation.json','decompressor.complete.json','stepper.complete.json','projector.complete.json')){Copy-Item -LiteralPath (Join-Path $trial "resources\$name") -Destination (Join-Path $destination 'resources')}}
Copy-Item -LiteralPath (Join-Path $project 'build\win32\Release\FalloutMesquida.dll') -Destination (Join-Path $GameDirectory 'Data\FOSE\Plugins\FalloutMesquida.dll')
Copy-Item -LiteralPath (Join-Path $runtime 'MOTION-MATCHING-LICENSE.txt') -Destination $destination
Copy-Item -LiteralPath (Join-Path $project 'out\distributable-trials\recording-candidates\hold\LICENSE') -Destination (Join-Path $destination 'HOLD-LICENSE.txt')
@'
HOLD motion data: RAI Institute / Boston Dynamics. CC BY 4.0.
Source: https://github.com/rai-opensource/hold
License: https://creativecommons.org/licenses/by/4.0/
Changes: resampled original human recordings, remapped hierarchy/axes, mirrored,
derived trajectory, velocity and contacts; learned weights trained on these adaptations.
Controller: Daniel Holden / orangeduck Motion-Matching, MIT; see accompanying license.
See provenance.json for exact source files and hashes. No LAFAN recordings or weights.
'@ | Set-Content (Join-Path $destination 'HOLD-NOTICE.txt') -Encoding UTF8
$settings=Join-Path $runtime 'preferred-settings.json'
$config=Get-Content $settings -Raw | ConvertFrom-Json
$config.motionModel=if($Learned){'hold-learned-motion-matching'}else{'hold-motion-matching'}
$config | ConvertTo-Json -Depth 20 | Set-Content $settings -Encoding UTF8
Write-Output "Installed $($config.motionModel); accepted controller backup remains intact."
