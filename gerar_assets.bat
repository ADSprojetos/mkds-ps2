@echo off
rem MKDS-PS2 - gerar assets da SUA ROM com um clique (Windows)
rem Uso: arraste o arquivo .nds para cima deste .bat, OU deixe a ROM
rem nesta pasta e de dois cliques. Gera a pasta assets\ aqui do lado.
setlocal
cd /d "%~dp0"
set "ROM=%~1"
if "%ROM%"=="" (
  for %%F in (*.nds) do set "ROM=%%F"
)
if "%ROM%"=="" (
  echo Nao achei nenhuma ROM .nds nesta pasta.
  echo Arraste o arquivo da ROM para cima deste gerar_assets.bat
  pause
  exit /b 1
)
echo ROM: %ROM%
where py >nul 2>nul
if %errorlevel%==0 (set "PY=py") else (set "PY=python")
%PY% -c "import numpy, PIL" 2>nul
if %errorlevel% neq 0 (
  echo Instalando numpy e Pillow ^(so na primeira vez^)...
  %PY% -m pip install numpy pillow
)
%PY% tools\extrator\converter.py "%ROM%" --saida assets
if %errorlevel% neq 0 (
  echo.
  echo Deu erro na conversao ^(veja a linha ERRO acima^). Tire uma foto desta janela e mande.
  pause
  exit /b 1
)
rem audsrv.irx dentro dos assets: rota 1 do audio (arquivo)
rem funciona mesmo se so a pasta assets for copiada (HD/ISO)
if exist "%~dp0audsrv.irx" copy /y "%~dp0audsrv.irx" assets\audsrv.irx >nul
echo.
echo PRONTO! Assets gerados: 32 pistas, 6 batalhas, 27 karts, pilotos animados (drivers/), contagem original (countdown.mk2m), audio por pista, vozes (audio/voice*.mk2a), fonte original (font.mk2f) e UI original (ui/*.mk2u).
echo.
echo PCSX2: deixe a pasta assets AO LADO do mkds-ps2.elf e ative
echo   Configuracoes ^> Emulacao ^> Host filesystem (marcar a caixa)
echo   Depois: Sistema ^> Iniciar arquivo ^> mkds-ps2.elf
echo OPL/PS2 real: copie a pasta assets INTEIRA (com tracks/, karts/, drivers/, audio/, ui/) para MKDSPS2/assets/ na raiz do HD.
echo.
pause
