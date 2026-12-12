#include "GoStream.h"

#include <ArduinoJson.h>
#include <fcntl.h>
#include <lwip/sockets.h>

namespace {

constexpr uint8_t HEAD1 = 0xEB;
constexpr uint8_t HEAD2 = 0xA6;
constexpr uint8_t PROTO = 0x00;
constexpr size_t HEADER = 5;

constexpr uint32_t RECONNECT_MS = 3000;
constexpr uint32_t CONNECT_TIMEOUT_MS = 2000;  // non-blocking: the UI keeps running
constexpr uint32_t POLL_MS = 1000;            // state refresh + keepalive
constexpr uint32_t STALE_MS = 5000;           // no reply for this long -> reconnect
constexpr uint32_t TRANSITION_POLL_MS = 250;
constexpr uint32_t TRANSITION_MIN_MS = 1500;  // switcher may be slow to start (seen ~2 s on 2.2.0)
constexpr uint32_t TRANSITION_GRACE_MS = 3000;  // give up this long after the expected end
constexpr uint32_t TRANSITION_MAX_MS = 10000;   // ...or after this when the rate is unknown
constexpr uint32_t SETTINGS_POLL_MS = 5000;     // transition style + rates

uint16_t crc16modbus(const uint8_t* d, size_t n) {
  uint16_t crc = 0xFFFF;
  for (size_t i = 0; i < n; ++i) {
    crc ^= d[i];
    for (int b = 0; b < 8; ++b) crc = (crc & 1) ? (crc >> 1) ^ 0xA001 : crc >> 1;
  }
  return crc;
}

// The switcher sends numbers either as JSON numbers or as strings.
bool toInt(JsonVariantConst v, int& out) {
  if (v.is<int>()) { out = v.as<int>(); return true; }
  if (v.is<const char*>()) {
    const char* s = v.as<const char*>();
    if (!s || !*s) return false;
    char* end = nullptr;
    long n = strtol(s, &end, 10);
    if (end == s) return false;
    out = (int)n;
    return true;
  }
  if (v.is<float>()) { out = (int)v.as<float>(); return true; }
  return false;
}

bool toFloat(JsonVariantConst v, float& out) {
  if (v.is<float>()) { out = v.as<float>(); return true; }
  if (v.is<const char*>()) {
    const char* s = v.as<const char*>();
    if (!s || !*s) return false;
    char* end = nullptr;
    float f = strtof(s, &end);
    if (end == s) return false;
    out = f;
    return true;
  }
  return false;
}

bool firstFloat(JsonVariantConst value, float& out) {
  if (value.is<JsonArrayConst>()) {
    JsonArrayConst a = value.as<JsonArrayConst>();
    if (a.size() == 0) return false;
    return toFloat(a[0], out);
  }
  return toFloat(value, out);
}

bool firstInt(JsonVariantConst value, int& out) {
  if (value.is<JsonArrayConst>()) {
    JsonArrayConst a = value.as<JsonArrayConst>();
    if (a.size() == 0) return false;
    return toInt(a[0], out);
  }
  return toInt(value, out);
}

}  // namespace

void GoStream::begin(const char* host, uint16_t port) {
  if (host_ == host && port_ == port) return;
  host_ = host;
  port_ = port;
  if (client_.connected()) client_.stop();  // switch to the new address
  abortConnect();
  lastConnectTry_ = 0;
  inputIds_[0] = 0; inputIds_[1] = 1; inputIds_[2] = 2; inputIds_[3] = 3;
}

void GoStream::send(const char* id, const char* type, int value, bool hasValue) {
  if (!client_.connected()) return;
  char json[128];
  int n = hasValue
      ? snprintf(json, sizeof(json), "{\"id\":\"%s\",\"type\":\"%s\",\"value\":[%d]}", id, type, value)
      : snprintf(json, sizeof(json), "{\"id\":\"%s\",\"type\":\"%s\"}", id, type);
  if (n <= 0 || n >= (int)sizeof(json)) return;

  uint8_t pkt[sizeof(json) + 7];
  const uint16_t len = n + 2;  // JSON + CRC
  pkt[0] = HEAD1;
  pkt[1] = HEAD2;
  pkt[2] = PROTO;
  pkt[3] = len & 0xFF;
  pkt[4] = len >> 8;
  memcpy(pkt + HEADER, json, n);
  const uint16_t crc = crc16modbus(pkt, HEADER + n);
  pkt[HEADER + n] = crc & 0xFF;
  pkt[HEADER + n + 1] = crc >> 8;
  client_.write(pkt, HEADER + n + 2);
}

