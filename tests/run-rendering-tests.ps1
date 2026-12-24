[CmdletBinding()]
param([string]$BuildDirectory = "build-rendering-tests", [string]$Configuration = "Release")
$ErrorActionPreference = "Stop"
$root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$build = Join-Path $root $BuildDirectory
$cmake = (Get-Command cmake -ErrorAction Stop).Source
& $cmake -S $root -B $build -DBUILD_TESTING=ON
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed: $LASTEXITCODE" }
& $cmake --build $build --config $Configuration --target MicrostructureCoreRenderingTests
if ($LASTEXITCODE -ne 0) { throw "Rendering test build failed: $LASTEXITCODE" }
& ctest --test-dir $build -C $Configuration -R MicrostructureCore.RenderingEquivalence --output-on-failure --verbose
if ($LASTEXITCODE -ne 0) { throw "Rendering equivalence tests failed: $LASTEXITCODE" }
Write-Host "Rendering equivalence tests passed."
