#include "PacketLog.h"

#include <SD.h>
#include <SPI.h>
#include <cstring>
#include <memory>
#include <new>

#include "BoardConfig.h"
#include "DebugLog.h"

namespace {
void yamlString(File& file, const char* value) {
  file.print('"');
  if (value) {
    for (const char* p = value; *p; ++p) {
      if (*p == '"' || *p == '\\') file.print('\\');
      if (*p == '\r' || *p == '\n') file.print(' ');
      else file.print(*p);
    }
  }
  file.print('"');
}

String yamlValue(const String& line) {
  const int colon = line.indexOf(':');
  if (colon < 0) return String();
  String value = line.substring(colon + 1);
  value.trim();
  if (value.length() >= 2 && value[0] == '"' && value[value.length() - 1] == '"') {
    String decoded;
    decoded.reserve(value.length() - 2);
    bool escaped = false;
    for (size_t i = 1; i + 1 < value.length(); ++i) {
      const char c = value[i];
      if (escaped) {
        decoded += c;
        escaped = false;
      } else if (c == '\\') {
        escaped = true;
      } else {
        decoded += c;
      }
    }
    return decoded;
  }
  return value;
}

bool yamlBool(const String& value) {
  return value == "true" || value == "yes" || value == "1";
}

bool validHexText(const char* value, size_t length) {
  if (!value || strlen(value) != length) return false;
  for (size_t i = 0; i < length; ++i) {
    if (!isxdigit(static_cast<unsigned char>(value[i]))) return false;
  }
  return true;
}

String timestamp(uint32_t ms) {
  const uint32_t hours = ms / 3600000UL;
  ms %= 3600000UL;
  const uint32_t minutes = ms / 60000UL;
  ms %= 60000UL;
  const uint32_t seconds = ms / 1000UL;
  const uint32_t millisPart = ms % 1000UL;
  char buffer[20];
  snprintf(buffer, sizeof(buffer), "%02lu:%02lu:%02lu.%03lu",
           static_cast<unsigned long>(hours), static_cast<unsigned long>(minutes),
           static_cast<unsigned long>(seconds), static_cast<unsigned long>(millisPart));
  return String(buffer);
}

String bytesToHex(const uint8_t* data, size_t length, size_t maximum = 24) {
  String result;
  const size_t shown = min(length, maximum);
  result.reserve(shown * 3 + 4);
  for (size_t i = 0; i < shown; ++i) {
    char value[4];
    snprintf(value, sizeof(value), "%02X", data[i]);
    if (i) result += ' ';
    result += value;
  }
  if (length > shown) result += " ...";
  return result;
}

String bytesToAscii(const uint8_t* data, size_t length, size_t maximum = 48) {
  String result;
  const size_t shown = min(length, maximum);
  result.reserve(shown + 4);
  for (size_t i = 0; i < shown; ++i) {
    const uint8_t value = data[i];
    result += value >= 0x20 && value <= 0x7E ? static_cast<char>(value) : '.';
  }
  if (length > shown) result += "...";
  return result;
}
}  // namespace

bool PacketLog::begin(ConfigStore& store, SemaphoreHandle_t spiMutex) {
  store_ = &store;
  spiMutex_ = spiMutex;
  mutex_ = xSemaphoreCreateMutex();
  configFileMutex_ = xSemaphoreCreateMutex();
  sdQueue_ = xQueueCreate(16, sizeof(PacketLogEntry));
  if (!mutex_ || !configFileMutex_ || !sdQueue_) return false;
  return xTaskCreatePinnedToCore(sdTaskEntry, "sd-log", 6144, this, 1, &sdTask_, 1) == pdPASS;
}

