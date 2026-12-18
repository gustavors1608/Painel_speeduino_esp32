#!/bin/sh
# Build sem janela (Linux/macOS), usado para testes automáticos: grava quadros em BMP.
# Exemplo: ./compilar_teste_linux.sh && ./build/sim_teste --sem-janela /tmp/quadros --capturar 3000,8000 --duracao 9000
# Teclas programadas: --teclas ms:codigo,... (códigos em core/speeduino_fake.h; falha n = 50 + n)
set -e
cd "$(dirname "$0")"
mkdir -p build
F="-std=gnu++17 -O2 -w -fno-extended-identifiers -no-pie -Icompat -Icore -I../lib/TFT_eSPI-master"
[ -f build/tft_espi_linux_v3.o ] || g++ $F -c ../lib/TFT_eSPI-master/TFT_eSPI.cpp -o build/tft_espi_linux_v3.o
g++ $F ../src/main.cpp core/sim_core.cpp core/speeduino_fake.cpp core/sim_injecao_nenhuma.cpp core/sim_calibra.cpp core/sim_sem_janela.cpp build/tft_espi_linux_v3.o -o build/sim_teste
