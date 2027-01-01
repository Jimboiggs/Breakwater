@echo off
setlocal
title Breakwater - making a standalone game
cd /d "%~dp0"
call "%~dp0Tools\FindEngine.bat"
if not defined UE goto failed
if not exist "%~dp0Content\Maps\Breakwater.umap" goto nomap
if exist "%~dp0Packaged\New" rmdir /s /q "%~dp0Packaged\New"
echo Packaging a standalone version into the Packaged folder. This is slow the first time.
call "%UE%\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun -project="%~dp0Breakwater.uproject" -platform=Win64 -clientconfig=Shipping -build -cook -stage -pak -iostore -compressed -prereqs -nodebuginfo -archive -archivedirectory="%~dp0Packaged\New" -noP4 -utf8output > "%~dp0PackageLog.txt" 2>&1
if errorlevel 1 goto failed
if not exist "%~dp0Packaged\New\Windows\Breakwater.exe" goto failed
rem Swapped in whole, so nothing from an older build is left among it.
if exist "%~dp0Packaged\Windows" rmdir /s /q "%~dp0Packaged\Windows"
if exist "%~dp0Packaged\Windows" goto busy
move "%~dp0Packaged\New\Windows" "%~dp0Packaged\Windows" >nul
if errorlevel 1 goto busy
rmdir "%~dp0Packaged\New"
echo The game is ready: Packaged\Windows\Breakwater.exe
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Tools\MakeZip.ps1"
if errorlevel 1 echo The game itself is fine. Only the zip is missing.
pause
exit /b 0

:nomap
echo Run 1_BuildGame.bat and 2_BuildContent.bat first.
pause
exit /b 1

:busy
echo The new build finished, but something is still using the old one in Packaged\Windows.
echo Close the game and any window open on that folder, then run this again. It is quicker the second time.
pause
exit /b 1

:failed
echo Packaging did not finish. The reason is in PackageLog.txt.
pause
exit /b 1
