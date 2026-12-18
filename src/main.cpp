// Painel Brasília v2 (ESP32 + ILI9488 480x320 + Speeduino por Bluetooth)
//
// Como a tela é desenhada:
//   A cena inteira (fundo, relógios, cartões, faixas e alerta crítico) é descrita numa
//   struct Cena. A cada quadro o código monta a cena nova, compara com a última que foi
//   para a tela e marca só os retângulos que mudaram. Cada retângulo é desenhado num buffer
//   de 480 x LINHAS_BUFFER pixels (TFT_eSprite) em faixas, com tudo que estiver por baixo,
//   e enviado pronto para a tela. Assim nada pisca e o SPI só transmite o que mudou.
//
// Arquivos: config.h (ajustes), fontes.h e icones.h (gerados por ferramentas/gerar_recursos.py).

#include <Arduino.h>
#include <algorithm>
#include <TFT_eSPI.h>
#include <FastLED.h>
#include "BluetoothSerial.h"
#include "config.h"
#include "fontes.h"
#include "icones.h"
#ifndef SIMULADOR_PC
#include <esp_task_wdt.h>
#include <esp_system.h>
#endif

TFT_eSPI tft = TFT_eSPI();
TFT_eSprite spr = TFT_eSprite(&tft);
BluetoothSerial SerialBT;
CRGB leds[NUM_LEDS];

