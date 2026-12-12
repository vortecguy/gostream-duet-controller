#include "AverTally.h"

namespace {
constexpr uint32_t REFRESH_MS = 5000;  // resend: UDP can drop, cameras reboot
}

void AverTally::sendLamp(const String& ip, bool on) {
  IPAddress addr;
  if (!addr.fromString(ip)) return;

  const uint8_t payload[] = {0x81, 0x01, 0x7E, 0x01, 0x0A, 0x00, (uint8_t)(on ? 0x02 : 0x03), 0xFF};
  uint8_t pkt[8 + sizeof(payload)];
  ++seq_;
  pkt[0] = 0x01;  // VISCA command
  pkt[1] = 0x00;
  pkt[2] = 0x00;
  pkt[3] = sizeof(payload);
  pkt[4] = seq_ >> 24;
  pkt[5] = seq_ >> 16;
  pkt[6] = seq_ >> 8;
  pkt[7] = seq_;
  memcpy(pkt + 8, payload, sizeof(payload));

  udp_.beginPacket(addr, PORT);
  udp_.write(pkt, sizeof(pkt));
  udp_.endPacket();
}

void AverTally::update(const String camIps[INPUTS], int programInput, bool networkUp) {
  if (!networkUp || programInput < 1 || programInput > INPUTS) return;

  const uint32_t now = millis();
  bool ipsChanged = false;
  for (int i = 0; i < INPUTS; ++i)
    if (camIps[i] != lastIps_[i]) ipsChanged = true;

  if (programInput == lastPgm_ && !ipsChanged && now - lastSend_ < REFRESH_MS) return;

  // A camera whose IP was removed from the settings gets switched off once.
  if (ipsChanged) {
    for (int i = 0; i < INPUTS; ++i) {
      if (lastIps_[i].isEmpty()) continue;
      bool stillUsed = false;
      for (int j = 0; j < INPUTS; ++j)
        if (camIps[j] == lastIps_[i]) stillUsed = true;
      if (!stillUsed) sendLamp(lastIps_[i], false);
    }
  }

  // One packet per camera; a camera patched to several inputs is lit if any
  // of them is on program.
  for (int i = 0; i < INPUTS; ++i) {
    if (camIps[i].isEmpty()) continue;
    bool seenBefore = false;
    for (int j = 0; j < i; ++j)
      if (camIps[j] == camIps[i]) seenBefore = true;
    if (seenBefore) continue;
    bool on = false;
    for (int j = 0; j < INPUTS; ++j)
      if (camIps[j] == camIps[i] && j + 1 == programInput) on = true;
    sendLamp(camIps[i], on);
  }

  if (programInput != lastPgm_)
    Serial.printf("[tally] program = input %d\n", programInput);
  lastPgm_ = programInput;
  for (int i = 0; i < INPUTS; ++i) lastIps_[i] = camIps[i];
  lastSend_ = now;
}