void GoStream::requestState() {
  send("pgmIndex", "get", 0, false);
  send("pvwIndex", "get", 0, false);
  send(statusId(), "get", 0, false);
}

// Firmware before 2.3.0 (e.g. 2.2.0) uses the older names: "autoTransition"
// for the running state, "transitionIndex" for the style and
// "transitionRate" [style] -> [style, seconds] for the rates.
void GoStream::requestTransitionSettings() {
  if (legacy_) {
    send("transitionIndex", "get", 0, false);
    for (int i = 0; i < 3; ++i) send("transitionRate", "get", i, true);
    return;
  }
  send("transitionStyle", "get", 0, false);
  send("transitionMixRate", "get", 0, false);
  send("transitionDipRate", "get", 0, false);
  send("transitionWipeRate", "get", 0, false);
}

uint32_t GoStream::transitionDurationMs() const {
  const float r = rates_[style_];
  return r > 0 ? (uint32_t)(r * 1000.0f + 0.5f) : 0;
}

const char* GoStream::transitionStyleName() const {
  static const char* names[] = {"MIX", "DIP", "WIPE"};
  return names[style_];
}

void GoStream::setPreview(int inputNum) {
  if (inputNum < 1 || inputNum > MAX_INPUTS) return;
  const int id = inputIds_[inputNum - 1];
  send("pvwIndex", "set", id, true);
  // Show it right away; the switcher's push confirms (or corrects) it.
  if (pvwId_ != id) { pvwId_ = id; changed(); }
}

void GoStream::autoTransition() {
  if (inTransition_) return;
  send("autoTransition", "set", 0, false);
  inTransition_ = true;
  sawTransitionActive_ = false;
  transitionStarted_ = millis();
  lastTransitionPoll_ = 0;
  changed();
}

int GoStream::idToInput(int id) const {
  if (id < 0) return 0;
  for (int i = 0; i < MAX_INPUTS; ++i)
    if (inputIds_[i] == id) return i + 1;
  return 0;
}

// Connecting without blocking: a plain WiFiClient::connect() freezes the
// whole UI (touch + screen) for its full timeout while the switcher is
// unreachable.
void GoStream::abortConnect() {
  if (pendingFd_ >= 0) {
    lwip_close(pendingFd_);
    pendingFd_ = -1;
  }
}

void GoStream::startConnect() {
  IPAddress ip;
  if (!ip.fromString(host_)) return;
  Serial.printf("[gostream] connecting to %s:%u\n", host_.c_str(), port_);

  const int fd = lwip_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (fd < 0) return;
  lwip_fcntl(fd, F_SETFL, lwip_fcntl(fd, F_GETFL, 0) | O_NONBLOCK);

  sockaddr_in addr = {};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(port_);
  addr.sin_addr.s_addr = (uint32_t)ip;
  const int r = lwip_connect(fd, (sockaddr*)&addr, sizeof(addr));
  if (r == 0 || errno == EINPROGRESS) {
    pendingFd_ = fd;
    pendingSince_ = millis();
  } else {
    lwip_close(fd);
  }
}

void GoStream::pollConnect() {
  fd_set wr;
  FD_ZERO(&wr);
  FD_SET(pendingFd_, &wr);
  timeval tv = {0, 0};
  const int r = lwip_select(pendingFd_ + 1, nullptr, &wr, nullptr, &tv);
  if (r > 0) {
    int err = 0;
    socklen_t len = sizeof(err);
    lwip_getsockopt(pendingFd_, SOL_SOCKET, SO_ERROR, &err, &len);
    if (err != 0) { abortConnect(); return; }
    const int fd = pendingFd_;
    pendingFd_ = -1;
    lwip_fcntl(fd, F_SETFL, lwip_fcntl(fd, F_GETFL, 0) & ~O_NONBLOCK);
    timeval to = {1, 0};  // never let a stuck write hang the UI for long
    lwip_setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &to, sizeof(to));
    lwip_setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &to, sizeof(to));
    client_ = WiFiClient(fd);
    onConnected();
  } else if (r < 0 || millis() - pendingSince_ > CONNECT_TIMEOUT_MS) {
    abortConnect();
  }
}

