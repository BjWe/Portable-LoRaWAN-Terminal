#pragma once

#include <RadioLib.h>

#include "ConfigStore.h"
#include "Models.h"
#include "PacketLog.h"

class LoRaWanService {
 public:
  LoRaWanService(ConfigStore& store, PacketLog& log, SemaphoreHandle_t spiMutex);
  bool begin();
  bool requestJoin(const AppConfig& config);
  bool requestDisconnect();
  bool requestClass(TargetClass targetClass);
  bool requestSend(const uint8_t* payload, uint8_t length, uint8_t port, bool confirmed,
                   bool notify = false);
  bool requestPromiscuous(bool enabled, uint8_t channel, uint8_t dataRate);
  RadioStatus status() const;
  // Hands out the result of the last uplink that was sent with notify set, once.
  // Returns false when nothing new finished since the previous call.
  bool consumeTxOutcome(TxOutcome& outcome);
  static const char* resultName(int16_t state);

 private:
  static void taskEntry(void* parameter);
  void taskLoop();
  void initializeRadio();
  void processCommand(const RadioCommand& command);
  void join(const LoRaWanProfile& profile, uint8_t profileIndex);
  void disconnect();
  void setClass(TargetClass targetClass);
  void send(const RadioCommand& command);
  void pollClassC();
  void startPromiscuous(uint8_t channel, uint8_t dataRate);
  void stopPromiscuous();
  void pollPromiscuous();
  void persistProtocolState();
  void updateStatusFromNode();
  void setMessage(int16_t result, const char* format, ...);
  void addSystemLog(int16_t result, const char* message);
  void publishTxOutcome(const TxOutcome& outcome);
  static bool parseHex(const char* text, uint8_t* output, size_t bytes);
  static uint64_t parseEui(const char* text);

  ConfigStore& store_;
  PacketLog& log_;
  SemaphoreHandle_t spiMutex_ = nullptr;
  SemaphoreHandle_t statusMutex_ = nullptr;
  QueueHandle_t commandQueue_ = nullptr;
  TaskHandle_t taskHandle_ = nullptr;
  RadioStatus status_{};
  TxOutcome txOutcome_{};
  bool txOutcomePending_ = false;
  uint8_t activeProfile_ = 0;  // Profile whose nonces/session are currently loaded.
  bool promiscuous_ = false;
  bool resumeAfterPromiscuous_ = false;

  SX1262 radio_;
  LoRaWANNode node_;
};
