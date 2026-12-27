@echo off
setlocal
title Breakwater - photo-scanned textures
cd /d "%~dp0"
echo Downloads two sets of free photo-scanned textures from polyhaven.com:
echo concrete for the yard, and rusted steel for the containers. Both are CC0, free for any use.
echo The game already includes its own versions, so this step is optional.
echo Run it before 2_BuildContent.bat.
echo.
pause
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Tools\GetScans.ps1"
pause
