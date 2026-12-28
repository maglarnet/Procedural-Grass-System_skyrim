@echo off
setlocal
cd /d "%~dp0"

set "VCVARS="
for %%E in (BuildTools Community Professional Enterprise) do (
    for %%P in ("%ProgramFiles(x86)%" "%ProgramFiles%") do (
        if not defined VCVARS if exist "%%~P\Microsoft Visual Studio\2022\%%E\VC\Auxiliary\Build\vcvars64.bat" (
            set "VCVARS=%%~P\Microsoft Visual Studio\2022\%%E\VC\Auxiliary\Build\vcvars64.bat"
        )
    )
)
if not defined VCVARS (
    echo ERROR: no Visual Studio 2022 found.
    exit /b 1
)
set "NMN_VCPKG=%VCPKG_ROOT%"
if "%NMN_VCPKG%"=="" set "NMN_VCPKG=C:\vcpkg"
if not exist "%NMN_VCPKG%\scripts\buildsystems\vcpkg.cmake" (
    echo ERROR: no vcpkg at "%NMN_VCPKG%". Set VCPKG_ROOT to its folder.
    exit /b 1
)
set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
call "%VCVARS%" >nul
if errorlevel 1 exit /b 1
rem vcvars64 may point VCPKG_ROOT at Visual Studio's own copy.
set "VCPKG_ROOT=%NMN_VCPKG%"
set "PATH=%PATH%;%ProgramFiles%\CMake\bin"

if not exist "extern\CommonLibSSE-NG\CMakeLists.txt" git submodule update --init --recursive --depth 1
if errorlevel 1 exit /b 1
cmake --preset release
if errorlevel 1 exit /b 1
cmake --build build/release
if errorlevel 1 exit /b 1
ctest --test-dir build/release --output-on-failure -j 5
exit /b %errorlevel%
