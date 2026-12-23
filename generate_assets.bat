@echo off
rem MKDS-PS2 - generate assets from YOUR ROM with one click (Windows)
rem Usage: drag the .nds file onto this .bat, OR leave the ROM
rem in this folder and double-click. Writes the assets\ folder next to it.
setlocal
cd /d "%~dp0"
set "ROM=%~1"
if "%ROM%"=="" (
  for %%F in (*.nds) do set "ROM=%%F"
)
if "%ROM%"=="" (
  echo No .nds ROM found in this folder.
  echo Drag the ROM file onto this generate_assets.bat
  pause
  exit /b 1
)
echo ROM: %ROM%
where py >nul 2>nul
if %errorlevel%==0 (set "PY=py") else (set "PY=python")
%PY% -c "import numpy, PIL" 2>nul
if %errorlevel% neq 0 (
  echo Installing numpy and Pillow ^(first time only^)...
  %PY% -m pip install numpy pillow
)
%PY% tools\extractor\converter.py "%ROM%" --output assets
if %errorlevel% neq 0 (
  echo.
  echo Conversion failed ^(see the ERROR line above^). Take a photo of this window and send it.
  pause
  exit /b 1
)
rem audsrv.irx inside assets: audio route 1 (file)
rem works even if only the assets folder is copied (HDD/ISO)
if exist "%~dp0audsrv.irx" copy /y "%~dp0audsrv.irx" assets\audsrv.irx >nul
echo.
echo DONE! Assets generated: 32 tracks, 6 battle arenas, 27 karts, animated drivers (drivers/), original countdown (countdown.mk2m), per-track audio, voices (audio/voice*.mk2a), original font (font.mk2f) and original UI (ui/*.mk2u).
echo.
echo PCSX2: leave the assets folder NEXT TO mkds-ps2.elf and enable
echo   Settings ^> Emulation ^> Host filesystem (tick the box)
echo   Then: System ^> Start File ^> mkds-ps2.elf
echo OPL/real PS2: copy the WHOLE assets folder (with tracks/, karts/, drivers/, audio/, ui/) to MKDSPS2/assets/ at the HDD root.
echo.
pause
