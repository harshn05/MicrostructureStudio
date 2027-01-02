[CmdletBinding()]
param(
    [string]$BuildDirectory = "build_phase_2d_benchmark",
    [string]$Configuration = "Release",
    [switch]$ContractOnly
)

$ErrorActionPreference = "Stop"
if ($Configuration -ne "Release") {
    throw "Phase 2D performance measurements must run with -Configuration Release."
}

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
$ctest = Get-Command ctest -ErrorAction Stop
$python = Get-Command python -ErrorAction Stop

try {
    $operatingSystem = Get-CimInstance Win32_OperatingSystem
    $processor = Get-CimInstance Win32_Processor | Select-Object -First 1
    $computer = Get-CimInstance Win32_ComputerSystem
    $env:MICROSTRUCTURECORE_HOST_OS =
        "$($operatingSystem.Caption) $($operatingSystem.Version) (Build $($operatingSystem.BuildNumber))"
    $env:MICROSTRUCTURECORE_CPU_MODEL = $processor.Name.Trim()
    Write-Host ("Installed physical memory: {0:N2} GiB" -f ($computer.TotalPhysicalMemory / 1GB))
}
catch {
    Write-Warning "Unable to query all Windows host metadata; unavailable fields will be recorded."
    $env:MICROSTRUCTURECORE_HOST_OS = "Windows (version unavailable)"
    $env:MICROSTRUCTURECORE_CPU_MODEL = "unavailable"
}

$env:MICROSTRUCTURECORE_ARCHITECTURE = $env:PROCESSOR_ARCHITECTURE
$env:MICROSTRUCTURECORE_MACHINE_NAME = $env:COMPUTERNAME
$env:MICROSTRUCTURECORE_BUILD_CONFIGURATION = $Configuration
$env:OMP_DYNAMIC = "FALSE"
$env:OMP_NUM_THREADS = "1"

Write-Host "=== CONFIGURING OPT-IN PHASE 2D BENCHMARK ==="
Invoke-Checked $cmake.Source @(
    "-S", $repoRoot,
    "-B", $buildPath,
    "-DCMAKE_BUILD_TYPE=$Configuration",
    "-DBUILD_TESTING=ON",
    "-DMS_ENABLE_PHASE_2D_BENCHMARK=ON"
)

Write-Host "=== BUILDING ONLY THE SERIAL/OPENMP BENCHMARK TARGETS ==="
Invoke-Checked $cmake.Source @(
    "--build", $buildPath,
    "--config", $Configuration,
    "--target", "MicrostructureCorePhase2DBenchmarks"
)

$outputDirectory = Join-Path $buildPath "phase2d-benchmark-bin"
$configuredOutputDirectory = Join-Path $outputDirectory $Configuration
if (Test-Path $configuredOutputDirectory) {
    $outputDirectory = $configuredOutputDirectory
}

$executable = Join-Path $outputDirectory "MicrostructureCorePhase2DBenchmarks.exe"
if (-not (Test-Path $executable)) {
    throw "Phase 2D benchmark executable not found: $executable"
}

Write-Host "=== RUNNING DYNAMIC-LOADING AND STATE-EQUIVALENCE CONTRACT TEST ==="
Invoke-Checked $ctest.Source @(
    "--test-dir", $buildPath,
    "-C", $Configuration,
    "-R", "MicrostructureCore[.]Phase2DBenchmarkContracts",
    "--output-on-failure"
)

$outputDataDirectory = Join-Path $buildPath "phase2d-benchmark-output"
New-Item -ItemType Directory -Force -Path $outputDataDirectory | Out-Null
$rawCsv = Join-Path $outputDataDirectory "phase2d-kernels-raw.csv"
$summaryCsv = Join-Path $outputDataDirectory "phase2d-kernels-summary.csv"

if ($ContractOnly) {
    Write-Host "=== PHASE 2D CONTRACT-ONLY CHECK COMPLETE ==="
    Write-Host "The benchmark binaries loaded and the serial/parallel smoke states matched."
    Write-Host "Run this script again without -ContractOnly to start the full Release capture."
    return
}

Write-Host "=== RUNNING INTERLEAVED UNINSTRUMENTED RELEASE CAPTURE ==="
Write-Host "Raw observations: $rawCsv"
& $executable $rawCsv
if ($LASTEXITCODE -ne 0) {
    throw "Phase 2D benchmark failed with exit code $LASTEXITCODE"
}

Write-Host "=== VALIDATING RAW DATA AND DERIVING PAIRED SPEEDUP SUMMARIES ==="
Invoke-Checked $python.Source @(
    (Join-Path $PSScriptRoot "phase2d\ValidatePhase2DBenchmarkCsv.py"),
    $rawCsv,
    "--summary-output",
    $summaryCsv
)

Write-Host "=== PHASE 2D PERFORMANCE CAPTURE COMPLETE ==="
Write-Host "Raw CSV: $rawCsv"
Write-Host "Summary CSV: $summaryCsv"
