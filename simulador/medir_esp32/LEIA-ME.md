# Medir o custo do desenho no ESP32 (QEMU)

O simulador usa `CICLOS_ESP32` (em `core/sim_calibra.cpp`) para saber quanto o ESP32 demora para
desenhar algumas cenas do painel. Esses números vêm daqui: o `medir_desenho.cpp` roda o desenho do
firmware (sem enviar para a tela) no **QEMU do ESP32** e conta as instruções de cada cena.

Resultado de 2026-12-18 (Arduino-ESP32 2.0.17, 240 MHz), antes e depois da otimização do desenho:

| Cena | Pixels | Antes | Depois |
|---|---|---|---|
| Tela inteira | 153.600 | 42,0 M ciclos (175 ms) | 19,6 M (82 ms) |
| Relógio do turbo | 38.809 | 18,3 M (76 ms) | 6,1 M (26 ms) |
| Relógio do lambda | 22.201 | 10,3 M (43 ms) | 3,6 M (15 ms) |
| Um cartão | 5.336 | 1,2 M (5 ms) | 0,9 M (4 ms) |
| Tela inteira com alerta crítico | 153.600 | 57,8 M (241 ms) | 25,4 M (106 ms) |

Além disso, agora um relógio que só mudou o ponteiro e o número redesenha uns 3 a 6 mil pixels em vez
de 22 a 39 mil.

Mais o envio pelo SPI a 40 MHz (3 bytes por pixel): a tela inteira leva mais uns 92 ms.

**Precisão:** o QEMU conta instruções, e o ESP32 real gasta um pouco mais de um ciclo por instrução
em média (contas de ponto flutuante, leituras da flash). Então o simulador tende a ser um pouco
**otimista**. Quando o painel rodar no ESP32 de verdade, o monitor serial mostra os quadros por segundo
reais; se forem diferentes do simulador, use `--ajuste-cpu` (por exemplo `--ajuste-cpu 1.3`).

## Como repetir a medição (Linux)

1. Crie uma pasta de sketch `medir/` com: `medir.ino` vazio, `medir_desenho.cpp`, `config.h`, `fontes.h`,
   `icones.h` e uma cópia de `src/main.cpp` com o nome `firmware_main.h`.
2. Compile com arduino-cli (core esp32 2.0.17, `PartitionScheme=huge_app`, `FlashMode=dio`), junte os
   binários com `esptool.py merge_bin` (bootloader 0x1000, partições 0x8000, boot_app0 0xe000, app 0x10000).
3. Rode no QEMU da Espressif com contagem de instruções:
   `qemu-system-xtensa -nographic -machine esp32 -icount shift=2 -drive file=flash.bin,if=mtd,format=raw`
4. As linhas `MEDIDA` mostram os ciclos de cada cena; copie para `CICLOS_ESP32`.
