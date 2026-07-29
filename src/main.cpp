#include <Arduino.h>
#include <SPI.h>

#include "AppInfo.h"
#include "BoardConfig.h"
#include "ConfigStore.h"
#include "DisplayManager.h"
#include "GpsService.h"
#include "InputManager.h"
#include "LoRaWanService.h"
#include "MapService.h"
#include "PacketLog.h"
#include "Ui.h"
#include "WifiWebService.h"

// Set by the tdeck-plus-profile build environment. Off costs nothing: every
// profiling statement expands to an empty statement.
#ifndef LOOP_PROFILING
#define LOOP_PROFILING 0
#endif

namespace {
#if LOOP_PROFILING
struct LoopProfiler {
  uint32_t iterations = 0;
  uint32_t totalUs = 0;
  uint32_t minUs = UINT32_MAX;
  uint32_t maxUs = 0;
  uint32_t displayUs = 0;
  uint32_t gpsUs = 0;
  uint32_t mapUs = 0;
  uint32_t webUs = 0;
  uint32_t uiUs = 0;
  uint32_t reportedAt = 0;
};
LoopProfiler profiler;
#define PROFILE_STAGE(field)                        \
  do {                                              \
    const uint32_t mark = micros();                 \
    profiler.field += mark - profileStage;          \
    profileStage = mark;                            \
  } while (0)
#else
#define PROFILE_STAGE(field) do { } while (0)
#endif

ConfigStore configStore;
PacketLog packetLog;
DisplayManager display;
InputManager input;
SemaphoreHandle_t spiMutex = nullptr;
LoRaWanService* lorawan = nullptr;
GpsService* gps = nullptr;
MapService* mapService = nullptr;
Ui* ui = nullptr;
WifiWebService* wifiWeb = nullptr;
uint32_t lastWifiUiUpdate = 0;

[[noreturn]] void fatal(const char* message) {
  Serial.printf("FATAL: %s\n", message);
  while (true) delay(1000);
}
}  // namespace

void setup() {
  Serial.begin(115200);
  delay(250);
  Serial.println("\n" APP_NAME " " APP_VERSION_FULL);

  pinMode(Board::POWER_ENABLE, OUTPUT);
  digitalWrite(Board::POWER_ENABLE, HIGH);  // Required for peripherals when battery-powered.

  pinMode(Board::SD_CS, OUTPUT);
  pinMode(Board::TFT_CS, OUTPUT);
  pinMode(Board::LORA_CS, OUTPUT);
  digitalWrite(Board::SD_CS, HIGH);
  digitalWrite(Board::TFT_CS, HIGH);
  digitalWrite(Board::LORA_CS, HIGH);
  pinMode(Board::SPI_MISO, INPUT_PULLUP);
  SPI.begin(Board::SPI_SCK, Board::SPI_MISO, Board::SPI_MOSI);

  spiMutex = xSemaphoreCreateMutex();
  if (!spiMutex) fatal("Cannot create SPI mutex");
  if (!configStore.begin()) fatal("Cannot open Preferences/NVS");
  if (!display.begin(spiMutex)) fatal("Display initialization failed");
  display.setPowerSettings(configStore.loadDisplaySettings());
  if (!packetLog.begin(configStore, spiMutex)) fatal("Cannot create packet log");

  lorawan = new LoRaWanService(configStore, packetLog, spiMutex);
  if (!lorawan || !lorawan->begin()) fatal("Cannot start LoRaWAN service");

  gps = new GpsService(configStore, *lorawan);
  if (!gps || !gps->begin()) fatal("Cannot start GPS service");

  mapService = new MapService();
  if (!mapService || !mapService->begin(spiMutex)) fatal("Cannot start map service");

  const AppConfig config = configStore.loadConfig();
  ui = new Ui(configStore, packetLog, *lorawan, *gps, *mapService);
  if (!ui || !ui->begin(config)) fatal("UI initialization failed");

  wifiWeb = new WifiWebService(configStore, packetLog, *lorawan, *gps);
  if (!wifiWeb || !wifiWeb->begin()) fatal("Cannot start WiFi/web service");
  ui->setWifiWeb(wifiWeb);

  input.begin(ui->group());
  ui->setTouchAvailable(input.touchAvailable());
  Serial.printf("Input: keyboard=%s, GT911 touch=%s, trackball=enabled\n",
                input.keyboardAvailable() ? "yes" : "no",
                input.touchAvailable() ? "yes" : "no (expected on T-Deck Plus)");
}

void loop() {
  // LVGL reports how long it may idle before its next timer is due; pacing the
  // loop with that instead of a fixed delay avoids pointless wake-ups without
  // hurting input or web responsiveness.
#if LOOP_PROFILING
  const uint32_t profileStart = micros();
  uint32_t profileStage = profileStart;
#endif

  const uint32_t nextTimerMs = display.loop(input.lastActivityMs());
  PROFILE_STAGE(displayUs);

  if (gps) gps->loop();
  PROFILE_STAGE(gpsUs);

  // Skipped entirely unless a tile download is queued.
  if (mapService && gps && mapService->hasPendingWork()) mapService->loop(gps->status());
  PROFILE_STAGE(mapUs);

  if (wifiWeb) wifiWeb->loop();
  PROFILE_STAGE(webUs);

  const uint32_t now = millis();
  if (ui && ui->consumeWifiSettingsChanged() && wifiWeb) wifiWeb->reloadSettings();
  if (ui && ui->consumeDisplaySettingsChanged()) {
    display.setPowerSettings(configStore.loadDisplaySettings());
  }
  if (wifiWeb && wifiWeb->consumeSettingsChanged() && ui) ui->reloadStoredSettings();
  if (ui && wifiWeb && now - lastWifiUiUpdate >= 500) {
    lastWifiUiUpdate = now;
    ui->setWifiStatus(wifiWeb->statusText().c_str());
  }
  if (ui) ui->loop();
  PROFILE_STAGE(uiUs);

#if LOOP_PROFILING
  const uint32_t elapsed = micros() - profileStart;
  ++profiler.iterations;
  profiler.totalUs += elapsed;
  if (elapsed < profiler.minUs) profiler.minUs = elapsed;
  if (elapsed > profiler.maxUs) profiler.maxUs = elapsed;
  if (now - profiler.reportedAt >= 5000 && profiler.iterations) {
    profiler.reportedAt = now;
    const uint32_t n = profiler.iterations;
    Serial.printf(
        "loop: n=%lu avg=%luus min=%luus max=%luus | lvgl=%lu gps=%lu map=%lu web=%lu ui=%lu\n",
        static_cast<unsigned long>(n),
        static_cast<unsigned long>(profiler.totalUs / n),
        static_cast<unsigned long>(profiler.minUs),
        static_cast<unsigned long>(profiler.maxUs),
        static_cast<unsigned long>(profiler.displayUs / n),
        static_cast<unsigned long>(profiler.gpsUs / n),
        static_cast<unsigned long>(profiler.mapUs / n),
        static_cast<unsigned long>(profiler.webUs / n),
        static_cast<unsigned long>(profiler.uiUs / n));
    profiler = LoopProfiler{};
    profiler.reportedAt = now;
  }
#endif

  constexpr uint32_t MIN_IDLE_MS = 1;
  constexpr uint32_t MAX_IDLE_MS = 5;  // Keeps web/input latency bounded.
  delay(nextTimerMs < MIN_IDLE_MS ? MIN_IDLE_MS
        : nextTimerMs > MAX_IDLE_MS ? MAX_IDLE_MS : nextTimerMs);
}
