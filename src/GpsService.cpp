#include "GpsService.h"

#include <cmath>
#include <cstring>

#include "BoardConfig.h"

namespace {
constexpr uint32_t MAX_FIX_AGE_MS = 15000;
constexpr uint32_t SEND_RETRY_MS = 10000;
constexpr uint8_t POSITION_PAYLOAD_VERSION = 1;
}  // namespace

GpsService::GpsService(ConfigStore& store, LoRaWanService& radio)
    : store_(store), radio_(radio) {}

bool GpsService::begin() {
  settings_ = store_.loadTrackerSettings();
  enabled_ = store_.loadGpsEnabled();
  status_.enabled = enabled_;
  // Under open sky the M10 emits a large NMEA burst every second across all
  // constellations. The 256-byte default RX buffer overflows whenever a main
  // loop iteration stalls (LVGL redraw, SD tile decode, web request), dropping
  // bytes and corrupting sentences into checksum failures. A 2 KB buffer holds
  // ~2 seconds of data at 9600 baud, well beyond any single stall. Must be set
  // before begin() to take effect.
  Serial1.setRxBufferSize(2048);
  const uint32_t baud = detectBaud();
  Serial.printf("GPS: MIA-M10Q UART at %lu baud, RX=%u TX=%u, %s\n",
                static_cast<unsigned long>(baud), Board::GPS_RX, Board::GPS_TX,
                enabled_ ? "enabled" : "disabled (power save)");
  if (!enabled_) enterBackup();  // Boot straight into backup mode when disabled.
  return true;
}

uint32_t GpsService::detectBaud() {
  // M10-class receivers don't all come up at the same rate (factory default or
  // a prior UBX-CFG-PRT can leave them at 38400/115200), which frames as pure
  // garbage at the wrong baud. Probe until we see real, checksum-valid NMEA.
  static constexpr uint32_t kCandidates[] = {9600, 38400, 115200, 57600, 4800};
  const uint32_t cached = store_.loadGpsBaud();

  // Cached rate first (fast path on every boot after the first), then the rest.
  uint32_t order[1 + sizeof(kCandidates) / sizeof(kCandidates[0])];
  size_t count = 0;
  if (cached) order[count++] = cached;
  for (uint32_t candidate : kCandidates) {
    bool seen = false;
    for (size_t i = 0; i < count; ++i)
      if (order[i] == candidate) { seen = true; break; }
    if (!seen) order[count++] = candidate;
  }

  for (size_t i = 0; i < count; ++i) {
    const uint32_t baud = order[i];
    Serial1.begin(baud, SERIAL_8N1, Board::GPS_RX, Board::GPS_TX);
    TinyGPSPlus probe;
    const uint32_t deadline = millis() + 1500;  // a couple of 1 Hz NMEA bursts
    while (static_cast<int32_t>(millis() - deadline) < 0) {
      while (Serial1.available()) probe.encode(static_cast<char>(Serial1.read()));
      if (probe.passedChecksum() >= 2) break;  // two good sentences, not a fluke
    }
    if (probe.passedChecksum() >= 2) {
      Serial.printf("GPS: locked %lu baud (%lu sentences)\n",
                    static_cast<unsigned long>(baud),
                    static_cast<unsigned long>(probe.passedChecksum()));
      if (baud != cached) store_.saveGpsBaud(baud);
      return baud;
    }
    Serial1.end();
  }

  // Nothing framed cleanly (module asleep in backup, or an unlisted rate). Keep
  // the port open at the best guess so the caller still has a working Serial1.
  const uint32_t fallback = cached ? cached : Board::GPS_BAUD;
  Serial.printf("GPS: no NMEA detected, falling back to %lu baud\n",
                static_cast<unsigned long>(fallback));
  Serial1.begin(fallback, SERIAL_8N1, Board::GPS_RX, Board::GPS_TX);
  return fallback;
}

