@echo off
rem SPDX-License-Identifier: GPL-3.0-or-later
rem CCDigitalRainScreenSaver - installs the screen saver to %SystemRoot%\System32 (run as administrator)
setlocal
cd /d "%~dp0"

net session >nul 2>&1
if errorlevel 1 (
    echo Please run this script as administrator.
    pause
    exit /b 1
)

set "ARCH=x64"
if /i "%PROCESSOR_ARCHITECTURE%"=="x86" if not defined PROCESSOR_ARCHITEW6432 set "ARCH=x86"
set "SRC=%ARCH%\CCDigitalRainScreenSaver.scr"
if not exist "%SRC%" set "SRC=bin\%ARCH%\CCDigitalRainScreenSaver.scr"
if not exist "%SRC%" (
    echo %SRC% not found.
    pause
    exit /b 1
)

rem From a 32-bit console, Sysnative is the real 64-bit System32
set "DEST=%SystemRoot%\System32"
if defined PROCESSOR_ARCHITEW6432 set "DEST=%SystemRoot%\Sysnative"

copy /y "%SRC%" "%DEST%\CCDigitalRainScreenSaver.scr" >nul || (echo Copy failed. & pause & exit /b 1)
echo CCDigitalRainScreenSaver installed to %DEST%.

rem Select it as the current screen saver and open the settings
reg add "HKCU\Control Panel\Desktop" /v SCRNSAVE.EXE /t REG_SZ /d "%SystemRoot%\System32\CCDigitalRainScreenSaver.scr" /f >nul
start "" control desk.cpl,,@screensaver
endlocal
