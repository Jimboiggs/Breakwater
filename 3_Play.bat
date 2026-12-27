@echo off
setlocal
cd /d "%~dp0"
call "%~dp0Tools\FindEngine.bat"
if not defined UE goto failed
if not exist "%~dp0Content\Maps\Breakwater.umap" goto nomap
echo Starting Breakwater. The first start compiles shaders and is slow. Later ones are quick.
start "" "%UE%\Engine\Binaries\Win64\UnrealEditor.exe" "%~dp0Breakwater.uproject" -game -nosplash -log=Play.log
exit /b 0

:nomap
echo The map has not been built yet. Run 1_BuildGame.bat, then 2_BuildContent.bat.
:failed
pause
exit /b 1
