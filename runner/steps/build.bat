@echo off
REM ===========================================================================
REM  Build one step of the Neon Runner tutorial.
REM
REM    build.bat step01_window step01
REM    build.bat step07_full   step07
REM
REM  Requires Visual Studio (vcvars64.bat). Adjust VS_PATH below if needed.
REM ===========================================================================
setlocal enabledelayedexpansion

set "VS_PATH=C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"

set FOLDER=%1
set SRC=%2

if "%FOLDER%"=="" goto usage
if "%SRC%"=="" goto usage

if not exist "%VS_PATH%" (
    echo ERROR: vcvars64.bat not found at:
    echo   %VS_PATH%
    echo Please edit VS_PATH at the top of this script.
    exit /b 1
)

call "%VS_PATH%" >nul 2>&1

pushd "%~dp0%FOLDER%"

cl /nologo /utf-8 /EHsc /O2 /W3 /D_CRT_SECURE_NO_WARNINGS %SRC%.cpp ^
   /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib winmm.lib /OUT:Step.exe

set RC=!errorlevel!
if exist %SRC%.obj del %SRC%.obj
popd

if "!RC!"=="0" (
    echo.
    echo BUILD OK  --^>  %FOLDER%\Step.exe
) else (
    echo.
    echo BUILD FAILED  ^(exit code !RC!^)
)
exit /b !RC!

:usage
echo Usage: build.bat ^<folder^> ^<source-name-without-extension^>
echo Example: build.bat step01_window step01
exit /b 1
