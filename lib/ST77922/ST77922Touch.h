// Touch controller built into the ST77922 panel (I2C 0x55).
// Register map from Freenove's ST77922_Touch driver.
#pragma once
#include <Arduino.h>

namespace st77922touch {

constexpr int TP_SDA = 38;
constexpr int TP_SCL = 39;
constexpr int TP_RST = 48;
constexpr int TP_INT = 47;

bool begin();

// Reads the first touch point, in the 480x320 landscape coordinates used by
// st77922::pushLandscape. Returns:
//   1  -> finger down, x/y set
//   0  -> controller reported "no finger"
//  -1  -> no new report since last call (state unchanged)
int read(int16_t& x, int16_t& y);

}  // namespace st77922touch
