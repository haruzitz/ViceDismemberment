#requires -Version 5.1
<#
.SYNOPSIS
    Valida todos os scripts Luau de src/bin/scripts usando o validador oficial do VISE.
#>
param(
    [switch]$Strict,
    [string]$PythonExe = "D:\GTAVI\HaruTools\mcp-env\Scripts\python.exe",
    [string]$ViseBundle = "D:\GTAVI\HaruLauncher\cache\VISE-Runner-Bundle-0.5.2-windows-x64.zip"
)

$ErrorActionPreference = "Stop"
try {
    Add-Type -AssemblyName System.IO.Compression.FileSystem -ErrorAction Stop
} catch {
    Add-Type -AssemblyName System.IO.Compression -ErrorAction Stop
}

$ProjectRoot = Split-Path -Parent $PSScriptRoot
$CacheDir = Join-Path $ProjectRoot ".cache\vise-validator"
$StageScripts = Join-Path $CacheDir "scripts"

if (-not (Test-Path -LiteralPath $PythonExe -PathType Leaf)) {
    throw "Python nao encontrado em '$PythonExe'."
}
if (-not (Test-Path -LiteralPath $ViseBundle -PathType Leaf)) {
    throw "Bundle VISE nao encontrado em '$ViseBundle'."
}

if (-not (Test-Path -LiteralPath $CacheDir)) { New-Item -ItemType Directory -Force -Path $CacheDir | Out-Null }
if (Test-Path -LiteralPath $StageScripts) { Remove-Item -Recurse -Force -LiteralPath $StageScripts }
New-Item -ItemType Directory -Force -Path (Join-Path $StageScripts "lib") | Out-Null

$z = [System.IO.Compression.ZipFile]::OpenRead($ViseBundle)
try {
    $Needed = @("tools/validate-luau-scripts.py", "tools/ragetools-pr-patches.json", "profiles/natives.1.0.2.1.json", "sdk/luau/vise.d.luau")
    $ZipRoot = "VISE-Runner-Bundle-0.5.2-windows-x64/"
    foreach ($rel in $Needed) {
        $entry = $z.GetEntry($ZipRoot + $rel)
        if ($null -eq $entry) { throw "Entrada ausente no bundle: $rel" }
        $dst = Join-Path $CacheDir ($rel -replace '/', '\')
        $p = Split-Path -Parent $dst
        if (-not (Test-Path $p)) { New-Item -ItemType Directory -Force -Path $p | Out-Null }
        $s = $entry.Open()
        $fs = [System.IO.File]::Create($dst)
        try { $s.CopyTo($fs) } finally { $fs.Dispose(); $s.Dispose() }
    }
} finally {
    $z.Dispose()
}

$OurScripts = Join-Path $ProjectRoot "src\bin\scripts"
Copy-Item -Recurse -Force (Join-Path $OurScripts "*") $StageScripts

$LuauFiles = @(Get-ChildItem -LiteralPath $StageScripts -Recurse -Filter "*.luau" | ForEach-Object { $_.FullName })
$ValidatorPy = Join-Path $CacheDir "tools\validate-luau-scripts.py"
$ArgsList = @($ValidatorPy) + $LuauFiles + @("--check")
if ($Strict) { $ArgsList += "--strict" }

Write-Output ("Executando validate-luau-scripts.py em {0} arquivos .luau ..." -f $LuauFiles.Count)
$global:LASTEXITCODE = 0
& $PythonExe @ArgsList
if ($LASTEXITCODE -ne 0) {
    throw "Validacao VISE falhou com codigo $LASTEXITCODE"
}
Write-Output "Validacao VISE concluida sem erros!"
