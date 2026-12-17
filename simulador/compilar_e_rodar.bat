@echo off
rem ==========================================================
rem  Simulador do Painel Brasilia - compila e abre no PC
rem  Usa o ..\src\main.cpp do firmware sem nenhuma alteracao.
rem ==========================================================
setlocal
cd /d "%~dp0"

where g++ >nul 2>nul
if errorlevel 1 (
  if exist "%~dp0w64devkit\bin\g++.exe" (
    set "PATH=%~dp0w64devkit\bin;%PATH%"
  ) else (
    echo.
    echo  Nao encontrei o compilador g++.
    echo  1. Baixe o w64devkit-x64 ^(.exe autoextraivel^) em:
    echo     https://github.com/skeeto/w64devkit/releases
    echo  2. Extraia a pasta "w64devkit" aqui dentro da pasta "simulador".
    echo  3. Rode este arquivo de novo.
    echo.
    pause
    exit /b 1
  )
)

if not exist build mkdir build
set FLAGS=-std=gnu++17 -O2 -w -fno-extended-identifiers -Icompat -Icore -I..\lib\TFT_eSPI-master
rem Endereco de imagem baixo: a TFT_eSPI guarda alguns ponteiros em 32 bits
set LINK=-static -Wl,--image-base=0x10000000 -Wl,--disable-dynamicbase -Wl,--disable-high-entropy-va -lgdi32 -lwinmm

rem A biblioteca TFT_eSPI so e compilada na primeira vez (demora uns segundos)
if not exist build\tft_espi_v2.o (
  echo Compilando a TFT_eSPI ^(so na primeira vez^)...
  g++ %FLAGS% -c ..\lib\TFT_eSPI-master\TFT_eSPI.cpp -o build\tft_espi_v2.o
  if errorlevel 1 goto erro
)

echo Compilando o firmware e o simulador...
g++ %FLAGS% ..\src\main.cpp core\sim_core.cpp core\speeduino_fake.cpp core\sim_injecao_nenhuma.cpp core\sim_windows.cpp build\tft_espi_v2.o -o build\simulador.exe %LINK%
if errorlevel 1 goto erro

echo Abrindo o simulador...
start "" build\simulador.exe %*
exit /b 0

:erro
echo.
echo  Erro na compilacao. Veja as mensagens acima.
pause
exit /b 1
