#pragma once

#include "Models.h"
#include "ConfigStore.h"

class PacketLog {
 public:
  static constexpr size_t CAPACITY = 32;

  bool begin(ConfigStore& store, SemaphoreHandle_t spiMutex);
  void add(const PacketLogEntry& entry);
  size_t snapshot(PacketLogEntry* output, size_t maximum) const;
  String formatForDisplay(size_t maximumEntries = 18) const;
  String formatDownlinksForDisplay(size_t maximumEntries = 12) const;
  void clear();
  // Bumped on every add()/clear() so the UI can skip the (expensive) string
  // formatting entirely while nothing has changed.
  uint32_t revision() const;
  String sdStatusText() const;
  // Distinguishes the failure reasons so the UI can tell the user what to fix.
  enum class ConfigLoad { Ok, NoCard, NoFile, Invalid };
  // Config YAML files live here; the file browser lists this directory.
  static constexpr const char* CONFIG_DIR = "/configs";
  bool saveConfigToSd(const char* path);
  ConfigLoad loadConfigFromSd(const char* path);
  // Lists *.yaml/*.yml file names (without directory) in CONFIG_DIR, sorted is
  // not guaranteed. Returns the count.
  size_t listConfigFiles(String* names, size_t maxNames);

 private:
  static void sdTaskEntry(void* parameter);
  void sdTaskLoop();
  bool mountSd();
  bool appendToSd(const PacketLogEntry& entry);
  bool writeConfigYaml(const char* path);

  mutable SemaphoreHandle_t mutex_ = nullptr;
  SemaphoreHandle_t spiMutex_ = nullptr;
  SemaphoreHandle_t configFileMutex_ = nullptr;
  ConfigStore* store_ = nullptr;
  QueueHandle_t sdQueue_ = nullptr;
  TaskHandle_t sdTask_ = nullptr;
  bool sdMounted_ = false;
  uint32_t backedUpRevision_ = 0;
  char sdStatus_[64] = "SD log starting...";
  PacketLogEntry entries_[CAPACITY]{};
  size_t head_ = 0;
  size_t count_ = 0;
  uint32_t revision_ = 0;
};
