param([string]$GameDirectory='C:\Program Files (x86)\Steam\steamapps\common\Fallout 3 goty')
$ErrorActionPreference='Stop'
if(Get-Process Fallout3 -ErrorAction SilentlyContinue){throw 'Close Fallout 3 before changing the controller.'}
$project=Split-Path $PSScriptRoot
$baseline=Join-Path $project 'out\baselines\accepted-learned-walk'
$manifest=Get-Content (Join-Path $baseline 'manifest.json') -Raw | ConvertFrom-Json
foreach($file in $manifest.files){if((Get-FileHash -LiteralPath (Join-Path $baseline $file.path) -Algorithm SHA256).Hash -ne $file.sha256){throw "Baseline backup verification failed: $($file.path)"}}
$runtime=Join-Path $GameDirectory 'Data\FOSE\Plugins\mesquida-runtime'
$listener=Get-NetUDPEndpoint -LocalPort 5182 -ErrorAction SilentlyContinue
if($listener){
 $owner=Get-CimInstance Win32_Process -Filter "ProcessId=$($listener[0].OwningProcess)"
 $allowed=@((Join-Path $runtime 'full-controller.exe'),(Join-Path $runtime '100style\style-controller.exe'))
 if($owner.ExecutablePath -notin $allowed){throw 'An unrelated process owns the controller port.'}
 Stop-Process -Id $owner.ProcessId
}
$trial=Join-Path $project 'out\distributable-trials\100style'
$destination=Join-Path $runtime '100style'
New-Item -ItemType Directory -Force (Join-Path $destination 'resources') | Out-Null
Copy-Item -LiteralPath (Join-Path $trial 'build\Release\style-review.exe') -Destination (Join-Path $destination 'style-controller.exe')
Copy-Item -LiteralPath (Join-Path $trial 'resources\database.bin') -Destination (Join-Path $destination 'resources\database.bin')
Copy-Item -LiteralPath (Join-Path $trial 'resources\provenance.json') -Destination $destination
Copy-Item -LiteralPath (Join-Path $project 'build\win32\Release\FalloutMesquida.dll') -Destination (Join-Path $GameDirectory 'Data\FOSE\Plugins\FalloutMesquida.dll')
Copy-Item -LiteralPath (Join-Path $runtime 'MOTION-MATCHING-LICENSE.txt') -Destination $destination
@'
100STYLE Neutral motion data by Ian Mason. CC BY 4.0.
Source: https://www.ianxmason.com/100style/
License: https://creativecommons.org/licenses/by/4.0/
Changes: trimmed recordings, converted units, mapped hierarchy, derived root trajectory,
velocities and contacts. Adapted knee pole and toe direction for this skeleton.
Controller: Daniel Holden / orangeduck Motion-Matching, MIT; see accompanying license.
This trial uses database search, without LAFAN data or pretrained neural weights.
'@ | Set-Content (Join-Path $destination '100STYLE-NOTICE.txt') -Encoding UTF8
$settings=Join-Path $runtime 'preferred-settings.json'
$config=Get-Content $settings -Raw | ConvertFrom-Json
$config.motionModel='100style-motion-matching'
$config | ConvertTo-Json -Depth 20 | Set-Content $settings -Encoding UTF8
Write-Output '100STYLE trial installed separately. Accepted controller and its database remain intact.'