void PacketLog::add(const PacketLogEntry& entry) {
  if (!mutex_) return;
  xSemaphoreTake(mutex_, portMAX_DELAY);
  entries_[head_] = entry;
  head_ = (head_ + 1) % CAPACITY;
  if (count_ < CAPACITY) ++count_;
  ++revision_;
  xSemaphoreGive(mutex_);
  if (sdQueue_ && xQueueSend(sdQueue_, &entry, 0) != pdPASS) {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    snprintf(sdStatus_, sizeof(sdStatus_), "SD queue full; entry not persisted");
    xSemaphoreGive(mutex_);
  }

  const char* direction = entry.direction == LogDirection::UPLINK ? "UP"
                          : entry.direction == LogDirection::DOWNLINK ? "DOWN"
                          : entry.direction == LogDirection::SNIFF ? "SNIFF" : "SYS";
  Serial.printf("[%10lu] %-4s", static_cast<unsigned long>(entry.timestampMs), direction);
  if (entry.direction != LogDirection::SYSTEM) {
    Serial.printf(" port=%u fcnt=%lu dr=%d len=%u confirmed=%s payload=%s",
                  entry.port, static_cast<unsigned long>(entry.frameCounter), entry.dataRate,
                  entry.length, entry.confirmed ? "yes" : "no",
                  bytesToHex(entry.payload, entry.length, 255).c_str());
    if (!isnan(entry.rssi)) Serial.printf(" rssi=%.1f", entry.rssi);
    if (!isnan(entry.snr)) Serial.printf(" snr=%.1f", entry.snr);
  }
  if (entry.message[0]) Serial.printf(" %s", entry.message);
  if (entry.result < 0) Serial.printf(" result=%d", entry.result);
  Serial.println();
}

size_t PacketLog::snapshot(PacketLogEntry* output, size_t maximum) const {
  if (!mutex_ || !output || !maximum) return 0;
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const size_t amount = min(count_, maximum);
  const size_t first = (head_ + CAPACITY - amount) % CAPACITY;
  for (size_t i = 0; i < amount; ++i) output[i] = entries_[(first + i) % CAPACITY];
  xSemaphoreGive(mutex_);
  return amount;
}

String PacketLog::formatForDisplay(size_t maximumEntries) const {
  const size_t capacity = min(maximumEntries, CAPACITY);
  std::unique_ptr<PacketLogEntry[]> buffer(new (std::nothrow) PacketLogEntry[capacity]);
  if (!buffer) return "Log unavailable (out of memory).";
  const size_t amount = snapshot(buffer.get(), capacity);
  String text;
  text.reserve(amount * 70);
  if (!amount) return "No packets yet.";
  for (size_t i = 0; i < amount; ++i) {
    const PacketLogEntry& item = buffer[i];
    text += timestamp(item.timestampMs);
    text += ' ';
    if (item.direction == LogDirection::SYSTEM) {
      text += "SYS ";
      text += item.message;
    } else {
      text += item.direction == LogDirection::UPLINK ? "UP  "
              : item.direction == LogDirection::SNIFF ? "RAW " : "DOWN";
      text += " p" + String(item.port) + " #" + String(item.frameCounter) + " ";
      text += bytesToHex(item.payload, item.length);
      if (item.direction == LogDirection::DOWNLINK && !isnan(item.rssi)) {
        text += "  " + String(item.rssi, 0) + "dBm/" + String(item.snr, 1) + "dB";
      }
      if (item.result < 0) text += " ERR " + String(item.result);
    }
    if (i + 1 < amount) text += '\n';
  }
  return text;
}

