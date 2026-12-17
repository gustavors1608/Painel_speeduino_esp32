// Simulador: FastLED falso. Os LEDs do shift light aparecem desenhados acima da tela.
#pragma once
#include "Arduino.h"

struct CRGB {
  union { struct { uint8_t r, g, b; }; uint8_t raw[3]; };
  CRGB() : r(0), g(0), b(0) {}
  CRGB(uint8_t ir, uint8_t ig, uint8_t ib) : r(ir), g(ig), b(ib) {}
  CRGB(uint32_t c) : r((c >> 16) & 0xff), g((c >> 8) & 0xff), b(c & 0xff) {}
  bool operator==(const CRGB& o) const { return r == o.r && g == o.g && b == o.b; }
  bool operator!=(const CRGB& o) const { return !(*this == o); }
  CRGB& nscale8(uint8_t s) { r = r * s / 255; g = g * s / 255; b = b * s / 255; return *this; }
  enum : uint32_t { Black = 0x000000, White = 0xFFFFFF, Red = 0xFF0000, Green = 0x008000, Lime = 0x00FF00,
                    Blue = 0x0000FF, Yellow = 0xFFFF00, Orange = 0xFFA500, Purple = 0x800080, Cyan = 0x00FFFF };
};

enum EOrder { RGB = 0012, RBG = 0021, GRB = 0102, GBR = 0120, BRG = 0201, BGR = 0210 };
enum LEDColorCorrection : uint32_t { TypicalSMD5050 = 0xFFB0F0, TypicalLEDStrip = 0xFFB0F0, UncorrectedColor = 0xFFFFFF };

template <uint8_t P, EOrder O = RGB> class WS2811 {};
template <uint8_t P, EOrder O = RGB> class WS2812 {};
template <uint8_t P, EOrder O = RGB> class WS2812B {};
template <uint8_t P, EOrder O = RGB> class SK6812 {};
template <uint8_t P, EOrder O = RGB> class WS2813 {};

class CLEDController {
public:
  CLEDController& setCorrection(uint32_t) { return *this; }
  CLEDController& setCorrection(CRGB) { return *this; }
  CLEDController& setTemperature(uint32_t) { return *this; }
  CLEDController& setDither(uint8_t = 1) { return *this; }
};

// Estado lido pelo simulador para desenhar os LEDs
extern CRGB* sim_leds;
extern int sim_num_leds;
extern uint8_t sim_led_brightness;
extern CRGB sim_led_shown[64];
void sim_leds_show();

class CFastLED {
public:
  template <template <uint8_t, EOrder> class CHIP, uint8_t PIN, EOrder ORDER = RGB>
  CLEDController& addLeds(CRGB* leds, int n, int = 0) { sim_leds = leds; sim_num_leds = n; return ctrl_; }
  void setBrightness(uint8_t b) { sim_led_brightness = b; }
  uint8_t getBrightness() { return sim_led_brightness; }
  void clear(bool writeData = false) { if (sim_leds) for (int i = 0; i < sim_num_leds; i++) sim_leds[i] = CRGB(); if (writeData) show(); }
  void show() { sim_leds_show(); }
  void show(uint8_t b) { sim_led_brightness = b; show(); }
  void setMaxPowerInVoltsAndMilliamps(uint8_t, uint32_t) {}
  void delay(unsigned long ms) { ::delay(ms); }
private:
  CLEDController ctrl_;
};
extern CFastLED FastLED;

inline void fill_solid(CRGB* leds, int n, const CRGB& c) { for (int i = 0; i < n; i++) leds[i] = c; }
