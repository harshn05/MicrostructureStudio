[CmdletBinding()]
param(
    [string]$BuildDirectory = "build_phase_2d",
    [string]$Configuration = "Release"
)

$ErrorActionPreference = "Stop"
$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$buildPath = Join-Path $repoRoot $BuildDirectory

function Invoke-Checked {
    param([string]$Executable, [string[]]$Arguments)
    & $Executable @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "$Executable failed with exit code $LASTEXITCODE"
    }
}

$cmake = Get-Command cmake -ErrorAction Stop
Write-Host "Configuring the opt-in Phase 2D correctness target."
Invoke-Checked $cmake.Source @(
    "-S", $repoRoot,
    "-B", $buildPath,
    "-DBUILD_TESTING=ON",
    "-DMS_ENABLE_PHASE_2D_EXPERIMENT=ON"
)

Write-Host "Building the unchanged serial library, serial reference tests, and parallel experiment tests."
Invoke-Checked $cmake.Source @(
    "--build", $buildPath,
    "--config", $Configuration,
    "--target", "MicrostructureCore", "MicrostructureCoreTests", "MicrostructureCoreParallelTests"
)

$ctest = Get-Command ctest -ErrorAction Stop
Write-Host "Running the serial deterministic-reference test."
Invoke-Checked $ctest.Source @(
    "--test-dir", $buildPath,
    "-C", $Configuration,
    "-R", "MicrostructureCore[.]DeterministicReference",
    "--output-on-failure"
)

Write-Host "Running the parallel deterministic-reference test."
Invoke-Checked $ctest.Source @(
    "--test-dir", $buildPath,
    "-C", $Configuration,
    "-R", "MicrostructureCore[.]Phase2DParallelReference",
    "--output-on-failure"
)

Write-Host "Phase 2D correctness checks completed."
