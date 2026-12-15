@echo off
rem SPDX-License-Identifier: GPL-3.0-or-later
rem CCDigitalRainScreenSaver - removes the screen saver (run as administrator)
setlocal

net session >nul 2>&1
if errorlevel 1 (
    echo Please run this script as administrator.
    pause
    exit /b 1
)

set "DEST=%SystemRoot%\System32"
if defined PROCESSOR_ARCHITEW6432 set "DEST=%SystemRoot%\Sysnative"

rem Deselect it if it is the active screen saver
for /f "tokens=2,*" %%a in ('reg query "HKCU\Control Panel\Desktop" /v SCRNSAVE.EXE 2^>nul ^| find /i "CCDigitalRainScreenSaver"') do (
    reg delete "HKCU\Control Panel\Desktop" /v SCRNSAVE.EXE /f >nul
)

if exist "%DEST%\CCDigitalRainScreenSaver.scr" del /f "%DEST%\CCDigitalRainScreenSaver.scr"

choice /m "Also delete the settings"
if not errorlevel 2 reg delete "HKCU\Software\CITRO Computer\CCDigitalRainScreenSaver" /f >nul 2>&1

echo CCDigitalRainScreenSaver removed.
pause
endlocal
