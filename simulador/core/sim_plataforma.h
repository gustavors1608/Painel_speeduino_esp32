// Simulador: interface com a janela (Windows) ou modo sem janela (testes).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct OpcoesSim {
  int escala = 2;                 // zoom da tela
  bool nitido = false;            // true = pixels exatos (blocos); false = ampliação suave
  bool sem_janela = false;        // modo teste: grava imagens em vez de abrir janela
  std::string pasta_quadros;      // modo teste: onde gravar
  std::vector<unsigned long> instantes_captura;  // modo teste: ms em que gravar
  unsigned long duracao_ms = 0;   // modo teste: tempo total
  int spi_mhz = 40;               // velocidade do SPI emulada (0 = sem limite)
  bool cpu_esp32 = true;          // estica o tempo de processamento para o do ESP32 (tecla V)
  double ajuste_cpu = 1.0;        // multiplica o fator calibrado (para acertar com o ESP32 de verdade)
};

// canvas: imagem ARGB (0x00RRGGBB) já montada pelo núcleo
bool plat_iniciar(int largura, int altura, const OpcoesSim& op);
bool plat_processar_eventos();    // false = usuário fechou
void plat_apresentar(const uint32_t* canvas, int largura, int altura, const std::vector<std::string>& painel);
int plat_proxima_tecla();         // 0 = nenhuma; senão TECLA_* ou 100 = captura de tela
void plat_dormir_ms(int ms);
