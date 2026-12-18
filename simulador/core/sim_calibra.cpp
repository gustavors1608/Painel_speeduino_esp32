// Simulador: calibra a "velocidade do ESP32" para este PC.
//
// O processador do PC é dezenas de vezes mais rápido que o do ESP32, então sem isso o simulador
// mostra mais quadros por segundo do que a tela de verdade vai mostrar. Aqui o desenho de algumas
// cenas do firmware é cronometrado no PC e comparado com o custo das MESMAS cenas no ESP32,
// medido no QEMU do ESP32 (veja medir_esp32/LEIA-ME.md). A razão vira o fator que o simulador
// usa para esticar o tempo de processamento do loop.
//
// Este arquivo inclui uma segunda cópia do firmware (src/main.cpp) com outros nomes, só para
// poder chamar as funções de desenho direto, sem mexer no estado do firmware que está rodando.
#define setup setup_calibra
#define loop loop_calibra
#define tft tft_calibra
#define spr spr_calibra
#define SerialBT SerialBT_calibra
#define leds leds_calibra
#include "../../src/main.cpp"
#undef setup
#undef loop
#include <chrono>

// Ciclos do ESP32 a 240 MHz (instruções contadas no QEMU, firmware de 2026-12-18), para as cenas abaixo.
static const double CICLOS_ESP32[] = {42038323, 18263238, 10318178, 1181104, 57794580};

static void desenha_sem_spi(const Cena& c, int x0, int y0, int w, int h) {
  for (int y = y0; y < y0 + h; y += linhas_buf) {
    int hs = std::min(linhas_buf, y0 + h - y);
    CX0 = x0; CY0 = y; CX1 = x0 + w; CY1 = y + hs;
    spr.setViewport(-x0, -y, x0 + w, y + hs, true);
    fundo_preto = c.preto;
    desenha_fundo();
    if (!c.preto) {
      desenha_topo(c);
      desenha_dial(0, c.dial[0]); desenha_dial(2, c.dial[2]); desenha_dial(1, c.dial[1]);
      for (int i = 0; i < 5; i++) desenha_card(i, c.card[i]);
      desenha_faixa(c.faixa);
      desenha_crit(c.crit);
    }
    spr.resetViewport();
  }
}

// Devolve quantas vezes o ESP32 é mais lento que este PC para desenhar o painel.
double sim_calibra_fator_esp32() {
  spr.setColorDepth(16);
  if (!spr.createSprite(480, LINHAS_BUFFER)) return 1;
  linhas_buf = LINHAS_BUFFER;
  t_partida = millis() - 20000;
  bruto = {3500, 0.85f, 0.88f, 3.2f, 3.4f, 160, 95, 35, 13.8f};
  filtrado = bruto; mostrado = bruto;
  teve_dados = true; motor_ligado = true; sincronizado = true; tem_pressoes = true; motor_desde = millis() - 20000;
  double melhor[5] = {1e18, 1e18, 1e18, 1e18, 1e18};
  for (int rep = 0; rep < 7; rep++) {
    for (int k = 0; k < 5; k++) {
      AV[0].nivel = k == 4 ? 2 : 0;
      ultimo_pacote = millis();
      monta_cena(millis());
      int x = 0, y = 0, w = 480, h = 320;
      if (k == 1) ret_dial(atual.dial[1], 1, x, y, w, h);
      if (k == 2) ret_dial(atual.dial[0], 0, x, y, w, h);
      if (k == 3) ret_card(0, atual.card[0], x, y, w, h);
      auto t = std::chrono::steady_clock::now();
      desenha_sem_spi(atual, x, y, w, h);
      double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count();
      melhor[k] = std::min(melhor[k], s);
    }
  }
  spr.deleteSprite();
  double pc = 0, esp = 0;
  for (int k = 0; k < 5; k++) { pc += melhor[k]; esp += CICLOS_ESP32[k] / 240e6; }
  return pc > 0 ? esp / pc : 1;
}
