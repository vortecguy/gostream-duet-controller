# Hardware

## The board

**Freenove ESP32-S3 Display 3.5" (FNK0104N)**

| Part | Detail |
|---|---|
| MCU | ESP32-S3R8: dual-core 240 MHz, 8 MB octal PSRAM |
| Flash | 16 MB |
| Panel | 3.5" IPS, 320×480, **ST77922** over QSPI. The firmware draws in landscape (480×320) |
| Touch | Built into the panel (Sitronix TDDI), I²C address `0x55` |
| USB | USB-C to the ESP32-S3's native USB (power, flashing and serial log) |
| Wi-Fi | 2.4 GHz only |

There's another Freenove 3.5" board with an ST7796 panel and an FT6336 touch chip. This firmware is written for the **ST77922** version (FNK0104N).
Check the model number on the box or the back of the PCB.

## Pins used

| Function | GPIO |
|---|---|
| LCD CS | 10 |
| LCD backlight | 41 |
| QSPI SCLK | 12 |
| QSPI D0 / D1 / D2 / D3 | 11 / 13 / 14 / 9 |
| Touch SDA / SCL | 38 / 39 |
| Touch RST / INT | 48 / 47 |

Free on the headers: **IO43/IO44** (UART header) and **IO45/IO46** (Extended IO header).
IO45 and IO46 are strapping pins. Anything connected to them must not pull them high or low during reset.

## Power

The board takes 5 V over USB-C and draws well under 500 mA, so any phone charger or a powered USB port works.

## Network options

The controller uses Wi-Fi. If you'd rather run it from a PoE switch:

| Option | What you need | Code changes |
|---|---|---|
| **A. PoE access point** (simplest) | A small PoE-powered 2.4 GHz access point near the controller, plus a USB-C power supply | None |
| **B. Wired Ethernet** | A PoE splitter with a 5 V USB-C output, and a W5500 SPI Ethernet module on IO43/44/45/46 | Needs an Ethernet driver added to `src/net.cpp` |

## Optional: hardwired tally output

Some PTZ joystick controllers (for example AVKANS / AVMATRIX models) have a GPIO tally input.
The controller could drive it from a spare GPIO through an **optocoupler** (such as a PC817), so the two devices share no ground.
This isn't in the firmware yet. Check your controller's manual for the tally pinout first.
