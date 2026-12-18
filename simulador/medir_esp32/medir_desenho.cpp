// Mede no ESP32 (emulado pelo QEMU) quantos ciclos o desenho de cada área custa, sem o SPI.
#define setup setup_fw
#define loop loop_fw
#include "firmware_main.h"  // cópia do src/main.cpp (veja LEIA-ME.md)
#undef setup
#undef loop

static uint32_t desenha_sem_spi(const Cena& c, int x0, int y0, int w, int h) {
  uint32_t t = ESP.getCycleCount();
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
  return ESP.getCycleCount() - t;
}
static void mede(const char* nome, int x, int y, int w, int h) {
  uint32_t us0 = micros();
  uint32_t ciclos = desenha_sem_spi(atual, x, y, w, h);
  uint32_t us = micros() - us0;
  Serial.printf("MEDIDA %-14s %3dx%3d px=%6d ciclos=%10u us=%8u ciclos/px=%.1f\n", nome, w, h, w * h, ciclos, us, (float)ciclos / (w * h));
}
void setup() {
  Serial.begin(115200);
  delay(100);
  spr.setColorDepth(16);
  if (spr.createSprite(480, LINHAS_BUFFER)) linhas_buf = LINHAS_BUFFER;
  Serial.printf("INICIO buffer=%d heap=%u\n", linhas_buf, ESP.getFreeHeap());
  t_partida = millis() - 20000;
  bruto = {3500, 0.85f, 0.88f, 3.2f, 3.4f, 160, 95, 35, 13.8f};
  filtrado = bruto; mostrado = bruto;
  teve_dados = true; motor_ligado = true; sincronizado = true; tem_pressoes = true; motor_desde = millis() - 20000;
  for (int rep = 0; rep < 2; rep++) {
    ultimo_pacote = millis();
    monta_cena(millis());
    mede("tela_inteira", 0, 0, 480, 320);
    int x, y, w, h;
    ret_dial(atual.dial[1], 1, x, y, w, h); mede("relogio_turbo", x, y, w, h);
    ret_dial(atual.dial[0], 0, x, y, w, h); mede("relogio_lambda", x, y, w, h);
    ret_card(0, atual.card[0], x, y, w, h); mede("cartao", x, y, w, h);
    mede("so_fundo", 0, 40, 30, 200);
  }
  // alerta crítico
  AV[0].nivel = 2; ultimo_pacote = millis();
  monta_cena(millis());
  mede("critico_tela", 0, 0, 480, 320);
  Serial.println("FIM");
}
void loop() { delay(1000); }
