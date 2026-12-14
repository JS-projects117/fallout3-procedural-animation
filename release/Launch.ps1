$ErrorActionPreference = 'Stop'
$plugins = Split-Path $PSScriptRoot
$game = Split-Path (Split-Path (Split-Path $plugins))
$loader = Join-Path $game 'fose_loader.exe'
$hold = Join-Path $PSScriptRoot 'hold'
$started = @()
try {
    if (!(Test-Path -LiteralPath $loader)) { throw "Install FOSE in $game first." }
    if (Get-Process Fallout3 -ErrorAction SilentlyContinue) { throw 'Exit Fallout 3 before launching.' }
    if (Test-Path -LiteralPath (Join-Path $plugins 'FalloutProceduralAnimation.dll')) {
        throw 'Disable the older FalloutProceduralAnimation.dll before launching this version.'
    }
    $env:HOLD_LEARNED = '1'
    foreach ($controller in @(@('hold\hold-controller.exe',5182), @('hold-npc\hold-npc-controller.exe',5183))) {
        $exe = Join-Path $PSScriptRoot $controller[0]
        $port = $controller[1]
        $env:HOLD_PORT = "$port"
        $bound = Get-NetUDPEndpoint -LocalPort $port -ErrorAction SilentlyContinue
        if ($bound) { throw "Port $port is busy. Close the previous animation controller before relaunching." }
        $child = Start-Process -FilePath $exe -WorkingDirectory $hold -WindowStyle Hidden -PassThru
        $started += $child
        $deadline = (Get-Date).AddSeconds(60)
        do {
            Start-Sleep -Milliseconds 250
            if ($child.HasExited) { throw "$exe exited during startup ($($child.ExitCode))." }
            $ready = Get-NetUDPEndpoint -LocalPort $port -OwningProcess $child.Id -ErrorAction SilentlyContinue
        } until ($ready -or (Get-Date) -gt $deadline)
        if (!$ready) { throw "Animation controller startup timed out on port $port." }
    }
    Start-Process -FilePath $loader -WorkingDirectory $game
    $deadline = (Get-Date).AddSeconds(60)
    do {
        Start-Sleep -Milliseconds 250
        $fallout = Get-Process Fallout3 -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq (Join-Path $game 'Fallout3.exe') }
    } until ($fallout -or (Get-Date) -gt $deadline)
    if (!$fallout) { throw 'FOSE did not start Fallout 3. Check that FOSE can launch this game version.' }
    $fallout.WaitForExit()
} finally {
    foreach ($child in $started) { if (!$child.HasExited) { $child.Kill(); $child.WaitForExit() } }
}
