@echo off
if not defined UE_ROOT (
  echo Set UE_ROOT to your Unreal Engine 5.9 installation directory first.
  exit /b 1
)
if not exist "%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor.exe" (
  echo Unreal Editor not found at UE_ROOT.
  exit /b 1
)
start "" "%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor.exe" "%~dp0ClansGAME.uproject" /Game/CLANS/Maps/L_OpenEdition -game -windowed -ResX=1280 -ResY=720