String PacketLog::formatDownlinksForDisplay(size_t maximumEntries) const {
  std::unique_ptr<PacketLogEntry[]> buffer(new (std::nothrow) PacketLogEntry[CAPACITY]);
  if (!buffer) return "RX unavailable (out of memory).";
  const size_t amount = snapshot(buffer.get(), CAPACITY);
  size_t downlinks = 0;
  for (size_t i = 0; i < amount; ++i) {
    if (buffer[i].direction == LogDirection::DOWNLINK ||
        buffer[i].direction == LogDirection::SNIFF) ++downlinks;
  }
  if (!downlinks) return "No downlinks received yet.";
  const size_t skip = downlinks > maximumEntries ? downlinks - maximumEntries : 0;
  size_t seen = 0;
  size_t written = 0;
  String text;
  text.reserve(min(downlinks, maximumEntries) * 130);
  for (size_t i = 0; i < amount; ++i) {
    const PacketLogEntry& item = buffer[i];
    if (item.direction != LogDirection::DOWNLINK &&
        item.direction != LogDirection::SNIFF) continue;
    if (seen++ < skip) continue;
    if (written++) text += "\n\n";
    text += timestamp(item.timestampMs) +
            (item.direction == LogDirection::SNIFF ? "  RAW p" : "  RX p") +
            String(item.port) + "  #" +
            String(item.frameCounter);
    if (!isnan(item.rssi)) text += "  " + String(item.rssi, 0) + "dBm";
    if (!isnan(item.snr)) text += "/" + String(item.snr, 1) + "dB";
    text += "\nHEX  " + bytesToHex(item.payload, item.length, 48);
    text += "\nTXT  " + bytesToAscii(item.payload, item.length, 48);
    if (item.direction == LogDirection::SNIFF && item.message[0]) {
      text += "\nMETA " + String(item.message);
    }
  }
  return text;
}

void PacketLog::clear() {
  if (!mutex_) return;
  xSemaphoreTake(mutex_, portMAX_DELAY);
  head_ = 0;
  count_ = 0;
  ++revision_;
  memset(entries_, 0, sizeof(entries_));
  xSemaphoreGive(mutex_);
}

uint32_t PacketLog::revision() const {
  if (!mutex_) return 0;
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const uint32_t value = revision_;
  xSemaphoreGive(mutex_);
  return value;
}

String PacketLog::sdStatusText() const {
  if (!mutex_) return "SD log unavailable";
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const String result(sdStatus_);
  xSemaphoreGive(mutex_);
  return result;
}

void PacketLog::sdTaskEntry(void* parameter) {
  static_cast<PacketLog*>(parameter)->sdTaskLoop();
}

void PacketLog::sdTaskLoop() {
  PacketLogEntry pending{};
  bool hasPending = false;
  uint32_t nextMountAttempt = 0;
  while (true) {
    if (!hasPending) {
      hasPending = xQueueReceive(sdQueue_, &pending, pdMS_TO_TICKS(1000)) == pdPASS;
    }
    const uint32_t now = millis();
    if (!sdMounted_ && static_cast<int32_t>(now - nextMountAttempt) >= 0) {
      if (!mountSd()) nextMountAttempt = now + 30000;
    }
    if (!sdMounted_) continue;

    if (hasPending) {
      if (!appendToSd(pending)) {
        sdMounted_ = false;
        nextMountAttempt = now + 1000;
        xSemaphoreTake(mutex_, portMAX_DELAY);
        snprintf(sdStatus_, sizeof(sdStatus_), "SD write failed; retrying");
        xSemaphoreGive(mutex_);
        continue;
      }
      hasPending = false;
    }
    // config.yaml is written only on an explicit Save SD, never automatically.
    // The previous auto-backup ran on boot (backedUpRevision_ 0 != initial
    // revision 1) and clobbered a user-placed config.yaml with the empty NVS
    // config before Load SD could read it -- and rewrote it on every uplink.
  }
}

bool PacketLog::mountSd() {
  bool mounted = false;
  if (spiMutex_) xSemaphoreTake(spiMutex_, portMAX_DELAY);
  SD.end();
  mounted = SD.begin(Board::SD_CS, SPI, 8000000);
  if (mounted) {
    File file = SD.open("/lorawan_log.csv", FILE_APPEND);
    if (!file) {
      mounted = false;
    } else {
      if (file.size() == 0) {
        file.println("boot_ms,direction,fport,fcnt,dr,confirmed,length,payload_hex,rssi,snr,result,message");
        file.flush();
      }
      file.close();
    }
  }
  if (spiMutex_) xSemaphoreGive(spiMutex_);
  xSemaphoreTake(mutex_, portMAX_DELAY);
  sdMounted_ = mounted;
  snprintf(sdStatus_, sizeof(sdStatus_), "%s",
           mounted ? "SD log: /lorawan_log.csv" : "No SD card; retry in 30s");
  xSemaphoreGive(mutex_);
  return mounted;
}

