# Installe le PrismEQ.vst3 compile dans le dossier VST3 de Windows.
# Usage :  powershell -ExecutionPolicy Bypass -File D:\Plugins\install.ps1
# Ableton doit etre ferme (il verrouille le plugin quand il est charge).
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$src = Join-Path $root 'build\PrismEQ_artefacts\Release\VST3\PrismEQ.vst3'
$dst = 'C:\Program Files\Common Files\VST3'

if (-not (Test-Path $src)) { throw "Plugin introuvable. Lancez d'abord build.ps1" }

if (Get-Process -Name 'Ableton*' -ErrorAction SilentlyContinue) {
    Write-Host "Ableton Live est ouvert : fermez-le puis relancez ce script." -ForegroundColor Yellow
    exit 1
}

$isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $isAdmin) {
    # Relance ce script en administrateur (Windows affiche une confirmation)
    Start-Process powershell -Verb RunAs -Wait -ArgumentList "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`""
    $ok = (Get-FileHash "$src\Contents\x86_64-win\PrismEQ.vst3").Hash -eq (Get-FileHash "$dst\PrismEQ.vst3\Contents\x86_64-win\PrismEQ.vst3" -ErrorAction SilentlyContinue).Hash
    if ($ok) { Write-Host "PrismEQ installe dans $dst" -ForegroundColor Green } else { Write-Host "Installation non effectuee." -ForegroundColor Red; exit 1 }
    exit 0
}

if (Test-Path "$dst\PrismEQ.vst3") { Remove-Item -Recurse -Force "$dst\PrismEQ.vst3" }
Copy-Item -Recurse -Force $src $dst
