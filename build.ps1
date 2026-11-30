# Compile PrismEQ (VST3 + Standalone + banc de test) puis lance les tests.
# Usage :  powershell -ExecutionPolicy Bypass -File D:\Plugins\build.ps1 [-NoTests]
param([switch]$NoTests)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot

# CMake fourni avec Visual Studio Build Tools (version figee pour des builds reproductibles)
$cmake = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
if (-not (Test-Path $cmake)) { $cmake = 'cmake' }

if (-not (Test-Path "$root\build\CMakeCache.txt")) {
    & $cmake -S $root -B "$root\build" -G "Visual Studio 17 2022" -A x64
    if ($LASTEXITCODE -ne 0) { throw "Echec de la configuration CMake" }
}

& $cmake --build "$root\build" --config Release --parallel
if ($LASTEXITCODE -ne 0) { throw "Echec de la compilation" }
Write-Host "`nCompilation OK : $root\build\PrismEQ_artefacts\Release\VST3\PrismEQ.vst3" -ForegroundColor Green

if (-not $NoTests) {
    & "$root\build\PrismEQTests_artefacts\Release\PrismEQTests.exe" "$root\build\PrismEQ_artefacts\Release\VST3\PrismEQ.vst3"
    exit $LASTEXITCODE
}
