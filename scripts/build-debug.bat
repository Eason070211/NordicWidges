@echo off
rem ---------------------------------------------------------------------------
rem Nordic Widgets - Debug build (Visual Studio 2022, x64, static CRT /MTd)
rem Output: build-debug\Debug\NordicWidgets.exe
rem ---------------------------------------------------------------------------
setlocal
cd /d "%~dp0\.."

where cmake >nul 2>nul
if errorlevel 1 (
    echo [error] CMake was not found in PATH.
    exit /b 1
)

cmake -S . -B build-debug -G "Visual Studio 17 2022" -A x64 -DNW_STATIC_CRT=ON -DNW_BUILD_TESTS=ON
if errorlevel 1 exit /b 1

cmake --build build-debug --config Debug --parallel
if errorlevel 1 exit /b 1

echo.
echo Built: build-debug\Debug\NordicWidgets.exe
endlocal
