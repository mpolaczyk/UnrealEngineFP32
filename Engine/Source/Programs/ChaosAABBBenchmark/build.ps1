param(
  [ValidateSet('Stock', 'Default')]
  [string] $Mode = 'Default'
)

$ErrorActionPreference = 'Stop'

$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..\..\..')).Path
$benchmark = Join-Path $root 'Engine\Source\Programs\ChaosAABBBenchmark'
$scratch = Join-Path $root 'Engine\Intermediate\ChaosAABBBenchmark'
$ispc = Join-Path $root 'Engine\Source\ThirdParty\Intel\ISPC\bin\Windows\ispc.exe'
$kernel = Join-Path $root 'Engine\Source\Runtime\Experimental\ChaosCore\Private\Chaos\AABB.ispc'
$corePublic = Join-Path $root 'Engine\Source\Runtime\Core\Public'

if ($Mode -eq 'Stock') {
  $scratch = Join-Path $scratch 'Stock'
  $enabled = 0
} else {
  $enabled = 1
}
$definitions = @(
  "UE_FORCE_FP32=$enabled"
  "UE_FP32_ANIMATION=$enabled"
  "UE_FP32_CHAOS=$enabled"
  'UE_FP32_CORE_MATH=0'
)
$ispcDefinitions = @($definitions | ForEach-Object { '-D' + $_ })
$cppDefinitions = @($definitions | ForEach-Object { '/D' + $_ })

New-Item -ItemType Directory -Force -Path $scratch | Out-Null

& $ispc $kernel -I $corePublic --target=avx2-i32x8 -O2 @ispcDefinitions `
  -h (Join-Path $scratch 'AABB_ispc.h') `
  -o (Join-Path $scratch 'AABB_ispc.obj')
if ($LASTEXITCODE -ne 0) { throw "ISPC failed with exit code $LASTEXITCODE" }

& cl /nologo /O2 /EHsc /W4 /std:c++20 /D_CRT_SECURE_NO_WARNINGS @cppDefinitions `
  /I $scratch /I $corePublic (Join-Path $benchmark 'main.cpp') `
  ('/Fo' + (Join-Path $scratch 'ChaosAABBBenchmark.obj')) `
  (Join-Path $scratch 'AABB_ispc.obj') `
  ('/Fe' + (Join-Path $scratch 'ChaosAABBBenchmark.exe')) `
  /link /INCREMENTAL:NO
if ($LASTEXITCODE -ne 0) { throw "MSVC failed with exit code $LASTEXITCODE" }
