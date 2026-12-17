// Simulador: substituto do Arduino.h para compilar o firmware no PC.
#pragma once
#include <cstdint>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <algorithm>
#include "WString.h"
#include "Print.h"

#define SIMULADOR_PC 1

// O firmware checa estes símbolos do ESP32 (Bluetooth)
#define CONFIG_BT_ENABLED 1
#define CONFIG_BLUEDROID_ENABLED 1

typedef uint8_t byte;
typedef bool boolean;
typedef unsigned int word;

#define HIGH 1
#define LOW 0
#define INPUT 0x01
#define OUTPUT 0x03
#define INPUT_PULLUP 0x05
#define MSBFIRST 1
#define LSBFIRST 0
#define PI 3.1415926535897932384626433832795
#define HALF_PI 1.5707963267948966192313216916398
#define TWO_PI 6.283185307179586476925286766559
#define DEG_TO_RAD 0.017453292519943295769236907684886
#define RAD_TO_DEG 57.295779513082320876798154814105

#ifndef PROGMEM
#define PROGMEM
#endif
#define IRAM_ATTR
#define pgm_read_byte(a)  (*(const uint8_t*)(a))
#define pgm_read_word(a)  (*(const uint16_t*)(a))
// No PC os ponteiros têm 64 bits e a TFT_eSPI guarda alguns em 32 bits (fontes embutidas):
// por isso o simulador é ligado com endereço de imagem baixo (veja os scripts de compilação).
#define pgm_read_dword(a) (*(const uint32_t*)(a))
#define pgm_read_pointer(a) (*(void* const*)(a))
#define pgm_read_float(a) (*(const float*)(a))
#define strlen_P strlen
#define strcpy_P strcpy
#define memcpy_P memcpy

#define lowByte(w) ((uint8_t)((w) & 0xff))
#define highByte(w) ((uint8_t)((w) >> 8))
#define bitRead(v, b) (((v) >> (b)) & 0x01)
#define bitSet(v, b) ((v) |= (1UL << (b)))
#define bitClear(v, b) ((v) &= ~(1UL << (b)))
#define bitWrite(v, b, x) ((x) ? bitSet(v, b) : bitClear(v, b))
#define bit(b) (1UL << (b))
#define _BV(b) (1UL << (b))
#define sq(x) ((x) * (x))
#define radians(d) ((d) * DEG_TO_RAD)
#define degrees(r) ((r) * RAD_TO_DEG)
#define digitalPinToBitMask(p) (1UL << ((p) & 31))
inline char* ltoa(long v, char* buf, int base) {
  char tmp[40]; int i = 0; bool neg = v < 0 && base == 10; unsigned long u = neg ? (unsigned long)(-v) : (unsigned long)v;
  do { int d = (int)(u % base); tmp[i++] = (char)(d < 10 ? '0' + d : 'a' + d - 10); u /= base; } while (u);
  int j = 0; if (neg) buf[j++] = '-'; while (i) buf[j++] = tmp[--i]; buf[j] = 0; return buf;
}
inline char* itoa(int v, char* buf, int base) { return ltoa(v, buf, base); }
inline char* ultoa(unsigned long u, char* buf, int base) {
  char tmp[40]; int i = 0; do { int d = (int)(u % base); tmp[i++] = (char)(d < 10 ? '0' + d : 'a' + d - 10); u /= base; } while (u);
  int j = 0; while (i) buf[j++] = tmp[--i]; buf[j] = 0; return buf;
}
inline char* dtostrf(double v, signed char w, unsigned char p, char* buf) { std::sprintf(buf, "%*.*f", w, p, v); return buf; }
#define noInterrupts()
#define interrupts()

template <class A, class B> inline auto min(A a, B b) -> decltype(a < b ? a : b) { return a < b ? a : b; }
template <class A, class B> inline auto max(A a, B b) -> decltype(a > b ? a : b) { return a > b ? a : b; }
template <class T, class L, class H> inline T constrain(T x, L lo, H hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline long map(long x, long in_min, long in_max, long out_min, long out_max) {
  return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
}

unsigned long millis();
unsigned long micros();
void delay(unsigned long ms);
void delayMicroseconds(unsigned int us);
void yield();
void pinMode(uint8_t pin, uint8_t mode);
void digitalWrite(uint8_t pin, uint8_t val);
int digitalRead(uint8_t pin);
int analogRead(uint8_t pin);
void analogWrite(uint8_t pin, int val);
long random(long max);
long random(long min, long max);
void randomSeed(unsigned long seed);

class Stream : public Print {
public:
  virtual int available() { return 0; }
  virtual int read() { return -1; }
  virtual int peek() { return -1; }
  void setTimeout(unsigned long t) { _timeout = t; }
  size_t readBytes(uint8_t* buf, size_t len);
  size_t readBytes(char* buf, size_t len) { return readBytes((uint8_t*)buf, len); }
  String readString() { String r; int c; while ((c = timedRead()) >= 0) r += (char)c; return r; }
  String readStringUntil(char t) { String r; int c; while ((c = timedRead()) >= 0 && c != t) r += (char)c; return r; }
protected:
  int timedRead();
  unsigned long _timeout = 1000;
};

// Serial do ESP32: no simulador vai para o console (janela preta) do programa
class HardwareSerial : public Stream {
public:
  void begin(unsigned long, ...) {}
  void end() {}
  operator bool() const { return true; }
  size_t write(uint8_t c) override { std::fputc(c, stdout); if (c == '\n') std::fflush(stdout); return 1; }
  using Print::write;
};
extern HardwareSerial Serial;

#include "FS.h"
