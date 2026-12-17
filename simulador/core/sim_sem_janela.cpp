// Simulador: plataforma "sem janela" (usada em testes automáticos fora do Windows).
#include "sim_plataforma.h"
#include <thread>
#include <chrono>
bool plat_iniciar(int, int, const OpcoesSim&) { return true; }
bool plat_processar_eventos() { return true; }
void plat_apresentar(const uint32_t*, int, int, const std::vector<std::string>&) {}
int plat_proxima_tecla() { return 0; }
void plat_dormir_ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