void GoStream::onConnected() {
  Serial.println("[gostream] connected");
  client_.setNoDelay(true);
  wasConnected_ = true;
  lastRx_ = lastPoll_ = millis();
  rxLen_ = 0;
  send("version", "get", 0, false);
  send("inputList", "get", 0, false);
  requestState();
  requestTransitionSettings();
  lastSettingsPoll_ = millis();
  changed();
}

void GoStream::loop() {
  const uint32_t now = millis();
  const bool isConn = client_.connected();

  if (!isConn) {
    if (wasConnected_) {
      Serial.println("[gostream] disconnected");
      wasConnected_ = false;
      pgmId_ = pvwId_ = -1;
      inTransition_ = false;
      rxLen_ = 0;
      changed();
    }
    if (pendingFd_ >= 0) {
      pollConnect();
    } else if (host_.length() && (lastConnectTry_ == 0 || now - lastConnectTry_ >= RECONNECT_MS)) {
      lastConnectTry_ = now;
      startConnect();
    }
    return;
  }

  handleBytes();
  // handleBytes() stamps lastRx_ with a fresh millis(), which can be later
  // than `now`; re-read the clock so the stale check can't wrap around.
  const uint32_t t = millis();

  if (t - lastPoll_ >= POLL_MS) {
    lastPoll_ = t;
    requestState();
  }

  if (t - lastRx_ > STALE_MS) {
    Serial.println("[gostream] no reply, reconnecting");
    client_.stop();
    return;
  }

  if (now - lastSettingsPoll_ >= SETTINGS_POLL_MS && !inTransition_) {
    lastSettingsPoll_ = now;
    requestTransitionSettings();
  }

  if (inTransition_) {
    const uint32_t dur = transitionDurationMs();
    const uint32_t limit = dur ? dur + TRANSITION_GRACE_MS : TRANSITION_MAX_MS;
    if (now - transitionStarted_ > limit) {
      inTransition_ = false;
      requestState();
      changed();
    } else if (now - lastTransitionPoll_ >= TRANSITION_POLL_MS) {
      lastTransitionPoll_ = now;
      send(statusId(), "get", 0, false);
    }
  }
}

void GoStream::handleBytes() {
  while (client_.available()) {
    const size_t room = sizeof(rx_) - rxLen_;
    if (room == 0) { rxLen_ = 0; continue; }  // garbage overflow: resync
    const int n = client_.read(rx_ + rxLen_, room);
    if (n <= 0) break;
    rxLen_ += n;
    lastRx_ = millis();

    // Extract every complete packet in the buffer.
    size_t pos = 0;
    while (true) {
      while (pos + 1 < rxLen_ && !(rx_[pos] == HEAD1 && rx_[pos + 1] == HEAD2)) ++pos;
      if (pos + HEADER > rxLen_) break;
      const size_t len = rx_[pos + 3] | (rx_[pos + 4] << 8);
      const size_t total = HEADER + len;
      if (len < 2 || total > sizeof(rx_)) { pos += 2; continue; }  // bogus header
      if (pos + total > rxLen_) break;                              // wait for rest
      const uint8_t* p = rx_ + pos;
      const uint16_t crc = p[total - 2] | (p[total - 1] << 8);
      if (crc == crc16modbus(p, total - 2)) {
        handlePacket(p + HEADER, len - 2);
        pos += total;
      } else {
        pos += 2;  // bad CRC: skip this header and resync
      }
    }
    if (pos > 0) {
      memmove(rx_, rx_ + pos, rxLen_ - pos);
      rxLen_ -= pos;
    }
  }
}

