param([string]$GameDirectory='C:\Program Files (x86)\Steam\steamapps\common\Fallout 3 goty')
$ErrorActionPreference='Stop'
if(Get-Process Fallout3 -ErrorAction SilentlyContinue){throw 'Close Fallout 3 before changing its camera profile.'}
$pluginDirectory=Join-Path $GameDirectory 'Data\FOSE\Plugins'
$profile=Join-Path $pluginDirectory 'FOSE_EnhancedCamera.ini'
if(!(Test-Path -LiteralPath (Join-Path $pluginDirectory 'FOSE_EnhancedCamera.dll')) -or !(Test-Path -LiteralPath $profile)){throw 'Install Enhanced Camera first. Its DLL is not bundled with this mod.'}
$profileText=[IO.File]::ReadAllText($profile)
$settings=@{bUseThirdPersonArms='1';bVisibleBodyPipboyMenu='1'}
foreach($name in $settings.Keys){
    $pattern='(?m)^'+[regex]::Escape($name)+'\s*=.*$'
    if(![regex]::IsMatch($profileText,$pattern)){throw "Expected Enhanced Camera setting missing: $name"}
    $profileText=[regex]::Replace($profileText,$pattern,$name+'='+$settings[$name])
}
$backup=$profile+'.before-mesquida-'+(Get-Date -Format 'yyyyMMdd-HHmmss')+'.bak'
Copy-Item -LiteralPath $profile -Destination $backup
[IO.File]::WriteAllText($profile,$profileText,[Text.Encoding]::Default)
Write-Output "Enhanced Camera third-person body/arms profile installed; existing camera and Pip-Boy arm handoff settings preserved. Backup: $backup"
