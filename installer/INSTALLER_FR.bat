@echo off
title BMW M5 E60
if not exist "%~dp0files\installer.ps1" (
  echo.
  echo   Decompressez tout le zip, puis relancez ce fichier.
) else (
  powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0files\installer.ps1" -Langue fr %*
)
echo.
echo   Appuyez sur une touche pour fermer.
pause >nul