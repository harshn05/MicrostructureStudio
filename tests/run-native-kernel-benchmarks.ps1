[CmdletBinding()]
param(
    [string]$BuildDirectory = "build_msvc",
    [string]$Configuration = "Release"
)

$ErrorActionPreference = "Stop"
if ($Configuration -ne "Release") {
    throw "Phase 2C.2 kernel measurements must run with -Configuration Release."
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
    $env:MICROSTRUCTURECORE_HOST_OS = "$($operatingSystem.Caption) $($operatingSystem.Version) (Build $($operatingSystem.BuildNumber))"
    $env:MICROSTRUCTURECORE_CPU_MODEL = $processor.Name.Trim()
}
catch {
    Write-Warning "Unable to query Windows host metadata; unavailable fields will be recorded."
    $env:MICROSTRUCTURECORE_HOST_OS = "Windows (version unavailable)"
    $env:MICROSTRUCTURECORE_CPU_MODEL = "unavailable"
}

$env:MICROSTRUCTURECORE_ARCHITECTURE = $env:PROCESSOR_ARCHITECTURE
$env:MICROSTRUCTURECORE_MACHINE_NAME = $env:COMPUTERNAME

Write-Host "=== CONFIGURING OPT-IN KERNEL BENCHMARK TARGETS ==="
Invoke-Checked $cmake.Source @(
    "-S", $repoRoot,
    "-B", $buildPath,
    "-DBUILD_TESTING=ON"
)

Write-Host "=== BUILDING CONTRACT TEST AND BENCHMARK ONLY ==="
Invoke-Checked $cmake.Source @(
    "--build", $buildPath,
    "--config", $Configuration,
    "--target",
    "MicrostructureCoreKernelBenchmarkTests",
    "MicrostructureCoreKernelBenchmarks"
)

Write-Host "=== RUNNING KERNEL CONTRACT TEST ==="
Invoke-Checked $ctest.Source @(
    "--test-dir", $buildPath,
    "-C", $Configuration,
    "-R", "MicrostructureCore.KernelBenchmarkContracts",
    "--output-on-failure"
)

$executable = Join-Path $buildPath "native\$Configuration\MicrostructureCoreKernelBenchmarks.exe"
if (-not (Test-Path $executable)) {
    $executable = Join-Path $buildPath "native\MicrostructureCoreKernelBenchmarks.exe"
}
if (-not (Test-Path $executable)) {
    throw "Kernel benchmark executable not found under $buildPath"
}

$outputDirectory = Join-Path $buildPath "kernel-benchmark-output"
New-Item -ItemType Directory -Force -Path $outputDirectory | Out-Null
$rawCsv = Join-Path $outputDirectory "kernel-benchmark-raw.csv"
$summaryCsv = Join-Path $outputDirectory "kernel-benchmark-summary.csv"

Write-Host "=== RUNNING INTERLEAVED RELEASE KERNEL BENCHMARK ==="
Write-Host "Raw observations: $rawCsv"
& $executable $rawCsv
if ($LASTEXITCODE -ne 0) {
    throw "Kernel benchmark failed with exit code $LASTEXITCODE"
}

Write-Host "=== VALIDATING RAW OBSERVATIONS AND DERIVING SUMMARIES ==="
Invoke-Checked $python.Source @(
    (Join-Path $PSScriptRoot "kernels\ValidateKernelBenchmarkCsv.py"),
    $rawCsv,
    "--summary-output",
    $summaryCsv
)

Write-Host "=== PHASE 2C.2 KERNEL BENCHMARK COMPLETE ==="
Write-Host "Raw CSV: $rawCsv"
Write-Host "Summary CSV: $summaryCsv"
