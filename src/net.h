// Wi-Fi management: saved settings, station mode, and a setup hotspot with a
// captive-portal web page.
//
// Behaviour
//  - No saved Wi-Fi          -> setup hotspot.
//  - Saved Wi-Fi             -> station mode, retry every 15 s.
//  - No Wi-Fi for 3 minutes  -> setup hotspot (fallback). The saved network is
//                               still retried every 30 s in the background
//                               (paused while a phone is on the hotspot). When
//                               it connects, the hotspot closes by itself.
//  - Setup opened by hand    -> stays open until settings are saved or the
//                               user taps EXIT on the screen.
#pragma once
#include <Arduino.h>

struct NetSettings {
  String ssid;
  String pass;
  String gostreamIp;
  String camIp[4];   // AVer camera on GoStream input 1..4 (empty = none)
};

namespace net {

enum class Mode { Station, Portal };

void begin();
void loop();

Mode mode();
bool portalIsFallback();       // opened because Wi-Fi was lost
bool portalIsManual();         // opened from the screen
bool connected();              // station connected to the saved network
bool hasSavedWifi();
const NetSettings& settings();
String apName();
String apIp();
String stationIp();
bool justSaved();              // settings saved, now trying them
int secondsUntilFallback();    // station mode, disconnected; -1 otherwise

void openPortal();             // from the screen (long press)
void closePortal();            // EXIT button, only if Wi-Fi is configured

uint32_t revision();           // bumps when anything shown on screen changes

}  // namespace net
