// Simulador: classe Print do Arduino (mesma lógica de formatação do core Arduino).
#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include "WString.h"

#define DEC 10
#define HEX 16
#define OCT 8
#define BIN 2

class Printable;

class Print {
public:
  virtual ~Print() {}
  virtual size_t write(uint8_t) = 0;
  virtual size_t write(const uint8_t* buf, size_t n) { size_t c = 0; while (n--) c += write(*buf++); return c; }
  size_t write(const char* str) { return str ? write((const uint8_t*)str, std::strlen(str)) : 0; }
  size_t write(const char* b, size_t n) { return write((const uint8_t*)b, n); }
  virtual int availableForWrite() { return 0; }
  virtual void flush() {}

  size_t print(const String& s) { return write(s.c_str(), s.length()); }
  size_t print(const char* s) { return write(s); }
  size_t print(char c) { return write((uint8_t)c); }
  size_t print(unsigned char n, int base = DEC) { return print((unsigned long)n, base); }
  size_t print(int n, int base = DEC) { return print((long)n, base); }
  size_t print(unsigned int n, int base = DEC) { return print((unsigned long)n, base); }
  size_t print(short n, int base = DEC) { return print((long)n, base); }
  size_t print(unsigned short n, int base = DEC) { return print((unsigned long)n, base); }
  size_t print(long n, int base = DEC) {
    if (base == 0) return write((uint8_t)n);
    if (base == 10 && n < 0) { size_t t = print('-'); return t + printNumber((unsigned long)(-n), 10); }
    return printNumber((unsigned long)n, base);
  }
  size_t print(unsigned long n, int base = DEC) { return base == 0 ? write((uint8_t)n) : printNumber(n, base); }
  size_t print(long long n, int base = DEC) { return print((long)n, base); }
  size_t print(unsigned long long n, int base = DEC) { return print((unsigned long)n, base); }
  size_t print(double n, int digits = 2) { return printFloat(n, digits); }

  template <typename T> size_t println(const T& v) { size_t n = print(v); return n + println(); }
  template <typename T> size_t println(const T& v, int b) { size_t n = print(v, b); return n + println(); }
  size_t println() { return write("\r\n"); }

  size_t printf(const char* fmt, ...) {
    char buf[512]; va_list ap; va_start(ap, fmt); int n = vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    if (n < 0) return 0; return write((const uint8_t*)buf, std::strlen(buf));
  }

private:
  size_t printNumber(unsigned long n, uint8_t base) {
    char buf[8 * sizeof(long) + 1]; char* str = &buf[sizeof(buf) - 1]; *str = '\0';
    if (base < 2) base = 10;
    do { char c = (char)(n % base); n /= base; *--str = c < 10 ? c + '0' : c + 'A' - 10; } while (n);
    return write(str);
  }
  // Mesmo algoritmo de Print::printFloat do core Arduino
  size_t printFloat(double number, uint8_t digits) {
    size_t n = 0;
    if (std::isnan(number)) return print("nan");
    if (std::isinf(number)) return print("inf");
    if (number > 4294967040.0) return print("ovf");
    if (number < -4294967040.0) return print("ovf");
    if (number < 0.0) { n += print('-'); number = -number; }
    double rounding = 0.5;
    for (uint8_t i = 0; i < digits; ++i) rounding /= 10.0;
    number += rounding;
    unsigned long int_part = (unsigned long)number;
    double remainder = number - (double)int_part;
    n += print(int_part);
    if (digits > 0) n += print(".");
    while (digits-- > 0) { remainder *= 10.0; unsigned int toPrint = (unsigned int)remainder; n += print(toPrint); remainder -= toPrint; }
    return n;
  }
};