bool PacketLog::appendToSd(const PacketLogEntry& entry) {
  bool ok = false;
  if (spiMutex_) xSemaphoreTake(spiMutex_, portMAX_DELAY);
  File file = SD.open("/lorawan_log.csv", FILE_APPEND);
  if (file) {
    const char* direction = entry.direction == LogDirection::UPLINK ? "uplink"
                            : entry.direction == LogDirection::DOWNLINK ? "downlink"
                            : entry.direction == LogDirection::SNIFF ? "sniff" : "system";
    file.print(entry.timestampMs);
    file.print(',');
    file.print(direction);
    file.print(',');
    file.print(entry.port);
    file.print(',');
    file.print(entry.frameCounter);
    file.print(',');
    file.print(entry.dataRate);
    file.print(',');
    file.print(entry.confirmed ? 1 : 0);
    file.print(',');
    file.print(entry.length);
    file.print(',');
    for (uint8_t i = 0; i < entry.length; ++i) {
      if (entry.payload[i] < 0x10) file.print('0');
      file.print(entry.payload[i], HEX);
    }
    file.print(',');
    if (!isnan(entry.rssi)) file.print(entry.rssi, 1);
    file.print(',');
    if (!isnan(entry.snr)) file.print(entry.snr, 1);
    file.print(',');
    file.print(entry.result);
    file.print(",\"");
    for (const char* p = entry.message; *p; ++p) {
      if (*p == '"') file.print('"');
      if (*p == '\r' || *p == '\n') file.print(' ');
      else file.print(*p);
    }
    file.println('"');
    file.flush();
    ok = file.getWriteError() == 0;
    file.close();
  }
  if (spiMutex_) xSemaphoreGive(spiMutex_);
  if (ok) {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    snprintf(sdStatus_, sizeof(sdStatus_), "%s",
             backedUpRevision_ ? "SD: log + config.yaml" : "SD log: /lorawan_log.csv");
    xSemaphoreGive(mutex_);
  }
  return ok;
}

