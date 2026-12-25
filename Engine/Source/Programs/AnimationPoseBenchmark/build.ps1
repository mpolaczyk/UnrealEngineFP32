param([switch]$ValidationOnly)

$ErrorActionPreference = 'Stop'

$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..\..\..')).Path
$engine = Join-Path $root 'Engine'
$program = Join-Path $engine 'Source\Programs\AnimationPoseBenchmark'
$output = Join-Path $engine 'Intermediate\AnimationPoseBenchmark'
$ispc = Join-Path $engine 'Source\ThirdParty\Intel\ISPC\bin\Windows\ispc.exe'
$coreInclude = Join-Path $engine 'Source\Runtime\Core\Public'
$animationInclude = Join-Path $engine 'Source\Runtime\Engine\Private\Animation'
$vsDevCmd = 'C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat'
$Stock = '57158df66100894d30bfab1ef1050c8ca62b4707'

New-Item -ItemType Directory -Force -Path $output | Out-Null

function Get-Function([string]$text, [string]$name) {
  $start = $text.IndexOf('export void ' + $name + '(')
  if ($start -lt 0) { throw "Missing export $name in stock source" }
  $brace = $text.IndexOf('{', $start)
  $depth = 0
  for ($i = $brace; $i -lt $text.Length; ++$i) {
    if ($text[$i] -eq '{') { ++$depth }
    elseif ($text[$i] -eq '}') {
      --$depth
      if ($depth -eq 0) { return $text.Substring($start, $i - $start + 1) }
    }
  }
  throw "Unterminated export $name"
}

function Write-StockMinimal([string]$source, [string]$destination, [string[]]$names) {
  $text = git -C $root show "${Stock}:Engine/$source" | Out-String
  if ($LASTEXITCODE -ne 0) { throw "Cannot read Engine/$source from stock baseline $Stock" }
  $result = $text.Substring(0, $text.IndexOf('export void'))
  foreach ($name in $names) {
    $result += (Get-Function $text $name) -replace `
      ('export void ' + $name), ('export void Stock_' + $name)
    $result += "`n`n"
  }
  Set-Content -LiteralPath $destination -Value $result -Encoding ascii
}

Write-StockMinimal `
  'Source/Runtime/Engine/Private/Animation/AnimationRuntime.ispc' `
  (Join-Path $output 'AnimationRuntime_stock.ispc') @('BlendTransformOverwrite', 'BlendTransformAccumulate', 'LerpBoneTransforms', 'AccumulateWithAdditiveScale')
Write-StockMinimal `
  'Source/Runtime/Engine/Private/Animation/BonePose.ispc' `
  (Join-Path $output 'BonePose_stock.ispc') @('NormalizeRotations')

$jobs = @(
  @((Join-Path $output 'AnimationRuntime_stock.ispc'), 'AnimationRuntime_stock'),
  @((Join-Path $output 'BonePose_stock.ispc'), 'BonePose_stock'),
  @((Join-Path $engine 'Source\Runtime\Engine\Private\Animation\AnimationRuntime.ispc'), 'AnimationRuntime_live'),
  @((Join-Path $engine 'Source\Runtime\Engine\Private\Animation\BonePose.ispc'), 'BonePose_live')
)
foreach ($job in $jobs) {
  & $ispc $job[0] -I $coreInclude -I $animationInclude `
    --target=avx2-i32x8 -O2 --emit-obj `
    -o (Join-Path $output ($job[1] + '.obj')) `
    -h (Join-Path $output ($job[1] + '.h'))
  if ($LASTEXITCODE -ne 0) { throw "ISPC failed for $($job[0])" }
}

$compile = 'call "' + $vsDevCmd + '" -arch=x64 >nul && cd /d "' + $output +
  '" && cl /nologo /O2 /EHsc /std:c++17 /W4 /arch:AVX2 /I "' + $output +
  '" "' + (Join-Path $program 'main.cpp') + '" ' +
  'AnimationRuntime_stock.obj BonePose_stock.obj AnimationRuntime_live.obj BonePose_live.obj ' +
  '/Fe:AnimationPoseBenchmark.exe /link /INCREMENTAL:NO > build.log 2>&1'
& $env:ComSpec /c $compile
if ($LASTEXITCODE -ne 0) {
  Get-Content -LiteralPath (Join-Path $output 'build.log')
  throw "MSVC build failed with exit code $LASTEXITCODE"
}

$validation = Join-Path $output 'validation.log'
Remove-Item -LiteralPath $validation -Force -ErrorAction SilentlyContinue
$benchmarkArgs = @()
if ($ValidationOnly) { $benchmarkArgs += '--validation-only' }
& (Join-Path $output 'AnimationPoseBenchmark.exe') @benchmarkArgs *> $validation
$runExitCode = $LASTEXITCODE
Get-Content -LiteralPath $validation
if ($runExitCode -ne 0) {
  throw "Benchmark failed with exit code $runExitCode"
}
