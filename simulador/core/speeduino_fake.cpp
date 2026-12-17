// Simulador: Speeduino falsa.
//
// Modo automático: roda um roteiro (partida, marcha lenta fria, aquecimento,
// arrancadas com turbo e troca de marcha, cruzeiro, desaceleração) e repete.
// Modo manual: você controla RPM e MAP pelo teclado.
// Teclas 1..9 ligam/desligam falhas (pressão de óleo, mistura pobre...); 0 limpa.
//
// O pacote enviado em resposta ao comando 'A' segue o layout das versões
// antigas da Speeduino (o mesmo que o firmware atual usa). Veja montar_pacote().
#include "speeduino_fake.h"
#include <Arduino.h>
#include <deque>
#include <vector>
#include <cmath>

static EstadoMotor st;
static ModoSim modo = MODO_AUTOMATICO;
static bool pausado = false;
static unsigned long t_inicio = 0, t_pausa_acum = 0, t_pausa_ini = 0, ultimo_ms = 0;
static std::string fase = "";
static float alvo_rpm_manual = 900, alvo_map_manual = 40;
static int forca_status = -1;  // -1 = automático

// Falhas que o usuário liga pelo teclado
enum { F_OLEO = 1, F_POBRE, F_OVERBOOST, F_COMB, F_CABECOTE, F_T_OLEO, F_BATERIA, F_SYNC, F_ECU, F_N };
static bool falha[F_N] = {};
static const char* nome_falha[F_N] = {"", "pressao oleo", "mistura pobre", "overboost", "pressao comb.",
                                      "cabecote quente", "oleo quente", "bateria", "sem sync", "ECU muda"};

// Bluetooth
static std::deque<uint8_t> rx_para_esp;       // bytes que o ESP32 vai ler
static std::deque<std::pair<unsigned long, std::vector<uint8_t>>> respostas_pendentes;
static bool pediu_dados = false;
static const unsigned long LATENCIA_BT_MS = 15;
static const int TAMANHO_PACOTE = 120;          // bytes após o 'A'

static float aproxima(float atual, float alvo, float taxa, float dt) {
  float k = 1.0f - std::exp(-taxa * dt);
  return atual + (alvo - atual) * k;
}
static float ruido(float amp) { return ((float)random(-1000, 1000) / 1000.0f) * amp; }

static unsigned long tempo_sim() {
  unsigned long agora = millis();
  unsigned long pausa = t_pausa_acum + (pausado ? agora - t_pausa_ini : 0);
  return agora - t_inicio - pausa;
}

