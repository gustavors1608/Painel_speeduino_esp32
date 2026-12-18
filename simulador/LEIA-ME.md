# Simulador do painel (PC)

Roda o **mesmo `src/main.cpp` do ESP32, sem nenhuma alteração**, numa janela do Windows.
A tela é desenhada pela **TFT_eSPI de verdade** (a da pasta `lib`) e o simulador emula o
controlador ILI9488 (480x320) byte a byte. O que aparece na janela é o que vai aparecer no display.

Também simula:
- o **tempo do SPI a 40 MHz**, como no ESP32, para as animações rodarem na velocidade real de envio;
- os **5 LEDs do shift light** (FastLED), desenhados acima da tela;
- a **Speeduino**: responde ao comando `'A'` pelo "Bluetooth" com um roteiro de 60 s
  (ignição, partida, marcha lenta, launch, arrancada com trocas, cruzeiro);
- `millis()`, `delay()` e `Serial.print()` (aparece no console).
- a **velocidade do processador do ESP32** (tecla `V` liga e desliga). O PC é dezenas de vezes mais rápido,
  então, ao abrir, o simulador cronometra o desenho do painel neste PC, compara com o tempo medido para o
  ESP32 (veja [`medir_esp32`](medir_esp32/LEIA-ME.md)) e passa a esticar o tempo de processamento na mesma
  proporção. O painel lateral mostra o fator e os quadros por segundo que chegam na tela.
  É uma estimativa (deve ficar um pouco otimista); o monitor serial do ESP32 de verdade dá o número real.

## Como usar (Windows)

Dê dois cliques em `compilar_e_rodar.bat`. Ele compila o firmware para o PC e abre o simulador.

Na primeira vez, se aparecer "Nao encontrei o compilador g++":
1. Baixe o **w64devkit** (`w64devkit-x64-….exe`) em https://github.com/skeeto/w64devkit/releases
2. Execute e extraia a pasta `w64devkit` **dentro desta pasta `simulador`**.
3. Rode o `compilar_e_rodar.bat` de novo. Não precisa instalar nada.

Opções: `build\simulador.exe --escala 3` (zoom 1 a 4), `--nitido` (mostra os pixels exatos, em blocos; o padrão é ampliação suave, mais parecida com a tela real de 3,5") e `--spi-mhz 0` (desliga o limite do SPI), `--velocidade-pc` (abre com a velocidade do ESP32 desligada) e `--ajuste-cpu 1.3` (ESP32 30% mais lento que a estimativa, para acertar com o número real).

## Teclas

| Tecla | Ação |
|---|---|
| Espaço | pausa / continua |
| M | alterna roteiro automático / controle manual |
| ↑ ↓ | RPM −/+ 250 (modo manual) |
| ← → | MAP −/+ 10 kPa (modo manual) |
| X | chave de mapa Sport/Eco |
| L | liga/desliga o bit de erro da ECU |
| T | esquenta motor e óleo |
| R | reinicia o roteiro |
| 1 a 9 | liga/desliga uma falha (abaixo); 0 limpa todas |
| I ou F5 | liga a chave de novo: reinicia o ESP32 do zero e mostra a partida |
| P ou F12 | salva a imagem da tela em `capturas\` |
| V | velocidade do ESP32 liga/desliga (desligada = velocidade do PC) |

Falhas: 1 pressão de óleo, 2 mistura pobre, 3 overboost, 4 pressão de combustível,
5 cabeçote quente, 6 óleo quente, 7 bateria baixa, 8 perda de sincronismo, 9 ECU para de responder.

## Linux / testes automáticos

`./compilar_teste_linux.sh` gera `build/sim_teste`, que roda sem janela e grava quadros em BMP:

```
./build/sim_teste --sem-janela /tmp/quadros --teclas 20000:51 --capturar 3000,22000 --duracao 23000
```

`--teclas ms:codigo` aperta teclas em instantes fixos (códigos em `core/speeduino_fake.h`; falha n = 50 + n).
Compile com `-DSIMULADOR_LOG` para ver no console os quadros por segundo e os avisos de acionamento.

## Observações

- Em `lib/TFT_eSPI-master/Processors/TFT_eSPI_Generic.c` (usado só no PC) a ordem dos bytes do
  `pushPixels` foi ajustada para seguir a mesma convenção do ESP32. O build do ESP32 não usa esse arquivo.
- O simulador é ligado com endereço de memória baixo porque a TFT_eSPI guarda alguns ponteiros em 32 bits.
