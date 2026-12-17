#requires -Version 5.1
<#
.SYNOPSIS
    Empacota ViceDismemberment para instalacao no Six Apples (HaruLauncher).
#>
param(
    [switch]$InstallToSixApples
)

$ErrorActionPreference = "Stop"
try {
    Add-Type -AssemblyName System.IO.Compression.FileSystem -ErrorAction Stop
} catch {
    Add-Type -AssemblyName System.IO.Compression -ErrorAction Stop
}

$Root = Split-Path -Parent $PSScriptRoot
$DistDir = Join-Path $Root "dist"
$StageDir = Join-Path $Root "build\pkg_stage"
New-Item -ItemType Directory -Force -Path $DistDir | Out-Null
if (Test-Path $StageDir) { Remove-Item -Recurse -Force $StageDir }
New-Item -ItemType Directory -Force -Path $StageDir | Out-Null

# Sync data JSONs into bin/plugins/ViceDismemberment/ so the plugin & modders always have them in payload
$PluginDataDir = Join-Path $Root "src\bin\plugins\ViceDismemberment"
New-Item -ItemType Directory -Force -Path $PluginDataDir | Out-Null
Copy-Item -Force (Join-Path $Root "data\anatomy_gtavi_1021.json") (Join-Path $PluginDataDir "anatomy_gtavi_1021.json")
Copy-Item -Force (Join-Path $Root "data\weapon_profiles.json") (Join-Path $PluginDataDir "weapon_profiles.json")

# Copy payload & metadata
Copy-Item -Recurse -Force (Join-Path $Root "src\bin") (Join-Path $StageDir "bin")
Copy-Item -Force (Join-Path $Root "mod.json") (Join-Path $StageDir "mod.json")
Copy-Item -Force (Join-Path $Root "README.md") (Join-Path $StageDir "README.md") -ErrorAction SilentlyContinue
Copy-Item -Force (Join-Path $Root "LICENSE") (Join-Path $StageDir "LICENSE")
Copy-Item -Recurse -Force (Join-Path $Root "include") (Join-Path $StageDir "include")

$ZipPath = Join-Path $DistDir "ViceDismemberment-v1.0.0-SixApples.zip"
if (Test-Path $ZipPath) { Remove-Item -Force $ZipPath }
[System.IO.Compression.ZipFile]::CreateFromDirectory($StageDir, $ZipPath)

$hash = (Get-FileHash -Algorithm SHA256 $ZipPath).Hash.ToLowerInvariant()
$SumFile = Join-Path $DistDir "SHA256SUMS.txt"
"$hash  ViceDismemberment-v1.0.0-SixApples.zip" | Set-Content -Encoding ASCII $SumFile

Write-Output "Pacote gerado: $ZipPath"
Write-Output "SHA256: $hash"

if ($InstallToSixApples) {
    $Target = "D:\GTAVI\HaruLauncher\mods\local\vice-dismemberment\payload"
    New-Item -ItemType Directory -Force -Path $Target | Out-Null
    Copy-Item -Recurse -Force (Join-Path $StageDir "bin") $Target
    Copy-Item -Force (Join-Path $Root "mod.json") (Split-Path -Parent $Target)
    Write-Output "Instalado em $Target"
}
