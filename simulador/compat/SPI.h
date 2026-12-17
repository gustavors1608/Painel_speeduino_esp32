// Simulador: barramento SPI falso. Os bytes vão para um controlador ILI9488 emulado.
#pragma once
#include "Arduino.h"

#define SPI_MODE0 0
#define SPI_MODE1 1
#define SPI_MODE2 2
#define SPI_MODE3 3

struct SPISettings {
  SPISettings() {}
  SPISettings(uint32_t, uint8_t, uint8_t) {}
};

void sim_spi_byte(uint8_t b);  // implementado em core/sim_core.cpp

class SPIClass {
public:
  void begin(int8_t = -1, int8_t = -1, int8_t = -1, int8_t = -1) {}
  void end() {}
  void pins(int8_t, int8_t, int8_t, int8_t) {}
  void setHwCs(bool) {}
  void setFrequency(uint32_t) {}
  void setDataMode(uint8_t) {}
  void setBitOrder(uint8_t) {}
  void beginTransaction(SPISettings) {}
  void endTransaction() {}
  uint8_t transfer(uint8_t b) { sim_spi_byte(b); return 0; }
  uint16_t transfer16(uint16_t w) { sim_spi_byte((uint8_t)(w >> 8)); sim_spi_byte((uint8_t)w); return 0; }
  uint32_t transfer32(uint32_t w) { transfer16((uint16_t)(w >> 16)); transfer16((uint16_t)w); return 0; }
  void transfer(void* buf, size_t n) { uint8_t* p = (uint8_t*)buf; while (n--) sim_spi_byte(*p++); }
  void transferBytes(const uint8_t* d, uint8_t* out, uint32_t n) { while (n--) { sim_spi_byte(*d++); if (out) *out++ = 0; } }
  void writeBytes(const uint8_t* d, uint32_t n) { while (n--) sim_spi_byte(*d++); }
  void write(uint8_t b) { sim_spi_byte(b); }
  void write16(uint16_t w) { transfer16(w); }
  void write32(uint32_t w) { transfer32(w); }
};
extern SPIClass SPI;