void GpsService::setEnabled(bool enabled) {
  if (enabled == enabled_) return;
  enabled_ = enabled;
  store_.saveGpsEnabled(enabled_);
  if (enabled_) {
    wakeModule();
    status_ = GpsStatus{};  // Start from a clean slate; counters restart.
    status_.enabled = true;
  } else {
    enterBackup();
    status_ = GpsStatus{};
    status_.enabled = false;
    lastByteAt_ = 0;
    prevPassedChecksum_ = 0;
    prevFailedChecksum_ = 0;
    trackerMessage_ = "GPS off";
  }
}

void GpsService::loop() {
  if (!enabled_) {
    // Receiver is in backup mode. Discard anything it still emits so the buffer
    // cannot overflow, but do no parsing or tracking.
    while (Serial1.available()) Serial1.read();
    return;
  }
  const uint32_t now = millis();
  // Drain only what was buffered on entry: bounds the pass, and lets us stamp
  // the arrival time once instead of calling millis() for every single byte.
  int pending = Serial1.available();
  if (pending > 0) {
    while (pending-- > 0) {
      const char c = static_cast<char>(Serial1.read());
      parser_.encode(c);
#if CONFIG_DEBUG_LOG
      debugNmea(c);
#endif
    }
    lastByteAt_ = now;
  }
  if (now - lastStatusUpdate_ >= 250) {
    lastStatusUpdate_ = now;
    refreshStatus();
  }
#if CONFIG_DEBUG_LOG
  if (now - lastNmeaSummary_ >= 2000) {
    lastNmeaSummary_ = now;
    Serial.printf("NMEA summary: lines=%lu bad=%lu | TinyGPS ok=%lu fail=%lu chars=%lu sat=%lu fixValid=%d\n",
                  static_cast<unsigned long>(nmeaLines_), static_cast<unsigned long>(nmeaBad_),
                  static_cast<unsigned long>(parser_.passedChecksum()),
                  static_cast<unsigned long>(parser_.failedChecksum()),
                  static_cast<unsigned long>(parser_.charsProcessed()),
                  static_cast<unsigned long>(parser_.satellites.isValid() ? parser_.satellites.value() : 0),
                  status_.fixValid);
    if (rawSampleLen_) {
      char hex[3 * sizeof(rawSample_) + 1];
      char asc[sizeof(rawSample_) + 1];
      size_t hp = 0;
      for (uint16_t i = 0; i < rawSampleLen_; ++i) {
        hp += snprintf(hex + hp, sizeof(hex) - hp, "%02X ", rawSample_[i]);
        asc[i] = (rawSample_[i] >= 0x20 && rawSample_[i] < 0x7F)
                     ? static_cast<char>(rawSample_[i]) : '.';
      }
      asc[rawSampleLen_] = '\0';
      Serial.printf("NMEA raw n=%u hex=[%s] asc=[%s]\n", rawSampleLen_, hex, asc);
      rawSampleLen_ = 0;
    }
  }
#endif
  processTracker();
}

#if CONFIG_DEBUG_LOG
void GpsService::debugNmea(char c) {
  if (rawSampleLen_ < sizeof(rawSample_)) rawSample_[rawSampleLen_++] = static_cast<uint8_t>(c);
  if (c == '\n' || c == '\r') {
    if (nmeaLen_ == 0) return;
    nmeaBuf_[nmeaLen_] = '\0';
    ++nmeaLines_;
    // NMEA checksum: XOR of everything between the '$'/'!' and the '*'.
    const char* star = strchr(nmeaBuf_, '*');
    bool ok = false;
    if ((nmeaBuf_[0] == '$' || nmeaBuf_[0] == '!') && star && star[1] && star[2]) {
      uint8_t sum = 0;
      for (const char* p = nmeaBuf_ + 1; p < star; ++p) sum ^= static_cast<uint8_t>(*p);
      ok = sum == static_cast<uint8_t>(strtoul(star + 1, nullptr, 16));
    }
    if (!ok) {
      ++nmeaBad_;
      Serial.printf("NMEA BAD (len=%u) [%s]\n", nmeaLen_, nmeaBuf_);
    }
    nmeaLen_ = 0;
    return;
  }
  if (nmeaLen_ < sizeof(nmeaBuf_) - 1) nmeaBuf_[nmeaLen_++] = c;
  else nmeaLen_ = 0;  // Overlong (garbage) line; drop and resync on next newline.
}
#endif

