// Simulador do painel: núcleo.
//  - Emula o controlador ILI9488 (recebe os bytes SPI que a TFT_eSPI manda)
//  - Implementa millis(), delay(), digitalWrite()... no PC
//  - Chama setup() e loop() do firmware (src/main.cpp, sem alterações)
#include <Arduino.h>
#include <SPI.h>
#include <FastLED.h>
#include <BluetoothSerial.h>
#include <tft_setup.h>
#include "sim_plataforma.h"
#include "speeduino_fake.h"
#include <chrono>
#include <thread>
#include <random>
#include <string>
#include <vector>
#include <cstdio>
#include <ctime>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define criar_pasta(p) _mkdir(p)
#else
#define criar_pasta(p) mkdir(p, 0755)
#endif

// ---- Firmware ----
void setup();
void loop();
void sim_injetar_variaveis(const EstadoMotor& e);  // sim_injecao.cpp
double sim_calibra_fator_esp32();                 // sim_calibra.cpp

// ---- Globais do "Arduino" ----
HardwareSerial Serial;
SPIClass SPI;
fs::FS SPIFFS;
fs::FS LittleFS;
CFastLED FastLED;
CRGB* sim_leds = nullptr;
int sim_num_leds = 0;
uint8_t sim_led_brightness = 255;
CRGB sim_led_shown[64];
static uint8_t sim_led_shown_brilho = 255;

static const int PAINEL_W = 320, PAINEL_H = 480;   // memória do ILI9488 (retrato)
static const int TELA_W = 480, TELA_H = 320;       // como a tela fica montada (paisagem)
static uint32_t gram[PAINEL_W * PAINEL_H];         // memória de vídeo do controlador

static OpcoesSim opcoes;
static auto t0 = std::chrono::steady_clock::now();
static unsigned long ultimo_quadro = 0;
static bool saindo = false;
static int dc_pin = HIGH;
static std::mt19937 rng(1);
static double seg_esperando = 0;     // tempo gasto esperando (SPI emulado, delay): não é processamento
static uint64_t bytes_pixel = 0;     // bytes de pixel recebidos pelo controlador
static double fator_esp32 = 1;       // ESP32 é tantas vezes mais lento que este PC (calibrado na partida)
static double qps_tela = 0;          // quadros por segundo que chegaram na tela
static void sim_tick(bool forcar = false);

// Velocidade do ESP32: o tempo que o firmware passou processando desde o último ponto (fora a espera
// do SPI e os delays) é esticado pelo fator calibrado. É chamado sempre que a TFT_eSPI abre uma
// transmissão (CS da tela em LOW) e no fim de cada loop(), para o atraso cair no meio do quadro como
// no ESP32. O tempo com o CS em LOW é envio de pixels: já é emulado pelo SPI a 40 MHz, não estica.
static std::chrono::steady_clock::time_point t_ponto;
static double esperando_ponto = 0;
static void estica_cpu() {
  // "devido": quanto o ESP32 ainda estaria atrasado em relação ao PC. Pode ficar negativo (crédito),
  // porque a janela do simulador também gasta tempo; assim esse tempo conta como parte do atraso.
  static double devido = 0;
  static bool dentro = false;
  if (dentro) return;
  auto agora = std::chrono::steady_clock::now();
  double proc = std::chrono::duration<double>(agora - t_ponto).count() - (seg_esperando - esperando_ponto);
  if (opcoes.cpu_esp32 && proc > 0) {
    dentro = true;
    devido += proc * (fator_esp32 * opcoes.ajuste_cpu - 1);
    while (devido > 0) {
      auto t = std::chrono::steady_clock::now();
      if (devido > 0.020) { sim_tick(); plat_dormir_ms(1); }  // espera longa: mantém a janela viva
      else while (std::chrono::steady_clock::now() - t < std::chrono::duration<double>(devido)) {}
      devido -= std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count();
    }
    if (devido < -0.050) devido = -0.050;
    dentro = false;
  }
  t_ponto = std::chrono::steady_clock::now(); esperando_ponto = seg_esperando;
}

