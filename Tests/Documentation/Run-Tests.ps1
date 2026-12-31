$ErrorActionPreference = "Stop"
$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
Push-Location $repoRoot
try {
    python -m unittest discover -s Tests\Documentation -p "test_*.py" -v
    if ($LASTEXITCODE -ne 0) {
        throw "Documentation tests failed."
    }
}
finally {
    Pop-Location
}
