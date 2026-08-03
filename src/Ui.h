#pragma once

#include <lvgl.h>

#include "ConfigStore.h"
#include "GpsService.h"
#include "LoRaWanService.h"
#include "MapService.h"
#include "PacketLog.h"
#include "WifiWebService.h"

#ifndef UI_ENABLE_ONSCREEN_KEYBOARD
#define UI_ENABLE_ONSCREEN_KEYBOARD 1
#endif

class Ui {
 public:
  Ui(ConfigStore& store, PacketLog& log, LoRaWanService& radio, GpsService& gps,
     MapService& map);
  bool begin(const AppConfig& config);
  void loop();
  void setTouchAvailable(bool available) { touchAvailable_ = available; }
  void setWifiWeb(WifiWebService* web) { wifiWeb_ = web; }
  lv_group_t* group() const { return group_; }
  bool consumeWifiSettingsChanged();
  bool consumeDisplaySettingsChanged();
  void reloadStoredSettings();
  void setWifiStatus(const char* status);

 private:
  enum class FieldKind : uint8_t { TEXT, Hex, PAYLOAD };

  static void joinEvent(lv_event_t* event);
  static void classEvent(lv_event_t* event);
  static void sendEvent(lv_event_t* event);
  static void saveEvent(lv_event_t* event);
  static void clearLogEvent(lv_event_t* event);
#if UI_ENABLE_ONSCREEN_KEYBOARD
  static void textareaEvent(lv_event_t* event);
  static void keyboardEvent(lv_event_t* event);
#endif
  static void spinEvent(lv_event_t* event);
  static void showKeyEvent(lv_event_t* event);
  static void loraProfileEvent(lv_event_t* event);
  static void wifiProfileEvent(lv_event_t* event);
  static void saveWifiEvent(lv_event_t* event);
  static void wifiScanEvent(lv_event_t* event);
  static void wifiScanPickEvent(lv_event_t* event);
  static void saveTrackerEvent(lv_event_t* event);
  static void trackerPortEvent(lv_event_t* event);
  static void gpsPowerEvent(lv_event_t* event);
  static void themeEvent(lv_event_t* event);
  static void powerSettingsEvent(lv_event_t* event);
  static void loadSdConfigEvent(lv_event_t* event);
  static void saveSdConfigEvent(lv_event_t* event);
  static void sdFileSelectEvent(lv_event_t* event);
  static void promiscuousEvent(lv_event_t* event);
  static void txBoardEvent(lv_event_t* event);
  static void txBoardSaveEvent(lv_event_t* event);
  static void txBoardDeleteEvent(lv_event_t* event);
  static void txBoardCloseEvent(lv_event_t* event);
  static void txBoardPortEvent(lv_event_t* event);
  static void mapZoomInEvent(lv_event_t* event);
  static void mapZoomOutEvent(lv_event_t* event);
  static void mapCenterEvent(lv_event_t* event);
  static void mapServerEvent(lv_event_t* event);
  static void mapDragEvent(lv_event_t* event);
  static void mapClickEvent(lv_event_t* event);
  static void mapKeyEvent(lv_event_t* event);
  static void mapLongPressEvent(lv_event_t* event);
  static void mapMeasureEvent(lv_event_t* event);
  static void poiSaveEvent(lv_event_t* event);
  static void poiCancelEvent(lv_event_t* event);
  static void tabChangeEvent(lv_event_t* event);

  void createInterface();
  void showSplash();