bool PacketLog::writeConfigYaml(const char* path) {
  if (!store_ || !path || !path[0]) return false;
  const String finalPath(path);
  const String tempPath = finalPath + ".tmp";
  const String bakPath = finalPath + ".bak";
  xSemaphoreTake(configFileMutex_, portMAX_DELAY);
  const AppConfig app = store_->loadConfig();
  const WifiSettings wifi = store_->loadWifiSettings();
  const TrackerSettings tracker = store_->loadTrackerSettings();
  const DisplaySettings display = store_->loadDisplaySettings();
  const TxBoardSettings board = store_->loadTxBoardSettings();

  bool ok = false;
  if (spiMutex_) xSemaphoreTake(spiMutex_, portMAX_DELAY);
  if (SD.exists(tempPath)) SD.remove(tempPath);
  File file = SD.open(tempPath, FILE_WRITE);
  if (file) {
    file.println("version: 1");
    file.print("active_lorawan_profile: ");
    file.println(app.profileIndex());
    file.println("lorawan_profiles:");
    for (size_t i = 0; i < LORAWAN_PROFILE_COUNT; ++i) {
      const LoRaWanProfile& profile = app.profiles[i];
      file.print("  - name: "); yamlString(file, profile.name); file.println();
      file.print("    dev_eui: "); yamlString(file, profile.devEui); file.println();
      file.print("    join_eui: "); yamlString(file, profile.joinEui); file.println();
      file.print("    app_key: "); yamlString(file, profile.appKey); file.println();
      file.print("    class: "); file.println(profile.targetClass == TargetClass::C ? "C" : "A");
      file.print("    adr: "); file.println(profile.adr ? "true" : "false");
    }
    file.println("tx_defaults:");
    file.print("  fport: "); file.println(app.port);
    file.print("  confirmed: "); file.println(app.confirmed ? "true" : "false");
    file.print("  format: "); file.println(app.payloadMode == PayloadMode::Hex ? "hex" : "ascii");
    file.println("wifi:");
    file.print("  mode: ");
    file.println(wifi.mode == WifiMode::ACCESS_POINT ? "access_point"
                 : wifi.mode == WifiMode::STATION ? "station" : "off");
    file.print("  selected_profile: "); file.println(wifi.selectedProfile);
    file.print("  ap_ssid: "); yamlString(file, wifi.apSsid); file.println();
    file.print("  ap_password: "); yamlString(file, wifi.apPassword); file.println();
    file.print("  web_password: "); yamlString(file, wifi.webPassword); file.println();
    file.println("  profiles:");
    for (const auto& profile : wifi.profiles) {
      file.print("    - ssid: "); yamlString(file, profile.ssid); file.println();
      file.print("      password: "); yamlString(file, profile.password); file.println();
    }
    file.println("tracker:");
    file.print("  enabled: "); file.println(tracker.enabled ? "true" : "false");
    file.print("  interval_minutes: "); file.println(tracker.intervalMinutes);
    file.print("  fport: "); file.println(tracker.port);
    file.println("display:");
    file.print("  dark_mode: "); file.println(display.darkMode ? "true" : "false");
    file.print("  energy_saving: "); file.println(display.energySaving ? "true" : "false");
    file.print("  brightness: "); file.println(display.brightness);
    file.print("  screen_off_seconds: "); file.println(display.screenOffSeconds);
    file.println("tx_board:");
    for (const auto& button : board.buttons) {
      if (!button.used) continue;
      char color[8];
      snprintf(color, sizeof(color), "#%06lX",
               static_cast<unsigned long>(button.color & 0xFFFFFF));
      file.print("  - name: "); yamlString(file, button.name); file.println();
      file.print("    color: "); yamlString(file, color); file.println();
      file.print("    fport: "); file.println(button.port);
      file.print("    format: "); file.println(button.mode == PayloadMode::Hex ? "hex" : "ascii");
      file.print("    confirmed: "); file.println(button.confirmed ? "true" : "false");
      file.print("    value: "); yamlString(file, button.value); file.println();
    }
    file.flush();
    ok = file.getWriteError() == 0;
    file.close();
  }
  if (ok) {
    if (SD.exists(bakPath)) SD.remove(bakPath);
    const bool hadConfig = SD.exists(finalPath);
    if (hadConfig && !SD.rename(finalPath, bakPath)) ok = false;
    if (ok && !SD.rename(tempPath, finalPath)) {
      ok = false;
      if (hadConfig) SD.rename(bakPath, finalPath);
    }
    if (ok && SD.exists(bakPath)) SD.remove(bakPath);
  }
  if (spiMutex_) xSemaphoreGive(spiMutex_);

  xSemaphoreTake(mutex_, portMAX_DELAY);
  snprintf(sdStatus_, sizeof(sdStatus_), ok ? "SD: saved %s" : "SD config write failed",
           finalPath.c_str());
  xSemaphoreGive(mutex_);
  xSemaphoreGive(configFileMutex_);
  return ok;
}

bool PacketLog::saveConfigToSd(const char* path) {
  if (!path || !path[0]) return false;
  if (!sdMounted_ && !mountSd()) return false;
  if (spiMutex_) xSemaphoreTake(spiMutex_, portMAX_DELAY);
  if (!SD.exists(CONFIG_DIR)) SD.mkdir(CONFIG_DIR);
  if (spiMutex_) xSemaphoreGive(spiMutex_);
  const bool ok = writeConfigYaml(path);
  if (ok && store_) backedUpRevision_ = store_->configurationRevision();
  return ok;
}

