@echo off
title BMW M5 E60
cd /d "%~dp0"
if not exist "mods\_desinstallation\desinstaller.ps1" (
  echo.
  echo   The folder mods\_desinstallation is missing. Run INSTALL_EN.bat again.
  echo   Press any key to close.
  pause >nul
  exit /b 1
)
powershell -NoProfile -ExecutionPolicy Bypass -File "mods\_desinstallation\desinstaller.ps1" -Langue en
if errorlevel 7 (echo.& echo   Press any key to close.& pause >nul& del "UNINSTALL_EN.bat" "DESINSTALLER_FR.bat" 2>nul& exit)
echo.
echo   Press any key to close.
pause >nul