// Roteiro do modo automático (tempo em segundos)
static void roteiro(float t, float& rpm_alvo, float& map_alvo, float& tps) {
  const float ciclo = 60.0f;
  float tc = std::fmod(t, ciclo);
  bool primeira_volta = t < ciclo;
  float boost_max = st.mapa2 ? 150.0f : 192.0f;  // Eco ~0,5 bar / Sport ~0,9 bar
  st.partida = st.ase = st.acel = st.desacel = st.corte_giro = st.flat_shift = st.launch = false;
  st.bomba = true;

  if (primeira_volta && tc < 2.5f) {
    fase = "Ignicao ligada"; rpm_alvo = 0; map_alvo = 100; tps = 0;
    st.funcionando = false; st.sincronizado = false; st.bomba = tc < 2.0f;  // escorva da bomba
    return;
  }
  if (primeira_volta && tc < 4.5f) {
    fase = "Partida"; rpm_alvo = 260 + ruido(30); map_alvo = 92; tps = 0;
    st.partida = true; st.funcionando = true; st.sincronizado = tc > 3.0f;
    return;
  }
  st.funcionando = true; st.sincronizado = true;
  if (primeira_volta && tc < 10.0f) { fase = "Pos-partida (ASE)"; rpm_alvo = 1250; map_alvo = 40; tps = 0; st.ase = true; return; }
  if (tc < 14.0f) { fase = "Marcha lenta"; rpm_alvo = 950 + ruido(25); map_alvo = 38 + ruido(1); tps = 0; return; }
  if (tc < 16.0f) { fase = "Launch (embreagem)"; rpm_alvo = 4000 + ruido(120); map_alvo = 120; tps = 100; st.launch = true; return; }
  const float inicio_arr = 16.0f;
  const float marchas[3] = {3.2f, 4.6f, 6.5f};
  float tt = tc - inicio_arr, acc = 0;
  for (int m = 0; m < 3; m++) {
    if (tt < acc + marchas[m]) {
      float f = (tt - acc) / marchas[m];
      char b[48]; snprintf(b, sizeof b, "Arrancada - %da marcha", m + 1); fase = b;
      if (f < 0.06f && m > 0) { rpm_alvo = 3900; map_alvo = boost_max - 25; tps = 100; st.flat_shift = true; }
      else {
        rpm_alvo = 3000 + f * 3500; tps = 100;
        float spool = std::min(1.0f, std::max(0.0f, (st.rpm - 2600) / 1400.0f));  // turbo enche
        map_alvo = 95 + (boost_max - 95) * spool;
        st.acel = f < 0.2f;
        if (rpm_alvo > 6300) { rpm_alvo = 6300; }
        st.corte_giro = st.rpm > 6200;
      }
      return;
    }
    acc += marchas[m];
  }
  float t2 = tt - acc;
  if (t2 < 2.0f) { fase = "Tirando o pe"; rpm_alvo = 3800; map_alvo = 25; tps = 0; st.desacel = true; return; }
  if (t2 < 14.0f) { fase = "Cruzeiro"; rpm_alvo = 3000 + 150 * std::sin(t2 * 0.8f); map_alvo = 80 + 8 * std::sin(t2 * 0.8f); tps = 30; return; }
  if (t2 < 18.0f) { fase = "Desacelerando"; rpm_alvo = 1500; map_alvo = 25; tps = 0; st.desacel = true; return; }
  fase = "Marcha lenta"; rpm_alvo = 950 + ruido(25); map_alvo = 38 + ruido(1); tps = 0;
}

