@echo off
rem Sets UE to the folder of Unreal Engine 5.9, or leaves it empty.
set "UE="
for /f "tokens=2,*" %%A in ('reg query "HKLM\SOFTWARE\EpicGames\Unreal Engine\5.9" /v InstalledDirectory 2^>nul ^| find "InstalledDirectory"') do set "UE=%%B"
if defined UE if exist "%UE%\Engine\Build\BatchFiles\Build.bat" goto :eof
set "UE=C:\Program Files\Epic Games\UE_5.9"
if exist "%UE%\Engine\Build\BatchFiles\Build.bat" goto :eof
set "UE=D:\Epic Games\UE_5.9"
if exist "%UE%\Engine\Build\BatchFiles\Build.bat" goto :eof
set "UE=%USERPROFILE%\Epic Games\UE_5.9"
if exist "%UE%\Engine\Build\BatchFiles\Build.bat" goto :eof
rem A folder typed in earlier is remembered here.
set "UE="
if exist "%~dp0EnginePath.txt" set /p "UE=" < "%~dp0EnginePath.txt"
if defined UE if exist "%UE%\Engine\Build\BatchFiles\Build.bat" goto :eof
set "UE="
echo.
echo I could not find Unreal Engine 5.9.
echo If it is installed, paste the full path of its UE_5.9 folder below. If not, press Enter and see Docs\BUILDING.md, step 1.
set /p "UE=UE_5.9 folder: "
if defined UE set "UE=%UE:"=%"
if defined UE if exist "%UE%\Engine\Build\BatchFiles\Build.bat" goto remember
set "UE="
echo That folder does not contain Unreal Engine 5.9.
goto :eof

:remember
>"%~dp0EnginePath.txt" echo %UE%
