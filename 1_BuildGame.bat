@echo off
setlocal
title Breakwater - building the game code
cd /d "%~dp0"
call "%~dp0Tools\FindEngine.bat"
if not defined UE goto failed

rem Unreal refuses to compile while its editor is open.
tasklist /nh /fi "imagename eq UnrealEditor.exe" 2>nul | find /i "UnrealEditor.exe" >nul
if not errorlevel 1 goto editoropen

echo Compiling the game. The window stays quiet until it is finished.
echo.
call "%UE%\Engine\Build\BatchFiles\Build.bat" BreakwaterEditor Win64 Development -Project="%~dp0Breakwater.uproject" -WaitMutex -NoHotReload > "%~dp0BuildLog.txt" 2>&1
set "RESULT=%ERRORLEVEL%"
type "%~dp0BuildLog.txt"
if not "%RESULT%"=="0" goto failed

echo.
echo Done. Next: 2_BuildContent.bat
pause
exit /b 0

:editoropen
echo Unreal Editor is open. Close it, then run this again.
pause
exit /b 1

:failed
echo.
echo The build did not finish. The details are in BuildLog.txt. Send that file back in our chat and I can fix it.
pause
exit /b 1