void speeduino_atualizar() {
  unsigned long agora = millis();
  if (t_inicio == 0) { t_inicio = agora; ultimo_ms = agora; randomSeed(42); }
  float dt = (agora - ultimo_ms) / 1000.0f;
  if (dt > 0 && !pausado) {
    ultimo_ms = agora;
    float t = tempo_sim() / 1000.0f;
    float rpm_alvo, map_alvo, tps;
    if (modo == MODO_AUTOMATICO) roteiro(t, rpm_alvo, map_alvo, tps);
    else {
      fase = "Manual";
      st.partida = st.ase = st.acel = st.desacel = st.launch = st.flat_shift = false;
      st.funcionando = alvo_rpm_manual > 0; st.sincronizado = alvo_rpm_manual > 0; st.bomba = st.funcionando;
      rpm_alvo = alvo_rpm_manual + (alvo_rpm_manual > 0 ? ruido(15) : 0);
      map_alvo = alvo_map_manual; tps = constrain((alvo_map_manual - 30) * 1.5f, 0.f, 100.f);
      st.corte_giro = st.rpm > 6200;
    }
    if (falha[F_OVERBOOST] && map_alvo > 110) map_alvo += 75;
    float taxa_rpm = rpm_alvo > st.rpm ? 2.2f : 4.0f;
    st.rpm = std::max(0.0f, aproxima(st.rpm, rpm_alvo, taxa_rpm, dt));
    if (rpm_alvo == 0 && st.rpm < 30) st.rpm = 0;
    st.map_kpa = aproxima(st.map_kpa, map_alvo, 8.0f, dt);
    st.tps = aproxima(st.tps, tps, 15.0f, dt);
    st.corte_turbo = st.map_kpa > 225;   // proteção de overboost da ECU (~1,25 bar)
    float boost = std::max(0.0f, (st.map_kpa - st.baro_kpa) / 100.0f);
    float carga = std::min(1.0f, st.map_kpa / 200.0f) * std::min(1.0f, st.rpm / 5000.0f);

    // Temperaturas
    float alvo_cab = st.funcionando ? 150.0f + 60.0f * carga : st.t_cabecote;
    if (falha[F_CABECOTE]) alvo_cab = 214;
    st.t_cabecote = aproxima(st.t_cabecote, alvo_cab, falha[F_CABECOTE] ? 0.5f : 0.05f, dt);
    float alvo_oleo = st.funcionando ? 92.0f + 15.0f * carga : st.t_oleo;
    if (falha[F_T_OLEO]) alvo_oleo = 128;
    st.t_oleo = aproxima(st.t_oleo, alvo_oleo, falha[F_T_OLEO] ? 0.4f : 0.015f, dt);
    st.t_ar = aproxima(st.t_ar, st.funcionando ? 32.0f + 25.0f * boost : 25.0f, 0.3f, dt);
    st.aquecendo = st.funcionando && st.t_oleo < 60.0f && !st.partida;

    // Pressão de óleo (bar)
    float visc = 1.0f + (95.0f - st.t_oleo) / 120.0f;
    float alvo_p = st.rpm < 150 ? 0.0f : std::min(5.5f, (0.6f + st.rpm / 1400.0f) * visc);
    if (falha[F_OLEO]) alvo_p *= 0.15f;
    st.p_oleo = std::max(0.0f, aproxima(st.p_oleo, alvo_p, 3.0f, dt));
    // Pressão de combustível: 3 bar + pressão do turbo (regulador referenciado)
    float alvo_comb = st.bomba ? 3.0f + (st.map_kpa - st.baro_kpa) / 100.0f : 0.0f;
    if (falha[F_COMB]) alvo_comb -= 1.2f;
    st.p_comb = std::max(0.0f, aproxima(st.p_comb, alvo_comb + ruido(0.03f), 6.0f, dt));

    float av = 8 + std::min(st.rpm, 3200.0f) / 3200.0f * 22.0f - (st.map_kpa - 30) / 100.0f * 12.0f;
    if (st.partida) av = 8;
    st.avanco = av + ruido(0.3f);
    st.dwell = st.rpm < 150 ? 0 : 3.2f - st.rpm / 6000.0f * 0.4f;
    st.bateria = st.partida ? 10.4f + ruido(0.2f) : (st.funcionando ? 14.1f + ruido(0.05f) : 12.5f);
    if (falha[F_BATERIA]) st.bateria = 11.2f + ruido(0.05f);
    st.afr_alvo = st.map_kpa > 105 ? 11.8f : (st.map_kpa > 85 ? 12.8f : (st.desacel ? 16.5f : 14.7f));
    float afr_real = st.afr_alvo + ruido(0.2f);
    if (falha[F_POBRE] && st.map_kpa > 110) afr_real = 14.2f;
    st.afr = aproxima(st.afr, afr_real, 5.0f, dt);
    st.lps = (uint16_t)(3900 - st.rpm * 0.12f + ruido(30));
    if (falha[F_SYNC] && st.funcionando) st.sincronizado = false;
    if (forca_status >= 0) {
      st.partida = forca_status == 1; st.ase = forca_status == 2; st.aquecendo = forca_status == 3;
      st.acel = forca_status == 4; st.desacel = forca_status == 5;
    }
  } else if (dt > 0) ultimo_ms = agora;

  while (!respostas_pendentes.empty() && respostas_pendentes.front().first <= agora) {
    for (uint8_t b : respostas_pendentes.front().second) rx_para_esp.push_back(b);
    respostas_pendentes.pop_front();
  }
}

static void put16(std::vector<uint8_t>& p, int i, int v) { p[i] = lowByte(v); p[i + 1] = highByte(v); }
static uint8_t temp_byte(float c) { return (uint8_t)constrain((long)std::lround(c) + 40, 0L, 255L); }