  void createHome(lv_obj_t* parent);
  void createTransmit(lv_obj_t* parent);
  void createTxBoard(lv_obj_t* parent);
  void openTxBoardEditor(int8_t index);
  void closeTxBoardEditor();
  void createReceive(lv_obj_t* parent);
  void createLog(lv_obj_t* parent);
  void createGps(lv_obj_t* parent);
  void createMap(lv_obj_t* parent);
  void openPoiEditor(double latitude, double longitude);
  void closePoiEditor();
  void createSystem(lv_obj_t* parent);
  void createSettings(lv_obj_t* parent);
  void createDisplaySettings(lv_obj_t* parent);
  void createSdConfig(lv_obj_t* parent);
  void createWifi(lv_obj_t* parent);
#if UI_ENABLE_ONSCREEN_KEYBOARD
  void createKeyboard();
#endif
  lv_obj_t* createButton(lv_obj_t* parent, const char* text, lv_event_cb_t callback,
                         lv_coord_t width, lv_coord_t height);
  lv_obj_t* createField(lv_obj_t* parent, const char* label, const char* value,
                        uint16_t maximum, FieldKind kind, bool password = false);
  void addToGroup(lv_obj_t* object);
  void refreshStatus(bool force = false);
  void refreshBattery(bool force = false);
  void refreshReceive(bool force = false);
  void refreshLog(bool force = false);
  void refreshGps(bool force = false);
  void refreshMap(bool force = false);
  bool readAndSaveSettings();
  void loadLoraFields();
  void refreshLoraProfileOptions();
  bool readAndSaveWifiSettings();
  void loadWifiFields();
  void refreshWifiProfileOptions();
  void pollWifiScan();
  bool buildPayload(uint8_t* output, uint8_t& length);
  void showMessage(const char* message, bool error = false);
  void pollTxOutcome();
  void showTxPending(uint8_t port, bool confirmed);
  void showTxOutcome(const TxOutcome& outcome);
  void showSnackbar(const char* title, const char* detail, lv_color_t color,
                    uint32_t durationMs);
  void hideSnackbar();
  void destroySnackbar();
  void setSdConfigStatus(const char* message, bool error);
  void refreshSdFileList();
  String sdConfigPath() const;
  static bool normalizeHex(const char* input, char* output, size_t digits);
  static uint8_t batteryPercent(uint16_t millivolts);

  ConfigStore& store_;
  PacketLog& log_;
  LoRaWanService& radio_;
  GpsService& gps_;
  MapService& map_;
  AppConfig config_{};
  WifiSettings wifiSettings_{};
  DisplaySettings displaySettings_{};
  TxBoardSettings txBoardSettings_{};
  bool themeChangePending_ = false;
  bool displaySettingsChanged_ = false;
  bool restoreSystemSdTab_ = false;  // Return to System->SD after a config-load rebuild.
  char pendingSdMessage_[72] = {};    // Survives the rebuild to confirm the load.
  lv_group_t* group_ = nullptr;
  lv_obj_t* rootTabs_ = nullptr;
  lv_obj_t* systemTabs_ = nullptr;  // LoRa / WiFi / Log inside the System tab.
  bool touchAvailable_ = false;
  uint32_t lastStatusRefresh_ = 0;
  uint32_t lastBatteryRefresh_ = 0;
  uint32_t lastReceiveRefresh_ = 0;
  uint32_t lastLogRefresh_ = 0;
  uint32_t lastGpsRefresh_ = 0;
  uint32_t lastMapRevision_ = UINT32_MAX;
  uint32_t lastLogRevision_ = UINT32_MAX;
  uint32_t lastReceiveRevision_ = UINT32_MAX;

  lv_obj_t* statusPill_ = nullptr;
  lv_obj_t* statusTitle_ = nullptr;
  lv_obj_t* statusMessage_ = nullptr;
  lv_obj_t* batteryLabel_ = nullptr;
  lv_obj_t* networkValues_ = nullptr;
  lv_obj_t* networkCaption_ = nullptr;
  lv_obj_t* homeWifiStatus_ = nullptr;
  lv_obj_t* radioValues_ = nullptr;
  lv_obj_t* signalBars_[4] = {};
  lv_obj_t* joinButton_ = nullptr;
  lv_obj_t* joinButtonLabel_ = nullptr;
  lv_obj_t* classAButton_ = nullptr;
  lv_obj_t* classCButton_ = nullptr;

  lv_obj_t* payloadArea_ = nullptr;
  lv_obj_t* payloadMode_ = nullptr;
  lv_obj_t* portSpinbox_ = nullptr;
  lv_obj_t* confirmedSwitch_ = nullptr;

  // Transient notification above the tab bar, used to report how an uplink the
  // user triggered on TX / TX Board actually ended.
  lv_obj_t* snackbar_ = nullptr;
  lv_obj_t* snackbarTitle_ = nullptr;
  lv_obj_t* snackbarDetail_ = nullptr;
  uint32_t snackbarShownAt_ = 0;
  uint32_t snackbarDurationMs_ = 0;

