#include "ST77922Touch.h"

#include <Wire.h>

namespace st77922touch {

namespace {

constexpr uint8_t  ADDR         = 0x55;
constexpr uint16_t REG_STATUS   = 0x0001;
constexpr uint16_t REG_TOUCH_INFO = 0x0010;
constexpr uint16_t REG_POINT0   = 0x0014;

constexpr uint16_t REG_MAX_TOUCHES = 0x0009;
constexpr size_t MAX_POINTS = 10;
size_t maxPoints = 5;  // read from the controller in begin()

constexpr int RAW_W = 320;  // portrait panel
constexpr int RAW_H = 480;

bool readReg(uint16_t reg, uint8_t* buf, size_t len) {
  Wire.beginTransmission(ADDR);
  Wire.write((uint8_t)(reg >> 8));
  Wire.write((uint8_t)reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint16_t)ADDR, len) != len) return false;
  for (size_t i = 0; i < len; ++i) buf[i] = Wire.read();
  return true;
}

}  // namespace

bool begin() {
  Wire.begin(TP_SDA, TP_SCL);
  Wire.setClock(100000);  // same speed as Freenove; bus is shared with the audio codec

  pinMode(TP_INT, INPUT);
  pinMode(TP_RST, OUTPUT);
  digitalWrite(TP_RST, LOW);
  delay(100);
  digitalWrite(TP_RST, HIGH);
  delay(100);

  // Wait (bounded) for the controller to finish booting.
  const uint32_t t0 = millis();
  uint8_t status = 0xFF;
  while (millis() - t0 < 1000) {
    if (readReg(REG_STATUS, &status, 1) && (status & 0x0F) == 0) {
      uint8_t n = 0;
      if (readReg(REG_MAX_TOUCHES, &n, 1) && n >= 1 && n <= MAX_POINTS) maxPoints = n;
      Serial.printf("[touch] ready, %u touch points\n", (unsigned)maxPoints);
      return true;
    }
    delay(10);
  }
  return false;
}

int read(int16_t& x, int16_t& y) {
  // Per the Sitronix ST77922 TDDI protocol (6.6 Reporting table): when the
  // "With Coord." bit (0x08) of 0x0010 is set, the host must read through
  // the LAST register of the LAST supported touch point. Only then does the
  // controller release INT and post the next report (including the one that
  // says the finger lifted). Reading just point 0 leaves it stuck forever.
  uint8_t buf[4 + 7 * MAX_POINTS];
  const size_t len = 4 + 7 * maxPoints;
  if (!readReg(REG_TOUCH_INFO, buf, len)) return -1;
  if (!(buf[0] & 0x08)) return -1;  // no new coordinates

  const uint8_t* p = buf + 4;       // point 0 (0x0014..0x001A)
  if (!(p[0] & 0x80)) return 0;     // valid bit clear: finger lifted

  const int rx = ((p[0] & 0x3F) << 8) | p[1];  // 0..319 portrait x
  const int ry = ((p[2] & 0x3F) << 8) | p[3];  // 0..479 portrait y

  // Landscape (Freenove rotation 1): x = ry, y = 320 - rx
  x = constrain(ry, 0, RAW_H - 1);
  y = constrain(RAW_W - rx, 0, RAW_W - 1);
  return 1;
}

}  // namespace st77922touch
