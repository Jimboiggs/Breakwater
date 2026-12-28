@echo off
setlocal
title Breakwater - building content and the maps
cd /d "%~dp0"
call "%~dp0Tools\FindEngine.bat"
if not defined UE goto failed
if not exist "%~dp0Binaries\Win64\UnrealEditor-Breakwater.dll" goto nocode

echo This imports the models, textures, animations and sounds, then builds the thirteen maps and the firing range.
echo It replaces the generated folders inside Content, including any changes you made to them in the editor.
echo It starts by downloading six free photo-scanned surfaces from polyhaven.com. If you are offline it uses its own.
echo The first run is slow and I have not been able to time it. As long as text keeps scrolling, it is working.
echo.
pause

powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Tools\GetScans.ps1"
echo.

for %%D in (Weapons Animation Characters Audio Effects Materials Textures Environment Vehicles Maps) do if exist "%~dp0Content\%%D" rmdir /s /q "%~dp0Content\%%D"
if exist "%~dp0SetupReport.txt" del "%~dp0SetupReport.txt"

"%UE%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%~dp0Breakwater.uproject" -run=BWSetup -unattended -nopause -nosplash -AllowCommandletRendering -stdout -abslog="%~dp0ContentLog.txt"

echo.
if not exist "%~dp0SetupReport.txt" goto failed
type "%~dp0SetupReport.txt"
echo.
find "FAIL" "%~dp0SetupReport.txt" >nul
if not errorlevel 1 goto partly
find "== Result" "%~dp0SetupReport.txt" >nul
if errorlevel 1 goto failed
echo Everything passed. Next: 3_Play.bat
pause
exit /b 0

:partly
echo Some checks failed. The game may still start. Send SetupReport.txt back in our chat and I can fix them.
pause
exit /b 2

:nocode
echo Run 1_BuildGame.bat first.
pause
exit /b 1

:failed
echo The content build stopped early. Send SetupReport.txt, if there is one, and ContentLog.txt back in our chat.
pause
exit /b 1
