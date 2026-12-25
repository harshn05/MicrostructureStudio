[CmdletBinding()]
param(
    [string]$BuildDirectory = "build-native-profiling",
    [string]$Configuration = "Release",
    [switch]$InstrumentedFirst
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

function Invoke-Profiler {
    param(
        [string]$Label,
        [string]$Executable,
        [string]$RawCsv
    )

    Write-Host "=== $Label ==="
    Write-Host "Raw observations: $RawCsv"
    & $Executable $RawCsv
    if ($LASTEXITCODE -ne 0) {
        throw "$Label failed with exit code $LASTEXITCODE"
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

if ($InstrumentedFirst) {
    Write-Host "Execution order: instrumented, then uninstrumented baseline."
    Invoke-Profiler "INSTRUMENTED PROFILER" $executable $instrumentedRawCsv
    Invoke-Profiler "UNINSTRUMENTED BASELINE (same workloads, no profile counters/timers)" $baselineExecutable $baselineRawCsv
}
else {
    Write-Host "Execution order: uninstrumented baseline, then instrumented."
    Invoke-Profiler "UNINSTRUMENTED BASELINE (same workloads, no profile counters/timers)" $baselineExecutable $baselineRawCsv
    Invoke-Profiler "INSTRUMENTED PROFILER" $executable $instrumentedRawCsv
}

$python = Get-Command python -ErrorAction Stop
Write-Host "=== VALIDATING RAW OBSERVATIONS ==="
Invoke-Checked $python.Source @(
    (Join-Path $PSScriptRoot "profiling\ValidateNativeProfilingCsv.py"),
    $baselineRawCsv,
    $instrumentedRawCsv
)