// Pacote do comando 'A' (índices depois do 'A'), layout das versões antigas da
// Speeduino: igual ao atual até o byte 21; o byte 22 (tpsDOT) tinha 1 byte só,
// então do 23 em diante tudo fica 1 posição antes do firmware atual.
static std::vector<uint8_t> montar_pacote() {
  std::vector<uint8_t> p(TAMANHO_PACOTE, 0);
  p[0] = (uint8_t)(millis() / 1000);                 // secl
  uint8_t s1 = 0;                                    // status1
  if (st.corte_turbo) s1 |= 1 << 5;                  // BIT_STATUS1_BOOSTCUT
  p[1] = s1;
  uint8_t eng = 0;                                   // engine (campo de bits)
  if (st.funcionando && !st.partida) eng |= 1 << 0;  // RUN
  if (st.partida)   eng |= 1 << 1;                   // CRANK
  if (st.ase)       eng |= 1 << 2;                   // ASE
  if (st.aquecendo) eng |= 1 << 3;                   // WARMUP
  if (st.acel)      eng |= 1 << 6;                   // MAPACC
  if (st.desacel)   eng |= 1 << 7;                   // MAPDCC
  p[2] = eng;
  static uint8_t perdas_sync = 0;
  static bool sync_ant = true;
  if (sync_ant && !st.sincronizado && st.funcionando) perdas_sync++;
  sync_ant = st.sincronizado;
  p[3] = perdas_sync;                                // syncLossCounter
  put16(p, 4, (int)std::lround(st.map_kpa));         // MAP (kPa)
  p[6] = temp_byte(st.t_ar);                         // IAT +40
  p[7] = temp_byte(st.t_cabecote);                   // CLT +40 (cabeçote)
  p[9] = (uint8_t)std::lround(st.bateria * 10);      // bateria x10
  p[10] = (uint8_t)std::lround(st.afr * 10);         // O2 (AFR x10)
  put16(p, 14, (int)std::lround(st.rpm));            // RPM
  p[21] = (uint8_t)std::lround(st.afr_alvo * 10);    // AFR alvo x10
  p[23] = (uint8_t)(int8_t)std::lround(st.avanco);   // avanço
  p[24] = (uint8_t)std::lround(st.tps);              // TPS %
  put16(p, 25, st.lps);                              // loops/s
  uint8_t sp = 0;                                    // status2 / spark (byte 31)
  if (st.launch)     sp |= 1 << 0;                   // BIT_STATUS2_HLAUNCH
  if (st.corte_giro) sp |= 1 << 2;                   // BIT_STATUS2_HRDLIMIT
  if (st.flat_shift) sp |= 1 << 3;                   // BIT_STATUS2_FLATSH
  if (st.corte_turbo) sp |= 1 << 4;                  // BIT_STATUS2_BOOSTCUT
  if (st.erro)       sp |= 1 << 5;                   // BIT_STATUS2_ERROR
  if (st.sincronizado) sp |= 1 << 7;                 // BIT_STATUS2_SYNC
  p[31] = sp;
  p[40] = (uint8_t)std::lround(st.baro_kpa);         // baro (kPa)
  put16(p, 41, (int)std::lround(st.t_oleo));         // canin[0]: temperatura do óleo (°C)
  uint8_t s3 = 0;                                    // status3 (byte 83)
  if (st.mapa2) s3 |= 1 << 2;                        // BIT_STATUS3_FUEL2_ACTIVE
  p[83] = s3;
  uint8_t s4 = 0;                                    // engineProtectStatus (byte 84)
  if (st.corte_giro) s4 |= 1 << 0;                   // RPM
  if (st.corte_turbo) s4 |= 1 << 1;                  // MAP
  if (falha[F_OLEO]) s4 |= 1 << 2;                   // OIL
  p[84] = s4;
  put16(p, 89, (int)std::lround(st.dwell * 10));     // dwell x10
  p[106] = (uint8_t)std::lround(st.p_comb * 14.5038f);  // pressão combustível (psi)
  p[107] = (uint8_t)std::lround(st.p_oleo * 14.5038f);  // pressão óleo (psi)
  return p;
}

