// Simulador: configuração da TFT_eSPI equivalente à Setup21_ILI9488 usada no ESP32
// (tela ILI9488 480x320, SPI). Este arquivo só é usado no PC.
#pragma once
#define USER_SETUP_LOADED
#define ILI9488_DRIVER
#define TFT_MISO 19
#define TFT_MOSI 23
#define TFT_SCLK 18
#define TFT_CS   15
#define TFT_DC    2
#define TFT_RST   4
#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4
#define LOAD_FONT6
#define LOAD_FONT7
#define LOAD_FONT8
#define LOAD_GFXFF
#define SMOOTH_FONT
#define SPI_FREQUENCY  75000000
#define SPI_READ_FREQUENCY  16000000
#define SPI_TOUCH_FREQUENCY  2500000
#define DISABLE_ALL_LIBRARY_WARNINGS
