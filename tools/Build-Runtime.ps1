#Requires -PSEdition Desktop
param([string]$Compiler = 'D:\AI\Tools\LLVM-MinGW\llvm-mingw-20260908-ucrt-x86_64\bin\clang.exe')
$ErrorActionPreference = 'Stop'
$repository = Split-Path -Parent $PSScriptRoot
if (-not (Test-Path -LiteralPath $Compiler -PathType Leaf)) { throw 'Provide -Compiler with an x64 LLVM-MinGW clang.exe path.' }
$temporary = "D:\AI\Temp\Q-Souls-1\$(Split-Path -Leaf (Split-Path -Parent $PSScriptRoot))\runtime-build"
New-Item -ItemType Directory -Path $temporary -Force | Out-Null
$cppCompiler = Join-Path (Split-Path -Parent $Compiler) 'clang++.exe'
. (Join-Path $PSScriptRoot 'Build-FpsObjects.ps1')
$fpsObjects = @(Build-FpsObjects -Compiler $cppCompiler -Repository $repository -Temporary $temporary)
$runtimeObjects = foreach ($source in 'RuntimeStartup', 'TitleMusic') {
    $object = Join-Path $temporary "$source.o"
    & $Compiler --target=x86_64-w64-mingw32 -c -O2 -Wall -Wextra -Werror `
        (Join-Path $repository "runtime\$source.c") -o $object
    if ($LASTEXITCODE -ne 0) { throw "Runtime compilation failed: $source.c" }
    $object
}
& $cppCompiler --target=x86_64-w64-mingw32 -std=c++17 -shared -static -fno-exceptions -fno-rtti -O2 -Wall -Wextra -Werror `
    $fpsObjects $runtimeObjects (Join-Path $repository 'runtime\QualitySettings.cpp') (Join-Path $repository 'runtime\TitleOverlay.cpp') (Join-Path $repository 'runtime\ControllerHelper.cpp') `
    -lgdi32 -ldxguid -ldbghelp '-Wl,--no-insert-timestamp' -o (Join-Path $repository 'runtime\QSoulsRuntime.dll')
if ($LASTEXITCODE -ne 0) { throw 'Runtime build failed.' }
