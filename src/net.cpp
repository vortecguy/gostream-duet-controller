#include "net.h"

#include <DNSServer.h>
#include <Preferences.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>

#include <vector>

#include "config.h"
#include "update_page.h"

namespace net {
namespace {

constexpr uint32_t STA_RETRY_MS = 15000;          // station mode retry interval
constexpr uint32_t FALLBACK_AFTER_MS = 180000;    // 3 minutes without Wi-Fi
constexpr uint32_t PORTAL_RETRY_MS = 30000;       // background retry while hotspot is up
constexpr uint32_t SCAN_CACHE_MS = 15000;
constexpr byte DNS_PORT = 53;

Preferences prefs;
DNSServer dns;
WebServer web(80);

NetSettings cfg;
Mode mode_ = Mode::Station;
bool fallback_ = false;
bool manual_ = false;
bool justSaved_ = false;
bool webStarted_ = false;
uint32_t rev_ = 1;

uint32_t lastAttempt_ = 0;
uint32_t disconnectedSince_ = 0;
wl_status_t lastStatus_ = WL_NO_SHIELD;
uint32_t applyAt_ = 0;   // apply newly saved settings at this time (0 = none)
uint32_t restartAt_ = 0; // restart after a firmware update (0 = none)
bool updateOk_ = false;
bool firstChunk_ = false;
String updateError_;

String scanHtml_;
uint32_t scanAt_ = 0;

void changed() { ++rev_; }

// ---------- settings ----------

bool isPlaceholder(const char* s) { return !s || !*s || !strncmp(s, "your-", 5); }

void loadSettings() {
  prefs.begin("gsctl", false);  // read-write so a first boot creates the namespace quietly
  auto get = [](const char* k) { return prefs.isKey(k) ? prefs.getString(k, "") : String(); };
  cfg.ssid = get("ssid");
  cfg.pass = get("pass");
  cfg.gostreamIp = get("ip");
  for (int i = 0; i < 4; ++i) cfg.camIp[i] = get((String("cam") + (i + 1)).c_str());
  prefs.end();

  // First boot: seed from include/secrets.h if it has real values.
  if (cfg.ssid.isEmpty() && !isPlaceholder(WIFI_SSID)) {
    cfg.ssid = WIFI_SSID;
    cfg.pass = WIFI_PASSWORD;
  }
  if (cfg.gostreamIp.isEmpty()) cfg.gostreamIp = GOSTREAM_IP;
}

void saveSettings() {
  prefs.begin("gsctl", false);
  prefs.putString("ssid", cfg.ssid);
  prefs.putString("pass", cfg.pass);
  prefs.putString("ip", cfg.gostreamIp);
  for (int i = 0; i < 4; ++i) prefs.putString((String("cam") + (i + 1)).c_str(), cfg.camIp[i]);
  prefs.end();
}

// ---------- station ----------

void tryStation() {
  if (cfg.ssid.isEmpty()) return;
  lastAttempt_ = millis();
  Serial.printf("[wifi] trying \"%s\"\n", cfg.ssid.c_str());
  WiFi.disconnect(false, false);
  WiFi.begin(cfg.ssid.c_str(), cfg.pass.c_str());
}

// ---------- web page ----------

String esc(const String& s) {
  String o;
  o.reserve(s.length() + 8);
  for (char c : s) {
    switch (c) {
      case '&': o += "&amp;"; break;
      case '<': o += "&lt;"; break;
      case '>': o += "&gt;"; break;
      case '"': o += "&quot;"; break;
      case '\'': o += "&#39;"; break;
      default: o += c;
    }
  }
  return o;
}

const char kHead[] PROGMEM = R"HTML(<!doctype html><html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>GoStream controller setup</title>
<style>
body{margin:0;background:#0b0c0e;color:#e6e9ee;font:16px/1.45 system-ui,-apple-system,sans-serif}
main{max-width:440px;margin:0 auto;padding:24px 18px 40px}
h1{font-size:22px;margin:0 0 4px}p.sub{color:#8b95a3;margin:0 0 22px}
label{display:block;font-weight:600;margin:16px 0 6px}
input,select{width:100%;box-sizing:border-box;font:inherit;padding:12px;border-radius:10px;border:2px solid #2c3139;background:#1a1d22;color:#e6e9ee}
input:focus,select:focus{outline:none;border-color:#f2a516}
.hint{color:#8b95a3;font-size:14px;margin-top:6px}
button{width:100%;margin-top:26px;padding:16px;font:700 18px system-ui,sans-serif;border:0;border-radius:12px;background:#f2a516;color:#1a1205}
.box{background:#1a1d22;border:2px solid #2c3139;border-radius:12px;padding:16px;margin-top:18px}
.ok{border-color:#4ee08a}.err{border-color:#ff6b5e}
a{color:#f2a516}
</style></head><body><main>)HTML";

const char kTail[] PROGMEM = "</main></body></html>";

void refreshScan() {
  if (!scanHtml_.isEmpty() && millis() - scanAt_ < SCAN_CACHE_MS) return;
  Serial.println("[setup] scanning networks");
  const int n = WiFi.scanNetworks(false, false);
  scanHtml_ = "";
  // Keep each SSID once, strongest first (results are already sorted by RSSI).
  std::vector<String> seen;
  for (int i = 0; i < n; ++i) {
    String s = WiFi.SSID(i);
    if (s.isEmpty()) continue;
    bool dup = false;
    for (auto& x : seen) if (x == s) { dup = true; break; }
    if (dup) continue;
    seen.push_back(s);
    const int rssi = WiFi.RSSI(i);
    const char* bars = rssi > -60 ? "strong" : rssi > -72 ? "good" : "weak";
    const bool open = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
    scanHtml_ += "<option value=\"" + esc(s) + "\"" + (s == cfg.ssid ? " selected" : "") + ">" +
                 esc(s) + " (" + bars + (open ? ", open" : "") + ")</option>";
  }
  WiFi.scanDelete();
  scanAt_ = millis();
}

void handleRoot() {
  refreshScan();
  String h = FPSTR(kHead);
  h += "<h1>GoStream controller settings</h1><p class=\"sub\">Pick the Wi-Fi network on the same LAN as your GoStream Duet.</p>";
  if (fallback_ && cfg.ssid.length())
    h += "<div class=\"box err\">Can't connect to <b>" + esc(cfg.ssid) +
         "</b>. The controller keeps trying it in the background and will switch back by itself when it's available.</div>";
  h += "<form method=\"post\" action=\"/save\">";
  h += "<label for=\"net\">Wi-Fi network</label><select id=\"net\" name=\"net\">";
  h += scanHtml_;
  h += "<option value=\"\">Other (type below)...</option></select>";
  h += "<label for=\"other\">Or type the network name</label><input id=\"other\" name=\"other\" autocomplete=\"off\" autocapitalize=\"none\" placeholder=\"Only if not in the list\">";
  h += "<div class=\"hint\">The ESP32 only sees 2.4 GHz Wi-Fi. <a href=\"/?rescan=1\">Scan again</a></div>";
  h += "<label for=\"pass\">Wi-Fi password</label><input id=\"pass\" name=\"pass\" type=\"password\" autocomplete=\"off\" placeholder=\"" +
       String(cfg.pass.length() ? "Leave blank to keep the saved password" : "") + "\">";
  h += "<label for=\"ip\">GoStream IP address</label><input id=\"ip\" name=\"ip\" inputmode=\"decimal\" required value=\"" + esc(cfg.gostreamIp) + "\" placeholder=\"192.168.1.80\">";
  h += "<div class=\"hint\">Shown in the switcher's network settings or in GoStream Studio. A static IP on the switcher is best.</div>";
  h += "<h2 style=\"font-size:18px;margin:30px 0 2px\">Camera tally lights</h2>"
       "<div class=\"hint\" style=\"margin-top:0\">IP address of the AVer camera on each GoStream input. The camera on "
       "program gets its tally light on; the rest are turned off. Leave blank for inputs without a network AVer camera.</div>";
  for (int i = 0; i < 4; ++i) {
    const String n(i + 1);
    h += "<label for=\"cam" + n + "\">Input " + n + " camera IP</label><input id=\"cam" + n + "\" name=\"cam" + n +
         "\" inputmode=\"decimal\" value=\"" + esc(cfg.camIp[i]) + "\" placeholder=\"blank = no tally\">";
  }
  h += "<button type=\"submit\">Save and connect</button></form>";
  h += "<p class=\"hint\" style=\"margin-top:28px\">Firmware v" GSCTL_VERSION " &middot; <a href=\"/update\">Update firmware</a></p>";
  h += FPSTR(kTail);
  web.send(200, "text/html", h);
}

void handleSave() {
  String ssid = web.arg("other");
  ssid.trim();
  if (ssid.isEmpty()) ssid = web.arg("net");
  String pass = web.arg("pass");
  String ip = web.arg("ip");
  ip.trim();

  String err;
  IPAddress parsed;
  if (ssid.isEmpty()) err = "Pick a Wi-Fi network or type its name.";
  else if (!parsed.fromString(ip)) err = "That GoStream IP address doesn't look right (example: 192.168.1.80).";

  String cams[4];
  for (int i = 0; i < 4 && err.isEmpty(); ++i) {
    cams[i] = web.arg(String("cam") + (i + 1));
    cams[i].trim();
    IPAddress c;
    if (cams[i].length() && !c.fromString(cams[i]))
      err = String("The camera IP for input ") + (i + 1) + " doesn't look right (example: 192.168.1.101).";
    else if (cams[i].length()) cams[i] = c.toString();
  }

  String h = FPSTR(kHead);
  if (err.length()) {
    h += "<h1>Not saved</h1><div class=\"box err\">" + esc(err) + "</div><p><a href=\"/\">Back</a></p>";
    h += FPSTR(kTail);
    web.send(400, "text/html", h);
    return;
  }

  const bool sameNet = (ssid == cfg.ssid);
  const String oldPass = cfg.pass;
  cfg.ssid = ssid;
  if (pass.length() || !sameNet) cfg.pass = pass;
  const bool wifiChanged = !sameNet || cfg.pass != oldPass;
  cfg.gostreamIp = parsed.toString();
  for (int i = 0; i < 4; ++i) cfg.camIp[i] = cams[i];
  saveSettings();
  Serial.printf("[setup] saved ssid=\"%s\" gostream=%s\n", cfg.ssid.c_str(), cfg.gostreamIp.c_str());

  h += "<h1>Saved</h1><div class=\"box ok\">The controller will use Wi-Fi <b>" + esc(cfg.ssid) +
       "</b> and will look for the GoStream at <b>" + esc(cfg.gostreamIp) +
       "</b>.<br><br>" +
       String(mode_ == Mode::Portal
           ? "This setup hotspot turns off once it connects, and your phone will go back to its normal Wi-Fi. "
             "If the password was wrong, the hotspot stays on so you can try again."
           : "If you changed the Wi-Fi, the controller rejoins now. If it can't connect within 3 minutes "
             "it opens its setup hotspot so you can fix it.") + "</div>";
  h += FPSTR(kTail);
  web.send(200, "text/html", h);

  if (mode_ == Mode::Portal) {
    manual_ = false;     // from now on, close the hotspot as soon as Wi-Fi connects
    justSaved_ = true;
  }
  // Only rejoin Wi-Fi if its details changed (or we're not on it yet);
  // a GoStream-IP-only change applies without dropping the connection.
  if (wifiChanged || WiFi.status() != WL_CONNECTED)
    applyAt_ = millis() + 1500;  // let the page reach the browser first
  changed();
}

// ---------- firmware update ----------

// Every GoStream controller app contains this text; the update page looks for it so a firmware
// from another project on the same board isn't installed by mistake.
const char kFwTag[] = "gsctl-fw:" GSCTL_VERSION;

// The same checks the update page makes in the browser, on the first chunk, before anything is
// written. Returns why the file is wrong, or "" when it looks like an ESP32-S3 app image.
String wrongFile(const uint8_t* b, size_t n) {
  if (n < 36) return "";  // too short to tell; the updater checks it
  if (b[0] != 0xE9) return "This isn't a firmware file for this controller";
  if (b[12] != 9 || b[13] != 0) return "This firmware is for a different chip, not this ESP32-S3";
  if (!(b[32] == 0x32 && b[33] == 0x54 && b[34] == 0xCD && b[35] == 0xAB))
    return "This is the complete USB image; use gostream-controller-<version>-update.bin";
  return "";
}

void handleUpdatePage() {
  String info = String("{\"board\":\"FNK0104N\",\"version\":\"" GSCTL_VERSION "\",\"feed\":\"" GSCTL_FEED_URL
                       "\",\"repo\":\"" GSCTL_REPO_URL "\",\"tag\":\"") + kFwTag + "\"}";
  web.setContentLength(CONTENT_LENGTH_UNKNOWN);
  web.send(200, "text/html", "");
  web.sendContent_P(PAGE_UPDATE_A);
  web.sendContent(info);
  web.sendContent_P(PAGE_UPDATE_B);
  web.sendContent("");
}

void handleUpdateUpload() {
  HTTPUpload& up = web.upload();
  if (up.status == UPLOAD_FILE_START) {
    updateOk_ = false;
    updateError_ = "";
    firstChunk_ = true;
    Serial.printf("[update] receiving %s\n", up.filename.c_str());
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) updateError_ = "not enough space";
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (firstChunk_) {
      firstChunk_ = false;
      const String why = wrongFile(up.buf, up.currentSize);
      if (why.length()) {
        updateError_ = why;
        Update.abort();
      }
    }
    if (updateError_.isEmpty() && Update.isRunning() && Update.write(up.buf, up.currentSize) != up.currentSize)
      updateError_ = Update.errorString();
  } else if (up.status == UPLOAD_FILE_END) {
    updateOk_ = updateError_.isEmpty() && Update.end(true);
    if (!updateOk_ && updateError_.isEmpty()) updateError_ = Update.errorString();
    Serial.printf("[update] %s (%u bytes)\n", updateOk_ ? "ok" : updateError_.c_str(), (unsigned)up.totalSize);
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    updateError_ = "upload interrupted";
  }
}

void handleUpdateDone() {
  if (updateOk_) {
    web.send(200, "text/plain", "ok");
    restartAt_ = millis() + 1500;  // let the reply reach the browser first
  } else {
    web.send(500, "text/plain", updateError_.length() ? updateError_ : String("upload failed"));
  }
}

void handleRedirect() {
  const String loc = (mode_ == Mode::Portal && web.client().localIP() == WiFi.softAPIP())
      ? String("http://") + WiFi.softAPIP().toString() + "/"
      : String("/");
  web.sendHeader("Location", loc, true);
  web.send(302, "text/plain", "");
}

void startWeb() {
  if (webStarted_) return;
  web.on("/", HTTP_GET, [] {
    if (web.hasArg("rescan")) scanAt_ = 0;
    handleRoot();
  });
  web.on("/save", HTTP_POST, handleSave);
  web.on("/update", HTTP_GET, handleUpdatePage);
  web.on("/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
  // Captive-portal probes from Android / iOS / Windows -> our page.
  web.on("/generate_204", handleRedirect);
  web.on("/hotspot-detect.html", handleRedirect);
  web.on("/connecttest.txt", handleRedirect);
  web.on("/ncsi.txt", handleRedirect);
  web.onNotFound(handleRedirect);
  web.begin();
  webStarted_ = true;
}

// ---------- portal ----------

void startPortal(bool fallback, bool manual) {
  fallback_ = fallback;
  manual_ = manual;
  justSaved_ = false;
  if (mode_ == Mode::Portal) { changed(); return; }

  Serial.printf("[setup] starting hotspot %s (%s)\n", apName().c_str(),
                manual ? "manual" : fallback ? "wifi lost" : "not configured");
  WiFi.mode(WIFI_AP_STA);
  // Own subnet so it never overlaps the venue LAN (192.168.4.x is common).
  WiFi.softAPConfig(IPAddress(10, 10, 10, 1), IPAddress(10, 10, 10, 1), IPAddress(255, 255, 255, 0));
  WiFi.softAP(apName().c_str());  // open network
  delay(100);
  dns.setErrorReplyCode(DNSReplyCode::NoError);
  dns.start(DNS_PORT, "*", WiFi.softAPIP());
  startWeb();
  scanAt_ = 0;
  mode_ = Mode::Portal;
  lastAttempt_ = millis();
  changed();
}

void stopPortal() {
  Serial.println("[setup] closing hotspot");
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  mode_ = Mode::Station;
  fallback_ = manual_ = justSaved_ = false;
  disconnectedSince_ = WiFi.status() == WL_CONNECTED ? 0 : millis();
  changed();
}

}  // namespace

void begin() {
  loadSettings();
  WiFi.persistent(false);       // we keep our own copy in Preferences
  WiFi.setAutoReconnect(false); // retries are handled here
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);         // lower latency for button presses
  startWeb();                   // settings page: served on the LAN and on the hotspot

  if (cfg.ssid.isEmpty()) {
    startPortal(false, false);
  } else {
    disconnectedSince_ = millis();
    tryStation();
  }
}

void loop() {
  const uint32_t now = millis();
  const wl_status_t st = WiFi.status();

  if (st != lastStatus_) {
    lastStatus_ = st;
    if (st == WL_CONNECTED)
      Serial.printf("[wifi] connected to \"%s\", IP %s\n", cfg.ssid.c_str(), WiFi.localIP().toString().c_str());
    changed();
  }

  web.handleClient();

  if (restartAt_ && (int32_t)(now - restartAt_) >= 0) {
    Serial.println("[update] restarting into the new firmware");
    delay(100);
    ESP.restart();
  }

  if (applyAt_ && (int32_t)(now - applyAt_) >= 0) {
    applyAt_ = 0;
    tryStation();
  }

  if (mode_ == Mode::Station) {
    if (st == WL_CONNECTED) {
      disconnectedSince_ = 0;
    } else {
      if (!disconnectedSince_) { disconnectedSince_ = now; changed(); }
      if (now - disconnectedSince_ >= FALLBACK_AFTER_MS) {
        startPortal(true, false);
      } else if (now - lastAttempt_ >= STA_RETRY_MS) {
        tryStation();
      }
      // countdown on screen: redraw once a second
      static uint32_t lastTick = 0;
      if (now - lastTick >= 1000) { lastTick = now; changed(); }
    }
  } else {  // Portal
    dns.processNextRequest();

    if (st == WL_CONNECTED && !manual_) {
      stopPortal();
    } else if (st != WL_CONNECTED && cfg.ssid.length() && !applyAt_ &&
               now - lastAttempt_ >= PORTAL_RETRY_MS) {
      // Retrying makes the radio hop channels, which drops phones on the
      // hotspot, so wait while someone is using the setup page.
      if (WiFi.softAPgetStationNum() == 0) tryStation();
      else lastAttempt_ = now;
    }
  }

}

Mode mode() { return mode_; }
bool portalIsFallback() { return mode_ == Mode::Portal && fallback_; }
bool portalIsManual() { return mode_ == Mode::Portal && manual_; }
bool connected() { return WiFi.status() == WL_CONNECTED; }
bool hasSavedWifi() { return cfg.ssid.length() > 0; }
const NetSettings& settings() { return cfg; }
bool justSaved() { return mode_ == Mode::Portal && justSaved_; }
uint32_t revision() { return rev_; }

String apName() {
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char buf[32];
  snprintf(buf, sizeof(buf), "GoStream-Setup-%02X%02X", mac[4], mac[5]);
  return buf;
}

String apIp() { return WiFi.softAPIP().toString(); }
String stationIp() { return WiFi.localIP().toString(); }

int secondsUntilFallback() {
  if (mode_ != Mode::Station || WiFi.status() == WL_CONNECTED || !disconnectedSince_) return -1;
  const uint32_t el = millis() - disconnectedSince_;
  return el >= FALLBACK_AFTER_MS ? 0 : (FALLBACK_AFTER_MS - el + 999) / 1000;
}

void openPortal() { startPortal(false, true); }

void closePortal() {
  if (mode_ != Mode::Portal || cfg.ssid.isEmpty()) return;
  stopPortal();
  if (WiFi.status() != WL_CONNECTED) tryStation();
}

}  // namespace net
