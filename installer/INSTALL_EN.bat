@echo off
title BMW M5 E60
if not exist "%~dp0files\installer.ps1" (
  echo.
  echo   Extract the whole zip first, then start this file again.
) else (
  powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0files\installer.ps1" -Langue en %*
)
echo.
echo   Press any key to close.
pause >nul