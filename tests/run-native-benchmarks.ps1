[CmdletBinding()]
param(
    [string]$BuildDirectory = "build-native-benchmarks",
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
Write-Host "Benchmark host CPU: $cpu"
Write-Host ("Installed physical memory: {0:N2} GiB" -f ($memoryBytes / 1GB))

$cmake = Get-Command cmake -ErrorAction Stop
Invoke-Checked $cmake.Source @(
    "-S", $repoRoot,
    "-B", $buildPath,
    "-DBUILD_TESTING=ON",
    "-DMICROSTRUCTURECORE_REGISTER_BENCHMARK_TEST=ON"
)

Invoke-Checked $cmake.Source @(
    "--build", $buildPath,
    "--config", $Configuration,
    "--target", "MicrostructureCoreBenchmarks"
)

Invoke-Checked "ctest" @(
    "--test-dir", $buildPath,
    "-C", $Configuration,
    "-R", "MicrostructureCore.PerformanceBaseline",
    "--output-on-failure",
    "--verbose"
)
