@echo off
setlocal
title Breakwater - making a standalone game
cd /d "%~dp0"
call "%~dp0Tools\FindEngine.bat"
if not defined UE goto failed
if not exist "%~dp0Content\Maps\Breakwater.umap" goto nomap
echo Packaging a standalone version into the Packaged folder. This is slow the first time.
call "%UE%\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun -project="%~dp0Breakwater.uproject" -platform=Win64 -clientconfig=Shipping -build -cook -stage -pak -iostore -compressed -prereqs -archive -archivedirectory="%~dp0Packaged" -noP4 -utf8output > "%~dp0PackageLog.txt" 2>&1
if errorlevel 1 goto failed
echo Done. Run Packaged\Windows\Breakwater.exe
pause
exit /b 0

:nomap
echo Run 1_BuildGame.bat and 2_BuildContent.bat first.
pause
exit /b 1

:failed
echo Packaging did not finish. Send PackageLog.txt back in our chat.
pause
exit /b 1
