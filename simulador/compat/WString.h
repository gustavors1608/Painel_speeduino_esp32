// Simulador: implementação mínima da classe String do Arduino.
#pragma once
#include <string>
#include <cstdio>
#include <cstring>
#include <cstdint>

class __FlashStringHelper;
#define F(s) (s)

class String {
public:
  std::string s;
  String() {}
  String(const char* c) : s(c ? c : "") {}
  String(const std::string& c) : s(c) {}
  String(char c) : s(1, c) {}
  String(unsigned char v, unsigned char base = 10) { fromU(v, base); }
  String(int v, unsigned char base = 10) { if (base == 10) s = std::to_string(v); else fromU((unsigned)v, base); }
  String(unsigned int v, unsigned char base = 10) { fromU(v, base); }
  String(long v, unsigned char base = 10) { if (base == 10) s = std::to_string(v); else fromU((unsigned long)v, base); }
  String(unsigned long v, unsigned char base = 10) { fromU(v, base); }
  String(long long v) : s(std::to_string(v)) {}
  String(unsigned long long v) : s(std::to_string(v)) {}
  String(float v, unsigned char d = 2) { fromF(v, d); }
  String(double v, unsigned char d = 2) { fromF(v, d); }

  const char* c_str() const { return s.c_str(); }
  unsigned int length() const { return (unsigned)s.size(); }
  char charAt(unsigned i) const { return i < s.size() ? s[i] : 0; }
  char operator[](unsigned i) const { return charAt(i); }
  char& operator[](unsigned i) { return s[i]; }
  void toCharArray(char* buf, unsigned n, unsigned idx = 0) const {
    if (!n) return; std::string t = idx < s.size() ? s.substr(idx) : "";
    std::strncpy(buf, t.c_str(), n - 1); buf[n - 1] = 0;
  }
  void getBytes(unsigned char* buf, unsigned n, unsigned idx = 0) const { toCharArray((char*)buf, n, idx); }
  int indexOf(char c, unsigned from = 0) const { auto p = s.find(c, from); return p == std::string::npos ? -1 : (int)p; }
  int indexOf(const String& c, unsigned from = 0) const { auto p = s.find(c.s, from); return p == std::string::npos ? -1 : (int)p; }
  int lastIndexOf(char c) const { auto p = s.rfind(c); return p == std::string::npos ? -1 : (int)p; }
  String substring(unsigned a) const { return a < s.size() ? String(s.substr(a)) : String(); }
  String substring(unsigned a, unsigned b) const { if (a > b) std::swap(a, b); return a < s.size() ? String(s.substr(a, b - a)) : String(); }
  long toInt() const { return std::atol(s.c_str()); }
  float toFloat() const { return (float)std::atof(s.c_str()); }
  void trim() { size_t a = s.find_first_not_of(" \t\r\n"); size_t b = s.find_last_not_of(" \t\r\n"); s = a == std::string::npos ? "" : s.substr(a, b - a + 1); }
  void toUpperCase() { for (auto& c : s) c = (char)toupper(c); }
  void toLowerCase() { for (auto& c : s) c = (char)tolower(c); }
  bool startsWith(const String& p) const { return s.rfind(p.s, 0) == 0; }
  bool endsWith(const String& p) const { return s.size() >= p.s.size() && s.compare(s.size() - p.s.size(), p.s.size(), p.s) == 0; }
  void replace(const String& a, const String& b) { if (a.s.empty()) return; size_t p = 0; while ((p = s.find(a.s, p)) != std::string::npos) { s.replace(p, a.s.size(), b.s); p += b.s.size(); } }
  bool equals(const String& o) const { return s == o.s; }
  bool reserve(unsigned n) { s.reserve(n); return true; }
  bool concat(const String& o) { s += o.s; return true; }

  String& operator+=(const String& o) { s += o.s; return *this; }
  String& operator+=(const char* o) { s += o; return *this; }
  String& operator+=(char o) { s += o; return *this; }
  String& operator+=(int o) { s += std::to_string(o); return *this; }
  String& operator+=(unsigned o) { s += std::to_string(o); return *this; }
  String& operator+=(long o) { s += std::to_string(o); return *this; }
  String& operator+=(unsigned long o) { s += std::to_string(o); return *this; }
  String& operator+=(float o) { s += String(o).s; return *this; }
  String& operator+=(double o) { s += String(o).s; return *this; }
  bool operator==(const String& o) const { return s == o.s; }
  bool operator==(const char* o) const { return s == o; }
  bool operator!=(const String& o) const { return s != o.s; }
  bool operator!=(const char* o) const { return s != o; }
  bool operator<(const String& o) const { return s < o.s; }

private:
  void fromU(unsigned long long v, unsigned base) {
    if (base < 2 || base > 36) base = 10;
    char buf[70]; int i = 69; buf[i] = 0;
    do { int d = (int)(v % base); buf[--i] = (char)(d < 10 ? '0' + d : 'a' + d - 10); v /= base; } while (v);
    s = &buf[i];
  }
  void fromF(double v, unsigned char d) { char buf[64]; std::snprintf(buf, sizeof buf, "%.*f", d, v); s = buf; }
};

inline String operator+(const String& a, const String& b) { String r(a); r += b; return r; }
inline String operator+(const String& a, const char* b) { String r(a); r += b; return r; }
inline String operator+(const char* a, const String& b) { String r(a); r += b; return r; }
inline String operator+(const String& a, char b) { String r(a); r += b; return r; }
inline String operator+(const String& a, int b) { String r(a); r += b; return r; }
inline String operator+(const String& a, unsigned b) { String r(a); r += b; return r; }
inline String operator+(const String& a, long b) { String r(a); r += b; return r; }
inline String operator+(const String& a, unsigned long b) { String r(a); r += b; return r; }
inline String operator+(const String& a, float b) { String r(a); r += b; return r; }
inline String operator+(const String& a, double b) { String r(a); r += b; return r; }
