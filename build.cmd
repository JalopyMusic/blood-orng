@echo off
setlocal EnableExtensions DisableDelayedExpansion
cd /d "%~dp0" || exit /b 1
where py.exe >nul 2>&1
if not errorlevel 1 goto launcher
where python.exe 2>nul | findstr /i /v /l "WindowsApps" >nul
if errorlevel 1 (
    echo Install 64-bit Python 3.10 or newer from python.org with the launcher or add it to PATH. 1>&2
    exit /b 2
)
python.exe -I -B -X utf8 windows.py %*
exit /b %errorlevel%
:launcher
py.exe -3 -I -B -X utf8 windows.py %*
exit /b %errorlevel%
