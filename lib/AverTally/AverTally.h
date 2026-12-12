// Tally lights on AVer PTZ / tracking cameras via VISCA over IP (UDP 52381).
//
//   Tally lamp on : 81 01 7E 01 0A 00 02 FF
//   Tally lamp off: 81 01 7E 01 0A 00 03 FF
//   VISCA-over-IP header: 01 00 | payload length u16 BE | sequence u32 BE
//
// Command from the open-source Companion module "companion-module-aver-ptz",
// which lists PTZ310/PTZ330, TR320/TR530 and TR311/TR313/TR331/TR333.
// AVer cameras have a single tally lamp (on/off), so only the program camera
// is lit.
#pragma once
#include <Arduino.h>
#include <WiFiUdp.h>

class AverTally {
 public:
  static constexpr uint16_t PORT = 52381;
  static constexpr int INPUTS = 4;

  // Call often. camIps[i] = camera on input i+1 ("" = none).
  // programInput: 1..4, or 0 when unknown (keeps the lamps as they are).
  void update(const String camIps[INPUTS], int programInput, bool networkUp);

 private:
  void sendLamp(const String& ip, bool on);

  WiFiUDP udp_;
  uint32_t seq_ = 0;
  int lastPgm_ = -1;
  String lastIps_[INPUTS];
  uint32_t lastSend_ = 0;
};
