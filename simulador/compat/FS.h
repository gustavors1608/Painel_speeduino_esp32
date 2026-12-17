// Simulador: sistema de arquivos (SPIFFS/LittleFS) apontando para a pasta "data" ao lado do executável.
// Permite usar tft.loadFont("NomeDaFonte") com arquivos .vlw, como no ESP32.
#pragma once
#include <cstdio>
#include <cstdint>
#include "WString.h"

namespace fs {
enum SeekMode { SeekSet = 0, SeekCur = 1, SeekEnd = 2 };
class File {
public:
  File(FILE* f = nullptr) : f_(f) {}
  operator bool() const { return f_ != nullptr; }
  int read() { return f_ ? std::fgetc(f_) : -1; }
  size_t read(uint8_t* buf, size_t n) { return f_ ? std::fread(buf, 1, n, f_) : 0; }
  bool seek(uint32_t pos, SeekMode m = SeekSet) { return f_ && std::fseek(f_, (long)pos, m == SeekSet ? SEEK_SET : m == SeekCur ? SEEK_CUR : SEEK_END) == 0; }
  size_t position() { return f_ ? (size_t)std::ftell(f_) : 0; }
  size_t size() { if (!f_) return 0; long p = std::ftell(f_); std::fseek(f_, 0, SEEK_END); long s = std::ftell(f_); std::fseek(f_, p, SEEK_SET); return (size_t)s; }
  int available() { return f_ ? (int)(size() - position()) : 0; }
  void close() { if (f_) std::fclose(f_); f_ = nullptr; }
private:
  FILE* f_;
};
class FS {
public:
  bool begin(bool = false) { return true; }
  bool exists(const String& p) { FILE* f = std::fopen(path(p).c_str(), "rb"); if (f) std::fclose(f); return f != nullptr; }
  File open(const String& p, const char* = "r") { return File(std::fopen(path(p).c_str(), "rb")); }
private:
  String path(const String& p) { return String("data") + p; }
};
}  // namespace fs
using fs::FS;
using fs::File;
extern fs::FS SPIFFS;
extern fs::FS LittleFS;
