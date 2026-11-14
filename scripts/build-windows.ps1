param(
    [string]$FoseSdkRoot = "$PSScriptRoot\..\out\downloads\fose_v1_2_beta2\src\fose",
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Release',
    [switch]$Clean
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot -Parent
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Install Visual Studio Build Tools 2022 with the C++ workload first.' }
$cmake = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
$ctest = Join-Path (Split-Path $cmake) 'ctest.exe'
if (-not (Test-Path $cmake)) { throw 'Install the Visual Studio C++ CMake tools.' }
& $cmake -S $repo -B "$repo\build\win32" -G 'Visual Studio 17 2022' -A Win32 -DFPA_BUILD_PLUGIN=ON "-DFOSE_SDK_ROOT=$FoseSdkRoot"
if ($LASTEXITCODE -ne 0) { throw 'Configure failed' }
if($Clean){ & $cmake --build "$repo\build\win32" --config $Configuration --target clean; if($LASTEXITCODE -ne 0){throw 'Clean failed'} }
& $cmake --build "$repo\build\win32" --config $Configuration
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
& $ctest --test-dir "$repo\build\win32" -C $Configuration --output-on-failure
if ($LASTEXITCODE -ne 0) { throw 'Tests failed' }
& $cmake --install "$repo\build\win32" --config $Configuration --prefix "$repo\out\package"
if ($LASTEXITCODE -ne 0) { throw 'Packaging failed' }
