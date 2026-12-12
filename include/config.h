#pragma once

// Put your real settings in include/secrets.h (copy secrets.example.h).
// secrets.h is git-ignored so your Wi-Fi password never gets committed.
#if __has_include("secrets.h")
#include "secrets.h"
#else
#warning "include/secrets.h not found: using placeholder settings from config.h"
#define WIFI_SSID      "your-wifi-name"
#define WIFI_PASSWORD  "your-wifi-password"
#define GOSTREAM_IP    "192.168.1.80"
#endif

// Name shown in the top bar.
#ifndef SWITCHER_LABEL
#define SWITCHER_LABEL "GoStream Duet"
#endif

// TCP control port used by GoStream Deck / Duet. Only change if OSEE does.
#ifndef GOSTREAM_PORT
#define GOSTREAM_PORT 19010
#endif
