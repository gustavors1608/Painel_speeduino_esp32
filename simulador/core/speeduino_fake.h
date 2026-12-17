// Simulador: Speeduino falsa (gera dados de motor realistas e responde ao comando 'A').
#pragma once
#include <cstdint>
#include <string>

struct EstadoMotor {
  float rpm = 0;          // rpm
  float map_kpa = 100;    // kPa absoluto (MAP interno da placa)
  float baro_kpa = 100;   // kPa (pressão atmosférica)
  float tps = 0;          // %
  float t_ar = 25;        // °C (IAT)
  float t_cabecote = 25;  // °C (entrada CLT da Speeduino)
  float t_oleo = 25;      // °C (entrada auxiliar)
  float avanco = 10;      // graus
  float p_oleo = 0;       // bar
  float p_comb = 0;       // bar
  float dwell = 3.0;      // ms
  float bateria = 12.6;   // V
  float afr = 14.7;
  float afr_alvo = 14.7;
  uint16_t lps = 3800;    // loops por segundo da ECU
  bool partida = false, ase = false, aquecendo = false, acel = false, desacel = false;
  bool sincronizado = false;
  bool funcionando = false;
  bool corte_giro = false;     // limitador de giro ativo
  bool launch = false;         // launch control ativo
  bool flat_shift = false;     // corte de troca (flat shift) ativo
  bool corte_turbo = false;    // proteção de overboost (boost cut) ativa
  bool mapa2 = false;          // segundo mapa (chave Sport/Eco)
  bool bomba = false;          // relé da bomba de combustível
  bool erro = false;           // bit de erro da ECU
};

enum ModoSim { MODO_AUTOMATICO = 0, MODO_MANUAL = 1 };

void speeduino_atualizar();                // avança a simulação (chamar sempre)
const EstadoMotor& speeduino_estado();
EstadoMotor& speeduino_estado_editavel();
void speeduino_tecla(int tecla);           // teclas do simulador
std::string speeduino_descricao_fase();
std::string speeduino_falhas_ativas();
bool speeduino_pausado();
ModoSim speeduino_modo();

// Lado "Bluetooth" (usado pelo BluetoothSerial falso)
void speeduino_recebe_byte(uint8_t b);
int speeduino_disponivel();
int speeduino_le_byte(bool consumir);
bool speeduino_firmware_pediu_dados();     // true depois que o firmware mandou algum 'A'

// Teclas
enum {
  TECLA_ESPACO = 1, TECLA_M, TECLA_CIMA, TECLA_BAIXO, TECLA_ESQ, TECLA_DIR,
  TECLA_S, TECLA_E, TECLA_R, TECLA_T, TECLA_O, TECLA_X, TECLA_L,
  TECLA_F0 = 50  // TECLA_F0 + n = falha n (0 limpa tudo)
};
