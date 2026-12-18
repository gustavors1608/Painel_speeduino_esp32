# Painel Brasília

Painel digital para uma VW Brasília com motor a ar turbo e injeção **Speeduino**.
Um **ESP32** lê os dados da Speeduino por **Bluetooth** e mostra tudo numa tela
**ILI9488 de 480x320** (SPI), com avisos por prioridade no estilo das injeções programáveis.

Inclui um **simulador para Windows** que roda o mesmo firmware no PC, com uma Speeduino
simulada, para testar o visual e os avisos sem gravar no ESP32, inclusive na velocidade estimada do ESP32.

> Estado: o firmware compila para o ESP32 e foi testado no simulador e no emulador do ESP32 (QEMU), mas ainda
> não rodou na placa de verdade.

![Painel em funcionamento](docs/normal.png)

## O que aparece na tela

- **Três relógios:** lambda, pressão do turbo (bar, com marca de pico) e pressão de óleo.
- **Cinco cartões:** temperatura do cabeçote, temperatura do óleo, pressão de combustível, ar e bateria.
- **Luzes-espia no topo:** ECU, sincronismo, óleo, temperatura, combustível, turbo, mistura, bateria e injeção;
  depois, launch, flat shift e corte de giro; à direita, o mapa ativo (SPT ou ECO).
- O conta-giros é analógico e fica fora da tela. Os 5 LEDs WS2811 fazem o shift light.

| Partida | Atenção | Crítico | Sem ECU |
|---|---|---|---|
| ![](docs/partida_esqueleto.png) | ![](docs/atencao.png) | ![](docs/critico.png) | ![](docs/sem_ecu.png) |

## Avisos

O mais grave sempre ganha a tela. Dentro de cada nível vale a ordem da lista.

**Crítico (vermelho):** a tela escurece, a moldura vermelha pisca e uma caixa grande mostra o problema e o valor.
Ordem: pressão de óleo, perda de sincronismo, pressão de combustível, overboost, cabeçote, óleo, mistura pobre.
A luz de injeção do topo e os LEDs de shift piscam em vermelho, no mesmo ritmo da moldura da tela e com 50% de brilho para não ofuscar (`BRILHO_LED_CRITICO` no `config.h`).

**Atenção (amarelo):** a leitura fica amarela e uma faixa amarela mostra o valor. Com vários avisos, aparece o
mais grave e um "+N".

**Acionamento:** troca de mapa (ECO/SPORT), launch e ECU conectada mostram uma faixa com barra de tempo de 5 s;
depois fica só o indicador no topo. Flat shift e corte de giro só acendem o ícone.

**Sem comunicação com a ECU:** depois de 1 s sem pacotes, os valores viram "--" e aparece a faixa vermelha.

Um aviso só entra depois de 0,8 s (atenção) ou 0,3 s (crítico) com a leitura fora do limite, e só sai depois de
1,5 s normal. Pressões só são vigiadas com o motor ligado há mais de 3 s.

### Limites iniciais

| Leitura | Atenção | Crítico |
|---|---|---|
| Pressão de óleo | abaixo de 1,5 bar acima de 2500 rpm | abaixo de 1,0 bar |
| Combustível menos turbo | abaixo de 2,6 bar | abaixo de 2,2 bar |
| Turbo | acima de 1,35 bar | acima de 1,60 bar |
| Cabeçote | 190 °C | 215 °C |
| Temperatura do óleo | 120 °C | 135 °C |
| Lambda (turbo acima de 0,2 bar) | acima de 0,90 | acima de 1,00 |
| Bateria | abaixo de 12,0 V ou acima de 15,2 V | |
| Ar | 60 °C | |
| Sincronismo | | qualquer perda com o motor girando |

Todos ficam em [`src/config.h`](src/config.h), junto com os tempos, o endereço Bluetooth e os índices do pacote.

## Hardware

| Item | Detalhe |
|---|---|
| Placa | ESP32 DevKit (esp32dev) |
| Tela | ILI9488 480x320 SPI: CS 15, DC 2, RST 4, MOSI 23, SCLK 18, MISO 19 (Setup21 da TFT_eSPI) |
| LEDs | 5 x WS2811 no pino 22 |
| ECU | Speeduino com módulo Bluetooth, comando `'A'` |

Sensores na Speeduino: rotação 60-2 (VR), fase Hall, MAP interno, TPS, temperatura do ar, do cabeçote e do óleo,
pressão de óleo e de combustível (PS-10), sonda lambda banda larga, chave de mapa Sport/Eco e embreagem.

## Como gravar no ESP32