// ================= Controlador ILI9488 emulado =================
namespace ili {
static uint8_t cmd = 0;
static int nparam = 0;
static uint8_t params[8];
static int xs = 0, xe = PAINEL_W - 1, ys = 0, ye = PAINEL_H - 1;  // janela (coordenadas lógicas)
static int cx = 0, cy = 0;
static uint8_t madctl = 0;
static uint8_t px[3]; static int npx = 0;
static bool invertido = false, ligado = true;

static void grava_pixel(uint32_t rgb) {
  // Endereço lógico (coluna cx, página cy) -> posição física, conforme MADCTL
  int c = cx, p = cy;
  bool mv = madctl & 0x20, mx = madctl & 0x40, my = madctl & 0x80;
  int x, y;
  if (mv) { x = p; y = c; } else { x = c; y = p; }
  if (mx) x = PAINEL_W - 1 - x;
  if (my) y = PAINEL_H - 1 - y;
  if (x >= 0 && x < PAINEL_W && y >= 0 && y < PAINEL_H) gram[y * PAINEL_W + x] = rgb;
  // Avança o ponteiro de escrita dentro da janela
  if (++cx > xe) { cx = xs; if (++cy > ye) cy = ys; }
}

static void comando(uint8_t c) {
  cmd = c; nparam = 0; npx = 0;
  switch (c) {
    case 0x01: madctl = 0; break;            // reset por software
    case 0x20: invertido = false; break;
    case 0x21: invertido = true; break;
    case 0x28: ligado = false; break;
    case 0x29: ligado = true; break;
    case 0x2C: cx = xs; cy = ys; break;      // RAMWR
  }
}

static void dado(uint8_t d) {
  switch (cmd) {
    case 0x2A:  // CASET
    case 0x2B:  // PASET
      if (nparam < 4) params[nparam++] = d;
      if (nparam == 4) {
        int a = (params[0] << 8) | params[1], b = (params[2] << 8) | params[3];
        if (cmd == 0x2A) { xs = a; xe = b; } else { ys = a; ye = b; }
      }
      break;
    case 0x2C:  // RAMWR (18 bits por pixel: 3 bytes R, G, B)
    case 0x3C:
      px[npx++] = d; bytes_pixel++;
      if (npx == 3) { npx = 0; grava_pixel(((uint32_t)px[0] << 16) | ((uint32_t)px[1] << 8) | px[2]); }
      break;
    case 0x36: madctl = d; break;
    default: break;
  }
}
}  // namespace ili

// Emula o tempo do barramento SPI do ESP32 (padrão 40 MHz): sem isso o PC desenharia
// instantaneamente e as animações pareceriam mais lisas do que vão ficar na tela de verdade.
static void espera_spi() {
  static uint64_t bytes = 0;
  static std::chrono::steady_clock::time_point ref;
  if (opcoes.spi_mhz <= 0) return;
  if (bytes == 0) ref = std::chrono::steady_clock::now();
  if ((++bytes & 255) != 0) return;
  auto alvo = ref + std::chrono::nanoseconds((uint64_t)(bytes * 8000.0 / opcoes.spi_mhz));
  auto agora = std::chrono::steady_clock::now();
  if (agora > alvo + std::chrono::milliseconds(2)) { bytes = 0; return; }  // estava parado: recomeça a conta
  while (std::chrono::steady_clock::now() < alvo) {}
}
void sim_spi_byte(uint8_t b) {
  if (dc_pin == LOW) ili::comando(b); else ili::dado(b);
  espera_spi();
}