void GpsService::sendUbx(uint8_t messageClass, uint8_t messageId,
                         const uint8_t* payload, uint16_t length) {
  uint8_t header[6] = {0xB5, 0x62, messageClass, messageId,
                       static_cast<uint8_t>(length & 0xFF),
                       static_cast<uint8_t>(length >> 8)};
  uint8_t ckA = 0, ckB = 0;
  for (size_t i = 2; i < 6; ++i) { ckA += header[i]; ckB += ckA; }
  for (uint16_t i = 0; i < length; ++i) { ckA += payload[i]; ckB += ckA; }
  Serial1.write(header, sizeof(header));
  if (length) Serial1.write(payload, length);
  Serial1.write(ckA);
  Serial1.write(ckB);
  Serial1.flush();
}

void GpsService::enterBackup() {
  // UBX-RXM-PMREQ: duration 0 (until wake-up), backup flag set, wake on UART RX.
  // This is what actually cuts the receiver's ~25 mA draw; verify on hardware.
  const uint8_t payload[16] = {
      0x00,                    // version
      0x00, 0x00, 0x00,        // reserved
      0x00, 0x00, 0x00, 0x00,  // duration = 0 (infinite)
      0x02, 0x00, 0x00, 0x00,  // flags: backup (bit 1)
      0x08, 0x00, 0x00, 0x00,  // wakeupSources: uartrx (bit 3)
  };
  sendUbx(0x02, 0x41, payload, sizeof(payload));
}

void GpsService::wakeModule() {
  // Any edge on the RX pin wakes the receiver from backup; a few dummy bytes do
  // it. It then reboots and resumes NMEA output on its own after ~1 s.
  const uint8_t wake[] = {0xFF, 0xFF, 0xFF, 0xFF};
  Serial1.write(wake, sizeof(wake));
  Serial1.flush();
}

void GpsService::reloadSettings() {
  settings_ = store_.loadTrackerSettings();
  nextSendAt_ = 0;
  trackerMessage_ = settings_.enabled ? "Tracker armed" : "Tracker off";
}

String GpsService::trackerStatusText() const {
  return trackerMessage_;
}

void GpsService::refreshStatus() {
  status_.enabled = enabled_;
  status_.charactersProcessed = parser_.charsProcessed();
  status_.dataReceived = status_.charactersProcessed > 0;
  status_.lastDataAgeMs = lastByteAt_ ? millis() - lastByteAt_ : UINT32_MAX;
  status_.passedChecksum = parser_.passedChecksum();
  status_.failedChecksum = parser_.failedChecksum();
  status_.sentencesWithFix = parser_.sentencesWithFix();
  // Judge link health on the sentences that arrived since the last refresh, not
  // on the lifetime totals. Only re-judge when a batch actually arrived so the
  // verdict is held (no flicker) during the idle gaps between 1 Hz bursts.
  const uint32_t passedDelta = status_.passedChecksum - prevPassedChecksum_;
  const uint32_t failedDelta = status_.failedChecksum - prevFailedChecksum_;
  if (passedDelta + failedDelta > 0) status_.checksumErrors = passedDelta == 0;
  prevPassedChecksum_ = status_.passedChecksum;
  prevFailedChecksum_ = status_.failedChecksum;
  status_.locationValid = parser_.location.isValid();
  status_.fixAgeMs = parser_.location.isValid() ? parser_.location.age() : UINT32_MAX;
  status_.fixValid = parser_.location.isValid() && status_.fixAgeMs <= MAX_FIX_AGE_MS;
  if (parser_.location.isValid()) {
    status_.latitude = parser_.location.lat();
    status_.longitude = parser_.location.lng();
  }
  status_.altitudeMeters = parser_.altitude.isValid() ? parser_.altitude.meters() : NAN;
  status_.speedKmph = parser_.speed.isValid() ? parser_.speed.kmph() : NAN;
  status_.satellites = parser_.satellites.isValid()
                           ? static_cast<uint8_t>(parser_.satellites.value() <= 255
                                                      ? parser_.satellites.value()
                                                      : 255)
                           : 0;
  status_.hdop = parser_.hdop.isValid() ? parser_.hdop.hdop() : NAN;
  status_.utcValid = parser_.date.isValid() && parser_.time.isValid();
  if (status_.utcValid) {
    status_.utcYear = parser_.date.year();
    status_.utcMonth = parser_.date.month();
    status_.utcDay = parser_.date.day();
    status_.utcHour = parser_.time.hour();
    status_.utcMinute = parser_.time.minute();
    status_.utcSecond = parser_.time.second();
  }
}