size_t PacketLog::listConfigFiles(String* names, size_t maxNames) {
  if (!names || !maxNames) return 0;
  if (!sdMounted_ && !mountSd()) return 0;
  size_t count = 0;
  if (spiMutex_) xSemaphoreTake(spiMutex_, portMAX_DELAY);
  File dir = SD.open(CONFIG_DIR);
  if (dir && dir.isDirectory()) {
    for (File entry = dir.openNextFile(); entry && count < maxNames;
         entry = dir.openNextFile()) {
      if (!entry.isDirectory()) {
        String name = entry.name();
        const int slash = name.lastIndexOf('/');
        if (slash >= 0) name = name.substring(slash + 1);
        String lower = name;
        lower.toLowerCase();
        if (lower.endsWith(".yaml") || lower.endsWith(".yml")) names[count++] = name;
      }
      entry.close();
    }
  }
  if (dir) dir.close();
  if (spiMutex_) xSemaphoreGive(spiMutex_);
  return count;
}

PacketLog::ConfigLoad PacketLog::loadConfigFromSd(const char* path) {
  if (!store_ || !path || !path[0]) return ConfigLoad::NoCard;
  if (!sdMounted_ && !mountSd()) return ConfigLoad::NoCard;
  xSemaphoreTake(configFileMutex_, portMAX_DELAY);

  AppConfig app = store_->loadConfig();
  WifiSettings wifi = store_->loadWifiSettings();
  TrackerSettings tracker = store_->loadTrackerSettings();
  DisplaySettings display = store_->loadDisplaySettings();
  TxBoardSettings board{};
  bool valid = true;
  bool sawVersion = false;
  enum class Section {
    ROOT, LORA, TX_DEFAULTS, WIFI, WIFI_PROFILES, TRACKER, DISPLAY_SETTINGS, TX_BOARD
  };
  Section section = Section::ROOT;
  int loraIndex = -1;
  int wifiIndex = -1;
  int boardIndex = -1;

  if (spiMutex_) xSemaphoreTake(spiMutex_, portMAX_DELAY);
  File file = SD.open(path, FILE_READ);
  const bool fileOpened = static_cast<bool>(file);
  if (!file) valid = false;
  while (valid && file && file.available()) {
    String line = file.readStringUntil('\n');
    line.replace("\r", "");
    if (!line.length() || line[0] == '#') continue;
#if CONFIG_DEBUG_LOG
    Serial.printf("Y len=%u [%s]\n", static_cast<unsigned>(line.length()), line.c_str());
#endif
    if (line == "lorawan_profiles:") { section = Section::LORA; loraIndex = -1; continue; }
    if (line == "tx_defaults:") { section = Section::TX_DEFAULTS; continue; }
    if (line == "wifi:") { section = Section::WIFI; continue; }
    if (line == "tracker:") { section = Section::TRACKER; continue; }
    if (line == "display:") { section = Section::DISPLAY_SETTINGS; continue; }
    if (line == "tx_board:") { section = Section::TX_BOARD; boardIndex = -1; continue; }
    if (section == Section::WIFI && line == "  profiles:") {
      section = Section::WIFI_PROFILES;
      wifiIndex = -1;
      continue;
    }

    const String value = yamlValue(line);
    if (line.startsWith("version:")) {
      sawVersion = value.toInt() == 1;
      valid = sawVersion;
    } else if (line.startsWith("active_lorawan_profile:")) {
      const int selected = value.toInt();
      valid = selected >= 0 && selected < static_cast<int>(LORAWAN_PROFILE_COUNT);
      if (valid) app.selectedProfile = selected;
    } else if (section == Section::LORA) {
      if (line.startsWith("  - name:")) {
        ++loraIndex;
        valid = loraIndex < static_cast<int>(LORAWAN_PROFILE_COUNT) && value.length() <= 16;
        if (valid) strlcpy(app.profiles[loraIndex].name, value.c_str(),
                           sizeof(app.profiles[loraIndex].name));
      } else if (loraIndex >= 0 && line.startsWith("    dev_eui:")) {
        valid = value.length() == 16;
        if (valid) strlcpy(app.profiles[loraIndex].devEui, value.c_str(),
                           sizeof(app.profiles[loraIndex].devEui));
      } else if (loraIndex >= 0 && line.startsWith("    join_eui:")) {
        valid = value.length() == 16;
        if (valid) strlcpy(app.profiles[loraIndex].joinEui, value.c_str(),
                           sizeof(app.profiles[loraIndex].joinEui));
      } else if (loraIndex >= 0 && line.startsWith("    app_key:")) {
        valid = value.length() == 32;
        if (valid) strlcpy(app.profiles[loraIndex].appKey, value.c_str(),
                           sizeof(app.profiles[loraIndex].appKey));
      } else if (loraIndex >= 0 && line.startsWith("    class:")) {
        valid = value == "A" || value == "C";
        if (valid) app.profiles[loraIndex].targetClass =
            value == "C" ? TargetClass::C : TargetClass::A;
      } else if (loraIndex >= 0 && line.startsWith("    adr:")) {
        app.profiles[loraIndex].adr = yamlBool(value);
      }
    } else if (section == Section::TX_DEFAULTS) {
      if (line.startsWith("  fport:")) {
        const int port = value.toInt(); valid = port >= 1 && port <= 223;
        if (valid) app.port = port;
      } else if (line.startsWith("  confirmed:")) app.confirmed = yamlBool(value);
      else if (line.startsWith("  format:")) {
        valid = value == "ascii" || value == "hex";
        if (valid) app.payloadMode = value == "hex" ? PayloadMode::Hex : PayloadMode::ASCII;
      }
    } else if (section == Section::WIFI) {
      if (line.startsWith("  mode:")) {
        valid = value == "off" || value == "access_point" || value == "station";
        if (valid) wifi.mode = value == "station" ? WifiMode::STATION
            : value == "access_point" ? WifiMode::ACCESS_POINT : WifiMode::OFF;
      } else if (line.startsWith("  selected_profile:")) {
        const int selected = value.toInt(); valid = selected >= 0 && selected < 4;
        if (valid) wifi.selectedProfile = selected;
      } else if (line.startsWith("  ap_ssid:")) {
        valid = value.length() <= 32;
        if (valid) strlcpy(wifi.apSsid, value.c_str(), sizeof(wifi.apSsid));
      } else if (line.startsWith("  ap_password:")) {
        valid = value.length() <= 64;
        if (valid) strlcpy(wifi.apPassword, value.c_str(), sizeof(wifi.apPassword));
      } else if (line.startsWith("  web_password:")) {
        valid = value.length() >= 8 && value.length() <= 32;
        if (valid) strlcpy(wifi.webPassword, value.c_str(), sizeof(wifi.webPassword));
      }
    } else if (section == Section::WIFI_PROFILES) {
      if (line.startsWith("    - ssid:")) {
        ++wifiIndex; valid = wifiIndex < static_cast<int>(WIFI_PROFILE_COUNT) && value.length() <= 32;
        if (valid) strlcpy(wifi.profiles[wifiIndex].ssid, value.c_str(),
                           sizeof(wifi.profiles[wifiIndex].ssid));
      } else if (wifiIndex >= 0 && line.startsWith("      password:")) {
        valid = value.length() <= 64;
        if (valid) strlcpy(wifi.profiles[wifiIndex].password, value.c_str(),
                           sizeof(wifi.profiles[wifiIndex].password));
      }
    } else if (section == Section::TRACKER) {
      if (line.startsWith("  enabled:")) tracker.enabled = yamlBool(value);
      else if (line.startsWith("  interval_minutes:")) tracker.intervalMinutes = value.toInt();
      else if (line.startsWith("  fport:")) tracker.port = value.toInt();
    } else if (section == Section::DISPLAY_SETTINGS) {
      if (line.startsWith("  dark_mode:")) display.darkMode = yamlBool(value);
      else if (line.startsWith("  energy_saving:")) display.energySaving = yamlBool(value);
      else if (line.startsWith("  brightness:")) display.brightness = value.toInt();
      else if (line.startsWith("  screen_off_seconds:")) display.screenOffSeconds = value.toInt();
    } else if (section == Section::TX_BOARD) {
      if (line.startsWith("  - name:")) {
        ++boardIndex;
        valid = boardIndex < static_cast<int>(TX_BOARD_BUTTON_COUNT) &&
                value.length() > 0 && value.length() <= 16;
        if (valid) {
          board.buttons[boardIndex].used = true;
          strlcpy(board.buttons[boardIndex].name, value.c_str(),
                  sizeof(board.buttons[boardIndex].name));
        }
      } else if (boardIndex >= 0 && line.startsWith("    color:")) {
        valid = value.length() == 7 && value[0] == '#';
        if (valid) board.buttons[boardIndex].color = strtoul(value.substring(1).c_str(), nullptr, 16);
      } else if (boardIndex >= 0 && line.startsWith("    fport:")) {
        const int port = value.toInt(); valid = port >= 1 && port <= 223;
        if (valid) board.buttons[boardIndex].port = port;
      } else if (boardIndex >= 0 && line.startsWith("    format:")) {
        valid = value == "ascii" || value == "hex";
        if (valid) board.buttons[boardIndex].mode =
            value == "hex" ? PayloadMode::Hex : PayloadMode::ASCII;
      } else if (boardIndex >= 0 && line.startsWith("    confirmed:")) {
        board.buttons[boardIndex].confirmed = yamlBool(value);
      } else if (boardIndex >= 0 && line.startsWith("    value:")) {
        valid = value.length() <= 64;
        if (valid) strlcpy(board.buttons[boardIndex].value, value.c_str(),
                           sizeof(board.buttons[boardIndex].value));
      }
    }
  }
  if (file) file.close();
  if (spiMutex_) xSemaphoreGive(spiMutex_);

  valid = valid && sawVersion && loraIndex + 1 == static_cast<int>(LORAWAN_PROFILE_COUNT);
  for (const auto& profile : app.profiles) {
    valid = valid && validHexText(profile.devEui, 16) &&
            validHexText(profile.joinEui, 16) && validHexText(profile.appKey, 32);
  }
  valid = valid && tracker.intervalMinutes >= 5 && tracker.intervalMinutes <= 1440 &&
          tracker.port >= 1 && tracker.port <= 223 &&
          display.brightness >= 1 && display.brightness <= 16 &&
          display.screenOffSeconds >= 30 && display.screenOffSeconds <= 300;

#if CONFIG_DEBUG_LOG
  Serial.printf("SD load parse: fileOpened=%d valid=%d profiles=%d p0='%s'/%s p1='%s'/%s\n",
                fileOpened, valid, loraIndex + 1, app.profiles[0].name, app.profiles[0].devEui,
                app.profiles[1].name, app.profiles[1].devEui);
#endif
  if (valid) {
    const bool okConfig = store_->saveConfig(app);
    const bool okWifi = store_->saveWifiSettings(wifi);
    const bool okTracker = store_->saveTrackerSettings(tracker);
    const bool okDisplay = store_->saveDisplaySettings(display);
    const bool okBoard = store_->saveTxBoardSettings(board);
    valid = okConfig && okWifi && okTracker && okDisplay && okBoard;
#if CONFIG_DEBUG_LOG
    Serial.printf("SD load save: config=%d wifi=%d tracker=%d display=%d board=%d\n",
                  okConfig, okWifi, okTracker, okDisplay, okBoard);
#endif
  }
  xSemaphoreGive(configFileMutex_);
  if (valid) {
    backedUpRevision_ = store_->configurationRevision();
    return ConfigLoad::Ok;
  }
  return fileOpened ? ConfigLoad::Invalid : ConfigLoad::NoFile;
}
