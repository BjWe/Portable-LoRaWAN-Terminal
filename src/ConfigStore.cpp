#include "ConfigStore.h"

#include <cstring>

#include "DebugLog.h"

namespace {
// Fresh release: a new namespace so nothing written by a development build is
// ever read back. This is not cosmetic -- padding makes every historical TX
// board layout exactly the same size as the current one, so a stale blob that
// also carried version 1 would pass both the size and the version check and be
// reinterpreted with the wrong field offsets.
constexpr const char* NAMESPACE_NAME = "loraterm";
// With no predecessors to migrate from, every stored blob starts at version 1.
constexpr uint32_t CONFIG_VERSION = 1;
constexpr uint32_t WIFI_VERSION = 1;
constexpr uint32_t TRACKER_VERSION = 1;
constexpr uint32_t DISPLAY_VERSION = 1;
constexpr uint32_t TX_BOARD_VERSION = 1;

struct StoredConfig {
  uint32_t version;
  AppConfig config;
};

struct StoredWifiSettings {
  uint32_t version;
  WifiSettings settings;
};

struct StoredTrackerSettings {
  uint32_t version;
  TrackerSettings settings;
};

struct StoredDisplaySettings {
  uint32_t version;
  DisplaySettings settings;
};

struct StoredTxBoardSettings {
  uint32_t version;
  TxBoardSettings settings;
};
}  // namespace

bool ConfigStore::begin() {
  mutex_ = xSemaphoreCreateMutex();
  return mutex_ != nullptr && preferences_.begin(NAMESPACE_NAME, false);
}

AppConfig ConfigStore::loadConfig() {
  AppConfig result;
  if (!mutex_) return result;
  xSemaphoreTake(mutex_, portMAX_DELAY);
  if (preferences_.getBytesLength("config") == sizeof(StoredConfig)) {
    StoredConfig stored{};
    preferences_.getBytes("config", &stored, sizeof(stored));
    if (stored.version == CONFIG_VERSION) result = stored.config;
  }
#if CONFIG_DEBUG_LOG
  const size_t storedLen = preferences_.getBytesLength("config");
#endif
  xSemaphoreGive(mutex_);
  if (result.selectedProfile >= LORAWAN_PROFILE_COUNT) result.selectedProfile = 0;
  for (auto& profile : result.profiles) {
    profile.name[sizeof(profile.name) - 1] = '\0';
    profile.devEui[sizeof(profile.devEui) - 1] = '\0';
    profile.joinEui[sizeof(profile.joinEui) - 1] = '\0';
    profile.appKey[sizeof(profile.appKey) - 1] = '\0';
  }
#if CONFIG_DEBUG_LOG
  Serial.printf("loadConfig: NVS len=%u (expect %u), sel=%u, p0='%s'/%s\n",
                static_cast<unsigned>(storedLen), static_cast<unsigned>(sizeof(StoredConfig)),
                result.selectedProfile, result.profiles[0].name, result.profiles[0].devEui);
#endif
  return result;
}

bool ConfigStore::saveConfig(const AppConfig& config) {
  if (!mutex_) return false;
  StoredConfig stored{CONFIG_VERSION, config};
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const size_t written = preferences_.putBytes("config", &stored, sizeof(stored));
  const bool ok = written == sizeof(stored);
  if (ok) ++configurationRevision_;
#if CONFIG_DEBUG_LOG
  Serial.printf("saveConfig: wrote %u/%u bytes, NVS len now %u, p0='%s'/%s\n",
                static_cast<unsigned>(written), static_cast<unsigned>(sizeof(stored)),
                static_cast<unsigned>(preferences_.getBytesLength("config")),
                config.profiles[0].name, config.profiles[0].devEui);
#endif
  xSemaphoreGive(mutex_);
  return ok;
}

