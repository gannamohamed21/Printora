param([string]$BuildDirectory = 'build/release')

$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
$programsX86 = [Environment]::GetFolderPath('ProgramFilesX86')
$vswhere = Join-Path $programsX86 'Microsoft Visual Studio/Installer/vswhere.exe'
$vs = & $vswhere -latest -version '[17.0,18.0)' -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual Studio 2022 with MSVC x64 tools is required.' }

$cmakeTools = Join-Path $vs 'Common7/IDE/CommonExtensions/Microsoft/CMake'
$cmake = Join-Path $cmakeTools 'CMake/bin/cmake.exe'
$ninja = Join-Path $cmakeTools 'Ninja/ninja.exe'
$msvcVersion = (Get-Content -Raw -LiteralPath (Join-Path $vs 'VC/Auxiliary/Build/Microsoft.VCToolsVersion.default.txt')).Trim()
$msvc = Join-Path $vs "VC/Tools/MSVC/$msvcVersion"
$compilerBin = Join-Path $msvc 'bin/Hostx64/x64'

$kits = Join-Path $programsX86 'Windows Kits/10'
$sdk = Get-ChildItem -LiteralPath (Join-Path $kits 'Include') -Directory |
    Where-Object { Test-Path -LiteralPath (Join-Path $kits "Lib/$($_.Name)/um/x64/winsqlite3.lib") } |
    Sort-Object { [version]$_.Name } -Descending |
    Select-Object -First 1 -ExpandProperty Name
if (-not $sdk) { throw 'A Windows SDK with the x64 SQLite import library is required.' }

$env:Path = "$compilerBin;$kits/bin/$sdk/x64;$env:Path"
$env:INCLUDE = "$msvc/include;$kits/Include/$sdk/ucrt;$kits/Include/$sdk/shared;$kits/Include/$sdk/um"
$env:LIB = "$msvc/lib/x64;$kits/Lib/$sdk/ucrt/x64;$kits/Lib/$sdk/um/x64"

$build = Join-Path $project $BuildDirectory
& $cmake -S $project -B $build -G Ninja "-DCMAKE_MAKE_PROGRAM=$ninja" "-DCMAKE_CXX_COMPILER=$compilerBin/cl.exe" -DCMAKE_BUILD_TYPE=Release -DPRINTORA_BUILD_SERVER=ON
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $cmake --build $build
exit $LASTEXITCODE
