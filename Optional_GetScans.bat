@echo off
setlocal
title Breakwater - photo-scanned textures
cd /d "%~dp0"
echo Downloads six free photo-scanned surfaces from polyhaven.com: concrete, rusted steel,
echo asphalt, grass, gravel and bark. All are CC0, free for any use.
echo 2_BuildContent.bat already does this by itself, so you only need this file
echo if you were offline then. Run 2_BuildContent.bat again afterwards.
echo.
pause
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Tools\GetScans.ps1"
pause
