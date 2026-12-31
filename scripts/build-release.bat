@echo off
rem ---------------------------------------------------------------------------
rem Nordic Widgets - Release build (Visual Studio 2022, x64, static CRT /MT)
rem Output: build-release\Release\NordicWidgets.exe
rem ---------------------------------------------------------------------------
setlocal
cd /d "%~dp0\.."

where cmake >nul 2>nul
if errorlevel 1 (
    echo [error] CMake was not found in PATH. Install CMake 3.20+ and the "Desktop development with C++" workload of Visual Studio 2022.
    exit /b 1
)

cmake -S . -B build-release -G "Visual Studio 17 2022" -A x64 -DNW_STATIC_CRT=ON -DNW_BUILD_TESTS=ON
if errorlevel 1 exit /b 1

cmake --build build-release --config Release --parallel
if errorlevel 1 exit /b 1

echo.
echo Built: build-release\Release\NordicWidgets.exe
echo Tests: build-release\Release\NordicLogicTests.exe  (run it to check the JSON / calendar logic)
endlocal
