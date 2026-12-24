[CmdletBinding()]
param([string]$BuildDirectory = "build-rendering-benchmarks", [string]$Configuration = "Release")
$ErrorActionPreference = "Stop"
$root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$build = Join-Path $root $BuildDirectory
$cmake = (Get-Command cmake -ErrorAction Stop).Source
& $cmake -S $root -B $build -DBUILD_TESTING=ON
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed: $LASTEXITCODE" }
& $cmake --build $build --config $Configuration --target MicrostructureCoreRenderingBenchmarks
if ($LASTEXITCODE -ne 0) { throw "Rendering benchmark build failed: $LASTEXITCODE" }
$exe = Join-Path $build "native\$Configuration\MicrostructureCoreRenderingBenchmarks.exe"
if (-not (Test-Path $exe)) { $exe = Join-Path $build "native\MicrostructureCoreRenderingBenchmarks.exe" }
if (-not (Test-Path $exe)) { throw "Rendering benchmark executable not found" }
& $exe
if ($LASTEXITCODE -ne 0) { throw "Rendering benchmark failed: $LASTEXITCODE" }
