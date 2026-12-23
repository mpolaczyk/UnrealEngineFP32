$ErrorActionPreference = 'Stop'

$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..\..\..')).Path
$benchmark = Join-Path $root 'Engine\Source\Programs\ChaosAABBBenchmark'
$scratch = Join-Path $root 'Engine\Intermediate\ChaosAABBBenchmark'
$ispc = Join-Path $root 'Engine\Source\ThirdParty\Intel\ISPC\bin\Windows\ispc.exe'
$kernel = Join-Path $root 'Engine\Source\Runtime\Experimental\ChaosCore\Private\Chaos\AABB.ispc'
$corePublic = Join-Path $root 'Engine\Source\Runtime\Core\Public'

New-Item -ItemType Directory -Force -Path $scratch | Out-Null

& $ispc $kernel -I $corePublic --target=avx2-i32x8 -O2 `
  -h (Join-Path $scratch 'AABB_ispc.h') `
  -o (Join-Path $scratch 'AABB_ispc.obj')
if ($LASTEXITCODE -ne 0) { throw "ISPC failed with exit code $LASTEXITCODE" }

& cl /nologo /O2 /EHsc /W4 /std:c++20 /D_CRT_SECURE_NO_WARNINGS `
  /I $scratch (Join-Path $benchmark 'main.cpp') `
  ('/Fo' + (Join-Path $scratch 'ChaosAABBBenchmark.obj')) `
  (Join-Path $scratch 'AABB_ispc.obj') `
  ('/Fe' + (Join-Path $scratch 'ChaosAABBBenchmark.exe')) `
  /link /INCREMENTAL:NO
if ($LASTEXITCODE -ne 0) { throw "MSVC failed with exit code $LASTEXITCODE" }