WifiSettings ConfigStore::loadWifiSettings() {
  WifiSettings result;
  if (!mutex_) return result;
  xSemaphoreTake(mutex_, portMAX_DELAY);
  if (preferences_.getBytesLength("wifi") == sizeof(StoredWifiSettings)) {
    StoredWifiSettings stored{};
    preferences_.getBytes("wifi", &stored, sizeof(stored));
    if (stored.version == WIFI_VERSION) result = stored.settings;
  }
  xSemaphoreGive(mutex_);
  if (result.selectedProfile >= WIFI_PROFILE_COUNT) result.selectedProfile = 0;
  result.apSsid[sizeof(result.apSsid) - 1] = '\0';
  result.apPassword[sizeof(result.apPassword) - 1] = '\0';
  result.webPassword[sizeof(result.webPassword) - 1] = '\0';
  for (auto& profile : result.profiles) {
    profile.ssid[sizeof(profile.ssid) - 1] = '\0';
    profile.password[sizeof(profile.password) - 1] = '\0';
  }
  return result;
}

bool ConfigStore::saveWifiSettings(const WifiSettings& settings) {
  if (!mutex_) return false;
  StoredWifiSettings stored{WIFI_VERSION, settings};
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const bool ok = preferences_.putBytes("wifi", &stored, sizeof(stored)) == sizeof(stored);
  if (ok) ++configurationRevision_;
  xSemaphoreGive(mutex_);
  return ok;
}

TrackerSettings ConfigStore::loadTrackerSettings() {
  TrackerSettings result;
  if (!mutex_) return result;
  xSemaphoreTake(mutex_, portMAX_DELAY);
  if (preferences_.getBytesLength("tracker") == sizeof(StoredTrackerSettings)) {
    StoredTrackerSettings stored{};
    preferences_.getBytes("tracker", &stored, sizeof(stored));
    if (stored.version == TRACKER_VERSION) result = stored.settings;
  }
  xSemaphoreGive(mutex_);
  if (result.intervalMinutes < 5 || result.intervalMinutes > 1440) result.intervalMinutes = 15;
  if (result.port < 1 || result.port > 223) result.port = 10;
  return result;
}

bool ConfigStore::saveTrackerSettings(const TrackerSettings& settings) {
  if (!mutex_) return false;
  StoredTrackerSettings stored{TRACKER_VERSION, settings};
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const bool ok = preferences_.putBytes("tracker", &stored, sizeof(stored)) == sizeof(stored);
  if (ok) ++configurationRevision_;
  xSemaphoreGive(mutex_);
  return ok;
}

DisplaySettings ConfigStore::loadDisplaySettings() {
  DisplaySettings result;
  if (!mutex_) return result;
  xSemaphoreTake(mutex_, portMAX_DELAY);
  if (preferences_.getBytesLength("display") == sizeof(StoredDisplaySettings)) {
    StoredDisplaySettings stored{};
    preferences_.getBytes("display", &stored, sizeof(stored));
    if (stored.version == DISPLAY_VERSION) result = stored.settings;
  }
  xSemaphoreGive(mutex_);
  if (result.brightness < 1 || result.brightness > 16) result.brightness = 12;
  if (result.screenOffSeconds != 30 && result.screenOffSeconds != 60 &&
      result.screenOffSeconds != 120 && result.screenOffSeconds != 300) {
    result.screenOffSeconds = 120;
  }
  return result;
}

bool ConfigStore::saveDisplaySettings(const DisplaySettings& settings) {
  if (!mutex_) return false;
  StoredDisplaySettings stored{DISPLAY_VERSION, settings};
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const bool ok = preferences_.putBytes("display", &stored, sizeof(stored)) == sizeof(stored);
  if (ok) ++configurationRevision_;
  xSemaphoreGive(mutex_);
  return ok;
}

TxBoardSettings ConfigStore::loadTxBoardSettings() {
  TxBoardSettings result;
  if (!mutex_) return result;
  xSemaphoreTake(mutex_, portMAX_DELAY);
  if (preferences_.getBytesLength("txboard") == sizeof(StoredTxBoardSettings)) {
    StoredTxBoardSettings stored{};
    preferences_.getBytes("txboard", &stored, sizeof(stored));
    if (stored.version == TX_BOARD_VERSION) result = stored.settings;
  }
  xSemaphoreGive(mutex_);
  for (auto& button : result.buttons) {
    button.name[sizeof(button.name) - 1] = '\0';
    button.value[sizeof(button.value) - 1] = '\0';
    if (button.port < 1 || button.port > 223) button.port = 1;
    if (button.mode != PayloadMode::ASCII && button.mode != PayloadMode::Hex) {
      button.mode = PayloadMode::ASCII;
    }
  }
  return result;
}

