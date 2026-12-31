@echo off
rem ============================================================
rem  MicrostructureStudio - Run All Application and Documentation Tests
rem
rem  Place this file in the repository root and execute it.
rem
rem  Test groups:
rem      1. Application and native correctness tests
rem      2. Documentation tests
rem
rem  Exit codes:
rem      0 = Both test runners passed
rem      1 = One or more test runners failed or were missing
rem ============================================================

setlocal EnableExtensions DisableDelayedExpansion
cd /d "%~dp0" || exit /b 1

set /a PASSED=0
set /a FAILED=0
set "FAILED_LIST="

echo.
echo ============================================================
echo  MicrostructureStudio - Full Test Suite
echo ============================================================
echo.

rem ------------------------------------------------------------
rem  1. Application and native correctness tests
rem ------------------------------------------------------------

echo.
echo ============================================================
echo  Running application and native correctness tests
echo ============================================================

if not exist "tests\run-all-tests.cmd" (
    echo [MISSING] tests\run-all-tests.cmd
    set /a FAILED+=1
    set "FAILED_LIST=%FAILED_LIST% Application/native tests (missing runner)"
) else (
    call "tests\run-all-tests.cmd"
    set "TEST_RC=%ERRORLEVEL%"

    if not "%TEST_RC%"=="0" (
        echo [FAILED] Application and native correctness tests
        set /a FAILED+=1
        set "FAILED_LIST=%FAILED_LIST% Application/native tests"
    ) else (
        echo [PASSED] Application and native correctness tests
        set /a PASSED+=1
    )
)

rem ------------------------------------------------------------
rem  2. Documentation tests
rem ------------------------------------------------------------

echo.
echo ============================================================
echo  Running documentation tests
echo ============================================================

if not exist "Tests\Documentation\Run-Tests.cmd" (
    echo [MISSING] Tests\Documentation\Run-Tests.cmd
    set /a FAILED+=1
    set "FAILED_LIST=%FAILED_LIST% Documentation tests (missing runner)"
) else (
    call "Tests\Documentation\Run-Tests.cmd"
    set "TEST_RC=%ERRORLEVEL%"

    if not "%TEST_RC%"=="0" (
        echo [FAILED] Documentation tests
        set /a FAILED+=1
        set "FAILED_LIST=%FAILED_LIST% Documentation tests"
    ) else (
        echo [PASSED] Documentation tests
        set /a PASSED+=1
    )
)

rem ------------------------------------------------------------
rem  3. Final summary
rem ------------------------------------------------------------

echo.
echo ============================================================
echo  FINAL SUMMARY
echo ============================================================
echo.
echo  Passed groups : %PASSED%
echo  Failed groups : %FAILED%

if not "%FAILED_LIST%"=="" (
    echo.
    echo  Failed or missing groups:
    echo  %FAILED_LIST%
)

echo.
echo  Note:
echo  This runner executes application/native correctness tests
echo  and documentation tests. Benchmarks and profiling are
echo  intentionally excluded.
echo ============================================================

if %FAILED% GTR 0 (
    echo.
    echo [FAILED] One or more test groups failed.
    exit /b 1
)

echo.
echo [SUCCESS] All test groups passed.
exit /b 0
