// Simulador: BluetoothSerial falso. Do outro lado está uma Speeduino simulada
// (core/speeduino_fake.cpp) que responde ao comando 'A' como a ECU real.
#pragma once
#include "Arduino.h"

class BluetoothSerial : public Stream {
public:
  bool begin(String name = "ESP32", bool isMaster = false);
  void end() {}
  bool connect(uint8_t remoteAddress[]);
  bool connect(String name);
  bool connect();
  bool connected(int timeout = 0);
  bool disconnect() { connected_ = false; return true; }
  bool hasClient() { return connected_; }
  int available() override;
  int read() override;
  int peek() override;
  size_t write(uint8_t c) override;
  using Print::write;
  void setPin(const char*) {}
private:
  bool connected_ = false;
};
