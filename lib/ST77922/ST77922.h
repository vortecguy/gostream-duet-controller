// ST77922 QSPI panel driver for the Freenove FNK0104N (3.5" 320x480 IPS).
// Init sequence and QSPI transaction format are taken from Freenove's
// Freenove_ESP32_S3_Display repository (Libraries/FNK0104N/TFT_eSPI_v2.5.43.zip).
// Changes: explicit begin() instead of work in a global constructor, and a
// full-frame push that rotates a landscape canvas in chunks through an
// internal DMA buffer (no 300 KB temporary allocation per frame).
#pragma once
#include <Arduino.h>

namespace st77922 {

constexpr int PANEL_W = 320;   // physical (portrait) width
constexpr int PANEL_H = 480;   // physical (portrait) height

constexpr int LCD_CS   = 10;
constexpr int LCD_BL   = 41;
constexpr int QSPI_SCLK = 12;
constexpr int QSPI_D0   = 11;
constexpr int QSPI_D1   = 13;
constexpr int QSPI_D2   = 14;
constexpr int QSPI_D3   = 9;

bool begin();
void backlight(bool on);

// Push a 480x320 landscape frame. `pixels` is row-major, 480 wide, with
// RGB565 values already byte-swapped (big-endian), which is what a
// TFT_eSprite stores internally.
void pushLandscape(const uint16_t* pixels);

}  // namespace st77922