void GpsService::processTracker() {
  if (!settings_.enabled) {
    nextSendAt_ = 0;
    wasJoined_ = false;
    trackerMessage_ = "Tracker off";
    return;
  }

  const RadioStatus radioStatus = radio_.status();
  if (!radioStatus.joined) {
    nextSendAt_ = 0;
    wasJoined_ = false;
    trackerMessage_ = "Tracker waiting for LoRaWAN join";
    return;
  }
  if (!wasJoined_) {
    wasJoined_ = true;
    nextSendAt_ = 0;  // First valid fix after a join is sent immediately.
  }
  if (!status_.fixValid) {
    nextSendAt_ = 0;
    trackerMessage_ = status_.dataReceived ? "Tracker waiting for GPS fix"
                                           : "Tracker waiting for GPS data";
    return;
  }

  const uint32_t now = millis();
  if (nextSendAt_ && static_cast<int32_t>(now - nextSendAt_) < 0) {
    const uint32_t remaining = (nextSendAt_ - now + 999) / 1000;
    trackerMessage_ = "Next position in " + String(remaining) + " s";
    return;
  }

  uint8_t payload[14];
  const uint8_t length = buildPositionPayload(payload, sizeof(payload));
  if (length && radio_.requestSend(payload, length, settings_.port, false)) {
    nextSendAt_ = now + static_cast<uint32_t>(settings_.intervalMinutes) * 60000UL;
    trackerMessage_ = "Position queued on port " + String(settings_.port);
  } else {
    nextSendAt_ = now + SEND_RETRY_MS;
    trackerMessage_ = "Position queue busy; retrying";
  }
}

uint8_t GpsService::buildPositionPayload(uint8_t* payload, size_t capacity) const {
  if (!payload || capacity < 14 || !status_.fixValid) return 0;
  payload[0] = POSITION_PAYLOAD_VERSION;
  payload[1] = 0;
  const int32_t latitude = static_cast<int32_t>(lround(status_.latitude * 10000000.0));
  const int32_t longitude = static_cast<int32_t>(lround(status_.longitude * 10000000.0));
  writeInt32(payload + 2, latitude);
  writeInt32(payload + 6, longitude);

  int16_t altitude = 0;
  if (!isnan(status_.altitudeMeters)) {
    payload[1] |= 0x01;
    altitude = static_cast<int16_t>(constrain(lround(status_.altitudeMeters), -32768L, 32767L));
  }
  writeInt16(payload + 10, altitude);
  if (!isnan(status_.hdop)) {
    payload[1] |= 0x02;
    payload[12] = static_cast<uint8_t>(constrain(lround(status_.hdop * 10.0f), 0L, 255L));
  } else {
    payload[12] = 0;
  }
  if (status_.satellites) payload[1] |= 0x04;
  payload[13] = status_.satellites;
  return 14;
}

void GpsService::writeInt32(uint8_t* destination, int32_t value) {
  const uint32_t bits = static_cast<uint32_t>(value);
  destination[0] = bits >> 24;
  destination[1] = bits >> 16;
  destination[2] = bits >> 8;
  destination[3] = bits;
}

void GpsService::writeInt16(uint8_t* destination, int16_t value) {
  const uint16_t bits = static_cast<uint16_t>(value);
  destination[0] = bits >> 8;
  destination[1] = bits;
}