void speeduino_recebe_byte(uint8_t b) {
  if (b == 'A') {
    pediu_dados = true;
    if (falha[F_ECU]) return;  // ECU não responde
    std::vector<uint8_t> r;
    r.push_back('A');
    auto p = montar_pacote();
    r.insert(r.end(), p.begin(), p.end());
    respostas_pendentes.push_back({millis() + LATENCIA_BT_MS, r});
  }
}
int speeduino_disponivel() { speeduino_atualizar(); return (int)rx_para_esp.size(); }
int speeduino_le_byte(bool consumir) {
  speeduino_atualizar();
  if (rx_para_esp.empty()) return -1;
  int b = rx_para_esp.front();
  if (consumir) rx_para_esp.pop_front();
  return b;
}
bool speeduino_firmware_pediu_dados() { return pediu_dados; }

const EstadoMotor& speeduino_estado() { return st; }
EstadoMotor& speeduino_estado_editavel() { return st; }
std::string speeduino_descricao_fase() { return fase; }
std::string speeduino_falhas_ativas() {
  std::string s;
  for (int i = 1; i < F_N; i++) if (falha[i]) { if (!s.empty()) s += ", "; s += nome_falha[i]; }
  return s.empty() ? "nenhuma" : s;
}
bool speeduino_pausado() { return pausado; }
ModoSim speeduino_modo() { return modo; }

void speeduino_tecla(int k) {
  if (k >= TECLA_F0 && k < TECLA_F0 + F_N) {
    int n = k - TECLA_F0;
    if (n == 0) for (auto& f : falha) f = false; else falha[n] = !falha[n];
    return;
  }
  switch (k) {
    case TECLA_ESPACO:
      if (!pausado) { pausado = true; t_pausa_ini = millis(); }
      else { pausado = false; t_pausa_acum += millis() - t_pausa_ini; ultimo_ms = millis(); }
      break;
    case TECLA_M:
      modo = modo == MODO_AUTOMATICO ? MODO_MANUAL : MODO_AUTOMATICO;
      alvo_rpm_manual = std::max(0.0f, std::round(st.rpm / 100) * 100); alvo_map_manual = st.map_kpa;
      break;
    case TECLA_CIMA:  modo = MODO_MANUAL; alvo_rpm_manual = std::min(7000.0f, alvo_rpm_manual + 250); break;
    case TECLA_BAIXO: modo = MODO_MANUAL; alvo_rpm_manual = std::max(0.0f, alvo_rpm_manual - 250); break;
    case TECLA_DIR:   modo = MODO_MANUAL; alvo_map_manual = std::min(250.0f, alvo_map_manual + 10); break;
    case TECLA_ESQ:   modo = MODO_MANUAL; alvo_map_manual = std::max(15.0f, alvo_map_manual - 10); break;
    case TECLA_T:     st.t_oleo = st.t_oleo > 100 ? 30 : st.t_oleo + 15; st.t_cabecote = st.t_cabecote > 170 ? 40 : st.t_cabecote + 30; break;
    case TECLA_O:     st.p_oleo = 0.2f; break;
    case TECLA_S:     st.sincronizado = !st.sincronizado; break;
    case TECLA_E:     forca_status = forca_status >= 5 ? -1 : forca_status + 1; break;
    case TECLA_X:     st.mapa2 = !st.mapa2; break;
    case TECLA_L:     st.erro = !st.erro; break;
    case TECLA_R:
      t_inicio = millis(); t_pausa_acum = 0; pausado = false; modo = MODO_AUTOMATICO; forca_status = -1;
      for (auto& f : falha) f = false;
      st = EstadoMotor();
      break;
  }
}
