@echo off
setlocal
rem Run from a Windows checkout with UE 5.8 and the Visual Studio C++ toolchain.
if not defined UE_ROOT set "UE_ROOT=C:\Program Files\Epic Games\UE_5.8"
set "BUILD=%UE_ROOT%\Engine\Build\BatchFiles\Build.bat"
if not exist "%BUILD%" (
  echo Cannot find "%BUILD%". Set UE_ROOT to the Unreal installation.
  exit /b 2
)
for %%P in ("%~dp0..\unreal\Slonk.uproject") do set "PROJECT=%%~fP"
rem The game build catches editor-only references. Separate units catch missing includes.
for %%T in (SlonkEditor Slonk) do (
  call "%BUILD%" %%T Win64 Development -Project="%PROJECT%" -DisableUnity -WaitMutex -NoHotReloadFromIDE
  if errorlevel 1 exit /b 1
)
