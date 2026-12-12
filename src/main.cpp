// GoStream Duet touch controller
// Freenove ESP32-S3 3.5" display (FNK0104N): tap an input to put it on
// preview, tap AUTO to run the auto transition.

#include <Arduino.h>
#include <TFT_eSPI.h>
#include <WiFi.h>

#include "net.h"

#include "AverTally.h"
#include "GoStream.h"
#include "ST77922.h"
#include "ST77922Touch.h"
#include "config.h"

namespace {

constexpr int W = 480;
constexpr int H = 320;

// Layout (landscape 480x320)
constexpr int BAR_H = 28;
constexpr int PAD = 8;
constexpr int IN_Y = BAR_H + PAD;          // 36
constexpr int IN_H = 140;
constexpr int IN_W = 110;
constexpr int IN_GAP = 8;
constexpr int AUTO_Y = IN_Y + IN_H + PAD;  // 184
constexpr int AUTO_H = H - PAD - AUTO_Y;   // 128
constexpr int AUTO_X = PAD;
constexpr int AUTO_W = W - 2 * PAD;

constexpr uint32_t TAP_COOLDOWN_MS = 250;
constexpr uint32_t TOUCH_RELEASE_TIMEOUT_MS = 400;
constexpr uint32_t LONG_PRESS_MS = 3000;
constexpr uint32_t BLINK_HALF_MS = 300;  // AUTO blink: 300 ms on, 300 ms off

// Setup screen EXIT button
constexpr int EXIT_W = 132;
constexpr int EXIT_H = 48;
constexpr int EXIT_X = W - PAD - EXIT_W;
constexpr int EXIT_Y = H - PAD - EXIT_H;

// Info screen buttons
constexpr int INFO_BTN_H = 52;
constexpr int INFO_BTN_Y = H - PAD - INFO_BTN_H;
constexpr int INFO_SETUP_X = PAD;
constexpr int INFO_SETUP_W = 220;
constexpr int INFO_BACK_W = 160;
constexpr int INFO_BACK_X = W - PAD - INFO_BACK_W;
constexpr uint32_t INFO_TIMEOUT_MS = 60000;

bool showInfo = false;
uint32_t infoOpenedAt = 0;
bool infoDirty = false;

TFT_eSPI tft;  // never initialised: only hosts the sprite + fonts
TFT_eSprite canvas(&tft);
GoStream gs;
AverTally tally;

uint16_t C_BG, C_BAR_LINE, C_TEXT, C_MUTED, C_IDLE_BG, C_IDLE_EDGE, C_IDLE_TEXT,
    C_PGM_BG, C_PGM_EDGE, C_PVW_BG, C_PVW_EDGE, C_AUTO_BG, C_AUTO_EDGE, C_AUTO_TEXT,
    C_BUSY_BG, C_BLINK_BG, C_OFF_BG, C_OFF_EDGE, C_OFF_TEXT;

void initColors() {
  auto c = [](uint32_t rgb) { return tft.color565(rgb >> 16, (rgb >> 8) & 0xFF, rgb & 0xFF); };
  C_BG = c(0x0B0C0E);
  C_BAR_LINE = c(0x1F2329);
  C_TEXT = c(0xE6E9EE);
  C_MUTED = c(0x8B95A3);
  C_IDLE_BG = c(0x1A1D22);
  C_IDLE_EDGE = c(0x2C3139);
  C_IDLE_TEXT = c(0xC9D1DB);
  C_PGM_BG = c(0x7A1610);
  C_PGM_EDGE = c(0xFF6B5E);
  C_PVW_BG = c(0x0F5A32);
  C_PVW_EDGE = c(0x4EE08A);
  C_AUTO_BG = c(0xF2A516);
  C_AUTO_EDGE = c(0xFFC95C);
  C_AUTO_TEXT = c(0x1A1205);
  C_BUSY_BG = c(0xFFFFFF);
  C_BLINK_BG = c(0x3A2804);  // AUTO's "off" phase while blinking
  C_OFF_BG = c(0x15171B);
  C_OFF_EDGE = c(0x23272E);
  C_OFF_TEXT = c(0x4A525E);
}

enum class Link { NoWifi, NoSwitcher, Online };

bool inSetup() { return net::mode() == net::Mode::Portal; }

Link linkState() {
  if (inSetup() || !net::connected()) return Link::NoWifi;
  if (!gs.connected() || !gs.hasState()) return Link::NoSwitcher;
  return Link::Online;
}

int inputX(int i) { return PAD + i * (IN_W + IN_GAP); }

void panel(int x, int y, int w, int h, int r, uint16_t edge, uint16_t fill) {
  canvas.fillSmoothRoundRect(x, y, w, h, r, edge, C_BG);
  canvas.fillSmoothRoundRect(x + 2, y + 2, w - 4, h - 4, r - 2, fill, edge);
}

void drawStatusBar(Link link) {
  canvas.drawFastHLine(0, BAR_H - 1, W, C_BAR_LINE);
  const uint16_t dot = link == Link::Online ? C_PVW_EDGE : (link == Link::NoSwitcher ? C_AUTO_BG : C_PGM_EDGE);
  canvas.fillSmoothCircle(PAD + 5, BAR_H / 2, 5, dot, C_BG);

  canvas.setTextDatum(ML_DATUM);
  canvas.setFreeFont(&FreeSansBold9pt7b);
  canvas.setTextColor(C_TEXT);
  const int nameEnd = PAD + 16 + canvas.drawString(SWITCHER_LABEL, PAD + 16, BAR_H / 2 - 1);

  canvas.setTextFont(2);
  canvas.setTextColor(C_MUTED);
  String sub;
  const NetSettings& cfg = net::settings();
  if (link == Link::NoWifi) {
    sub = String("Joining \"") + cfg.ssid + "\"";
    const int s = net::secondsUntilFallback();
    if (s >= 0) { char t[24]; snprintf(t, sizeof(t), "  setup in %d:%02d", s / 60, s % 60); sub += t; }
  } else if (link == Link::NoSwitcher) sub = String("Connecting to ") + cfg.gostreamIp + "...";
  else sub = cfg.gostreamIp;
  canvas.drawString(sub, nameEnd + 10, BAR_H / 2);

  if (link == Link::Online) {
    canvas.setFreeFont(&FreeSansBold9pt7b);
    canvas.setTextDatum(MR_DATUM);
    const int pvw = gs.previewInput(), pgm = gs.programInput();
    String pvwS = String("PVW ") + (pvw ? String("IN ") + pvw : String("--"));
    String pgmS = String("PGM ") + (pgm ? String("IN ") + pgm : String("--"));
    canvas.setTextColor(C_PVW_EDGE);
    const int pvwW = canvas.drawString(pvwS, W - PAD, BAR_H / 2 - 1);
    canvas.setTextColor(C_PGM_EDGE);
    canvas.drawString(pgmS, W - PAD - pvwW - 14, BAR_H / 2 - 1);
  }
}

void drawInputs(Link link) {
  const bool online = link == Link::Online;
  const int pgm = online ? gs.programInput() : 0;
  const int pvw = online ? gs.previewInput() : 0;

  for (int i = 0; i < GoStream::MAX_INPUTS; ++i) {
    const int n = i + 1;
    const int x = inputX(i);
    uint16_t bg = C_IDLE_BG, edge = C_IDLE_EDGE, fg = C_IDLE_TEXT;
    const char* tag = "";
    if (!online) { bg = C_OFF_BG; edge = C_OFF_EDGE; fg = C_OFF_TEXT; }
    else if (n == pgm) { bg = C_PGM_BG; edge = C_PGM_EDGE; fg = TFT_WHITE; tag = "PROGRAM"; }
    else if (n == pvw) { bg = C_PVW_BG; edge = C_PVW_EDGE; fg = TFT_WHITE; tag = "PREVIEW"; }

    panel(x, IN_Y, IN_W, IN_H, 8, edge, bg);
    const int cx = x + IN_W / 2;

    canvas.setTextDatum(MC_DATUM);
    canvas.setTextColor(fg);
    canvas.setFreeFont(&FreeSansBold9pt7b);
    canvas.drawString("IN", cx, IN_Y + 20);

    canvas.setTextFont(8);  // 75 px digits
    canvas.drawNumber(n, cx, IN_Y + IN_H / 2 + 2);

    if (*tag) {
      canvas.setFreeFont(&FreeSansBold9pt7b);
      canvas.drawString(tag, cx, IN_Y + IN_H - 18);
    }
  }
}

void drawAuto(Link link) {
  const int cx = AUTO_X + AUTO_W / 2;
  canvas.setTextDatum(MC_DATUM);

  if (link != Link::Online) {
    panel(AUTO_X, AUTO_Y, AUTO_W, AUTO_H, 10, C_OFF_EDGE, C_OFF_BG);
    canvas.setTextColor(C_OFF_TEXT);
    canvas.setFreeFont(&FreeSansBold24pt7b);
    canvas.drawString("AUTO", cx, AUTO_Y + AUTO_H / 2 - 14);
    canvas.setFreeFont(&FreeSansBold9pt7b);
    canvas.drawString(link == Link::NoWifi ? "NO WI-FI  -  HOLD TOP BAR 3 s FOR INFO / SETUP" : "NOT CONNECTED TO SWITCHER", cx, AUTO_Y + AUTO_H / 2 + 30);
    return;
  }

  if (gs.inTransition()) {
    // Blink for as long as the switcher's auto transition runs, with a
    // countdown and progress bar timed from its rate for the current style.
    const uint32_t el = gs.transitionElapsedMs();
    const uint32_t dur = gs.transitionDurationMs();
    const bool lit = (el / BLINK_HALF_MS) % 2 == 0;
    const uint16_t fill = lit ? C_AUTO_BG : C_BLINK_BG;
    const uint16_t fg = lit ? C_AUTO_TEXT : C_AUTO_EDGE;
    panel(AUTO_X, AUTO_Y, AUTO_W, AUTO_H, 10, C_AUTO_EDGE, fill);
    canvas.setTextColor(fg);
    canvas.setFreeFont(&FreeSansBold24pt7b);
    canvas.drawString("AUTO", cx, AUTO_Y + AUTO_H / 2 - 18);
    canvas.setFreeFont(&FreeSansBold9pt7b);
    if (dur) {
      const uint32_t left = el < dur ? dur - el : 0;
      char sub[40];
      snprintf(sub, sizeof sub, "%s   %lu.%lu s", gs.transitionStyleName(),
               (unsigned long)(left / 1000), (unsigned long)((left % 1000) / 100));
      canvas.drawString(sub, cx, AUTO_Y + AUTO_H / 2 + 22);
      const int bx = AUTO_X + 16, bw = AUTO_W - 32, by = AUTO_Y + AUTO_H - 22, bh = 8;
      const int done = (int)((uint64_t)bw * (el < dur ? el : dur) / dur);
      canvas.fillRoundRect(bx, by, bw, bh, 4, lit ? C_AUTO_EDGE : C_OFF_BG);
      if (done > 0) canvas.fillRoundRect(bx, by, done, bh, 4, fg);
    } else {
      canvas.drawString("TRANSITION IN PROGRESS", cx, AUTO_Y + AUTO_H / 2 + 26);
    }
    return;
  }

  panel(AUTO_X, AUTO_Y, AUTO_W, AUTO_H, 10, C_AUTO_EDGE, C_AUTO_BG);
  canvas.setTextColor(C_AUTO_TEXT);
  canvas.setFreeFont(&FreeSansBold24pt7b);
  canvas.drawString("AUTO", cx, AUTO_Y + AUTO_H / 2 - 14);
  canvas.setFreeFont(&FreeSansBold9pt7b);
  const int pvw = gs.previewInput();
  String sub = pvw ? String("PREVIEW IN ") + pvw + "  >  PROGRAM" : String("PREVIEW  >  PROGRAM");
  canvas.drawString(sub, cx, AUTO_Y + AUTO_H / 2 + 30);
}

void drawSetup() {
  const NetSettings& cfg = net::settings();

  // top bar
  canvas.drawFastHLine(0, BAR_H - 1, W, C_BAR_LINE);
  canvas.fillSmoothCircle(PAD + 5, BAR_H / 2, 5, C_AUTO_BG, C_BG);
  canvas.setTextDatum(ML_DATUM);
  canvas.setFreeFont(&FreeSansBold9pt7b);
  canvas.setTextColor(C_TEXT);
  canvas.drawString("Wi-Fi setup", PAD + 16, BAR_H / 2 - 1);

  // step 1
  int y = BAR_H + 22;
  canvas.setTextColor(C_MUTED);
  canvas.drawString("1   On your phone, join this Wi-Fi:", PAD + 4, y);
  y += 40;
  canvas.setTextColor(C_AUTO_BG);
  canvas.setFreeFont(&FreeSansBold18pt7b);
  canvas.drawString(net::apName(), PAD + 28, y);

  // step 2
  y += 44;
  canvas.setFreeFont(&FreeSansBold9pt7b);
  canvas.setTextColor(C_MUTED);
  canvas.drawString("2   The setup page opens. If not, go to:", PAD + 4, y);
  y += 32;
  canvas.setFreeFont(&FreeSansBold12pt7b);
  canvas.setTextColor(C_TEXT);
  canvas.drawString(String("http://") + net::apIp(), PAD + 28, y);

  // step 3
  y += 36;
  canvas.setFreeFont(&FreeSansBold9pt7b);
  canvas.setTextColor(C_MUTED);
  canvas.drawString("3   Pick your Wi-Fi, enter the GoStream IP, Save", PAD + 4, y);

  // status line
  String status;
  uint16_t color = C_MUTED;
  if (net::justSaved()) {
    status = String("Saved. Connecting to \"") + cfg.ssid + "\"...";
    color = C_PVW_EDGE;
  } else if (net::portalIsFallback()) {
    status = String("Can't reach \"") + cfg.ssid + "\" - still retrying";
    color = C_PGM_EDGE;
  } else if (!net::hasSavedWifi()) {
    status = "No Wi-Fi saved yet";
  } else if (net::connected()) {
    status = String("On \"") + cfg.ssid + "\"  (" + net::stationIp() + ")";
  }
  canvas.setTextFont(2);
  canvas.setTextColor(color);
  canvas.drawString(status, PAD + 4, H - PAD - EXIT_H / 2);

  if (net::portalIsManual() && net::hasSavedWifi()) {
    panel(EXIT_X, EXIT_Y, EXIT_W, EXIT_H, 8, C_IDLE_EDGE, C_IDLE_BG);
    canvas.setTextDatum(MC_DATUM);
    canvas.setFreeFont(&FreeSansBold9pt7b);
    canvas.setTextColor(C_TEXT);
    canvas.drawString("EXIT", EXIT_X + EXIT_W / 2, EXIT_Y + EXIT_H / 2 - 1);
  }
}

void infoRow(int y, const char* label, const String& value, uint16_t color, const GFXfont* font) {
  canvas.setTextDatum(ML_DATUM);
  canvas.setTextFont(2);
  canvas.setTextColor(C_MUTED);
  canvas.drawString(label, PAD + 4, y);
  canvas.setFreeFont(font);
  canvas.setTextColor(color);
  canvas.drawString(value, 150, y - 1);
}

void drawInfo() {
  const NetSettings& cfg = net::settings();
  const bool wifi = net::connected();

  canvas.drawFastHLine(0, BAR_H - 1, W, C_BAR_LINE);
  canvas.fillSmoothCircle(PAD + 5, BAR_H / 2, 5, wifi ? C_PVW_EDGE : C_PGM_EDGE, C_BG);
  canvas.setTextDatum(ML_DATUM);
  canvas.setFreeFont(&FreeSansBold9pt7b);
  canvas.setTextColor(C_TEXT);
  canvas.drawString("Controller info", PAD + 16, BAR_H / 2 - 1);

  const String ip = wifi ? net::stationIp() : String("not on Wi-Fi");

  // Settings URL gets its own full-width line.
  canvas.setTextDatum(ML_DATUM);
  canvas.setTextFont(2);
  canvas.setTextColor(C_MUTED);
  canvas.drawString("Settings page - open on any phone or computer on this Wi-Fi:", PAD + 4, BAR_H + 18);
  canvas.setFreeFont(&FreeSansBold18pt7b);
  canvas.setTextColor(wifi ? C_AUTO_BG : C_OFF_TEXT);
  canvas.drawString(wifi ? String("http://") + ip : String("not on Wi-Fi"), PAD + 4, BAR_H + 50);

  String ssid = cfg.ssid.length() ? cfg.ssid : String("not set");
  if (ssid.length() > 22) ssid = ssid.substring(0, 21) + "...";
  infoRow(BAR_H + 98, "Controller IP", ip, wifi ? C_TEXT : C_PGM_EDGE, &FreeSansBold12pt7b);
  infoRow(BAR_H + 132, "Wi-Fi", ssid, C_TEXT, &FreeSansBold12pt7b);
  infoRow(BAR_H + 166, "GoStream", cfg.gostreamIp + (gs.connected() ? "   connected" : "   not connected"),
          gs.connected() ? C_PVW_EDGE : C_PGM_EDGE, &FreeSansBold9pt7b);

  panel(INFO_SETUP_X, INFO_BTN_Y, INFO_SETUP_W, INFO_BTN_H, 8, C_IDLE_EDGE, C_IDLE_BG);
  panel(INFO_BACK_X, INFO_BTN_Y, INFO_BACK_W, INFO_BTN_H, 8, C_AUTO_EDGE, C_AUTO_BG);
  canvas.setTextDatum(MC_DATUM);
  canvas.setFreeFont(&FreeSansBold9pt7b);
  canvas.setTextColor(C_TEXT);
  canvas.drawString("WI-FI SETUP HOTSPOT", INFO_SETUP_X + INFO_SETUP_W / 2, INFO_BTN_Y + INFO_BTN_H / 2 - 1);
  canvas.setTextColor(C_AUTO_TEXT);
  canvas.drawString("BACK", INFO_BACK_X + INFO_BACK_W / 2, INFO_BTN_Y + INFO_BTN_H / 2 - 1);
}

void render() {
  if (showInfo && !inSetup()) {
    canvas.fillSprite(C_BG);
    drawInfo();
    st77922::pushLandscape((const uint16_t*)canvas.getPointer());
    return;
  }
  if (inSetup()) {
    canvas.fillSprite(C_BG);
    drawSetup();
    st77922::pushLandscape((const uint16_t*)canvas.getPointer());
    return;
  }
  const Link link = linkState();
  canvas.fillSprite(C_BG);
  drawStatusBar(link);
  drawInputs(link);
  drawAuto(link);
  st77922::pushLandscape((const uint16_t*)canvas.getPointer());
}

void onTap(int16_t x, int16_t y) {
  if (showInfo && !inSetup()) {
    if (y >= INFO_BTN_Y - 8) {
      if (x >= INFO_BACK_X - 8) {
        showInfo = false;
        infoDirty = true;
      } else if (x < INFO_SETUP_X + INFO_SETUP_W + 8) {
        Serial.println("[ui] info -> setup hotspot");
        showInfo = false;
        infoDirty = true;
        net::openPortal();
      }
    }
    return;
  }
  if (inSetup()) {
    if (net::portalIsManual() && net::hasSavedWifi() &&
        x >= EXIT_X - 8 && y >= EXIT_Y - 8) {
      Serial.println("[ui] exit setup");
      net::closePortal();
    }
    return;
  }
  if (linkState() != Link::Online) return;

  if (y >= IN_Y && y < IN_Y + IN_H) {
    for (int i = 0; i < GoStream::MAX_INPUTS; ++i) {
      const int bx = inputX(i);
      // Generous hit area: include half the gap on each side.
      if (x >= bx - IN_GAP / 2 && x < bx + IN_W + IN_GAP / 2) {
        const int n = i + 1;
        if (n != gs.programInput() && !gs.inTransition()) {
          Serial.printf("[ui] preview -> IN %d\n", n);
          gs.setPreview(n);
        }
        return;
      }
    }
  } else if (y >= AUTO_Y - PAD / 2) {
    if (!gs.inTransition()) {
      Serial.println("[ui] AUTO");
      gs.autoTransition();
    }
  }
}

void pollTouch() {
  static bool down = false;
  static uint32_t lastReport = 0;
  static uint32_t lastTap = 0;
  static uint32_t lastPoll = 0;
  static uint32_t downSince = 0;
  static int16_t downY = 0;
  static bool longFired = false;

  const uint32_t now = millis();
  if (now - lastPoll < 15) return;
  lastPoll = now;

  int16_t x, y;
  const int r = st77922touch::read(x, y);
  if (r == 1) {
    lastReport = now;
    if (!down) {
      down = true;
      downSince = now;
      downY = y;
      longFired = false;
      if (now - lastTap >= TAP_COOLDOWN_MS) {
        lastTap = now;
        onTap(x, y);
      }
    }
  } else if (r == 0) {
    down = false;
  }

  // Hold the top bar ("GoStream Duet") for 3 s to show the controller's info.
  if (down && !longFired && !inSetup() && !showInfo && downY < BAR_H + 6 &&
      now - downSince >= LONG_PRESS_MS) {
    longFired = true;
    Serial.println("[ui] long press -> info");
    showInfo = true;
    infoOpenedAt = now;
    infoDirty = true;
  } else if (down && now - lastReport > TOUCH_RELEASE_TIMEOUT_MS) {
    down = false;  // missed the release report
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\nGoStream touch controller");

  if (!st77922::begin()) Serial.println("[lcd] init FAILED");
  if (!st77922touch::begin()) Serial.println("[touch] controller did not report ready");

  initColors();
  canvas.setColorDepth(16);
  if (!canvas.createSprite(W, H)) {
    Serial.println("[lcd] could not allocate frame buffer (is PSRAM enabled?)");
  }
  render();
  st77922::backlight(true);

  net::begin();
  gs.begin(net::settings().gostreamIp.c_str(), GOSTREAM_PORT);
}

void loop() {
  static uint32_t lastRev = 0, lastNetRev = 0;
  static Link lastLink = Link::NoWifi;

  net::loop();
  // Picks up a new IP saved from the setup page (no-op when unchanged).
  gs.begin(net::settings().gostreamIp.c_str(), GOSTREAM_PORT);
  if (!inSetup() && net::connected()) gs.loop();
  tally.update(net::settings().camIp, (gs.connected() && gs.hasState()) ? gs.programInput() : 0,
               net::connected());
  pollTouch();

  if (showInfo && millis() - infoOpenedAt > INFO_TIMEOUT_MS) {
    showInfo = false;
    infoDirty = true;
  }

  // While a transition runs, redraw every 100 ms for the blink + countdown.
  static uint32_t lastAnim = 0;
  const uint32_t anim = (gs.inTransition() && !showInfo && !inSetup()) ? gs.transitionElapsedMs() / 100 + 1 : 0;
  if (anim != lastAnim) {
    lastAnim = anim;
    infoDirty = true;
  }

  const Link link = linkState();
  if (infoDirty || gs.revision() != lastRev || net::revision() != lastNetRev || link != lastLink) {
    infoDirty = false;
    lastRev = gs.revision();
    lastNetRev = net::revision();
    lastLink = link;
    render();
  }
  delay(1);
}
