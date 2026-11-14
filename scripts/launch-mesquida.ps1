param([string]$GameDirectory='C:\Program Files (x86)\Steam\steamapps\common\Fallout 3 goty')
$ErrorActionPreference='Stop'
$helper=Join-Path $GameDirectory 'Data\FOSE\Plugins\mesquida-runtime\game-bridge.mjs'
$settings=Join-Path (Split-Path $helper) 'preferred-settings.json'
if (!(Test-Path -LiteralPath $helper)) { throw 'Mesquida runtime is not installed.' }
$config=Get-Content -LiteralPath $settings -Raw | ConvertFrom-Json
$style=$config.motionModel -eq '100style-motion-matching'
$hold=$config.motionModel -in @('hold-motion-matching','hold-learned-motion-matching')
$learned=($config.motionModel -eq 'learned-motion-matching') -or $style -or $hold
$runtime=Split-Path $helper
if($learned){$helper=Join-Path $runtime 'full-controller.exe';if(!(Test-Path -LiteralPath $helper)){throw 'Full learned controller is missing.'}}
if($style){$runtime=Join-Path $runtime '100style';$helper=Join-Path $runtime 'style-controller.exe';if(!(Test-Path -LiteralPath $helper)){throw '100STYLE controller is missing.'}}
if($hold){$runtime=Join-Path $runtime 'hold';$helper=Join-Path $runtime 'hold-controller.exe';if(!(Test-Path -LiteralPath $helper)){throw 'HOLD controller is missing.'}}
$listener=Get-NetUDPEndpoint -LocalPort 5182 -ErrorAction SilentlyContinue
if ($listener) {
    $owner=Get-CimInstance Win32_Process -Filter "ProcessId=$($listener[0].OwningProcess)"
    if (!$owner.CommandLine.Contains($helper)) { throw 'Port 5182 belongs to another process; no process was stopped.' }
} else {
    if($learned){
        $logDir=Join-Path $env:LOCALAPPDATA 'FalloutProceduralAnimation'
        $previousHoldMode=$env:HOLD_LEARNED
        try {
            $env:HOLD_LEARNED=if($config.motionModel -eq 'hold-learned-motion-matching'){'1'}else{'0'}
            Start-Process -FilePath $helper -WindowStyle Hidden -WorkingDirectory $runtime -RedirectStandardOutput (Join-Path $logDir 'learned-controller-out.log') -RedirectStandardError (Join-Path $logDir 'learned-controller.log')
        } finally {$env:HOLD_LEARNED=$previousHoldMode}
    }else{
        $node=(Get-Command node.exe).Source
        Start-Process -FilePath $node -ArgumentList @(('"'+$helper+'"'),('"'+$settings+'"')) -WindowStyle Hidden -WorkingDirectory (Split-Path $helper)
    }
    for($i=0;$i -lt 30;$i++) {
        Start-Sleep -Milliseconds 100
        if(Get-NetUDPEndpoint -LocalPort 5182 -ErrorAction SilentlyContinue){break}
    }
    if(!(Get-NetUDPEndpoint -LocalPort 5182 -ErrorAction SilentlyContinue)){throw 'Mesquida helper did not start; game was not launched.'}
}
# Human NPCs use an isolated server with bounded per-actor state. The accepted
# player helper, model and data remain unchanged.
if($hold){
    $npcHelper=Join-Path (Split-Path $runtime) 'hold-npc\hold-npc-controller.exe'
    if(!(Test-Path -LiteralPath $npcHelper)){throw 'NPC HOLD helper is missing.'}
    $npcListener=Get-NetUDPEndpoint -LocalPort 5183 -ErrorAction SilentlyContinue
    if($npcListener){
        $npcOwner=Get-CimInstance Win32_Process -Filter "ProcessId=$($npcListener[0].OwningProcess)"
        if(!$npcOwner.CommandLine.Contains($npcHelper)){throw 'Port 5183 belongs to another process.'}
    }else{
        $previousNpcPort=$env:HOLD_PORT;$previousNpcMode=$env:HOLD_LEARNED
        try{
            $env:HOLD_PORT='5183';$env:HOLD_LEARNED=if($config.motionModel -eq 'hold-learned-motion-matching'){'1'}else{'0'}
            $npcLogDir=Join-Path $env:LOCALAPPDATA 'FalloutProceduralAnimation'
            Start-Process -FilePath $npcHelper -WindowStyle Hidden -WorkingDirectory $runtime -RedirectStandardOutput (Join-Path $npcLogDir 'npc-controller-out.log') -RedirectStandardError (Join-Path $npcLogDir 'npc-controller.log')
        }finally{$env:HOLD_PORT=$previousNpcPort;$env:HOLD_LEARNED=$previousNpcMode}
        for($i=0;$i -lt 50;$i++){Start-Sleep -Milliseconds 100;if(Get-NetUDPEndpoint -LocalPort 5183 -ErrorAction SilentlyContinue){break}}
        if(!(Get-NetUDPEndpoint -LocalPort 5183 -ErrorAction SilentlyContinue)){throw 'NPC helper did not start; game was not launched.'}
    }
}
$prefs=Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'My Games\Fallout3\FalloutPrefs.ini'
if(Test-Path -LiteralPath $prefs){
    $text=[IO.File]::ReadAllText($prefs)
    if($text -match '(?m)^bFull Screen='){
        $text=[regex]::Replace($text,'(?m)^bFull Screen=.*$','bFull Screen=0')
        [IO.File]::WriteAllText($prefs,$text,[Text.Encoding]::Default)
    }
}
if(!(Get-Process Fallout3 -ErrorAction SilentlyContinue)){
    Start-Process -FilePath (Join-Path $GameDirectory 'fose_loader.exe') -WorkingDirectory $GameDirectory
}
Write-Output 'Mesquida helper ready; Fallout 3 requested in windowed mode. F8 toggles the adapter.'