// ================= Funções do Arduino =================
unsigned long millis() {
  return (unsigned long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
}
unsigned long micros() {
  return (unsigned long)std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count();
}
void delay(unsigned long ms) {
  auto t = std::chrono::steady_clock::now();
  unsigned long ini = millis();
  while (millis() - ini < ms) { sim_tick(); plat_dormir_ms(1); }
  seg_esperando += std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count();
}
void delayMicroseconds(unsigned int us) {
  unsigned long ini = micros();
  while (micros() - ini < us) {}
}
void yield() { sim_tick(); }
void pinMode(uint8_t, uint8_t) {}
void digitalWrite(uint8_t pin, uint8_t val) {
#ifdef TFT_DC
  if (pin == TFT_DC) dc_pin = val;
#endif
#ifdef TFT_CS
  static std::chrono::steady_clock::time_point t_cs;
  static int cs = HIGH;
  if (pin == TFT_CS && val != cs) {
    cs = val;
    if (val == LOW) { estica_cpu(); t_cs = std::chrono::steady_clock::now(); }
    else seg_esperando += std::chrono::duration<double>(std::chrono::steady_clock::now() - t_cs).count();
  }
#endif
}
int digitalRead(uint8_t) { return HIGH; }
int analogRead(uint8_t) { return 0; }
void analogWrite(uint8_t, int) {}
long random(long mx) { return mx <= 0 ? 0 : (long)(rng() % (unsigned long)mx); }
long random(long mn, long mx) { return mx <= mn ? mn : mn + random(mx - mn); }
void randomSeed(unsigned long s) { rng.seed(s); }

int Stream::timedRead() {
  unsigned long ini = millis();
  do { int c = read(); if (c >= 0) return c; sim_tick(); } while (millis() - ini < _timeout);
  return -1;
}
size_t Stream::readBytes(uint8_t* buf, size_t len) {
  size_t n = 0;
  while (n < len) { int c = timedRead(); if (c < 0) break; buf[n++] = (uint8_t)c; }
  return n;
}

// ================= Bluetooth falso =================
static bool bt_conectado = false;
bool BluetoothSerial::begin(String, bool) { return true; }
bool BluetoothSerial::connect(uint8_t*) { delay(1500); connected_ = bt_conectado = true; return true; }
bool BluetoothSerial::connect(String) { return connect((uint8_t*)nullptr); }
bool BluetoothSerial::connect() { return connect((uint8_t*)nullptr); }
bool BluetoothSerial::connected(int) { return connected_; }
int BluetoothSerial::available() { return connected_ ? speeduino_disponivel() : 0; }
int BluetoothSerial::read() { return connected_ ? speeduino_le_byte(true) : -1; }
int BluetoothSerial::peek() { return connected_ ? speeduino_le_byte(false) : -1; }
size_t BluetoothSerial::write(uint8_t c) { if (connected_) speeduino_recebe_byte(c); return 1; }

// ================= LEDs =================
void sim_leds_show() {
  for (int i = 0; i < sim_num_leds && i < 64; i++) sim_led_shown[i] = sim_leds[i];
  sim_led_shown_brilho = sim_led_brightness;
}

// ================= Montagem da imagem =================
static const int MARGEM = 16, BARRA_LED = 44;
static int canvas_w() { return TELA_W * opcoes.escala + 2 * MARGEM; }
static int canvas_h() { return TELA_H * opcoes.escala + BARRA_LED + 2 * MARGEM; }
static std::vector<uint32_t> canvas;

static uint32_t pixel_tela(int X, int Y) {
  // A tela está montada em paisagem: X da tela = linha física, Y da tela = coluna física
  uint32_t c = gram[X * PAINEL_W + Y];
  if (ili::invertido) c = ~c & 0xFFFFFF;
  if (!ili::ligado) c = 0;
  return c;
}

static void montar_canvas() {
  int W = canvas_w(), H = canvas_h(), s = opcoes.escala;
  canvas.assign((size_t)W * H, 0x202226);
  // moldura
  for (int y = BARRA_LED + MARGEM - 4; y < BARRA_LED + MARGEM + TELA_H * s + 4; y++)
    for (int x = MARGEM - 4; x < MARGEM + TELA_W * s + 4; x++) canvas[(size_t)y * W + x] = 0x0b0b0c;
  // tela
  if (s == 1 || opcoes.nitido) {
    // Pixels exatos (blocos s x s)
    for (int Y = 0; Y < TELA_H; Y++)
      for (int X = 0; X < TELA_W; X++) {
        uint32_t c = pixel_tela(X, Y);
        for (int dy = 0; dy < s; dy++) {
          uint32_t* linha = &canvas[(size_t)(BARRA_LED + MARGEM + Y * s + dy) * W + MARGEM + X * s];
          for (int dx = 0; dx < s; dx++) linha[dx] = c;
        }
      }
  } else {
    // Ampliação suave (bilinear): no monitor do PC cada pixel da tela vira um bloco;
    // na tela real de 3,5" os pixels são bem menores, então a imagem suave fica mais parecida.
    static std::vector<uint32_t> fonte;
    fonte.resize((size_t)TELA_W * TELA_H);
    for (int Y = 0; Y < TELA_H; Y++)
      for (int X = 0; X < TELA_W; X++) fonte[(size_t)Y * TELA_W + X] = pixel_tela(X, Y);
    for (int y = 0; y < TELA_H * s; y++) {
      float fy = (y + 0.5f) / s - 0.5f;
      int y0 = (int)std::floor(fy); float wy = fy - y0;
      int ya = std::max(0, y0), yb = std::min(TELA_H - 1, y0 + 1);
      uint32_t* linha = &canvas[(size_t)(BARRA_LED + MARGEM + y) * W + MARGEM];
      for (int x = 0; x < TELA_W * s; x++) {
        float fx = (x + 0.5f) / s - 0.5f;
        int x0 = (int)std::floor(fx); float wx = fx - x0;
        int xa = std::max(0, x0), xb = std::min(TELA_W - 1, x0 + 1);
        uint32_t c00 = fonte[(size_t)ya * TELA_W + xa], c10 = fonte[(size_t)ya * TELA_W + xb];
        uint32_t c01 = fonte[(size_t)yb * TELA_W + xa], c11 = fonte[(size_t)yb * TELA_W + xb];
        uint32_t out = 0;
        for (int sh = 0; sh <= 16; sh += 8) {
          float a = ((c00 >> sh) & 255) * (1 - wx) + ((c10 >> sh) & 255) * wx;
          float b = ((c01 >> sh) & 255) * (1 - wx) + ((c11 >> sh) & 255) * wx;
          out |= (uint32_t)(a * (1 - wy) + b * wy + 0.5f) << sh;
        }
        linha[x] = out;
      }
    }
  }
  // LEDs do shift light
  int n = sim_num_leds > 0 ? std::min(sim_num_leds, 64) : 5;
  int raio = 12, espaco = 44;
  int x0 = W / 2 - (n - 1) * espaco / 2, cy = MARGEM + BARRA_LED / 2 - 6;
  float b = 0.35f + 0.65f * sim_led_shown_brilho / 255.0f;
  for (int i = 0; i < n; i++) {
    CRGB c = sim_num_leds > 0 ? sim_led_shown[i] : CRGB();
    bool aceso = c.r || c.g || c.b;
    uint32_t cor = aceso ? ((uint32_t)(c.r * b) << 16) | ((uint32_t)(c.g * b) << 8) | (uint32_t)(c.b * b) : 0x3a3a3e;
    int cx = x0 + i * espaco;
    for (int y = -raio - 6; y <= raio + 6; y++)
      for (int x = -raio - 6; x <= raio + 6; x++) {
        int d2 = x * x + y * y, px = cx + x, py = cy + y;
        if (px < 0 || py < 0 || px >= W || py >= H) continue;
        uint32_t& dst = canvas[(size_t)py * W + px];
        if (d2 <= raio * raio) dst = cor;
        else if (aceso && d2 <= (raio + 6) * (raio + 6)) {  // brilho em volta
          float a = 0.45f * (1.0f - (std::sqrt((float)d2) - raio) / 6.0f);
          uint32_t r = (uint32_t)(((dst >> 16) & 255) * (1 - a) + ((cor >> 16) & 255) * a);
          uint32_t g = (uint32_t)(((dst >> 8) & 255) * (1 - a) + ((cor >> 8) & 255) * a);
          uint32_t bb = (uint32_t)((dst & 255) * (1 - a) + (cor & 255) * a);
          dst = (r << 16) | (g << 8) | bb;
        }
      }
  }
}

// Grava a tela (480x320, sem zoom) em BMP
static bool salvar_bmp(const std::string& caminho) {
  FILE* f = std::fopen(caminho.c_str(), "wb");
  if (!f) return false;
  int w = TELA_W, h = TELA_H, linha = w * 3, tam = 54 + linha * h;
  uint8_t cab[54] = {'B', 'M'};
  auto p32 = [&](int o, uint32_t v) { cab[o] = v; cab[o + 1] = v >> 8; cab[o + 2] = v >> 16; cab[o + 3] = v >> 24; };
  p32(2, tam); p32(10, 54); p32(14, 40); p32(18, w); p32(22, h); cab[26] = 1; cab[28] = 24; p32(34, linha * h);
  std::fwrite(cab, 1, 54, f);
  std::vector<uint8_t> buf(linha);
  for (int y = h - 1; y >= 0; y--) {
    for (int x = 0; x < w; x++) { uint32_t c = pixel_tela(x, y); buf[x * 3] = c & 255; buf[x * 3 + 1] = (c >> 8) & 255; buf[x * 3 + 2] = (c >> 16) & 255; }
    std::fwrite(buf.data(), 1, linha, f);
  }
  std::fclose(f);
  return true;
}
// Grava o canvas inteiro (tela com zoom + LEDs) em BMP
static bool salvar_canvas_bmp(const std::string& caminho) {
  FILE* f = std::fopen(caminho.c_str(), "wb");
  if (!f) return false;
  int w = canvas_w(), h = canvas_h(), linha = (w * 3 + 3) & ~3, tam = 54 + linha * h;
  uint8_t cab[54] = {'B', 'M'};
  auto p32 = [&](int o, uint32_t v) { cab[o] = v; cab[o + 1] = v >> 8; cab[o + 2] = v >> 16; cab[o + 3] = v >> 24; };
  p32(2, tam); p32(10, 54); p32(14, 40); p32(18, w); p32(22, h); cab[26] = 1; cab[28] = 24; p32(34, linha * h);
  std::fwrite(cab, 1, 54, f);
  std::vector<uint8_t> buf(linha, 0);
  for (int y = h - 1; y >= 0; y--) {
    for (int x = 0; x < w; x++) { uint32_t c = canvas[(size_t)y * w + x]; buf[x * 3] = c & 255; buf[x * 3 + 1] = (c >> 8) & 255; buf[x * 3 + 2] = (c >> 16) & 255; }
    std::fwrite(buf.data(), 1, linha, f);
  }
  std::fclose(f);
  return true;
}

static std::vector<std::pair<unsigned long, int>> teclas_programadas;  // modo teste
static std::string mensagem_rodape;
static unsigned long mensagem_ate = 0;

static void capturar_tela() {
  criar_pasta("capturas");
  char nome[96];
  std::time_t t = std::time(nullptr);
  std::strftime(nome, sizeof nome, "capturas/tela_%Y%m%d_%H%M%S.bmp", std::localtime(&t));
  bool ok = salvar_bmp(nome);
  mensagem_rodape = ok ? std::string("Salvo: ") + nome : "Erro ao salvar captura";
  mensagem_ate = millis() + 3000;
}

static std::vector<std::string> texto_painel() {
  const EstadoMotor& e = speeduino_estado();
  char b[128];
  std::vector<std::string> L;
  L.push_back("SPEEDUINO SIMULADA");
  L.push_back(std::string("Modo: ") + (speeduino_modo() == MODO_AUTOMATICO ? "automatico" : "manual") + (speeduino_pausado() ? " (PAUSADO)" : ""));
  L.push_back("Fase: " + speeduino_descricao_fase());
  L.push_back(std::string("Dados: ") + (speeduino_firmware_pediu_dados() ? "via Bluetooth ('A')" : "injetados direto"));
  L.push_back("");
  snprintf(b, sizeof b, "RPM        %6.0f", e.rpm); L.push_back(b);
  snprintf(b, sizeof b, "MAP        %6.0f kPa (%+.2f bar)", e.map_kpa, (e.map_kpa - e.baro_kpa) / 100.0f); L.push_back(b);
  snprintf(b, sizeof b, "TPS        %6.0f %%", e.tps); L.push_back(b);
  snprintf(b, sizeof b, "Avanco     %6.1f graus", e.avanco); L.push_back(b);
  snprintf(b, sizeof b, "Lambda     %6.2f (AFR %.1f)", e.afr / 14.7f, e.afr); L.push_back(b);
  snprintf(b, sizeof b, "T. ar      %6.0f C", e.t_ar); L.push_back(b);
  snprintf(b, sizeof b, "T. cabecote%6.0f C", e.t_cabecote); L.push_back(b);
  snprintf(b, sizeof b, "T. oleo    %6.0f C", e.t_oleo); L.push_back(b);
  snprintf(b, sizeof b, "P. oleo    %6.1f bar", e.p_oleo); L.push_back(b);
  snprintf(b, sizeof b, "P. comb.   %6.1f bar", e.p_comb); L.push_back(b);
  snprintf(b, sizeof b, "Bateria    %6.1f V", e.bateria); L.push_back(b);
  std::string s = "Status:";
  if (!e.funcionando) s += " desligado";
  if (e.funcionando && !e.partida) s += " ligado";
  if (e.partida) s += " partida";
  if (e.aquecendo) s += " aquecendo";
  if (e.launch) s += " launch";
  if (e.flat_shift) s += " flat";
  if (e.corte_giro) s += " corte";
  L.push_back(s);
  L.push_back(std::string("Sync: ") + (e.sincronizado ? "sim" : "nao") + "   Mapa: " + (e.mapa2 ? "2 (ECO)" : "1 (SPORT)"));
  L.push_back("Falhas: " + speeduino_falhas_ativas());
  L.push_back("");
  L.push_back("TECLAS");
  L.push_back("Espaco pausa   M auto/manual");
  L.push_back("Cima/Baixo RPM  Esq/Dir MAP");
  L.push_back("X  chave de mapa Sport/Eco");
  L.push_back("T  esquenta motor   R zera a ECU");
  L.push_back("I ou F5  liga a chave de novo");
  L.push_back("FALHAS (liga/desliga, 0 limpa)");
  L.push_back("1 P.oleo   2 pobre   3 overboost");
  L.push_back("4 P.comb   5 cabecote  6 T.oleo");
  L.push_back("7 bateria  8 sync     9 ECU muda");
  L.push_back("P ou F12  salvar imagem da tela");
  L.push_back("V  velocidade do ESP32 liga/desliga");
  if (opcoes.cpu_esp32) { snprintf(b, sizeof b, "Processador: como o ESP32 (%.0fx mais lento que o PC)", fator_esp32 * opcoes.ajuste_cpu); L.push_back(b); }
  else L.push_back("Processador: velocidade do PC (irreal)");
  snprintf(b, sizeof b, "Quadros por segundo na tela: %.1f", qps_tela); L.push_back(b);
  L.push_back(opcoes.spi_mhz > 0 ? "SPI emulado a " + std::to_string(opcoes.spi_mhz) + " MHz (como no ESP32)" : std::string("SPI sem limite de velocidade"));
  L.push_back("");
  if (millis() < mensagem_ate) L.push_back(mensagem_rodape);
  return L;
}

// Chamado o tempo todo (no loop e dentro de delay): atualiza simulação, teclado e janela ~60x/s
static void sim_tick(bool forcar) {
  speeduino_atualizar();
  unsigned long agora = millis();
  if (!forcar && agora - ultimo_quadro < 16) return;
  ultimo_quadro = agora;
  if (!opcoes.sem_janela) {
    if (!plat_processar_eventos()) { saindo = true; std::exit(0); }
    int k;
    while ((k = plat_proxima_tecla()) != 0) {
      if (k == 100) capturar_tela();
      else if (k == 101) {
        opcoes.cpu_esp32 = !opcoes.cpu_esp32;
        mensagem_rodape = opcoes.cpu_esp32 ? "Velocidade do ESP32: ligada" : "Velocidade do ESP32: desligada (velocidade do PC)";
        mensagem_ate = millis() + 3000;
      } else speeduino_tecla(k);
    }
  }
  montar_canvas();
  while (!teclas_programadas.empty() && agora >= teclas_programadas.front().first) {
    if (teclas_programadas.front().second == 101) opcoes.cpu_esp32 = !opcoes.cpu_esp32;
    else speeduino_tecla(teclas_programadas.front().second);
    teclas_programadas.erase(teclas_programadas.begin());
  }
  if (!opcoes.sem_janela) plat_apresentar(canvas.data(), canvas_w(), canvas_h(), texto_painel());
  else {
    while (!opcoes.instantes_captura.empty() && agora >= opcoes.instantes_captura.front()) {
      char nome[512];
      snprintf(nome, sizeof nome, "%s/quadro_%06lu.bmp", opcoes.pasta_quadros.c_str(), opcoes.instantes_captura.front());
      salvar_canvas_bmp(nome);
      opcoes.instantes_captura.erase(opcoes.instantes_captura.begin());
    }
    if (opcoes.duracao_ms && agora >= opcoes.duracao_ms) std::exit(0);
  }
}

int main(int argc, char** argv) {
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--nitido") opcoes.nitido = true;
    if (a == "--escala" && i + 1 < argc) opcoes.escala = std::max(1, std::min(4, atoi(argv[++i])));
    else if (a == "--sem-janela" && i + 1 < argc) { opcoes.sem_janela = true; opcoes.pasta_quadros = argv[++i]; }
    else if (a == "--capturar" && i + 1 < argc) {  // lista de ms separados por vírgula
      std::string l = argv[++i]; size_t p = 0;
      while (p < l.size()) { size_t q = l.find(',', p); if (q == std::string::npos) q = l.size(); opcoes.instantes_captura.push_back(std::stoul(l.substr(p, q - p))); p = q + 1; }
    } else if (a == "--teclas" && i + 1 < argc) {  // ms:codigo,ms:codigo (codigos de speeduino_fake.h)
      std::string l = argv[++i]; size_t p = 0;
      while (p < l.size()) { size_t q = l.find(',', p); if (q == std::string::npos) q = l.size();
        std::string it = l.substr(p, q - p); size_t c = it.find(':');
        teclas_programadas.push_back({std::stoul(it.substr(0, c)), std::stoi(it.substr(c + 1))}); p = q + 1; }
    } else if (a == "--duracao" && i + 1 < argc) opcoes.duracao_ms = std::stoul(argv[++i]);
    else if (a == "--spi-mhz" && i + 1 < argc) opcoes.spi_mhz = atoi(argv[++i]);
    else if (a == "--velocidade-pc") opcoes.cpu_esp32 = false;
    else if (a == "--ajuste-cpu" && i + 1 < argc) opcoes.ajuste_cpu = atof(argv[++i]);
  }
  fator_esp32 = sim_calibra_fator_esp32();
  std::printf("Calibracao: o ESP32 desenha o painel ~%.0fx mais devagar que este PC%s\n", fator_esp32,
              opcoes.cpu_esp32 ? " (simulando essa velocidade; tecla V desliga)" : "");
  std::fflush(stdout);
  if (opcoes.sem_janela && opcoes.duracao_ms == 0) opcoes.duracao_ms = 10000;
  std::fill(gram, gram + PAINEL_W * PAINEL_H, 0x000000);
  if (!opcoes.sem_janela && !plat_iniciar(canvas_w(), canvas_h(), opcoes)) {
    std::fprintf(stderr, "Nao foi possivel abrir a janela\n");
    return 1;
  }
  t0 = std::chrono::steady_clock::now();
  t_ponto = t0; esperando_ponto = seg_esperando;
  setup();
  for (;;) {
    if (!speeduino_firmware_pediu_dados()) sim_injetar_variaveis(speeduino_estado());
    uint64_t px0 = bytes_pixel;
    t_ponto = std::chrono::steady_clock::now(); esperando_ponto = seg_esperando;
    loop();
    estica_cpu();
    static unsigned long t_qps = 0; static int quadros = 0;
    if (bytes_pixel != px0) quadros++;
    if (millis() - t_qps >= 1000) { qps_tela = quadros * 1000.0 / (millis() - t_qps); quadros = 0; t_qps = millis(); }
    sim_tick();
  }
}
