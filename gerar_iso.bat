@echo off
rem MKDS-PS2 - gerar a ISO do jogo com um clique (Windows)
rem Uso: de dois cliques neste arquivo (usa a pasta assets e o
rem mkds-ps2.elf que estao aqui do lado), OU arraste a pasta assets
rem para cima dele. Cria o arquivo mkds-ps2.iso aqui do lado.
rem Antes disso, gere os assets da sua ROM com o gerar_assets.bat.
setlocal
cd /d "%~dp0"
set "ASSETS=%~1"
if "%ASSETS%"=="" set "ASSETS=%~dp0assets"
if not exist "%ASSETS%\manifest.txt" (
  if exist "%ASSETS%\assets\manifest.txt" set "ASSETS=%ASSETS%\assets"
)
if not exist "%ASSETS%\manifest.txt" (
  echo Nao achei a pasta assets ^(com manifest.txt dentro^).
  echo Primeiro rode o gerar_assets.bat arrastando a sua ROM .nds
  echo para cima dele. Depois de dois cliques neste gerar_iso.bat,
  echo ou arraste a pasta assets gerada para cima dele.
  pause
  exit /b 1
)
if not exist "%~dp0mkds-ps2.elf" (
  echo Nao achei o mkds-ps2.elf aqui do lado do gerar_iso.bat.
  echo Deixe os dois na mesma pasta e tente de novo.
  pause
  exit /b 1
)
where py >nul 2>nul
if %errorlevel%==0 (set "PY=py") else (set "PY=python")
if not exist "%~dp0audsrv.irx" if not exist "%ASSETS%\audsrv.irx" (
  echo Nao achei o audsrv.irx aqui do lado do gerar_iso.bat.
  echo Sem ele a ISO abre SEM SOM. Extraia o zip inteiro de novo
  echo ^(o audsrv.irx fica ao lado do mkds-ps2.elf^) e tente outra vez.
  pause
  exit /b 1
)
echo Gerando a ISO com os assets de: %ASSETS%
%PY% tools\empacotar_iso.py --assets "%ASSETS%" --elf "%~dp0mkds-ps2.elf" --saida "%~dp0mkds-ps2.iso"
if %errorlevel% neq 0 (
  echo.
  echo Deu erro ^(veja a linha ERRO acima^). Tire uma foto desta janela e mande.
  pause
  exit /b 1
)
echo.
echo PRONTO! Criado: mkds-ps2.iso ^(aqui do lado^)
echo PCSX2: Sistema ^> Iniciar disco ^> mkds-ps2.iso
echo OPL/PS2 real: copie o mkds-ps2.iso para a pasta DVD do HD e
echo   abra ele na lista de jogos do OPL.
echo Nao precisa mais da pasta assets solta p/ jogar pela ISO.
echo Uso pessoal: a ISO contem assets da sua ROM, nao distribua.
echo.
pause
