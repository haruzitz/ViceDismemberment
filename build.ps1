#requires -Version 5.1
<#
.SYNOPSIS
    Pipeline completa do ViceDismemberment:
      1. Verifica RVAs contra game_scarlett_master.exe (quando presente)
      2. Compila ViceDismemberment.asi e test_abi_and_mask.exe (Zig x86_64-windows-gnu)
      3. Executa unit tests nativos
      4. Valida scripts Luau com o validador oficial VISE
      5. (Opcional -RunBlender) Gera rig de referencia e stump caps no Blender
      6. Gera pacote ZIP Six Apples + SHA256SUMS.txt
#>
param(
    [switch]$Strict,
    [switch]$RunBlender,
    [switch]$InstallToSixApples
)

$ErrorActionPreference = "Stop"
$Root = $PSScriptRoot
$Py = "D:\GTAVI\HaruLauncher\builds\kelvaroq\bin\runtime\python.exe"
$Zig = (Get-ChildItem "$env:LOCALAPPDATA\Microsoft\WinGet\Packages" -Recurse -Filter "zig.exe" -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty FullName)
if (-not $Zig) {
    $ZigCmd = Get-Command zig -ErrorAction SilentlyContinue
    if ($ZigCmd) { $Zig = $ZigCmd.Source }
}
if (-not $Zig) { throw "Zig 0.17+ nao encontrado." }

Write-Output "=== [1/6] Verificando RVAs 1.0.2.1 ==="
& $Py (Join-Path $Root "tools\verify_rvas.py")
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Output "`n=== [2/6] Compilando ViceDismemberment.asi e unit tests ==="
New-Item -ItemType Directory -Force (Join-Path $Root "build"), (Join-Path $Root "src\bin\plugins") | Out-Null
$Inc1 = Join-Path $Root "include"
$Inc2 = Join-Path $Root "native\src"
$CommonSrc = @(
    (Join-Path $Root "native\src\detour.cpp"),
    (Join-Path $Root "native\src\skeleton_mask.cpp"),
    (Join-Path $Root "native\src\config.cpp"),
    (Join-Path $Root "native\src\dismember_hook.cpp")
)

& $Zig c++ -target x86_64-windows-gnu -std=c++17 -O2 -shared -fno-exceptions -fno-rtti `
    "-I$Inc1" "-I$Inc2" @CommonSrc (Join-Path $Root "native\src\limb_spawner.cpp") (Join-Path $Root "native\src\dllmain.cpp") `
    -o (Join-Path $Root "build\ViceDismemberment.dll")
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
Copy-Item -Force (Join-Path $Root "build\ViceDismemberment.dll") (Join-Path $Root "src\bin\plugins\ViceDismemberment.asi")

& $Zig c++ -target x86_64-windows-gnu -std=c++17 -O2 -fno-exceptions -fno-rtti `
    "-I$Inc1" "-I$Inc2" @CommonSrc (Join-Path $Root "native\tests\test_abi_and_mask.cpp") `
    -o (Join-Path $Root "build\test_abi_and_mask.exe")
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Output "`n=== [3/6] Executando unit tests C++ ==="
& (Join-Path $Root "build\test_abi_and_mask.exe")
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Output "`n=== [4/6] Validando scripts Luau (VISE 1.0.2.1) ==="
& (Join-Path $Root "tools\validate.ps1") -Strict:$Strict
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

if ($RunBlender) {
    Write-Output "`n=== [5/6] Gerando assets 3D no Blender ==="
    $Blender = "D:\SteamLibrary\steamapps\common\Blender\blender.exe"
    & $Blender --background --python (Join-Path $Root "blender\generate_anatomy_assets.py")
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
} else {
    Write-Output "`n=== [5/6] Blender ignorado (use -RunBlender para regenerar) ==="
}

Write-Output "`n=== [6/6] Empacotando Six Apples ZIP ==="
& (Join-Path $Root "tools\package.ps1") -InstallToSixApples:$InstallToSixApples
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Output "`nBuild completo ViceDismemberment concluido com sucesso!"
