[CmdletBinding()]
param(
    [string]$BuildDirectory = "build-all-tests",
    [string]$Configuration = "Release"
)

$ErrorActionPreference = "Stop"
$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$buildPath = Join-Path $repoRoot $BuildDirectory
$results = [System.Collections.Generic.List[object]]::new()

function Invoke-Checked {
    param(
        [string]$Executable,
        [string[]]$Arguments,
        [string]$Description
    )

    Write-Host ""
    Write-Host ">>> $Description" -ForegroundColor Cyan
    & $Executable @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "$Description failed with exit code $LASTEXITCODE"
    }
}

function Add-Result {
    param([string]$Name, [bool]$Passed, [string]$Detail = "")
    $results.Add([pscustomobject]@{
        Name = $Name
        Passed = $Passed
        Detail = $Detail
    })
    if ($Passed) {
        Write-Host "[PASS] $Name" -ForegroundColor Green
    }
    else {
        Write-Host "[FAIL] $Name $Detail" -ForegroundColor Red
    }
}

$cmake = (Get-Command cmake -ErrorAction Stop).Source
$ctest = (Get-Command ctest -ErrorAction Stop).Source
$dotnet = (Get-Command dotnet -ErrorAction Stop).Source

Write-Host "============================================================"
Write-Host " MicrostructureStudio - Complete Correctness Test Suite"
Write-Host "============================================================"
Write-Host "Configuration : $Configuration"
Write-Host "Build directory: $buildPath"
Write-Host "Benchmarks and profiling are intentionally excluded."

try {
    Invoke-Checked $cmake @(
        "-S", $repoRoot,
        "-B", $buildPath,
        "-DBUILD_TESTING=ON"
    ) "Configure test build"

    Invoke-Checked $cmake @(
        "--build", $buildPath,
        "--config", $Configuration,
        "--target",
        "MicrostructureCore",
        "MicrostructureCoreTests",
        "MicrostructureCoreRenderingTests",
        "MicrostructureCoreTilePruningSupportTests",
        "MicrostructureCoreKernelBenchmarkTests"
    ) "Build native correctness targets"
}
catch {
    Write-Host ""
    Write-Host "[FATAL] Test configuration/build could not complete: $_" -ForegroundColor Red
    exit 1
}

$nativeTests = @(
    @{ Name = "Native deterministic reference"; Pattern = "MicrostructureCore[.]DeterministicReference" },
    @{ Name = "Rendering equivalence"; Pattern = "MicrostructureCore[.]RenderingEquivalence" },
    @{ Name = "Spatial tile-pruning support"; Pattern = "MicrostructureCore[.]TilePruningSupport" },
    @{ Name = "Standalone kernel contracts"; Pattern = "MicrostructureCore[.]KernelBenchmarkContracts" }
)

foreach ($test in $nativeTests) {
    try {
        Invoke-Checked $ctest @(
            "--test-dir", $buildPath,
            "-C", $Configuration,
            "-R", $test.Pattern,
            "--output-on-failure"
        ) $test.Name
        Add-Result $test.Name $true
    }
    catch {
        Add-Result $test.Name $false $_.Exception.Message
    }
}

$nativeBin = Join-Path $buildPath "native_bin"
if (-not (Test-Path (Join-Path $nativeBin "MicrostructureCore.dll"))) {
    Add-Result "Managed application tests" $false "Native DLL not found at $nativeBin"
}
else {
    $oldPath = $env:PATH
    try {
        $env:PATH = "$nativeBin;$oldPath"
        Invoke-Checked $dotnet @(
            "run",
            "--project", (Join-Path $PSScriptRoot "managed\MicrostructureStudio.ManagedTests.csproj"),
            "--configuration", $Configuration
        ) "Managed application tests"
        Add-Result "Managed application tests" $true
    }
    catch {
        Add-Result "Managed application tests" $false $_.Exception.Message
    }
    finally {
        $env:PATH = $oldPath
    }
}

Write-Host ""
Write-Host "============================================================"
Write-Host " Test Summary"
Write-Host "============================================================"
foreach ($result in $results) {
    if ($result.Passed) {
        Write-Host ("[PASS] " + $result.Name) -ForegroundColor Green
    }
    else {
        Write-Host ("[FAIL] " + $result.Name + " - " + $result.Detail) -ForegroundColor Red
    }
}

$passedCount = @($results | Where-Object Passed).Count
$failedCount = $results.Count - $passedCount
Write-Host ""
Write-Host "Total: $($results.Count) | Passed: $passedCount | Failed: $failedCount"

if ($failedCount -gt 0) {
    Write-Host "SOME TESTS FAILED" -ForegroundColor Red
    exit 1
}

Write-Host "ALL CORRECTNESS TESTS PASSED" -ForegroundColor Green
exit 0
