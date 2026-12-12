// Minimal client for the OSEE GoStream (Deck / Duet) network control protocol.
//
// Protocol (from the open-source Bitfocus Companion module
// companion-module-osee-gostream, TCP port 19010):
//   packet = EB A6 | 00 (proto) | len u16 LE | JSON utf-8 | crc16-modbus u16 LE
//   len = JSON length + 2 (covers JSON + CRC); CRC covers everything before it.
//   JSON = {"id":"<command>","type":"get"|"set"|"pus","value":[...]}
//   "pus" packets are pushed by the switcher when state changes.
#pragma once
#include <Arduino.h>
#include <WiFiClient.h>

class GoStream {
 public:
  static constexpr uint16_t DEFAULT_PORT = 19010;
  static constexpr int MAX_INPUTS = 4;

  void begin(const char* host, uint16_t port = DEFAULT_PORT);
  void loop();  // call often: connects, reads, polls

  bool connected() { return client_.connected(); }

  // Commands. Input numbers are 1..4 (button numbers); mapped to the
  // switcher's source ids internally.
  void setPreview(int inputNum);
  void autoTransition();

  // State (input numbers 1..4, or 0 when the source is not one of the 4 inputs)
  int programInput() const { return idToInput(pgmId_); }
  int previewInput() const { return idToInput(pvwId_); }
  bool inTransition() const { return inTransition_; }
  // Auto transition length for the current style, from the switcher
  // (0 = not reported yet), and how long the running one has been going.
  uint32_t transitionDurationMs() const;
  uint32_t transitionElapsedMs() const { return inTransition_ ? millis() - transitionStarted_ : 0; }
  const char* transitionStyleName() const;  // "MIX", "DIP" or "WIPE"
  bool hasState() const { return pgmId_ >= 0 && pvwId_ >= 0; }

  // Bumped whenever anything visible changes.
  uint32_t revision() const { return rev_; }

 private:
  void send(const char* id, const char* type, int value, bool hasValue);
  void requestState();
  void requestTransitionSettings();
  const char* statusId() const { return legacy_ ? "autoTransition" : "transitionStatus"; }
  void handleBytes();
  void handlePacket(const uint8_t* json, size_t len);
  int idToInput(int id) const;
  void changed() { ++rev_; }

  void startConnect();
  void pollConnect();
  void onConnected();
  void abortConnect();

  WiFiClient client_;
  int pendingFd_ = -1;          // non-blocking connect in progress
  uint32_t pendingSince_ = 0;
  String host_;
  uint16_t port_ = DEFAULT_PORT;
  bool wasConnected_ = false;
  uint32_t lastConnectTry_ = 0;
  uint32_t lastPoll_ = 0;
  uint32_t lastRx_ = 0;

  // Source ids of inputs 1..4. Newer firmware reports these via "inputList"
  // (typically 1,2,3,4); older firmware used 0..3, which is the default
  // until a list arrives.
  int inputIds_[MAX_INPUTS] = {0, 1, 2, 3};

  int pgmId_ = -1;
  int pvwId_ = -1;
  bool inTransition_ = false;
  uint32_t transitionStarted_ = 0;
  bool sawTransitionActive_ = false;
  uint32_t lastTransitionPoll_ = 0;
  uint32_t lastSettingsPoll_ = 0;
  bool legacy_ = false;                  // firmware < 2.3.0: older message names
  int style_ = 0;                        // 0 mix, 1 dip, 2 wipe
  float rates_[3] = {0, 0, 0};           // seconds; 0 = unknown

  uint8_t rx_[2048];
  size_t rxLen_ = 0;
  uint32_t rev_ = 1;
};
