#pragma once

#include <Preferences.h>
#include <RadioLib.h>

#include "Models.h"

class ConfigStore {
 public:
  bool begin();
  AppConfig loadConfig();
  bool saveConfig(const AppConfig& config);
  WifiSettings loadWifiSettings();
  bool saveWifiSettings(const WifiSettings& settings);
  TrackerSettings loadTrackerSettings();
  bool saveTrackerSettings(const TrackerSettings& settings);
  DisplaySettings loadDisplaySettings();
  bool saveDisplaySettings(const DisplaySettings& settings);
  TxBoardSettings loadTxBoardSettings();
  bool saveTxBoardSettings(const TxBoardSettings& settings);
  // GPS power state, kept as a standalone flag (device-local power preference,
  // not part of the config.yaml backup). Defaults to on.
  bool loadGpsEnabled();
  bool saveGpsEnabled(bool enabled);
  // Last UART baud that produced valid NMEA, cached so boot skips the probe
  // loop. 0 means "unknown, auto-detect".
  uint32_t loadGpsBaud();
  bool saveGpsBaud(uint32_t baud);
  uint32_t configurationRevision();

  bool loadNonces(uint8_t profile, uint8_t* destination, size_t length);
  bool saveNonces(uint8_t profile, const uint8_t* source, size_t length);
  bool loadSession(uint8_t profile, uint8_t* destination, size_t length);
  bool saveSession(uint8_t profile, const uint8_t* source, size_t length);
  void clearSession(uint8_t profile);

 private:
  // NVS keys are per profile, e.g. "nonces0" / "session2".
  static void profileKey(char* out, size_t size, const char* prefix, uint8_t profile);

  Preferences preferences_;
  SemaphoreHandle_t mutex_ = nullptr;
  uint32_t configurationRevision_ = 1;
};