bool ConfigStore::saveTxBoardSettings(const TxBoardSettings& settings) {
  if (!mutex_) return false;
  StoredTxBoardSettings stored{TX_BOARD_VERSION, settings};
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const bool ok = preferences_.putBytes("txboard", &stored, sizeof(stored)) == sizeof(stored);
  if (ok) ++configurationRevision_;
  xSemaphoreGive(mutex_);
  return ok;
}

bool ConfigStore::loadGpsEnabled() {
  if (!mutex_) return true;
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const bool value = preferences_.getBool("gpsen", true);
  xSemaphoreGive(mutex_);
  return value;
}

bool ConfigStore::saveGpsEnabled(bool enabled) {
  if (!mutex_) return false;
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const bool ok = preferences_.putBool("gpsen", enabled);
  xSemaphoreGive(mutex_);
  return ok;
}

uint32_t ConfigStore::loadGpsBaud() {
  if (!mutex_) return 0;
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const uint32_t value = preferences_.getULong("gpsbaud", 0);
  xSemaphoreGive(mutex_);
  return value;
}

bool ConfigStore::saveGpsBaud(uint32_t baud) {
  if (!mutex_) return false;
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const bool ok = preferences_.putULong("gpsbaud", baud) == sizeof(baud);
  xSemaphoreGive(mutex_);
  return ok;
}

uint32_t ConfigStore::configurationRevision() {
  if (!mutex_) return 0;
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const uint32_t result = configurationRevision_;
  xSemaphoreGive(mutex_);
  return result;
}

void ConfigStore::profileKey(char* out, size_t size, const char* prefix, uint8_t profile) {
  if (profile >= LORAWAN_PROFILE_COUNT) profile = 0;
  snprintf(out, size, "%s%u", prefix, profile);
}

bool ConfigStore::loadNonces(uint8_t profile, uint8_t* destination, size_t length) {
  if (!mutex_ || !destination) return false;
  char key[16];
  profileKey(key, sizeof(key), "nonces", profile);
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const bool valid = preferences_.getBytesLength(key) == length;
  const bool ok = valid && preferences_.getBytes(key, destination, length) == length;
  xSemaphoreGive(mutex_);
  return ok;
}

bool ConfigStore::saveNonces(uint8_t profile, const uint8_t* source, size_t length) {
  if (!mutex_ || !source) return false;
  char key[16];
  profileKey(key, sizeof(key), "nonces", profile);
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const bool ok = preferences_.putBytes(key, source, length) == length;
  xSemaphoreGive(mutex_);
  return ok;
}

bool ConfigStore::loadSession(uint8_t profile, uint8_t* destination, size_t length) {
  if (!mutex_ || !destination) return false;
  char key[16];
  profileKey(key, sizeof(key), "session", profile);
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const bool valid = preferences_.getBytesLength(key) == length;
  const bool ok = valid && preferences_.getBytes(key, destination, length) == length;
  xSemaphoreGive(mutex_);
  return ok;
}

bool ConfigStore::saveSession(uint8_t profile, const uint8_t* source, size_t length) {
  if (!mutex_ || !source) return false;
  char key[16];
  profileKey(key, sizeof(key), "session", profile);
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const bool ok = preferences_.putBytes(key, source, length) == length;
  xSemaphoreGive(mutex_);
  return ok;
}

void ConfigStore::clearSession(uint8_t profile) {
  if (!mutex_) return;
  char key[16];
  profileKey(key, sizeof(key), "session", profile);
  xSemaphoreTake(mutex_, portMAX_DELAY);
  preferences_.remove(key);
  xSemaphoreGive(mutex_);
}
