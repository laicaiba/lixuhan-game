@echo off
REM ============================================================
REM  build.bat  -  build VOID DEVOURER (C++ console game)
REM                uses the MSVC compiler shipped with VS 2026
REM
REM  usage : double-click this file, or run: build.bat
REM  output: void_devourer.exe
REM
REM  MinGW / g++ equivalent:
REM      g++ -O2 -std=c++17 -static void_devourer.cpp -o void_devourer.exe
REM ============================================================
setlocal enabledelayedexpansion
cd /d "%~dp0"

REM --- locate MSVC toolchain (newest version wins) ---
set "VS=C:\Program Files\Microsoft Visual Studio\18\Community"
set "MSVC="
for /d %%d in ("%VS%\VC\Tools\MSVC\*") do set "MSVC=%%d"

REM --- locate Windows SDK ---
set "SDK=C:\Program Files (x86)\Windows Kits\10"
set "SDKVER="
for /d %%d in ("%SDK%\Include\*") do set "SDKVER=%%~nxd"

if "%MSVC%"=="" (
    echo [build.bat] MSVC not found. Install "Desktop development with C++".
    exit /b 1
)

set "PATH=%MSVC%\bin\Hostx64\x64;%PATH%"
set "INCLUDE=%MSVC%\include;%SDK%\Include\%SDKVER%\ucrt;%SDK%\Include\%SDKVER%\shared;%SDK%\Include\%SDKVER%\um"
set "LIB=%MSVC%\lib\x64;%SDK%\Lib\%SDKVER%\ucrt\x64;%SDK%\Lib\%SDKVER%\um\x64"

REM /utf-8 : parse source as UTF-8 (Chinese text in game)
REM /MT    : static C runtime, exe runs anywhere without DLLs
REM /O2    : optimize
cl /nologo /utf-8 /std:c++17 /EHsc /O2 /MT void_devourer.cpp /Fe:void_devourer.exe /Fo:void_devourer.obj user32.lib

if errorlevel 1 (
    echo.
    echo [build.bat] BUILD FAILED.
    exit /b 1
)
echo.
echo [build.bat] BUILD OK  --^>  void_devourer.exe
echo [build.bat] Double-click the exe to play.
endlocal
