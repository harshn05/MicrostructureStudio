[CmdletBinding()]
param(
    [string]$BuildDirectory = "build-native-profiling",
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

$cpu = Get-CimInstance Win32_Processor | Select-Object -First 1 -ExpandProperty Name
$memoryBytes = (Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory
Write-Host "Profiling host CPU: $cpu"
Write-Host ("Installed physical memory: {0:N2} GiB" -f ($memoryBytes / 1GB))

$cmake = Get-Command cmake -ErrorAction Stop
Invoke-Checked $cmake.Source @(
    "-S", $repoRoot,
    "-B", $buildPath,
    "-DBUILD_TESTING=ON"
)

Invoke-Checked $cmake.Source @(
    "--build", $buildPath,
    "--config", $Configuration,
    "--target", "MicrostructureCoreProfiler", "MicrostructureCoreProfilerBaseline"
)

$executable = Join-Path $buildPath "native\$Configuration\MicrostructureCoreProfiler.exe"
if (-not (Test-Path $executable)) {
    $executable = Join-Path $buildPath "native\MicrostructureCoreProfiler.exe"
}
if (-not (Test-Path $executable)) {
    throw "Profiler executable not found under $buildPath"
}

$baselineExecutable = Join-Path $buildPath "native\$Configuration\MicrostructureCoreProfilerBaseline.exe"
if (-not (Test-Path $baselineExecutable)) {
    $baselineExecutable = Join-Path $buildPath "native\MicrostructureCoreProfilerBaseline.exe"
}
if (-not (Test-Path $baselineExecutable)) {
    throw "Uninstrumented baseline executable not found under $buildPath"
}

$rawOutputDirectory = Join-Path $buildPath "profiling-output"
New-Item -ItemType Directory -Force -Path $rawOutputDirectory | Out-Null
$baselineRawCsv = Join-Path $rawOutputDirectory "baseline-raw.csv"
$instrumentedRawCsv = Join-Path $rawOutputDirectory "instrumented-raw.csv"

Write-Host "=== UNINSTRUMENTED BASELINE (same workloads, no profile counters/timers) ==="
Write-Host "Raw observations: $baselineRawCsv"
& $baselineExecutable $baselineRawCsv
if ($LASTEXITCODE -ne 0) {
    throw "Uninstrumented baseline failed with exit code $LASTEXITCODE"
}

Write-Host "=== INSTRUMENTED PROFILER ==="
Write-Host "Raw observations: $instrumentedRawCsv"
& $executable $instrumentedRawCsv
if ($LASTEXITCODE -ne 0) {
    throw "Profiler failed with exit code $LASTEXITCODE"
}

$python = Get-Command python -ErrorAction Stop
Write-Host "=== VALIDATING PAIRED RAW OBSERVATIONS ==="
Invoke-Checked $python.Source @(
    (Join-Path $PSScriptRoot "profiling\\ValidateNativeProfilingCsv.py"),
    $baselineRawCsv,
    $instrumentedRawCsv
)