// =====================================================================
// Cores (24 bits) e utilidades
// =====================================================================
enum : uint32_t {
  K_W = 0xffffff, K_LBL = 0x8b95a1, K_AMB = 0xffb000, K_RED = 0xff1a1a, K_GRN = 0x18d26e,
  K_CYA = 0x19c3ff, K_BLU = 0x3b82f6, K_OFF = 0x2a313a, K_PRETO = 0x000000,
  K_DIAL = 0x06080b, K_DIAL_BORDA = 0x1a2129, K_TRILHO = 0x1b232c, K_TRACO = 0x5b6672, K_APAGADO = 0x3a424c,
  K_CARD1 = 0x1a2029, K_CARD2 = 0x0c0f14, K_CARD_BORDA = 0x1f2731, K_CAIXA = 0x0b0e12,
  K_ECO = 0x0f5132, K_SPT = 0x7a0f0f, K_NUM_OFF = 0x5b6672
};
static inline uint16_t c16(uint32_t c) { return ((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x001F); }
static uint32_t mistura(uint32_t a, uint32_t b, float t) {  // t=0 -> a, t=1 -> b
  if (t <= 0) return a; if (t >= 1) return b;
  int r = ((a >> 16) & 255) + (((int)((b >> 16) & 255) - (int)((a >> 16) & 255)) * t);
  int g = ((a >> 8) & 255) + (((int)((b >> 8) & 255) - (int)((a >> 8) & 255)) * t);
  int bl = (a & 255) + (((int)(b & 255) - (int)(a & 255)) * t);
  return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
}
static float limita(float x, float a = 0, float b = 1) { return x < a ? a : (x > b ? b : x); }
static float suave(float x) { x = limita(x); return 1 - (1 - x) * (1 - x) * (1 - x); }            // ease-out
static float repique(float x) { x = limita(x); const float c = 1.6f; float u = x - 1; return 1 + (c + 1) * u * u * u + c * u * u; }
static bool pisca(uint32_t agora, float hz) { return ((uint32_t)(agora * hz * 2 / 1000)) % 2 == 0; }

// =====================================================================
// Recorte do quadro atual (coordenadas da tela)
// =====================================================================
static int CX0, CY0, CX1, CY1;  // área sendo desenhada agora (fim exclusivo)
static bool visivel(int x, int y, int w, int h) { return x < CX1 && x + w > CX0 && y < CY1 && y + h > CY0; }
// Acesso direto ao buffer do sprite (bem mais rápido que drawPixel/readPixel, que conferem
// viewport e coordenadas a cada pixel). O pixel (CX0, CY0) da tela é o primeiro do buffer;
// a TFT_eSprite guarda as cores de 16 bits com os bytes trocados.
static const int LARG_BUF = 480;
static uint16_t* BUF = nullptr;
static inline uint16_t* end_px(int x, int y) { return BUF + (y - CY0) * LARG_BUF + (x - CX0); }
static inline uint16_t troca(uint16_t c) { return (uint16_t)((c >> 8) | (c << 8)); }
static inline void ponto(int x, int y, uint8_t a, uint16_t cor) {
  if (x < CX0 || x >= CX1 || y < CY0 || y >= CY1 || !a) return;
  uint16_t* p = end_px(x, y);
  if (a >= 250) { *p = troca(cor); return; }
  *p = troca(spr.alphaBlend(a, cor, troca(*p)));
}


// Linha grossa suavizada com pontas redondas (cápsula). Feita aqui porque as linhas largas e as
// pontas redondas de arco da TFT_eSPI não respeitam a origem deslocada do buffer de desenho.
static void linha(float ax, float ay, float bx, float by, float larg, uint32_t cor) {
  float r = larg / 2;
  int x0 = (int)floorf(std::min(ax, bx) - r - 1), x1 = (int)ceilf(std::max(ax, bx) + r + 1);
  int y0 = (int)floorf(std::min(ay, by) - r - 1), y1 = (int)ceilf(std::max(ay, by) + r + 1);
  if (!visivel(x0, y0, x1 - x0 + 1, y1 - y0 + 1)) return;
  float dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
  uint16_t c = c16(cor);
  for (int y = std::max(y0, CY0); y <= std::min(y1, CY1 - 1); y++)
    for (int x = std::max(x0, CX0); x <= std::min(x1, CX1 - 1); x++) {
      float px = x - ax, py = y - ay;
      float t = l2 > 0 ? limita((px * dx + py * dy) / l2) : 0;
      float ex = px - t * dx, ey = py - t * dy;
      float a = r + 0.5f - sqrtf(ex * ex + ey * ey);
      if (a > 0) ponto(x, y, (uint8_t)(255 * limita(a)), c);
    }
}

// Fundo: degradê radial com pontilhado para não formar faixas
static const uint8_t BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
static bool fundo_preto = false;
// Disco que vai ser pintado por cima, opaco (o fundo de cada relógio): o fundo da tela não precisa
// ser calculado ali dentro.
struct Disco { int16_t cx, cy, r; };
static inline uint16_t pixel_fundo(int x, float fy, const uint8_t* bay, const float* FX2) {
  float t = sqrtf(FX2[x] + fy); if (t > 1) t = 1;
  float d = (bay[x & 3] - 7.5f) / 16.0f;
  int r = (int)(20 - 18 * t + d * 8), g = (int)(27 - 24 * t + d * 4), b = (int)(36 - 32 * t + d * 8);
  r = r < 0 ? 0 : r; g = g < 0 ? 0 : g; b = b < 0 ? 0 : b;
  return troca(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
static void desenha_fundo(const Disco* discos = nullptr, int n_discos = 0) {
  static float FX2[480]; static bool fx_pronto = false;
  if (!fx_pronto) { for (int x = 0; x < 480; x++) { float fx = (x - 240) / 336.0f; FX2[x] = fx * fx; } fx_pronto = true; }
  for (int y = CY0; y < CY1; y++) {
    uint16_t* linha_buf = end_px(CX0, y);
    if (fundo_preto) { memset(linha_buf, 0, (CX1 - CX0) * 2); continue; }
    float fy = (y - 144) / 224.0f; fy *= fy;
    const uint8_t* bay = BAYER[y & 3];
    // trechos [ini, fim] desta linha cobertos pelos discos, em ordem de x
    int ini[3], fim[3], n = 0;
    for (int k = 0; k < n_discos && n < 3; k++) {
      int dy = y - discos[k].cy, r = discos[k].r;
      if (dy < -r || dy > r) continue;
      int m = (int)sqrtf((float)(r * r - dy * dy));
      int a = discos[k].cx - m, b = discos[k].cx + m, j = n++;
      while (j > 0 && ini[j - 1] > a) { ini[j] = ini[j - 1]; fim[j] = fim[j - 1]; j--; }
      ini[j] = a; fim[j] = b;
    }
    int x = CX0;
    for (int k = 0; k <= n; k++) {
      int ate = k < n ? std::min(ini[k], CX1) : CX1;  // desenha até antes do próximo trecho coberto
      for (; x < ate; x++) linha_buf[x - CX0] = pixel_fundo(x, fy, bay, FX2);
      if (k < n && fim[k] + 1 > x) x = fim[k] + 1;
    }
  }
}

// =====================================================================
// Texto com fontes suavizadas (4 bits de transparência)
// =====================================================================
static uint16_t le_utf8(const char*& s) {
  uint8_t c = (uint8_t)*s++;
  if (c < 0x80) return c;
  if ((c & 0xE0) == 0xC0) { uint16_t r = ((c & 0x1F) << 6) | ((uint8_t)*s & 0x3F); if (*s) s++; return r; }
  if ((c & 0xF0) == 0xE0) { uint16_t r = ((c & 0x0F) << 12); if (*s) r |= ((uint8_t)*s++ & 0x3F) << 6; if (*s) r |= ((uint8_t)*s++ & 0x3F); return r; }
  return '?';
}
static const Glifo* glifo(const Fonte& f, uint16_t cod) {
  int a = 0, b = f.n - 1;
  while (a <= b) { int m = (a + b) / 2; if (f.g[m].cod == cod) return &f.g[m]; if (f.g[m].cod < cod) a = m + 1; else b = m - 1; }
  return nullptr;
}
static int largura_texto(const char* s, const Fonte& f) {
  int w = 0;
  while (*s) { const Glifo* g = glifo(f, le_utf8(s)); if (g) w += g->avanco; }
  return w;
}
enum { ESQ = 0, CENTRO = 1, DIR = 2 };
// y = linha de base do texto
static void texto(int x, int y, const char* s, const Fonte& f, uint32_t cor, int alinha = ESQ, uint8_t opac = 255) {
  if (alinha != ESQ) { int w = largura_texto(s, f); x -= alinha == CENTRO ? w / 2 : w; }
  if (!visivel(x - 4, y - f.ascendente - 2, 2000, f.altura + 6)) return;
  uint16_t c = c16(cor);
  while (*s) {
    const Glifo* g = glifo(f, le_utf8(s));
    if (!g) continue;
    int gx = x + g->xo, gy = y + g->yo;
    if (g->w && visivel(gx, gy, g->w, g->h)) {
      const uint8_t* p = f.bmp + g->pos;
      for (int j = 0; j < g->h; j++)
        for (int i = 0; i < g->w; i++) {
          int k = j * g->w + i;
          uint8_t a = (k & 1) ? (p[k >> 1] & 15) : (p[k >> 1] >> 4);
          if (a) ponto(gx + i, gy + j, (uint8_t)(a * 17 * opac / 255), c);
        }
    }
    x += g->avanco;
  }
}

// Ícones (n x n pixels, 4 bits de transparência)
enum Icone { IC_ECU, IC_SYNC, IC_OLEO, IC_TEMP, IC_COMB, IC_TURBO, IC_LAMBDA, IC_BAT, IC_MOTOR, IC_LAUNCH, IC_FLAT, IC_LIMIT,
             IC_MAPA_E, IC_MAPA_S, IC_NENHUM };
static const uint8_t* const ICONES[] = {ic_ecu, ic_sync, ic_oleo, ic_temp, ic_comb, ic_turbo, ic_lambda, ic_bat, ic_motor, ic_launch, ic_flat, ic_limit};
static const uint8_t* icone_grande(int ic) {
  switch (ic) { case IC_OLEO: return ic_oleo_g; case IC_SYNC: return ic_sync_g; case IC_COMB: return ic_comb_g; case IC_TURBO: return ic_turbo_g;
                case IC_TEMP: return ic_temp_g; case IC_LAMBDA: return ic_lambda_g; case IC_BAT: return ic_bat_g; }
  return ic_oleo_g;
}
static void desenha_mapa(int x, int y, uint32_t cor, const char* letra) {  // quadradinho com E ou S
  if (!visivel(x, y, 24, 24)) return;
  spr.drawRoundRect(x + 1, y + 2, 22, 20, 3, c16(cor));
  spr.drawRoundRect(x + 2, y + 3, 20, 18, 2, c16(cor));
  texto(x + 12, y + 17, letra, F_B13, cor, CENTRO);
}
static void desenha_icone(int ic, int x, int y, uint32_t cor, uint8_t opac = 255, int n = 24) {
  if (ic == IC_MAPA_E) { desenha_mapa(x, y, cor, "E"); return; }
  if (ic == IC_MAPA_S) { desenha_mapa(x, y, cor, "S"); return; }
  if (ic >= IC_MAPA_E || !visivel(x, y, n, n)) return;
  const uint8_t* m = n == 24 ? ICONES[ic] : icone_grande(ic);
  uint16_t c = c16(cor);
  for (int j = 0; j < n; j++)
    for (int i = 0; i < n; i++) {
      int k = j * n + i;
      uint8_t a = (k & 1) ? (m[k >> 1] & 15) : (m[k >> 1] >> 4);
      if (a) ponto(x + i, y + j, (uint8_t)(a * 17 * opac / 255), c);
    }
}

// =====================================================================
// A cena
// =====================================================================
struct DialC { int16_t x, y; uint8_t escala; uint8_t opac; uint8_t modo; int16_t ang; int16_t pico; uint8_t est; char txt[10]; };
struct CardC { int8_t dy; uint8_t opac; uint8_t modo; uint8_t est; char txt[10]; };
struct FaixaC { uint8_t ativa; int8_t dy; uint8_t icone; uint8_t mais; uint32_t cor, cor_txt; char txt[32]; char sub[16]; int16_t barra; int16_t ind; };
struct CritC { uint8_t ativo, moldura, icone, mais; char tit[28]; char val[12]; char un[6]; char dica[48]; };
struct Cena {
  uint8_t preto;
  uint32_t ic_cor[12]; uint8_t ic_opac[12]; uint8_t chip;  // chip: 0 nada, 1 SPT, 2 ECO, 3 esqueleto
  DialC dial[3];        // 0 lambda, 1 turbo, 2 pressão de óleo
  CardC card[5];        // cabeçote, óleo, combustível, ar, bateria
  FaixaC faixa;
  CritC crit;
};
static Cena atual, tela;  // tela = o que está na tela agora
static bool tela_valida = false;

enum { EST_OK, EST_ATENCAO, EST_CRITICO, EST_APAGADO };
enum { MODO_ESQUELETO, MODO_NORMAL };
struct DialG { int cx, cy, R; const Fonte* f; int px; uint32_t cor; const char* rotulo; const char* unidade; };
static const DialG DG[3] = {{82, 150, 62, &F_N34, 34, K_CYA, "LAMBDA", "λ"}, {240, 148, 86, &F_N52, 52, K_CYA, "TURBO", "BAR"},
                            {398, 150, 62, &F_N34, 34, K_GRN, "P. ÓLEO", "BAR"}};
static const char* const ROTULO_CARD[5] = {"CABEÇOTE", "T. ÓLEO", "P. COMB.", "AR", "BATERIA"};
static const int ARCO_INI = 55, ARCO_FIM = 305;  // graus da TFT_eSPI (0 = embaixo, sentido horário)

// ---------------- relógio ----------------
static void ret_dial(const DialC& d, int i, int& x, int& y, int& w, int& h) {
  int R = (DG[i].R + 12) * (d.escala > 100 ? d.escala : 100) / 100;
  x = d.x - R; y = d.y - R; w = h = 2 * R + 1;
}
static void desenha_dial(int i, const DialC& d) {
  int bx, by, bw, bh; ret_dial(d, i, bx, by, bw, bh);
  if (!visivel(bx, by, bw, bh) || d.opac == 0) return;
  const DialG& g = DG[i];
  int cx = d.x, cy = d.y;
  float e = d.escala / 100.0f;
  int R = (int)(g.R * e + 0.5f);
  float op = d.opac / 255.0f;
  uint32_t fundo_dial = d.est == EST_CRITICO ? mistura(K_DIAL, K_RED, 0.18f) : K_DIAL;
  spr.fillSmoothCircle(cx, cy, R + (int)(8 * e), c16(fundo_dial));
  // Atenção: o drawArc da TFT_eSPI NÃO lê o fundo; a borda suavizada mistura com a cor de fundo passada.
  // (0x00FFFFFF aqui vira branco e deixa a borda serrilhada e clara.)
  uint16_t bg = c16(fundo_dial);
  spr.drawArc(cx, cy, R + (int)(8 * e), R + (int)(6 * e), 0, 360, c16(mistura(K_DIAL, K_DIAL_BORDA, op)), bg, true);
  if (R > 10) {
    uint32_t ct = mistura(fundo_dial, K_TRILHO, op);
    spr.drawArc(cx, cy, R + (int)(4 * e), R - (int)(4 * e), ARCO_INI, ARCO_FIM, c16(ct), bg, true);
    float a0 = ARCO_INI * DEG_TO_RAD, a1 = ARCO_FIM * DEG_TO_RAD;
    linha(cx - R * sinf(a0), cy + R * cosf(a0), cx - R * sinf(a0), cy + R * cosf(a0), 8 * e, ct);
    linha(cx - R * sinf(a1), cy + R * cosf(a1), cx - R * sinf(a1), cy + R * cosf(a1), 8 * e, ct);
  }
  if (d.modo == MODO_ESQUELETO) return;
  uint32_t cor = d.est == EST_ATENCAO ? K_AMB : d.est == EST_CRITICO ? K_RED : g.cor;
  if (d.ang > ARCO_INI + 1 && d.est != EST_APAGADO) {
    uint32_t g1 = mistura(fundo_dial, cor, 0.10f), g2 = mistura(fundo_dial, cor, 0.28f);
    spr.drawArc(cx, cy, R + 9, R - 9, ARCO_INI, d.ang, c16(g1), bg, true);
    spr.drawArc(cx, cy, R + 6, R - 6, ARCO_INI, d.ang, c16(g2), c16(g1), true);
    spr.drawArc(cx, cy, R + 3, R - 3, ARCO_INI, d.ang, c16(cor), c16(g2), true);
    float a0 = ARCO_INI * DEG_TO_RAD, a1 = d.ang * DEG_TO_RAD;
    linha(cx - R * sinf(a0), cy + R * cosf(a0), cx - R * sinf(a0), cy + R * cosf(a0), 6, cor);
    linha(cx - R * sinf(a1), cy + R * cosf(a1), cx - R * sinf(a1), cy + R * cosf(a1), 6, cor);
  }
  for (int k = 0; k <= 10; k++) {
    float a = (ARCO_INI + (ARCO_FIM - ARCO_INI) * k / 10.0f) * DEG_TO_RAD;
    float s = -sinf(a), c = cosf(a);
    linha(cx + (R - 12) * s, cy + (R - 12) * c, cx + (R - 6) * s, cy + (R - 6) * c, k % 5 ? 1.0f : 2.0f, K_TRACO);
  }
  if (d.pico > ARCO_INI && d.est != EST_APAGADO) {
    float a = d.pico * DEG_TO_RAD, s = -sinf(a), c = cosf(a);
    linha(cx + (R - 9) * s, cy + (R - 9) * c, cx + (R + 5) * s, cy + (R + 5) * c, 3, mistura(fundo_dial, K_W, 0.85f));
  }
  uint32_t cv = d.est == EST_ATENCAO ? K_AMB : d.est == EST_CRITICO ? K_RED : d.est == EST_APAGADO ? K_NUM_OFF : K_W;
  int base = cy + (int)(g.px * 0.32f);
  texto(cx, base, d.txt, *g.f, cv, CENTRO);
  texto(cx, base + 18, g.rotulo, F_B11, K_LBL, CENTRO);
  texto(cx, cy - (int)(g.px * 0.45f), g.unidade, F_B11, K_LBL, CENTRO);
}

// ---------------- cartões ----------------
static void ret_card(int i, const CardC& c, int& x, int& y, int& w, int& h) { x = 6 + i * 94 - 1; y = 258 + c.dy - 1; w = 92; h = 58; }
static void desenha_card(int i, const CardC& c) {
  int x = 6 + i * 94, y = 258 + c.dy, w = 90, h = 56;
  if (!visivel(x - 1, y - 1, w + 2, h + 2) || c.opac == 0) return;
  float op = c.opac / 255.0f;
  for (int j = 0; j < h; j++) {
    if (y + j < CY0 || y + j >= CY1) continue;
    int in = j == 0 || j == h - 1 ? 2 : (j == 1 || j == h - 2 ? 1 : 0);
    uint32_t cor = c.est == EST_CRITICO ? K_RED : mistura(K_CARD1, K_CARD2, j / (float)h);
    if (op < 1) cor = mistura(0x05070a, cor, op);
    spr.drawFastHLine(x + in, y + j, w - 2 * in, c16(cor));
  }
  uint32_t borda = c.est == EST_ATENCAO ? K_AMB : c.est == EST_CRITICO ? K_RED : K_CARD_BORDA;
  if (op < 1) borda = mistura(0x05070a, borda, op);
  spr.drawRoundRect(x, y, w, h, 3, c16(borda));
  if (c.est == EST_ATENCAO) spr.drawRoundRect(x + 1, y + 1, w - 2, h - 2, 2, c16(borda));
  if (c.modo == MODO_ESQUELETO) return;
  texto(x + w / 2, y + 15, ROTULO_CARD[i], F_B10, c.est == EST_CRITICO ? K_W : K_LBL, CENTRO);
  uint32_t cv = c.est == EST_ATENCAO ? K_AMB : c.est == EST_APAGADO ? K_NUM_OFF : K_W;
  texto(x + w / 2, y + 44, c.txt, F_N24, cv, CENTRO);
}

// ---------------- topo ----------------
static int x_icone(int i) { return i < 9 ? 8 + i * 35 : 336 + (i - 9) * 33; }
static void desenha_topo(const Cena& c) {
  if (!visivel(0, 0, 480, 34)) return;
  for (int i = 0; i < 12; i++) desenha_icone(i, x_icone(i), 5, c.ic_cor[i], c.ic_opac[i]);
  if (c.ic_opac[11] > 0 && visivel(326, 6, 1, 23)) spr.drawFastVLine(326, 6, 23, c16(K_OFF));
  if (c.chip) {
    uint32_t cor = c.chip == 2 ? K_ECO : c.chip == 1 ? K_SPT : K_CARD_BORDA;
    spr.fillSmoothRoundRect(436, 6, 40, 22, 3, c16(cor), 0x00FFFFFF);
    if (c.chip < 3) texto(456, 22, c.chip == 2 ? "ECO" : "SPT", F_B11, K_W, CENTRO);
  }
}

// ---------------- faixa (aviso no meio da tela) ----------------
static int largura_faixa(const FaixaC& f) {
  int w = (f.icone != IC_NENHUM ? 54 : 30) + largura_texto(f.txt, F_B13);
  if (f.sub[0]) w += largura_texto(f.sub, F_N15) + 18;
  return w < 220 ? 220 : w;
}
static void ret_faixa(const FaixaC& f, int& x, int& y, int& w, int& h) {
  int lw = largura_faixa(f); x = 240 - lw / 2; y = 214 + f.dy; w = lw + (f.mais ? 34 : 0); h = 34;
}
static void desenha_faixa(const FaixaC& f) {
  if (!f.ativa) return;
  int x, y, w, h; ret_faixa(f, x, y, w, h);
  int lw = largura_faixa(f);
  if (!visivel(x, y, w, h)) return;
  spr.fillSmoothRoundRect(x, y, lw, 34, 4, c16(f.cor), 0x00FFFFFF);
  int tx = x + 16;
  if (f.icone != IC_NENHUM) { desenha_icone(f.icone, x + 10, y + 5, f.cor_txt); tx = x + 40; }
  texto(tx, y + 22, f.txt, F_B13, f.cor_txt);
  if (f.sub[0]) texto(x + lw - 14, y + 23, f.sub, F_N15, f.cor_txt, DIR);
  if (f.barra >= 0) {
    spr.fillRect(x + 3, y + 29, lw - 6, 3, c16(mistura(f.cor, K_PRETO, 0.35f)));
    spr.fillRect(x + 3, y + 29, f.barra, 3, c16(mistura(f.cor, f.cor_txt, 0.85f)));
  }
  if (f.ind >= 0) spr.fillRect(x + 3 + f.ind, y + 29, 58, 3, c16(mistura(f.cor, K_W, 0.85f)));
  if (f.mais) {
    spr.fillSmoothRoundRect(x + lw + 6, y + 4, 26, 26, 3, c16(f.cor), 0x00FFFFFF);
    char b[6]; snprintf(b, sizeof b, "+%d", f.mais);
    texto(x + lw + 19, y + 22, b, F_B13, f.cor_txt, CENTRO);
  }
}

// ---------------- alerta crítico (tela inteira) ----------------
static void escurece() {  // 72% de preto por cima de tudo que já foi desenhado
  for (int y = CY0; y < CY1; y++) {
    uint16_t* q = end_px(CX0, y);
    for (int x = CX0; x < CX1; x++, q++) {
      uint16_t p = troca(*q);
      uint16_t r = (p >> 11) & 31, g = (p >> 5) & 63, b = p & 31;
      *q = troca(((r * 72 / 256) << 11) | ((g * 72 / 256) << 5) | (b * 72 / 256));
    }
  }
}
static void desenha_crit(const CritC& c) {
  if (!c.ativo) return;
  escurece();
  uint16_t vm = c16(K_RED);
  if (c.moldura) { spr.fillRect(0, 0, 480, 8, vm); spr.fillRect(0, 312, 480, 8, vm); spr.fillRect(0, 0, 8, 320, vm); spr.fillRect(472, 0, 8, 320, vm); }
  if (!visivel(38, 50, 404, 204)) return;
  spr.fillRect(38, 50, 404, 204, vm);
  spr.fillRect(41, 86, 398, 165, c16(K_CAIXA));
  texto(240, 75, "ALERTA CRÍTICO", F_B15, K_W, CENTRO);
  if (c.mais) {
    spr.fillRoundRect(396, 58, 36, 22, 3, c16(mistura(K_RED, K_PRETO, 0.35f)));
    char b[6]; snprintf(b, sizeof b, "+%d", c.mais); texto(414, 74, b, F_B13, K_W, CENTRO);
  }
  desenha_icone(c.icone, 62, 112, K_RED, 255, 77);
  texto(160, 122, c.tit, strlen(c.tit) > 18 ? F_B19 : F_B24, K_W);
  texto(160, 192, c.val, F_N70, K_RED);
  if (c.un[0]) texto(160 + largura_texto(c.val, F_N70) + 10, 192, c.un, F_B19, K_LBL);
  texto(160, 230, c.dica, F_B13, K_LBL);
}

// ---------------- desenha a cena numa área ----------------
static int linhas_buf = 0;  // altura do buffer de desenho que conseguiu ser criado
static void comunicacao();
// Desenha no buffer a faixa (x0, y)-(x0+w, y+hs) da tela; hs <= linhas_buf
static void desenha_banda(const Cena& c, int x0, int y, int w, int hs) {
  CX0 = x0; CY0 = y; CX1 = x0 + w; CY1 = y + hs;
  spr.setViewport(-x0, -y, x0 + w, y + hs, true);
  BUF = (uint16_t*)spr.getPointer();
  fundo_preto = c.preto;
  Disco discos[3]; int nd = 0;
  for (int i = 0; i < 3; i++) {
    const DialC& d = c.dial[i];
    if (d.opac == 0) continue;
    float e = d.escala / 100.0f;
    int R = (int)(DG[i].R * e + 0.5f);
    discos[nd++] = {d.x, d.y, (int16_t)(R + (int)(8 * e) - 2)};  // 2 px para dentro da borda suavizada
  }
  desenha_fundo(discos, nd);
  if (!c.preto) {
    desenha_topo(c);
    desenha_dial(0, c.dial[0]); desenha_dial(2, c.dial[2]); desenha_dial(1, c.dial[1]);
    for (int i = 0; i < 5; i++) desenha_card(i, c.card[i]);
    desenha_faixa(c.faixa);
    desenha_crit(c.crit);
  }
  spr.resetViewport();
}
static void desenha_area(const Cena& c, int x0, int y0, int w, int h) {
  if (linhas_buf <= 0) return;  // sem buffer de desenho (faltou memória)
  for (int y = y0; y < y0 + h; y += linhas_buf) {
    int hs = std::min(linhas_buf, y0 + h - y);
    desenha_banda(c, x0, y, w, hs);
    spr.pushSprite(x0, y, 0, 0, w, hs);
    // Desenhar um quadro leva dezenas de ms no ESP32: atende o Bluetooth entre as faixas,
    // senão cada troca de pedido e resposta esperaria um quadro inteiro.
    comunicacao();
  }
}

// Lista de áreas sujas do quadro
struct Ret { int16_t x, y, w, h; };
static const int MAX_SUJAS = 48;
static Ret sujas[MAX_SUJAS]; static int n_sujas = 0;
static void marca(int x, int y, int w, int h) {
  if (x < 0) { w += x; x = 0; } if (y < 0) { h += y; y = 0; }
  if (x + w > 480) w = 480 - x; if (y + h > 320) h = 320 - y;
  if (w <= 0 || h <= 0) return;
  for (int i = 0; i < n_sujas; i++) {  // junta com uma que já contém ou é contida
    Ret& r = sujas[i];
    if (x >= r.x && y >= r.y && x + w <= r.x + r.w && y + h <= r.y + r.h) return;
    if (r.x >= x && r.y >= y && r.x + r.w <= x + w && r.y + r.h <= y + h) { r = {(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h}; return; }
  }
  if (n_sujas == MAX_SUJAS) { n_sujas = 0; marca(0, 0, 480, 320); return; }
  sujas[n_sujas++] = {(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h};
}

// Retângulo que contém o anel entre os raios ri e re, do ângulo a0 ao a1 (graus da TFT_eSPI:
// 0 = embaixo, sentido horário), com folga para a borda suavizada e as pontas redondas.
static void marca_arco(int cx, int cy, int ri, int re, int a0, int a1) {
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  auto inclui = [&](float ang, int r) {
    float a = ang * DEG_TO_RAD, px = cx - r * sinf(a), py = cy + r * cosf(a);
    x0 = std::min(x0, px); x1 = std::max(x1, px); y0 = std::min(y0, py); y1 = std::max(y1, py);
  };
  for (int r : {ri, re}) { inclui(a0, r); inclui(a1, r); }
  for (int q = 0; q <= 360; q += 90) if (q > a0 && q < a1) inclui(q, re);  // passou por um ponto cardeal
  const int F = 5;
  marca((int)floorf(x0) - F, (int)floorf(y0) - F, (int)ceilf(x1 - x0) + 2 * F + 1, (int)ceilf(y1 - y0) + 2 * F + 1);
}
// Relógio que só mudou o ponteiro, o número ou o pico: marca só essas partes (bem menos pixels
// para calcular e mandar pelo SPI do que o relógio inteiro).
static bool marca_dial_parcial(int i, const DialC& a, const DialC& b) {
  if (a.x != b.x || a.y != b.y || a.escala != 100 || b.escala != 100 || a.opac != b.opac || a.modo != b.modo || a.est != b.est) return false;
  const DialG& g = DG[i];
  if (a.ang != b.ang) {
    int lo = std::min(a.ang, b.ang), hi = std::max(a.ang, b.ang);
    if (lo <= ARCO_INI + 1) lo = ARCO_INI;  // o arco aparece ou some inteiro, com a ponta do começo
    marca_arco(b.x, b.y, g.R - 10, g.R + 10, lo, hi);
  }
  if (a.pico != b.pico) {
    if (a.pico > ARCO_INI) marca_arco(b.x, b.y, g.R - 11, g.R + 7, a.pico, a.pico);
    if (b.pico > ARCO_INI) marca_arco(b.x, b.y, g.R - 11, g.R + 7, b.pico, b.pico);
  }
  if (strcmp(a.txt, b.txt)) {
    int base = b.y + (int)(g.px * 0.32f);
    for (const char* t : {a.txt, b.txt}) {  // área com tinta de cada texto (a fonte é inclinada)
      int x = b.x - largura_texto(t, *g.f) / 2, x0 = 9999, x1 = -9999, y0 = 9999, y1 = -9999;
      const char* s = t;
      while (*s) {
        const Glifo* gl = glifo(*g.f, le_utf8(s)); if (!gl) continue;
        if (gl->w) { x0 = std::min(x0, x + gl->xo); x1 = std::max(x1, x + gl->xo + gl->w); y0 = std::min(y0, base + gl->yo); y1 = std::max(y1, base + gl->yo + gl->h); }
        x += gl->avanco;
      }
      if (x1 > x0) marca(x0 - 2, y0 - 2, x1 - x0 + 4, y1 - y0 + 4);
    }
  }
  return true;
}

static void compara_e_desenha() {
  n_sujas = 0;
  const Cena& a = tela; const Cena& b = atual;
  if (!tela_valida || a.preto != b.preto || a.crit.ativo != b.crit.ativo || memcmp(a.crit.tit, b.crit.tit, sizeof a.crit.tit) ||
      a.crit.mais != b.crit.mais || a.crit.icone != b.crit.icone) {
    marca(0, 0, 480, 320);
  } else if (b.crit.ativo) {  // com o crítico aberto, o resto fica parado por baixo
    if (a.crit.moldura != b.crit.moldura) { marca(0, 0, 480, 8); marca(0, 312, 480, 8); marca(0, 0, 8, 320); marca(472, 0, 8, 320); }
    if (strcmp(a.crit.val, b.crit.val) || strcmp(a.crit.dica, b.crit.dica) || strcmp(a.crit.un, b.crit.un)) marca(150, 128, 290, 110);
    if (n_sujas) { Cena guarda = b; guarda.dial[0] = a.dial[0]; guarda.dial[1] = a.dial[1]; guarda.dial[2] = a.dial[2];
                   memcpy(guarda.card, a.card, sizeof a.card); guarda.faixa = a.faixa; memcpy(guarda.ic_cor, a.ic_cor, sizeof a.ic_cor);
                   memcpy(guarda.ic_opac, a.ic_opac, sizeof a.ic_opac); guarda.chip = a.chip;
                   for (int i = 0; i < n_sujas; i++) desenha_area(guarda, sujas[i].x, sujas[i].y, sujas[i].w, sujas[i].h);
                   tela = guarda; }
    return;
  } else {
    if (memcmp(a.ic_cor, b.ic_cor, sizeof a.ic_cor) || memcmp(a.ic_opac, b.ic_opac, sizeof a.ic_opac) || a.chip != b.chip) {
      for (int i = 0; i < 12; i++) if (a.ic_cor[i] != b.ic_cor[i] || a.ic_opac[i] != b.ic_opac[i]) marca(x_icone(i), 5, 24, 24);
      if (a.chip != b.chip) marca(436, 6, 40, 22);
      if ((a.ic_opac[11] > 0) != (b.ic_opac[11] > 0)) marca(326, 6, 1, 23);
    }
    for (int i = 0; i < 3; i++)
      if (memcmp(&a.dial[i], &b.dial[i], sizeof(DialC)) && !marca_dial_parcial(i, a.dial[i], b.dial[i])) {
        int x, y, w, h; ret_dial(a.dial[i], i, x, y, w, h); marca(x, y, w, h);
        ret_dial(b.dial[i], i, x, y, w, h); marca(x, y, w, h);
      }
    for (int i = 0; i < 5; i++)
      if (memcmp(&a.card[i], &b.card[i], sizeof(CardC))) {
        int x, y, w, h; ret_card(i, a.card[i], x, y, w, h); marca(x, y, w, h);
        ret_card(i, b.card[i], x, y, w, h); marca(x, y, w, h);
      }
    FaixaC fa = a.faixa, fb = b.faixa; int16_t ba = fa.barra, bb = fb.barra; fa.barra = fb.barra = 0;
    if (memcmp(&fa, &fb, sizeof(FaixaC))) {
      int x, y, w, h;
      if (a.faixa.ativa) { ret_faixa(a.faixa, x, y, w, h); marca(x, y, w, h); }
      if (b.faixa.ativa) { ret_faixa(b.faixa, x, y, w, h); marca(x, y, w, h); }
    } else if (ba != bb && b.faixa.ativa) {
      int x, y, w, h; ret_faixa(b.faixa, x, y, w, h); marca(x + 3, y + 29, largura_faixa(b.faixa) - 6, 3);
    }
  }
  for (int i = 0; i < n_sujas; i++) desenha_area(atual, sujas[i].x, sujas[i].y, sujas[i].w, sujas[i].h);
  tela = atual; tela_valida = true;
}

// =====================================================================
// Dados da Speeduino
// =====================================================================
struct Dados { float rpm, turbo, lambda, p_oleo, p_comb, cab, t_oleo, ar, bat; };
static Dados bruto = {}, filtrado = {};
static bool motor_ligado = false, sincronizado = false, launch = false, flat = false, corte_giro = false, erro_ecu = false, mapa_eco = false;
static bool tem_pressoes = false;
static uint8_t perdas_sync = 0, perdas_sync_ini = 0;
static uint32_t ultimo_pacote = 0, motor_desde = 0, ultima_perda_sync = 0;
static bool teve_dados = false;
static uint8_t pk[PK_TAM];

static void processa_pacote(int n) {
  if (n < PK_TAM) memset(pk + n, 0, PK_TAM - n);  // nada de sobra do pacote anterior misturada
  auto u16 = [&](int i) { return (uint16_t)(pk[i] | (pk[i + 1] << 8)); };
  float baro = pk[PK_BARO] ? pk[PK_BARO] : 100;
  bruto.rpm = u16(PK_RPM);
  bruto.turbo = (u16(PK_MAP) - baro) / 100.0f;
  bruto.lambda = pk[PK_AFR] / 10.0f / AFR_ESTEQ;
  bruto.cab = (int)pk[PK_CLT] - 40;
  bruto.ar = (int)pk[PK_IAT] - 40;
  bruto.bat = pk[PK_BAT] / 10.0f;
  bruto.t_oleo = (int16_t)u16(PK_T_OLEO);
  tem_pressoes = n > PK_P_OLEO;
  if (tem_pressoes) { bruto.p_comb = pk[PK_P_COMB] / 14.5038f; bruto.p_oleo = pk[PK_P_OLEO] / 14.5038f; }
  bool ligado = (pk[PK_ENGINE] & 1) && bruto.rpm > 400;
  if (ligado && !motor_ligado) motor_desde = millis();
  motor_ligado = ligado;
  uint8_t s2 = pk[PK_STATUS2];
  launch = s2 & 1; corte_giro = s2 & 4; flat = s2 & 8; erro_ecu = s2 & 32; sincronizado = s2 & 128;
  mapa_eco = pk[PK_STATUS3] & 4;
  if (!teve_dados) { perdas_sync_ini = pk[PK_SYNC_PERDAS]; filtrado = bruto; }
  if (pk[PK_SYNC_PERDAS] != perdas_sync && teve_dados) ultima_perda_sync = millis();
  perdas_sync = pk[PK_SYNC_PERDAS];
#ifdef SIMULADOR_LOG
  if (teve_dados && millis() - ultimo_pacote > 300) fprintf(stderr, "%6lu intervalo grande: %lu ms (n=%d)\n", (unsigned long)millis(), (unsigned long)(millis() - ultimo_pacote), n);
#endif
  ultimo_pacote = millis();
  teve_dados = true;
}

// Pedido e resposta do comando 'A'. Não tem checksum, então o cuidado é nunca começar a ler
// no meio de um pacote: depois de cada resposta (ou de um pedido sem resposta) a linha precisa
// ficar em silêncio por SILENCIO_MS antes do próximo 'A'. Sem isso, o resto de um pacote maior
// que PK_TAM, ou uma resposta atrasada, pode ter um byte 0x41 ('A') lido como início de pacote,
// e todos os valores sairiam deslocados.
static void comunicacao() {
  enum { LIVRE, PEDIU, RECEBENDO, DRENANDO };
  static uint8_t estado = LIVRE;
  static uint32_t t_pedido = 0, t_resposta = 0, t_ult_byte = 0;
  if (!SerialBT.connected()) { estado = LIVRE; return; }
  uint32_t agora = millis();
  switch (estado) {
    case RECEBENDO:
      if (SerialBT.available() >= PK_TAM || agora - t_resposta > ESPERA_PACOTE_MS) {
        int n = 0;
        while (SerialBT.available() && n < PK_TAM) pk[n++] = SerialBT.read();
        if (n >= 32) processa_pacote(n);
        estado = DRENANDO; t_ult_byte = agora;
      }
      return;
    case PEDIU:
      while (SerialBT.available()) {
        t_ult_byte = agora;
        if (SerialBT.read() == 'A') { estado = RECEBENDO; t_resposta = agora; break; }
      }
      if (estado == RECEBENDO) {  // se o pacote já chegou inteiro, lê agora mesmo
        if (SerialBT.available() >= PK_TAM) comunicacao();
        return;
      }
      if (agora - t_pedido > TIMEOUT_PEDIDO_MS) { estado = DRENANDO; t_ult_byte = agora; }
      return;
    case DRENANDO:  // joga fora o que sobrar até a linha ficar quieta
      while (SerialBT.available()) { SerialBT.read(); t_ult_byte = agora; }
      if (agora - t_ult_byte >= SILENCIO_MS) estado = LIVRE;
      return;
    default:
      while (SerialBT.available()) SerialBT.read();
      SerialBT.write('A'); estado = PEDIU; t_pedido = agora;
  }
}

// =====================================================================
// Avisos
// =====================================================================
struct Aviso {
  const char* id; uint8_t icone; int8_t elemento;  // elemento: 0-2 relógio, 10-14 cartão, -1 nenhum
  const char* titulo; const char* curto; const char* dica;
  uint8_t nivel, bruto; uint32_t desde, quando;
};
static Aviso AV[] = {  // a ordem é a prioridade
  {"poleo", IC_OLEO, 2, "PRESSÃO DE ÓLEO", "PRESSÃO DE ÓLEO BAIXA", "mín. 1.0 bar com o motor ligado"},
  {"sync", IC_SYNC, -1, "PERDA DE SINCRONISMO", "PERDA DE SINCRONISMO", "confira sensor de rotação e de fase"},
  {"comb", IC_COMB, 12, "PRESSÃO DE COMBUSTÍVEL", "COMBUSTÍVEL BAIXO", "combustível menos turbo abaixo de 2,2 bar"},
  {"turbo", IC_TURBO, 1, "OVERBOOST", "TURBO ALTO", "máx. 1.6 bar · alivie o pé"},
  {"cab", IC_TEMP, 10, "CABEÇOTE SUPERAQUECIDO", "CABEÇOTE QUENTE", "máx. 215 °C · reduza a carga"},
  {"toleo", IC_TEMP, 11, "ÓLEO SUPERAQUECIDO", "ÓLEO QUENTE", "máx. 135 °C"},
  {"lambda", IC_LAMBDA, 0, "MISTURA POBRE", "MISTURA POBRE", "com turbo acima de 0.2 bar"},
  {"bat", IC_BAT, 14, "BATERIA", "BATERIA", ""},
  {"ar", IC_TEMP, 13, "AR QUENTE", "AR QUENTE", ""},
};
static const int N_AV = sizeof(AV) / sizeof(AV[0]);

static uint8_t nivel_bruto(int i, const Dados& d) {
  uint32_t agora = millis();
  bool vigia_pressao = motor_ligado && agora - motor_desde > MOTOR_LIGADO_MS && tem_pressoes;
  switch (i) {
    case 0: if (!vigia_pressao) return 0; return d.p_oleo < LIM_P_OLEO_CRITICO ? 2 : (d.p_oleo < LIM_P_OLEO_ATENCAO && d.rpm > RPM_P_OLEO_ATENCAO) ? 1 : 0;
    case 1: return motor_ligado && (!sincronizado || (ultima_perda_sync && agora - ultima_perda_sync < 5000)) ? 2 : 0;
    case 2: { if (!vigia_pressao) return 0; float df = d.p_comb - d.turbo; return df < LIM_COMB_CRITICO ? 2 : df < LIM_COMB_ATENCAO ? 1 : 0; }
    case 3: return d.turbo > LIM_TURBO_CRITICO ? 2 : d.turbo > LIM_TURBO_ATENCAO ? 1 : 0;
    case 4: return d.cab >= LIM_CAB_CRITICO ? 2 : d.cab >= LIM_CAB_ATENCAO ? 1 : 0;
    case 5: return d.t_oleo >= LIM_T_OLEO_CRITICO ? 2 : d.t_oleo >= LIM_T_OLEO_ATENCAO ? 1 : 0;
    case 6: if (d.turbo < LIM_LAMBDA_TURBO || !motor_ligado) return 0; return d.lambda > LIM_LAMBDA_CRITICO ? 2 : d.lambda > LIM_LAMBDA_ATENCAO ? 1 : 0;
    case 7: return (d.bat < LIM_BAT_BAIXA || d.bat > LIM_BAT_ALTA) && motor_ligado ? 1 : 0;
    case 8: return d.ar >= LIM_AR_ATENCAO ? 1 : 0;
  }
  return 0;
}
static void valor_aviso(int i, const Dados& d, char* v, int nv, char* u, int nu) {
  u[0] = 0;
  switch (i) {
    case 0: snprintf(v, nv, "%.1f", d.p_oleo); snprintf(u, nu, "bar"); break;
    case 1: snprintf(v, nv, "%dx", (uint8_t)(perdas_sync - perdas_sync_ini)); break;
    case 2: snprintf(v, nv, "%.1f", d.p_comb); snprintf(u, nu, "bar"); break;
    case 3: snprintf(v, nv, "%.2f", d.turbo); snprintf(u, nu, "bar"); break;
    case 4: snprintf(v, nv, "%d°", (int)lroundf(d.cab)); break;
    case 5: snprintf(v, nv, "%d°", (int)lroundf(d.t_oleo)); break;
    case 6: snprintf(v, nv, "λ %.2f", d.lambda); break;
    case 7: snprintf(v, nv, "%.1f V", d.bat); break;
    case 8: snprintf(v, nv, "%d°", (int)lroundf(d.ar)); break;
  }
}
static void atualiza_avisos(bool ao_vivo) {
  uint32_t agora = millis();
  for (int i = 0; i < N_AV; i++) {
    Aviso& a = AV[i];
    uint8_t b = ao_vivo ? nivel_bruto(i, filtrado) : 0;
    if (b != a.bruto) { a.bruto = b; a.desde = agora; }
    if (b > a.nivel && agora - a.desde >= (b == 2 ? T_ENTRA_CRITICO : T_ENTRA_ATENCAO)) { a.nivel = b; a.quando = agora; }
    else if (b < a.nivel && (agora - a.desde >= T_SAI_AVISO || !ao_vivo)) { a.nivel = b; if (b) a.quando = agora; }
  }
}

// =====================================================================
// Faixas de acionamento (mapa, launch, ECU conectada)
// =====================================================================
struct Acionamento { bool ativo; uint32_t inicio, dur; uint32_t cor; uint8_t icone; char txt[32]; char sub[16]; };
static Acionamento acion = {};
static void mostra_acionamento(const char* txt, uint32_t cor, uint8_t icone, uint32_t dur, const char* sub = "") {
#ifdef SIMULADOR_LOG
  fprintf(stderr, "%6lu acionamento: %s\n", (unsigned long)millis(), txt);
#endif
  acion.ativo = true; acion.inicio = millis(); acion.dur = dur; acion.cor = cor; acion.icone = icone;
  strncpy(acion.txt, txt, sizeof acion.txt - 1); strncpy(acion.sub, sub, sizeof acion.sub - 1);
}

// =====================================================================
// Monta a cena do quadro
// =====================================================================
static uint32_t t_partida = 0;
static float pico_turbo = 0; static uint32_t t_pico = 0;
static uint32_t ult_txt = 0; static Dados mostrado = {};
static uint32_t faixa_id_ant = 0, faixa_inicio = 0, t_flat = 0, t_corte = 0;
static FaixaC faixa_saindo = {}; static uint32_t faixa_saida = 0;

static int16_t angulo(float frac) { return (int16_t)lroundf(ARCO_INI + (ARCO_FIM - ARCO_INI) * limita(frac)); }

static void monta_cena(uint32_t agora) {
  Cena& c = atual;
  memset(&c, 0, sizeof c);
  uint32_t bt = agora - t_partida;
  c.faixa.icone = IC_NENHUM; c.faixa.barra = -1; c.faixa.ind = -1;
  if (bt < 350) { c.preto = 1; return; }

  // ---------- partida: esqueleto da tela surgindo ----------
  if (bt < 1900) {
    for (int i = 0; i < 12; i++) { c.ic_cor[i] = K_OFF; c.ic_opac[i] = (uint8_t)(255 * suave((bt - 1350.0f - i * 40) / 200)); }
    if (bt > 1350 + 12 * 40) c.chip = 3;
    float q = suave((bt - 750.0f) / 400);
    for (int s = 0; s < 3; s += 2) {
      DialC& d = c.dial[s]; d.modo = MODO_ESQUELETO;
      d.x = (int16_t)lroundf(240 + (DG[s].cx - 240) * q); d.y = (int16_t)lroundf(148 + 2 * q);
      d.escala = (uint8_t)(60 + 40 * q); d.opac = bt > 750 ? (uint8_t)(255 * q) : 0;
    }
    DialC& t = c.dial[1]; t.modo = MODO_ESQUELETO; t.x = 240; t.y = 148;
    t.escala = (uint8_t)limita(100 * repique((bt - 350.0f) / 400), 1, 120); t.opac = (uint8_t)(255 * limita((bt - 350.0f) / 150));
    for (int i = 0; i < 5; i++) {
      float o = suave((bt - 1150.0f - i * 70) / 250);
      c.card[i].modo = MODO_ESQUELETO; c.card[i].opac = (uint8_t)(255 * o); c.card[i].dy = (int8_t)lroundf((1 - o) * 24);
    }
    return;
  }

  bool teste_luzes = bt < 2900;
  bool perdida = teve_dados && agora - ultimo_pacote > TEMPO_SEM_DADOS_MS;
  bool conectando = !teste_luzes && !teve_dados;
  bool sem_dados = teste_luzes || conectando || perdida;
  bool ao_vivo = !sem_dados;

  // valores mostrados: números a 10 Hz
  if (agora - ult_txt >= 100) { ult_txt = agora; mostrado = filtrado; }

  bool algum_crit = false, algum_aten = false;
  for (int i = 0; i < N_AV; i++) { if (AV[i].nivel == 2) algum_crit = true; if (AV[i].nivel == 1) algum_aten = true; }

  // ---------- topo ----------
  for (int i = 0; i < 12; i++) c.ic_opac[i] = 255;
  if (teste_luzes) {
    for (int i = 0; i < 12; i++) c.ic_cor[i] = i < 2 ? K_GRN : i < 9 ? K_AMB : K_BLU;
  } else {
    for (int i = 0; i < 12; i++) c.ic_cor[i] = K_OFF;
    int nivel_ic[9] = {0}; uint32_t quando_ic[9] = {0};
    for (int i = 0; i < N_AV; i++) {
      int k = AV[i].icone; if (k > 8 || !AV[i].nivel) continue;
      if (AV[i].nivel > nivel_ic[k]) nivel_ic[k] = AV[i].nivel;
      if (AV[i].quando > quando_ic[k]) quando_ic[k] = AV[i].quando;
    }
    for (int k = IC_OLEO; k <= IC_BAT; k++) {
      if (!nivel_ic[k] || sem_dados) continue;
      uint32_t cor = nivel_ic[k] == 2 ? K_RED : K_AMB;
      bool apaga = (agora - quando_ic[k] < T_PISCA_ENTRADA && !pisca(agora, 3)) || (nivel_ic[k] == 2 && !pisca(agora, 2));
      c.ic_cor[k] = apaga ? K_OFF : cor;
    }
    c.ic_cor[IC_ECU] = conectando ? (pisca(agora, 2) ? K_BLU : K_OFF) : perdida ? (pisca(agora, 1) ? K_RED : K_OFF) : K_GRN;
    if (!sem_dados) {
      c.ic_cor[IC_SYNC] = AV[1].nivel ? (pisca(agora, 2) ? K_RED : K_OFF) : sincronizado ? K_GRN : K_OFF;
      c.ic_cor[IC_MOTOR] = algum_crit ? (pisca(agora, 2) ? K_RED : K_OFF) : erro_ecu ? K_AMB : K_OFF;
      if (flat) t_flat = agora;          // o ícone fica aceso mais 600 ms depois do último sinal
      if (corte_giro) t_corte = agora;
      c.ic_cor[IC_LAUNCH] = launch ? K_BLU : K_OFF;
      c.ic_cor[IC_FLAT] = t_flat && agora - t_flat < 600 ? K_BLU : K_OFF;
      c.ic_cor[IC_LIMIT] = t_corte && agora - t_corte < 600 ? K_BLU : K_OFF;
      if (launch && acion.ativo && acion.icone == IC_LAUNCH && agora - acion.inicio < 1500 && !pisca(agora, 3)) c.ic_cor[IC_LAUNCH] = K_OFF;
    }
  }
  c.chip = mapa_eco ? 2 : 1;

  // ---------- relógios ----------
  float varre = -1;
  if (teste_luzes) { float x = (bt - 1900.0f) / 1000; varre = x < 0.5f ? suave(x * 2) : 1 - suave((x - 0.5f) * 2); }
  float fr[3] = {(filtrado.lambda - 0.6f) / 0.6f, (filtrado.turbo + 1) / 2.5f, filtrado.p_oleo / 6};
  if (fr[1] > pico_turbo) { pico_turbo = fr[1]; t_pico = agora; }
  else if (agora - t_pico > T_PICO_TURBO) pico_turbo = std::max(fr[1], pico_turbo - 0.004f);
  auto est_el = [&](int el) -> uint8_t {
    if (sem_dados) return EST_APAGADO;
    for (int i = 0; i < N_AV; i++) if (AV[i].elemento == el && AV[i].nivel) return AV[i].nivel;
    return EST_OK;
  };
  for (int i = 0; i < 3; i++) {
    DialC& d = c.dial[i];
    d.x = DG[i].cx; d.y = DG[i].cy; d.escala = 100; d.opac = 255; d.modo = MODO_NORMAL;
    if (varre >= 0) { d.ang = angulo(varre); d.est = EST_OK; strcpy(d.txt, "--"); continue; }
    d.est = est_el(i);
    if (sem_dados) { d.ang = 0; strcpy(d.txt, "--"); continue; }
    d.ang = angulo(fr[i]);
    if (i == 1) d.pico = angulo(pico_turbo);
    if (i == 0) snprintf(d.txt, sizeof d.txt, "%.2f", mostrado.lambda);
    if (i == 1) snprintf(d.txt, sizeof d.txt, "%.2f", mostrado.turbo);
    if (i == 2) { if (tem_pressoes) snprintf(d.txt, sizeof d.txt, "%.1f", mostrado.p_oleo); else strcpy(d.txt, "--"); }
  }
  // ---------- cartões ----------
  for (int i = 0; i < 5; i++) {
    CardC& k = c.card[i]; k.opac = 255; k.modo = MODO_NORMAL; k.est = est_el(10 + i);
    if (sem_dados) { strcpy(k.txt, "--"); continue; }
    switch (i) {
      case 0: snprintf(k.txt, sizeof k.txt, "%d°", (int)lroundf(mostrado.cab)); break;
      case 1: snprintf(k.txt, sizeof k.txt, "%d°", (int)lroundf(mostrado.t_oleo)); break;
      case 2: if (tem_pressoes) snprintf(k.txt, sizeof k.txt, "%.1f", mostrado.p_comb); else strcpy(k.txt, "--"); break;
      case 3: snprintf(k.txt, sizeof k.txt, "%d°", (int)lroundf(mostrado.ar)); break;
      case 4: snprintf(k.txt, sizeof k.txt, "%.1f", mostrado.bat); break;
    }
  }

  // ---------- faixa: conectando > sem ECU > atenção > acionamento ----------
  FaixaC& f = c.faixa;
  uint32_t id = 0;
  int n_aten = 0, primeiro = -1;
  for (int i = 0; i < N_AV; i++) if (AV[i].nivel == 1) { if (primeiro < 0) primeiro = i; n_aten++; }
  if (conectando) {
    id = 1; f.ativa = 1; f.cor = K_BLU; f.cor_txt = K_W; f.icone = IC_ECU; strcpy(f.txt, "CONECTANDO À ECU");
    f.ind = (int16_t)((agora % 900) * (largura_faixa(f) - 64) / 900);
  } else if (perdida) {
    id = 2; f.ativa = 1; f.cor = K_RED; f.cor_txt = K_W; f.icone = IC_ECU; strcpy(f.txt, "SEM COMUNICAÇÃO COM A ECU");
  } else if (!teste_luzes && n_aten && !algum_crit) {
    id = 100 + primeiro; f.ativa = 1; f.cor = K_AMB; f.cor_txt = K_PRETO; f.icone = AV[primeiro].icone; f.mais = n_aten - 1;
    const char* curto = AV[primeiro].curto;
    if (primeiro == 7) curto = filtrado.bat < LIM_BAT_BAIXA ? "BATERIA BAIXA" : "BATERIA ALTA";
    strncpy(f.txt, curto, sizeof f.txt - 1);
    char v[12], u[6]; valor_aviso(primeiro, filtrado, v, sizeof v, u, sizeof u);
    snprintf(f.sub, sizeof f.sub, u[0] ? "%s %s" : "%s", v, u);
  } else if (!teste_luzes && acion.ativo && !algum_crit) {
    uint32_t e = agora - acion.inicio;
    if (e > acion.dur) acion.ativo = false;
    else {
      id = 1000 + acion.inicio; f.ativa = 1; f.cor = acion.cor; f.cor_txt = K_W; f.icone = acion.icone;
      strcpy(f.txt, acion.txt); strcpy(f.sub, acion.sub);
      f.barra = (int16_t)((largura_faixa(f) - 6) * (1 - e / (float)acion.dur));
    }
  }
  if (id != faixa_id_ant) {
    if (faixa_id_ant && !id) { faixa_saindo = tela.faixa; faixa_saida = agora; }
    faixa_id_ant = id; faixa_inicio = agora;
  }
  if (f.ativa) f.dy = (int8_t)lroundf((1 - suave((agora - faixa_inicio) / (float)T_FAIXA_ANIM)) * 10);
  else if (faixa_saindo.ativa && agora - faixa_saida < T_FAIXA_ANIM && !algum_crit) {
    f = faixa_saindo; f.dy = (int8_t)lroundf(suave((agora - faixa_saida) / (float)T_FAIXA_ANIM) * 12);
  } else faixa_saindo.ativa = 0;

  // ---------- alerta crítico ----------
  if (algum_crit && ao_vivo) {
    int n = 0, k = -1;
    for (int i = 0; i < N_AV; i++) if (AV[i].nivel == 2) { if (k < 0) k = i; n++; }
    CritC& cr = c.crit; cr.ativo = 1; cr.moldura = pisca(agora, 2); cr.icone = AV[k].icone; cr.mais = n - 1;
    strncpy(cr.tit, AV[k].titulo, sizeof cr.tit - 1); strncpy(cr.dica, AV[k].dica, sizeof cr.dica - 1);
    valor_aviso(k, filtrado, cr.val, sizeof cr.val, cr.un, sizeof cr.un);
  }
}

// =====================================================================
// LEDs do shift light
// =====================================================================
// forcar = acabou de mandar um quadro para a tela: atualiza na hora, para piscar junto com ela
static void atualiza_leds(uint32_t agora, bool forcar = false) {
  static uint32_t ult = 0; if (!forcar && agora - ult < 30) return; ult = agora;
  FastLED.clear();
  bool ao_vivo = teve_dados && agora - ultimo_pacote < TEMPO_SEM_DADOS_MS;
  if (tela_valida && tela.crit.ativo) {
    // Alerta crítico: pisca em vermelho junto com a moldura que está na tela agora,
    // com brilho reduzido para não ofuscar
    FastLED.setBrightness(BRILHO_LED_CRITICO);
    if (tela.crit.moldura) fill_solid(leds, NUM_LEDS, CRGB(255, 0, 0));
  } else if (ao_vivo) {
    float r = filtrado.rpm;
    if (r >= RPM_SHIFT) { FastLED.setBrightness(100); if (pisca(agora, 6)) fill_solid(leds, NUM_LEDS, CRGB(255, 0, 0)); }
    else {
      if (r >= RPM_LED1) { FastLED.setBrightness(50); leds[0] = leds[4] = CRGB(0, 255, 0); }
      if (r >= RPM_LED2) { FastLED.setBrightness(75); leds[1] = leds[3] = CRGB(255, 165, 0); }
    }
  }
  FastLED.show();
}

// =====================================================================
// Segurança: watchdog, Bluetooth fora do loop e telemetria pela USB
// =====================================================================
#ifndef SIMULADOR_PC
// O loop (tela, avisos, LEDs) é vigiado: se ficar WDT_SEGUNDOS sem passar pelo fim, o ESP32 reinicia
// sozinho, em vez de deixar a tela congelada mostrando valores velhos.
static void liga_watchdog() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  esp_task_wdt_config_t cfg = {};
  cfg.timeout_ms = WDT_SEGUNDOS * 1000; cfg.idle_core_mask = 1; cfg.trigger_panic = true;
  if (esp_task_wdt_reconfigure(&cfg) != ESP_OK) esp_task_wdt_init(&cfg);
#else
  esp_task_wdt_init(WDT_SEGUNDOS, true);  // true = reinicia (o padrão do Arduino só escreve um aviso)
#endif
  esp_task_wdt_add(NULL);
}
static inline void alimenta_watchdog() { esp_task_wdt_reset(); }

// SerialBT.connect() trava por até 10 s quando a Speeduino não responde. Por isso ela roda numa
// tarefa separada, no núcleo 0 (o mesmo da pilha Bluetooth), e a tela continua animando.
static void tarefa_bluetooth(void*) {
  for (;;) {
    if (!SerialBT.connected()) SerialBT.connect(MAC_SPEEDUINO);
    vTaskDelay(pdMS_TO_TICKS(RECONECTAR_A_CADA_MS));
  }
}
static void inicia_bluetooth() { xTaskCreatePinnedToCore(tarefa_bluetooth, "bt_conecta", 4096, nullptr, 1, nullptr, 0); }

static const char* motivo_reset() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "ligou";
    case ESP_RST_BROWNOUT: return "QUEDA DE TENSAO (brownout)";
    case ESP_RST_PANIC: return "ERRO (panic)";
    case ESP_RST_TASK_WDT: case ESP_RST_INT_WDT: case ESP_RST_WDT: return "WATCHDOG";
    case ESP_RST_SW: return "reinicio por software";
    default: return "outro";
  }
}
// A cada 10 s, pela USB (115200): quadros por segundo, quadro mais lento, memória livre e pilha do loop.
static void telemetria(uint32_t agora, uint32_t dur_quadro) {
  static uint32_t t0 = 0, quadros = 0, pior = 0;
  quadros++; if (dur_quadro > pior) pior = dur_quadro;
  if (agora - t0 < 10000) return;
  Serial.printf("[painel] %.1f quadros/s, pior %u ms | heap livre %u (min %u, maior bloco %u) | pilha do loop sobrando %u | BT %s\n",
                quadros * 1000.0f / (agora - t0), (unsigned)pior, (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap(),
                (unsigned)ESP.getMaxAllocHeap(), (unsigned)uxTaskGetStackHighWaterMark(NULL), SerialBT.connected() ? "ok" : "desconectado");
  t0 = agora; quadros = 0; pior = 0;
}
#else
// Simulador: sem watchdog nem tarefas; a conexão "trava" o loop como antes (só 1,5 s).
static void liga_watchdog() {}
static inline void alimenta_watchdog() {}
static void inicia_bluetooth() {}
static void telemetria(uint32_t, uint32_t) {}
#endif

// =====================================================================
void setup() {
  Serial.begin(115200);
#ifndef SIMULADOR_PC
  Serial.printf("\n[painel] partida, motivo do último reset: %s\n", motivo_reset());
#endif
  tft.init();
  tft.setRotation(1);
  tft.fillScreen(TFT_BLACK);
  spr.setColorDepth(16);
  // Buffer de desenho antes do Bluetooth (que ocupa muita RAM). Se faltar memória, tenta um menor.
  for (int linhas = LINHAS_BUFFER; linhas >= 8 && !linhas_buf; linhas /= 2)
    if (spr.createSprite(480, linhas)) linhas_buf = linhas;
  if (linhas_buf != LINHAS_BUFFER) Serial.printf("[painel] buffer de desenho reduzido para %d linhas\n", linhas_buf);
  FastLED.addLeds<WS2811, LED_PIN, GRB>(leds, NUM_LEDS).setCorrection(TypicalLEDStrip);
  FastLED.clear(); FastLED.show();
  SerialBT.begin(NOME_BT, true);
  t_partida = millis();
  liga_watchdog();
}

void loop() {
  static uint32_t ult_quadro = 0, ult_loop = 0, ult_tentativa = 0;
  static bool eco_ant = false, launch_ant = false, dados_ant = false, primeiro = true, bt_iniciado = false;
  alimenta_watchdog();
  comunicacao();
  uint32_t agora = millis();  // depois da comunicação, para nunca ficar antes do último pacote

  // filtro dos valores (constante de tempo FILTRO_MS)
  float dt = agora - ult_loop; ult_loop = agora;
  float k = 1 - expf(-dt / FILTRO_MS);
  float* fb = (float*)&bruto; float* ff = (float*)&filtrado;
  for (unsigned i = 0; i < sizeof(Dados) / sizeof(float); i++) ff[i] += (fb[i] - ff[i]) * k;

  bool ao_vivo = agora - t_partida > 2900 && teve_dados && agora - ultimo_pacote <= TEMPO_SEM_DADOS_MS;
  atualiza_avisos(ao_vivo);

  // eventos de acionamento
  if (ao_vivo && !dados_ant) mostra_acionamento("ECU CONECTADA", K_ECO, IC_ECU, T_ECU_CONECTADA);
  dados_ant = ao_vivo;
  if (ao_vivo) {
    if (primeiro) { eco_ant = mapa_eco; launch_ant = launch; primeiro = false; }
    if (mapa_eco != eco_ant) {
      if (mapa_eco) mostra_acionamento("MAPA ECO SELECIONADO", K_ECO, IC_MAPA_E, T_ACIONAMENTO);
      else mostra_acionamento("MAPA SPORT SELECIONADO", K_SPT, IC_MAPA_S, T_ACIONAMENTO);
    }
    if (launch && !launch_ant) {
      char b[16]; snprintf(b, sizeof b, "%d rpm", (int)(lroundf(bruto.rpm / 100) * 100));
      mostra_acionamento("LAUNCH ATIVO", K_BLU, IC_LAUNCH, T_ACIONAMENTO, b);
    }
    eco_ant = mapa_eco; launch_ant = launch;
  }

  if (agora - ult_quadro >= QUADRO_MS) {
    ult_quadro = agora;
    monta_cena(agora);
    compara_e_desenha();
    atualiza_leds(millis(), true);
    telemetria(agora, millis() - agora);
#ifdef SIMULADOR_LOG
    static uint32_t q = 0, t0 = 0; q++;
    if (agora - t0 >= 2000) { fprintf(stderr, "%6lu %.1f quadros/s\n", (unsigned long)agora, q * 1000.0f / (agora - t0)); q = 0; t0 = agora; }
#endif
  }
  atualiza_leds(agora);

  // Bluetooth: conecta depois da animação de partida (a tela já mostra "Conectando à ECU") e reconecta se cair
  if (ult_quadro - t_partida > 2950) {
#ifdef SIMULADOR_PC
    (void)bt_iniciado;
    if (!SerialBT.connected() && agora - ult_tentativa > RECONECTAR_A_CADA_MS) { ult_tentativa = agora; SerialBT.connect(MAC_SPEEDUINO); }
#else
    (void)ult_tentativa;
    if (!bt_iniciado) { bt_iniciado = true; inicia_bluetooth(); }
#endif
  }
}
