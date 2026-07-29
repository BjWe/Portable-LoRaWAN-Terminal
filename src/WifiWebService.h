#pragma once

#include <WebServer.h>
#include <WiFi.h>

#include "ConfigStore.h"
#include "GpsService.h"
#include "LoRaWanService.h"
#include "PacketLog.h"

class WifiWebService {
 public:
  WifiWebService(ConfigStore& store, PacketLog& log, LoRaWanService& radio, GpsService& gps);
  bool begin();
  void loop();
  void reloadSettings();
  bool consumeSettingsChanged();
  String statusText() const;

  // WiFi scanning, shared by the web endpoint and the device UI. Async so the
  // ~2-4 s scan never blocks the main loop / LVGL.
  enum class ScanState { Idle, Running, Done };
  void beginScan();
  ScanState scanState() const;
  // Fills up to `max` unique SSIDs (deduplicated by name so multi-cell APs
  // collapse to one entry), strongest signal first. Returns the count.
  uint8_t scanResults(String* out, uint8_t max) const;

 private:
  void configureRoutes();
  void applySettings();
  void startAccessPoint(bool fallback);
  void startStation();
  void stopWifi();
  void startServer();
  bool authorized();
  void sendJson(int code, const String& json);
  void handleRoot();
  void handleStatus();
  void handleLog();
  void handleConfig();
  void handleTransmit();
  void handleJoin();
  void handleLorawanConfig();
  void handleLorawanKey();
  void handleWifiScan();
  void handleWifiConfig();
  void handleTrackerConfig();
  void handleTxBoard();
  static String jsonEscape(const char* text);
  static bool parseHex(const String& text, uint8_t* output, size_t& length);
  static bool normalizeHex(const String& input, char* output, size_t digits);
  static bool validPassword(const String& password, bool allowEmpty);

  ConfigStore& store_;
  PacketLog& log_;
  LoRaWanService& radio_;
  GpsService& gps_;
  WebServer server_{80};
  WifiSettings settings_{};
  bool routesConfigured_ = false;
  bool serverRunning_ = false;
  bool stationConnecting_ = false;
  bool fallbackAp_ = false;
  bool settingsChanged_ = false;
  uint32_t stationStartedAt_ = 0;
  uint32_t reconnectAt_ = 0;
  uint32_t applyAt_ = 0;
};