void GoStream::handlePacket(const uint8_t* json, size_t len) {
  JsonDocument doc;
  if (deserializeJson(doc, json, len)) return;
  const char* id = doc["id"] | "";
  JsonVariantConst value = doc["value"];
  int v = 0;

  if (!strcmp(id, "pvwIndex")) {
    if (firstInt(value, v) && v != pvwId_) { pvwId_ = v; changed(); }
  } else if (!strcmp(id, "pgmIndex")) {
    if (firstInt(value, v) && v != pgmId_) { pgmId_ = v; changed(); }
  } else if (!strcmp(id, "version")) {
    // "2.2.0": older than 2.3.0 -> legacy message names
    const char* ver = value.is<JsonArrayConst>() ? (value[0] | "") : (value | "");
    int major = 0, minor = 0;
    if (sscanf(ver, "%d.%d", &major, &minor) >= 1) {
      const bool legacy = major < 2 || (major == 2 && minor < 3);
      Serial.printf("[gostream] firmware %s%s\n", ver, legacy ? " (legacy protocol)" : "");
      if (legacy != legacy_) {
        legacy_ = legacy;
        requestState();
        requestTransitionSettings();
      }
    }
  } else if (!strcmp(id, "transitionIndex")) {
    if (firstInt(value, v) && v >= 0 && v < 3 && v != style_) { style_ = v; changed(); }
  } else if (!strcmp(id, "transitionRate")) {
    // [style, seconds]
    if (value.is<JsonArrayConst>() && value.size() >= 2) {
      int which = -1;
      float r = 0;
      if (toInt(value[0], which) && which >= 0 && which < 3 && toFloat(value[1], r) && r > 0 &&
          r <= 30 && r != rates_[which]) {
        rates_[which] = r;
        changed();
      }
    }
  } else if (!strcmp(id, "transitionStatus") || (!strcmp(id, "autoTransition") && !value.isNull())) {
    // 1 = running. (Legacy autoTransition also reports 2 = PGM and PVW are
    // the same source, which counts as not running.)
    if (!firstInt(value, v)) return;
    if (v == 1) {
      sawTransitionActive_ = true;
      if (!inTransition_) {  // started from the switcher's own panel
        inTransition_ = true;
        transitionStarted_ = millis();
        changed();
      }
    } else if (inTransition_ &&
               (sawTransitionActive_ || millis() - transitionStarted_ > TRANSITION_MIN_MS)) {
      inTransition_ = false;
      requestState();
      changed();
    }
  } else if (!strcmp(id, "transitionStyle")) {
    // "Mix" / "Dip" / "Wipe" (or 0 / 1 / 2)
    JsonVariantConst x = value.is<JsonArrayConst>() ? value[0] : value;
    int st = -1;
    if (x.is<const char*>()) {
      const char* n = x.as<const char*>();
      if (!strcasecmp(n, "Mix")) st = 0;
      else if (!strcasecmp(n, "Dip")) st = 1;
      else if (!strcasecmp(n, "Wipe")) st = 2;
      else toInt(x, st);
    } else {
      toInt(x, st);
    }
    if (st >= 0 && st < 3 && st != style_) { style_ = st; changed(); }
  } else if (!strcmp(id, "transitionMixRate") || !strcmp(id, "transitionDipRate") ||
             !strcmp(id, "transitionWipeRate")) {
    float r = 0;
    const int which = id[10] == 'M' ? 0 : id[10] == 'D' ? 1 : 2;  // "transition" is 10 chars
    if (firstFloat(value, r) && r > 0 && r <= 30 && r != rates_[which]) { rates_[which] = r; changed(); }
  } else if (!strcmp(id, "inputList")) {
    // value may be [1,2,3,4] or ["1,2,3,4"]
    int ids[MAX_INPUTS];
    int count = 0;
    auto add = [&](int x) { if (count < MAX_INPUTS) ids[count++] = x; };
    if (value.is<JsonArrayConst>()) {
      for (JsonVariantConst e : value.as<JsonArrayConst>()) {
        if (e.is<const char*>()) {
          String s = e.as<const char*>();
          int start = 0;
          while (start < (int)s.length()) {
            int comma = s.indexOf(',', start);
            if (comma < 0) comma = s.length();
            String part = s.substring(start, comma);
            part.trim();
            if (part.length()) add(part.toInt());
            start = comma + 1;
          }
        } else {
          int x;
          if (toInt(e, x)) add(x);
        }
      }
    }
    if (count == MAX_INPUTS) {
      memcpy(inputIds_, ids, sizeof(ids));
      Serial.printf("[gostream] input ids: %d %d %d %d\n", ids[0], ids[1], ids[2], ids[3]);
      changed();
    }
  }
}
