#pragma once

#include <TinyGPSPlus.h>

#include "ConfigStore.h"
#include "DebugLog.h"
#include "LoRaWanService.h"
#include "Models.h"

class GpsService {
 public:
  GpsService(ConfigStore& store, LoRaWanService& radio);
  bool begin();
  void loop();
  GpsStatus status() const { return status_; }
  TrackerSettings settings() const { return settings_; }
  void reloadSettings();
  String trackerStatusText() const;
  bool enabled() const { return enabled_; }
  void setEnabled(bool enabled);  // Powers the receiver down/up to save energy.

 private:
  void refreshStatus();
  void processTracker();
  // Brings Serial1 up at a baud that actually yields valid NMEA. Tries the
  // cached rate first, then a candidate list; returns the rate it locked.
  uint32_t detectBaud();
  void sendUbx(uint8_t messageClass, uint8_t messageId, const uint8_t* payload, uint16_t length);
  void enterBackup();
  void wakeModule();
#if CONFIG_DEBUG_LOG
  void debugNmea(char c);  // Verifies each sentence and logs the failing ones.
#endif
  uint8_t buildPositionPayload(uint8_t* payload, size_t capacity) const;
  static void writeInt32(uint8_t* destination, int32_t value);
  static void writeInt16(uint8_t* destination, int16_t value);

  ConfigStore& store_;
  LoRaWanService& radio_;
  TinyGPSPlus parser_;
  GpsStatus status_{};
  TrackerSettings settings_{};
  bool enabled_ = true;
  uint32_t lastStatusUpdate_ = 0;
  uint32_t lastByteAt_ = 0;
  uint32_t prevPassedChecksum_ = 0;
  uint32_t prevFailedChecksum_ = 0;
  uint32_t nextSendAt_ = 0;
  bool wasJoined_ = false;
  String trackerMessage_ = "Tracker off";
#if CONFIG_DEBUG_LOG
  char nmeaBuf_[128] = {};
  uint16_t nmeaLen_ = 0;
  uint32_t nmeaLines_ = 0;
  uint32_t nmeaBad_ = 0;
  uint32_t lastNmeaSummary_ = 0;
  uint8_t rawSample_[48] = {};  // First raw bytes of each summary window.
  uint16_t rawSampleLen_ = 0;
#endif
};