  lv_obj_t* txBoardEditor_ = nullptr;
  lv_obj_t* txBoardTab_ = nullptr;
  lv_obj_t* txBoardNameArea_ = nullptr;
  lv_obj_t* txBoardValueArea_ = nullptr;
  lv_obj_t* txBoardPortSpinbox_ = nullptr;
  lv_obj_t* txBoardColor_ = nullptr;
  lv_obj_t* txBoardMode_ = nullptr;
  lv_obj_t* txBoardConfirmed_ = nullptr;
  int8_t txBoardEditIndex_ = -1;

  lv_obj_t* logArea_ = nullptr;
  lv_obj_t* sdLogStatus_ = nullptr;
  lv_obj_t* sdConfigStatus_ = nullptr;
  lv_obj_t* sdFileNameArea_ = nullptr;
  lv_obj_t* sdFileList_ = nullptr;
  lv_obj_t* receiveArea_ = nullptr;
  lv_obj_t* promiscuousSwitch_ = nullptr;
  lv_obj_t* promiscuousFrequency_ = nullptr;
  lv_obj_t* promiscuousDataRate_ = nullptr;
  lv_obj_t* promiscuousStatus_ = nullptr;

  lv_obj_t* loraProfile_ = nullptr;
  lv_obj_t* loraNameArea_ = nullptr;
  lv_obj_t* devEuiArea_ = nullptr;
  lv_obj_t* joinEuiArea_ = nullptr;
  lv_obj_t* appKeyArea_ = nullptr;
  lv_obj_t* adrSwitch_ = nullptr;
  lv_obj_t* showKeySwitch_ = nullptr;
  lv_obj_t* themeSwitch_ = nullptr;
  lv_obj_t* energySavingSwitch_ = nullptr;
  lv_obj_t* brightnessDropdown_ = nullptr;
  lv_obj_t* screenOffDropdown_ = nullptr;

  WifiWebService* wifiWeb_ = nullptr;
  lv_obj_t* wifiStatus_ = nullptr;
  lv_obj_t* wifiMode_ = nullptr;
  lv_obj_t* wifiProfile_ = nullptr;
  lv_obj_t* wifiScanDropdown_ = nullptr;
  bool wifiScanPending_ = false;
  uint32_t wifiScanStartedAt_ = 0;
  lv_obj_t* wifiSsidArea_ = nullptr;
  lv_obj_t* wifiPasswordArea_ = nullptr;
  lv_obj_t* apSsidArea_ = nullptr;
  lv_obj_t* apPasswordArea_ = nullptr;
  lv_obj_t* webPasswordArea_ = nullptr;
  bool wifiSettingsChanged_ = false;

  lv_obj_t* gpsFixStatus_ = nullptr;
  lv_obj_t* gpsPowerSwitch_ = nullptr;
  lv_obj_t* gpsCoordinates_ = nullptr;
  lv_obj_t* gpsDetails_ = nullptr;
  lv_obj_t* gpsDiagnostics_ = nullptr;
  lv_obj_t* trackerStatus_ = nullptr;
  lv_obj_t* trackerSwitch_ = nullptr;
  lv_obj_t* trackerInterval_ = nullptr;
  lv_obj_t* trackerPortSpinbox_ = nullptr;
  lv_obj_t* mapCanvas_ = nullptr;
  lv_obj_t* mapStatus_ = nullptr;
  lv_obj_t* mapMeasure_ = nullptr;
  lv_obj_t* mapAttribution_ = nullptr;
  // LVGL has no double-click event; two clicks close in time and position are
  // detected here.
  uint32_t lastMapClickAt_ = 0;
  lv_point_t lastMapClickPoint_{0, 0};
  // A long press that follows a drag must not open the POI dialog.
  bool mapDragged_ = false;
  lv_obj_t* poiEditor_ = nullptr;
  lv_obj_t* poiNameArea_ = nullptr;
  lv_obj_t* poiColor_ = nullptr;
  double poiLatitude_ = 0.0;
  double poiLongitude_ = 0.0;

#if UI_ENABLE_ONSCREEN_KEYBOARD
  lv_obj_t* keyboardPanel_ = nullptr;
  lv_obj_t* keyboard_ = nullptr;
  lv_obj_t* activeTextarea_ = nullptr;
#endif
  static Ui* instance_;
};