1. Abra a pasta no VS Code com PlatformIO.
2. Em `src/config.h`, coloque o endereço MAC do Bluetooth da sua Speeduino em `MAC_SPEEDUINO`.
3. Confira os índices `PK_*` do pacote `'A'` para a versão do firmware da sua Speeduino
   (principalmente temperatura do óleo e pressões).
4. **Upload**. O `platformio.ini` já usa a partição `huge_app.csv`, porque o Bluetooth clássico ocupa bastante espaço.

Build conferido com o core Arduino-ESP32 2.0.17: usa uns 1,29 MB de flash (de 3 MB) e 45 KB de RAM fixa,
mais 30 KB do buffer de desenho. As versões da plataforma e da FastLED ficam travadas no `platformio.ini`.

### Robustez

- **Watchdog**: se o loop (tela, avisos, LEDs) ficar 5 s parado, o ESP32 reinicia sozinho (`WDT_SEGUNDOS` no `config.h`).
- **Bluetooth**: a conexão com a Speeduino roda numa tarefa separada, então a tela não congela enquanto tenta
  conectar (a tentativa pode levar até 10 s) e reconecta sozinha se cair.
- **Pacotes**: depois de cada resposta, espera a linha ficar em silêncio antes do próximo pedido, para nunca
  ler um pacote deslocado (o comando `'A'` não tem checksum). O Bluetooth também é atendido entre as faixas
  do desenho, para os dados não atrasarem enquanto a tela é redesenhada.
- **Memória**: nada de `String` nem alocação durante o uso; só o buffer de desenho é alocado, uma vez, na partida.
- **Monitor serial** (115200): na partida mostra o motivo do último reset (queda de tensão, watchdog, erro) e,
  a cada 10 s, quadros por segundo, quadro mais lento, memória livre e quanto sobra da pilha do loop.

## Como o desenho funciona

A tela inteira é descrita numa struct `Cena`. A cada quadro o firmware monta a cena nova, compara com a que
está na tela e redesenha só os retângulos que mudaram. Cada retângulo é montado num buffer de 480 x 32 pixels
(`TFT_eSprite`, 30 KB) com tudo o que estiver por baixo e enviado pronto, então nada pisca.

- Fontes e ícones têm 16 níveis de transparência, para bordas suaves; são gerados por
  [`ferramentas/gerar_recursos.py`](ferramentas/gerar_recursos.py) a partir da FreeSans e dos ícones SVG.
- A ILI9488 por SPI recebe 3 bytes por pixel: a tela inteira custa uns 92 ms a 40 MHz, por isso o redesenho parcial.
- Quando um relógio só muda o ponteiro ou o número, só esses pedaços são redesenhados (e não o relógio inteiro).
- O fundo degradê e os pixels suavizados são escritos direto no buffer, e o fundo não é calculado embaixo dos
  relógios. Na TFT_eSPI local, `drawArc` e `fillSmoothCircle` pulam as linhas fora da faixa sendo desenhada.
- Velocidade estimada no ESP32 (desenho medido no QEMU + SPI a 40 MHz): uns 20 quadros por segundo com os
  relógios mexendo (eram 4 a 6 antes da otimização). O simulador reproduz essa velocidade (tecla `V`).

## Estrutura

```
platformio.ini
src/            firmware (main.cpp, config.h, fontes.h, icones.h)
lib/            TFT_eSPI já configurada para a ILI9488 (Setup21), com 2 ajustes de velocidade
ferramentas/    gerador de fontes e ícones
simulador/      simulador de PC (veja simulador/LEIA-ME.md)
  medir_esp32/  medição do tempo de desenho no emulador do ESP32 (QEMU)
docs/           imagens
legado/         firmware anterior, para referência
```

## Simulador

No Windows, dê dois cliques em `simulador/compilar_e_rodar.bat`. Na primeira vez ele pede o
[w64devkit](https://github.com/skeeto/w64devkit/releases) (é só extrair dentro da pasta `simulador`).
As teclas 1 a 9 ligam falhas, X troca o mapa e 0 limpa tudo. A tecla V liga ou desliga a velocidade do ESP32:
ao abrir, o simulador mede o próprio PC e atrasa o processamento para ficar parecido com o ESP32 (é uma
estimativa; o monitor serial do ESP32 mostra o número real). Detalhes em [`simulador/LEIA-ME.md`](simulador/LEIA-ME.md).

## Licença

Código do painel: MIT. A TFT_eSPI tem a licença dela em `lib/TFT_eSPI-master/license.txt`.
As fontes são derivadas da GNU FreeFont (GPL com exceção de fontes).
