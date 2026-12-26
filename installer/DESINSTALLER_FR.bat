@echo off
title BMW M5 E60
cd /d "%~dp0"
if not exist "mods\_desinstallation\desinstaller.ps1" (
  echo.
  echo   Le dossier mods\_desinstallation manque. Relancez INSTALLER_FR.bat.
  echo   Appuyez sur une touche pour fermer.
  pause >nul
  exit /b 1
)
powershell -NoProfile -ExecutionPolicy Bypass -File "mods\_desinstallation\desinstaller.ps1" -Langue fr
if errorlevel 7 (echo.& echo   Appuyez sur une touche pour fermer.& pause >nul& del "UNINSTALL_EN.bat" "DESINSTALLER_FR.bat" 2>nul& exit)
echo.
echo   Appuyez sur une touche pour fermer.
pause >nul