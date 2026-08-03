#include "LoRaWanService.h"

#include <SPI.h>
#include <cstdarg>
#include <cstring>

#include "BoardConfig.h"

LoRaWanService::LoRaWanService(ConfigStore& store, PacketLog& log, SemaphoreHandle_t spiMutex)
    : store_(store),
      log_(log),
      spiMutex_(spiMutex),
      radio_(new Module(Board::LORA_CS, Board::LORA_DIO1, Board::LORA_RST, Board::LORA_BUSY)),
      node_(&radio_, &EU868, 0) {}

bool LoRaWanService::begin() {
  statusMutex_ = xSemaphoreCreateMutex();
  commandQueue_ = xQueueCreate(5, sizeof(RadioCommand));
  if (!statusMutex_ || !commandQueue_) return false;
  return xTaskCreatePinnedToCore(taskEntry, "lorawan", 12288, this, 2, &taskHandle_, 0) == pdPASS;
}

bool LoRaWanService::requestJoin(const AppConfig& config) {
  if (status().promiscuous) return false;
  RadioCommand command{};
  command.type = RadioCommandType::JOIN;
  command.profile = config.active();
  command.profileIndex = config.profileIndex();
  return xQueueSend(commandQueue_, &command, 0) == pdPASS;
}

bool LoRaWanService::requestDisconnect() {
  if (status().promiscuous) return requestPromiscuous(false, 0, 5);
  RadioCommand command{};
  command.type = RadioCommandType::DISCONNECT;
  return xQueueSend(commandQueue_, &command, 0) == pdPASS;
}

bool LoRaWanService::requestClass(TargetClass targetClass) {
  if (status().promiscuous) return false;
  RadioCommand command{};
  command.type = RadioCommandType::SET_CLASS;
  command.targetClass = targetClass;
  return xQueueSend(commandQueue_, &command, 0) == pdPASS;
}

bool LoRaWanService::requestSend(const uint8_t* payload, uint8_t length, uint8_t port,
                                 bool confirmed, bool notify) {
  if (status().promiscuous) return false;
  if ((!payload && length) || port == 0 || port > 223) return false;
  RadioCommand command{};
  command.type = RadioCommandType::SEND;
  command.port = port;
  command.confirmed = confirmed;
  command.notify = notify;
  command.length = length;
  if (length) memcpy(command.payload, payload, length);
  return xQueueSend(commandQueue_, &command, 0) == pdPASS;
}

bool LoRaWanService::requestPromiscuous(bool enabled, uint8_t channel, uint8_t dataRate) {
  if (channel > 7 || dataRate > 5) return false;
  RadioCommand command{};
  command.type = enabled ? RadioCommandType::START_PROMISCUOUS
                         : RadioCommandType::STOP_PROMISCUOUS;
  command.sniffChannel = channel;
  command.sniffDataRate = dataRate;
  return xQueueSend(commandQueue_, &command, 0) == pdPASS;
}

bool LoRaWanService::consumeTxOutcome(TxOutcome& outcome) {
  if (!statusMutex_) return false;
  xSemaphoreTake(statusMutex_, portMAX_DELAY);
  const bool pending = txOutcomePending_;
  if (pending) outcome = txOutcome_;
  txOutcomePending_ = false;
  xSemaphoreGive(statusMutex_);
  return pending;
}

RadioStatus LoRaWanService::status() const {
  RadioStatus copy{};
  if (!statusMutex_) return copy;
  xSemaphoreTake(statusMutex_, portMAX_DELAY);
  copy = status_;
  xSemaphoreGive(statusMutex_);
  return copy;
}

void LoRaWanService::taskEntry(void* parameter) {
  static_cast<LoRaWanService*>(parameter)->taskLoop();
}

void LoRaWanService::taskLoop() {
  initializeRadio();
  while (true) {
    RadioCommand command{};
    if (xQueueReceive(commandQueue_, &command, pdMS_TO_TICKS(12)) == pdPASS) {
      processCommand(command);
    }
    if (promiscuous_) pollPromiscuous();
    else pollClassC();
  }
}

void LoRaWanService::initializeRadio() {
  if (spiMutex_) xSemaphoreTake(spiMutex_, portMAX_DELAY);
  ConfigLoRa_t config;
  config.frequency = 868.0f;
  const int16_t state = radio_.begin(config);
  if (spiMutex_) xSemaphoreGive(spiMutex_);

  xSemaphoreTake(statusMutex_, portMAX_DELAY);
  status_.radioReady = state == RADIOLIB_ERR_NONE;
  status_.lastResult = state;
  snprintf(status_.message, sizeof(status_.message), "%s",
           state == RADIOLIB_ERR_NONE ? "SX1262 ready / EU868" : "SX1262 not detected");
  xSemaphoreGive(statusMutex_);
  addSystemLog(state, status_.message);
}

void LoRaWanService::processCommand(const RadioCommand& command) {
  switch (command.type) {
    case RadioCommandType::JOIN:
      join(command.profile, command.profileIndex);
      break;
    case RadioCommandType::DISCONNECT:
      disconnect();
      break;
    case RadioCommandType::SET_CLASS:
      setClass(command.targetClass);
      break;
    case RadioCommandType::SEND:
      send(command);
      break;
    case RadioCommandType::START_PROMISCUOUS:
      startPromiscuous(command.sniffChannel, command.sniffDataRate);
      break;
    case RadioCommandType::STOP_PROMISCUOUS:
      stopPromiscuous();
      break;
  }
}

void LoRaWanService::join(const LoRaWanProfile& profile, uint8_t profileIndex) {
  if (!status().radioReady) {
    setMessage(RADIOLIB_ERR_CHIP_NOT_FOUND, "Cannot join: SX1262 unavailable");
    return;
  }

  activeProfile_ = profileIndex < LORAWAN_PROFILE_COUNT ? profileIndex : 0;

  uint8_t appKey[16];
  if (!parseHex(profile.appKey, appKey, sizeof(appKey))) {
    setMessage(RADIOLIB_ERR_UNKNOWN, "Invalid AppKey");
    return;
  }

  xSemaphoreTake(statusMutex_, portMAX_DELAY);
  status_.joining = true;
  status_.joined = false;
  snprintf(status_.message, sizeof(status_.message), "Joining EU868...");
  xSemaphoreGive(statusMutex_);
  addSystemLog(0, "OTAA join started");

  if (spiMutex_) xSemaphoreTake(spiMutex_, portMAX_DELAY);
  int16_t state = node_.beginOTAA(parseEui(profile.joinEui), parseEui(profile.devEui), nullptr,
                                  appKey);  // LoRaWAN 1.0.x: AppKey is the root key.

  uint8_t nonces[RADIOLIB_LORAWAN_NONCES_BUF_SIZE];
  if (state == RADIOLIB_ERR_NONE && store_.loadNonces(activeProfile_, nonces, sizeof(nonces))) {
    const int16_t restored = node_.setBufferNonces(nonces);
    if (restored != RADIOLIB_ERR_NONE) store_.clearSession(activeProfile_);
  }
  uint8_t session[RADIOLIB_LORAWAN_SESSION_BUF_SIZE];
  if (state == RADIOLIB_ERR_NONE && store_.loadSession(activeProfile_, session, sizeof(session))) {
    const int16_t restored = node_.setBufferSession(session);
    if (restored != RADIOLIB_ERR_NONE) store_.clearSession(activeProfile_);
  }

  node_.setADR(profile.adr);
  if (state == RADIOLIB_ERR_NONE) state = node_.activateOTAA();
  persistProtocolState();  // Also persist a consumed DevNonce after a failed join.

  if (node_.isActivated()) {
    const int16_t classState = node_.setClass(profile.targetClass == TargetClass::C
                                                  ? RADIOLIB_LORAWAN_CLASS_C
                                                  : RADIOLIB_LORAWAN_CLASS_A);
    if (classState != RADIOLIB_ERR_NONE) state = classState;
  }
  if (spiMutex_) xSemaphoreGive(spiMutex_);

  xSemaphoreTake(statusMutex_, portMAX_DELAY);
  status_.joining = false;
  status_.joined = node_.isActivated();
  status_.adr = profile.adr;
  status_.activeClass = node_.isActivated() && node_.getClass() == RADIOLIB_LORAWAN_CLASS_C
                            ? TargetClass::C
                            : TargetClass::A;
  status_.lastResult = state;
  if (status_.joined) {
    status_.devAddr = node_.getDevAddr();
    snprintf(status_.message, sizeof(status_.message), "%s, Class %c",
             state == RADIOLIB_LORAWAN_SESSION_RESTORED ? "Session restored" : "OTAA joined",
             status_.activeClass == TargetClass::C ? 'C' : 'A');
  } else {
    snprintf(status_.message, sizeof(status_.message), "Join failed: %s (%d)", resultName(state), state);
  }
  xSemaphoreGive(statusMutex_);
  addSystemLog(state, status_.message);
}

void LoRaWanService::disconnect() {
  if (spiMutex_) xSemaphoreTake(spiMutex_, portMAX_DELAY);
  if (node_.isActivated()) node_.setClass(RADIOLIB_LORAWAN_CLASS_A);
  node_.clearSession();  // Drop the live session; the stored copy is kept for resume.
  radio_.standby();
  if (spiMutex_) xSemaphoreGive(spiMutex_);
  // The stored per-profile session and nonces are deliberately retained so a
  // later join to this profile can resume instead of forcing a fresh OTAA.
  // Changing a profile's keys clears its session explicitly (see ConfigStore).

  xSemaphoreTake(statusMutex_, portMAX_DELAY);
  const bool radioReady = status_.radioReady;
  status_ = RadioStatus{};
  status_.radioReady = radioReady;
  snprintf(status_.message, sizeof(status_.message), "Disconnected; session retained for resume");
  xSemaphoreGive(statusMutex_);
  addSystemLog(0, "Disconnected; session and nonces retained for resume");
}

void LoRaWanService::setClass(TargetClass targetClass) {
  if (!node_.isActivated()) {
    setMessage(RADIOLIB_ERR_NETWORK_NOT_JOINED, "Join before changing class");
    return;
  }
  if (spiMutex_) xSemaphoreTake(spiMutex_, portMAX_DELAY);
  const int16_t state = node_.setClass(targetClass == TargetClass::C
                                           ? RADIOLIB_LORAWAN_CLASS_C
                                           : RADIOLIB_LORAWAN_CLASS_A);
  persistProtocolState();
  if (spiMutex_) xSemaphoreGive(spiMutex_);

  xSemaphoreTake(statusMutex_, portMAX_DELAY);
  status_.lastResult = state;
  if (state == RADIOLIB_ERR_NONE) status_.activeClass = targetClass;
  snprintf(status_.message, sizeof(status_.message), "Class %c: %s",
           targetClass == TargetClass::C ? 'C' : 'A', resultName(state));
  xSemaphoreGive(statusMutex_);
  addSystemLog(state, status_.message);
}

void LoRaWanService::send(const RadioCommand& command) {
  if (!node_.isActivated()) {
    setMessage(RADIOLIB_ERR_NETWORK_NOT_JOINED, "Send rejected: not joined");
    if (command.notify) {
      TxOutcome rejected{};
      rejected.confirmed = command.confirmed;
      rejected.port = command.port;
      rejected.result = RADIOLIB_ERR_NETWORK_NOT_JOINED;
      publishTxOutcome(rejected);
    }
    return;
  }

  xSemaphoreTake(statusMutex_, portMAX_DELAY);
  snprintf(status_.message, sizeof(status_.message), "Sending %u bytes on port %u...",
           command.length, command.port);
  xSemaphoreGive(statusMutex_);

  uint8_t downlink[255]{};
  size_t downlinkLength = sizeof(downlink);
  LoRaWANEvent_t uplinkEvent{};
  LoRaWANEvent_t downlinkEvent{};

  if (spiMutex_) xSemaphoreTake(spiMutex_, portMAX_DELAY);
  const int16_t state = node_.sendReceive(command.payload, command.length, command.port,
                                          downlink, &downlinkLength, command.confirmed,
                                          &uplinkEvent, &downlinkEvent);
  const float rssi = state > 0 ? radio_.getRSSI() : NAN;
  const float snr = state > 0 ? radio_.getSNR() : NAN;
  persistProtocolState();
  if (spiMutex_) xSemaphoreGive(spiMutex_);

  PacketLogEntry up{};
  up.timestampMs = millis();
  up.direction = LogDirection::UPLINK;
  up.port = command.port;
  up.confirmed = command.confirmed;
  up.frameCounter = uplinkEvent.fCnt;
  up.dataRate = uplinkEvent.datarate;
  up.result = state < 0 ? state : 0;
  up.length = command.length;
  memcpy(up.payload, command.payload, command.length);
  snprintf(up.message, sizeof(up.message), "%s", state < 0 ? resultName(state) : "sent");
  log_.add(up);

  if (state > 0) {
    PacketLogEntry down{};
    down.timestampMs = millis();
    down.direction = LogDirection::DOWNLINK;
    down.port = downlinkEvent.fPort;
    down.confirmed = downlinkEvent.confirmed;
    down.frameCounter = downlinkEvent.fCnt;
    down.dataRate = downlinkEvent.datarate;
    down.rssi = rssi;
    down.snr = snr;
    down.length = min(downlinkLength, sizeof(down.payload));
    memcpy(down.payload, downlink, down.length);
    snprintf(down.message, sizeof(down.message), "Rx window %d", state);
    log_.add(down);
  }

  xSemaphoreTake(statusMutex_, portMAX_DELAY);
  status_.lastResult = state < 0 ? state : RADIOLIB_ERR_NONE;
  status_.fCntUp = node_.getFCntUp();
  status_.fCntDown = max(node_.getAFCntDown(), node_.getNFCntDown());
  status_.dataRate = uplinkEvent.datarate;
  if (state > 0) {
    status_.rssi = rssi;
    status_.snr = snr;
    snprintf(status_.message, sizeof(status_.message), "Uplink sent; downlink on port %u", downlinkEvent.fPort);
  } else if (state == 0) {
    snprintf(status_.message, sizeof(status_.message), "Uplink sent; no Class-A downlink");
  } else {
    snprintf(status_.message, sizeof(status_.message), "Send failed: %s (%d)", resultName(state), state);
  }
  xSemaphoreGive(statusMutex_);

  if (command.notify) {
    TxOutcome outcome{};
    outcome.confirmed = command.confirmed;
    // sendReceive() returns the Rx window a downlink was received in (1 or 2),
    // 0 when both windows stayed empty. The ACK bit only appears on a downlink,
    // so a confirmed uplink without one was not acknowledged.
    outcome.rxWindow = state > 0 ? static_cast<uint8_t>(state) : 0;
    outcome.acknowledged = state > 0 && downlinkEvent.confirming;
    outcome.port = command.port;
    outcome.dataRate = uplinkEvent.datarate;
    outcome.rssi = rssi;
    outcome.snr = snr;
    outcome.result = state < 0 ? state : RADIOLIB_ERR_NONE;
    publishTxOutcome(outcome);
  }
}

void LoRaWanService::publishTxOutcome(const TxOutcome& outcome) {
  xSemaphoreTake(statusMutex_, portMAX_DELAY);
  txOutcome_ = outcome;
  txOutcomePending_ = true;
  xSemaphoreGive(statusMutex_);
}

void LoRaWanService::startPromiscuous(uint8_t channel, uint8_t dataRate) {
  static const float frequencies[] = {
      868.1f, 868.3f, 868.5f, 867.1f, 867.3f, 867.5f, 867.7f, 867.9f};
  static const uint8_t spreadingFactors[] = {12, 11, 10, 9, 8, 7};
  if (channel >= sizeof(frequencies) / sizeof(frequencies[0]) ||
      dataRate >= sizeof(spreadingFactors) / sizeof(spreadingFactors[0])) {
    setMessage(RADIOLIB_ERR_INVALID_DATA_RATE, "Invalid sniffer channel or DR");
    return;
  }

  resumeAfterPromiscuous_ = node_.isActivated();
  if (resumeAfterPromiscuous_) {
    if (spiMutex_) xSemaphoreTake(spiMutex_, portMAX_DELAY);
    node_.setClass(RADIOLIB_LORAWAN_CLASS_A);
    persistProtocolState();
    if (spiMutex_) xSemaphoreGive(spiMutex_);
  }

  ConfigLoRa_t config;
  config.frequency = frequencies[channel];
  config.bandwidth = 125.0f;
  config.spreadingFactor = spreadingFactors[dataRate];
  config.codingRate = 5;
  config.syncWord = RADIOLIB_LORA_SYNC_WORD_PUBLIC;
  config.preambleLength = 8;
  if (spiMutex_) xSemaphoreTake(spiMutex_, portMAX_DELAY);
  radio_.standby();
  int16_t state = radio_.begin(config);
  if (state == RADIOLIB_ERR_NONE) state = radio_.startReceive();
  if (spiMutex_) xSemaphoreGive(spiMutex_);

  promiscuous_ = state == RADIOLIB_ERR_NONE;
  xSemaphoreTake(statusMutex_, portMAX_DELAY);
  const bool ready = status_.radioReady;
  status_ = RadioStatus{};
  status_.radioReady = ready;
  status_.promiscuous = promiscuous_;
  status_.promiscuousFrequency = frequencies[channel];
  status_.promiscuousDataRate = dataRate;
  status_.lastResult = state;
  if (promiscuous_) {
    snprintf(status_.message, sizeof(status_.message), "Sniffer %.1f MHz DR%u (SF%u)",
             frequencies[channel], dataRate, spreadingFactors[dataRate]);
  } else {
    snprintf(status_.message, sizeof(status_.message), "Sniffer start failed: %d", state);
  }
  xSemaphoreGive(statusMutex_);
  addSystemLog(state, status_.message);
}

void LoRaWanService::stopPromiscuous() {
  if (!promiscuous_) return;
  promiscuous_ = false;
  xSemaphoreTake(statusMutex_, portMAX_DELAY);
  status_.promiscuous = false;
  xSemaphoreGive(statusMutex_);
  if (spiMutex_) xSemaphoreTake(spiMutex_, portMAX_DELAY);
  radio_.standby();
  if (spiMutex_) xSemaphoreGive(spiMutex_);
  initializeRadio();
  if (resumeAfterPromiscuous_) {
    const AppConfig config = store_.loadConfig();
    join(config.active(), config.profileIndex());
  } else {
    setMessage(0, "Sniffer stopped; LoRaWAN ready");
  }
  resumeAfterPromiscuous_ = false;
}

void LoRaWanService::pollPromiscuous() {
  if (digitalRead(Board::LORA_DIO1) == LOW) return;
  uint8_t payload[255]{};
  size_t length = 0;
  int16_t state = RADIOLIB_ERR_UNKNOWN;
  float rssi = NAN;
  float snr = NAN;
  if (spiMutex_ && xSemaphoreTake(spiMutex_, pdMS_TO_TICKS(5)) != pdTRUE) return;
  length = min(radio_.getPacketLength(), sizeof(payload));
  if (length) state = radio_.readData(payload, length);
  if (state == RADIOLIB_ERR_NONE) {
    rssi = radio_.getRSSI();
    snr = radio_.getSNR();
  }
  radio_.startReceive();
  if (spiMutex_) xSemaphoreGive(spiMutex_);
  if (state != RADIOLIB_ERR_NONE || !length) return;

  PacketLogEntry entry{};
  const RadioStatus sniffStatus = status();
  entry.timestampMs = millis();
  entry.direction = LogDirection::SNIFF;
  entry.length = length;
  entry.dataRate = sniffStatus.promiscuousDataRate;
  entry.rssi = rssi;
  entry.snr = snr;
  memcpy(entry.payload, payload, length);

  static const char* messageTypes[] = {
      "Join request", "Join accept", "Unconfirmed uplink", "Unconfirmed downlink",
      "Confirmed uplink", "Confirmed downlink", "Rejoin", "Proprietary"};
  const uint8_t mtype = payload[0] >> 5;
  if (length >= 12 && mtype >= 2 && mtype <= 5) {
    const uint32_t devAddr = static_cast<uint32_t>(payload[1]) |
                             (static_cast<uint32_t>(payload[2]) << 8) |
                             (static_cast<uint32_t>(payload[3]) << 16) |
                             (static_cast<uint32_t>(payload[4]) << 24);
    entry.frameCounter = static_cast<uint16_t>(payload[6]) |
                         (static_cast<uint16_t>(payload[7]) << 8);
    const uint8_t foptsLength = payload[5] & 0x0F;
    const size_t portIndex = 8U + foptsLength;
    if (portIndex < length - 4U) entry.port = payload[portIndex];
    snprintf(entry.message, sizeof(entry.message), "%.1fMHz DR%u %s DevAddr=%08lX encrypted",
             sniffStatus.promiscuousFrequency, sniffStatus.promiscuousDataRate,
             messageTypes[mtype], static_cast<unsigned long>(devAddr));
  } else {
    snprintf(entry.message, sizeof(entry.message), "%.1fMHz DR%u %s encrypted",
             sniffStatus.promiscuousFrequency, sniffStatus.promiscuousDataRate,
             messageTypes[mtype]);
  }
  log_.add(entry);

  xSemaphoreTake(statusMutex_, portMAX_DELAY);
  status_.rssi = rssi;
  status_.snr = snr;
  snprintf(status_.message, sizeof(status_.message),
           "Sniffed %u bytes, %.0f dBm, %.1f dB", entry.length, rssi, snr);
  xSemaphoreGive(statusMutex_);
}

void LoRaWanService::pollClassC() {
  RadioStatus current = status();
  if (!current.joined || current.activeClass != TargetClass::C) return;

  uint8_t payload[255]{};
  size_t length = sizeof(payload);
  LoRaWANEvent_t event{};
  if (spiMutex_ && xSemaphoreTake(spiMutex_, pdMS_TO_TICKS(2)) != pdTRUE) return;
  const int16_t state = node_.getDownlinkClassC(payload, &length, &event);
  float rssi = NAN;
  float snr = NAN;
  if (state > 0) {
    rssi = radio_.getRSSI();
    snr = radio_.getSNR();
    persistProtocolState();
  }
  if (spiMutex_) xSemaphoreGive(spiMutex_);
  if (state <= 0) return;

  PacketLogEntry down{};
  down.timestampMs = millis();
  down.direction = LogDirection::DOWNLINK;
  down.port = event.fPort;
  down.confirmed = event.confirmed;
  down.frameCounter = event.fCnt;
  down.dataRate = event.datarate;
  down.rssi = rssi;
  down.snr = snr;
  down.length = min(length, sizeof(down.payload));
  memcpy(down.payload, payload, down.length);
  snprintf(down.message, sizeof(down.message), "Class C");
  log_.add(down);

  xSemaphoreTake(statusMutex_, portMAX_DELAY);
  status_.fCntDown = max(node_.getAFCntDown(), node_.getNFCntDown());
  status_.dataRate = event.datarate;
  status_.rssi = rssi;
  status_.snr = snr;
  status_.lastResult = RADIOLIB_ERR_NONE;
  snprintf(status_.message, sizeof(status_.message), "Class-C downlink: port %u, %u bytes",
           event.fPort, down.length);
  xSemaphoreGive(statusMutex_);
}

void LoRaWanService::persistProtocolState() {
  store_.saveNonces(activeProfile_, node_.getBufferNonces(), RADIOLIB_LORAWAN_NONCES_BUF_SIZE);
  if (node_.isActivated()) {
    store_.saveSession(activeProfile_, node_.getBufferSession(), RADIOLIB_LORAWAN_SESSION_BUF_SIZE);
  }
}

void LoRaWanService::updateStatusFromNode() {
  xSemaphoreTake(statusMutex_, portMAX_DELAY);
  status_.joined = node_.isActivated();
  status_.devAddr = node_.getDevAddr();
  status_.fCntUp = node_.getFCntUp();
  status_.fCntDown = max(node_.getAFCntDown(), node_.getNFCntDown());
  status_.activeClass = node_.getClass() == RADIOLIB_LORAWAN_CLASS_C ? TargetClass::C : TargetClass::A;
  xSemaphoreGive(statusMutex_);
}

void LoRaWanService::setMessage(int16_t result, const char* format, ...) {
  xSemaphoreTake(statusMutex_, portMAX_DELAY);
  status_.lastResult = result;
  va_list arguments;
  va_start(arguments, format);
  vsnprintf(status_.message, sizeof(status_.message), format, arguments);
  va_end(arguments);
  xSemaphoreGive(statusMutex_);
  addSystemLog(result, status_.message);
}

void LoRaWanService::addSystemLog(int16_t result, const char* message) {
  PacketLogEntry entry{};
  entry.timestampMs = millis();
  entry.direction = LogDirection::SYSTEM;
  entry.result = result;
  snprintf(entry.message, sizeof(entry.message), "%s", message ? message : "");
  log_.add(entry);
}

bool LoRaWanService::parseHex(const char* text, uint8_t* output, size_t bytes) {
  if (!text || !output || strlen(text) != bytes * 2) return false;
  for (size_t i = 0; i < bytes; ++i) {
    char pair[3] = {text[i * 2], text[i * 2 + 1], '\0'};
    char* end = nullptr;
    const unsigned long value = strtoul(pair, &end, 16);
    if (!end || *end != '\0') return false;
    output[i] = static_cast<uint8_t>(value);
  }
  return true;
}

uint64_t LoRaWanService::parseEui(const char* text) {
  return text ? strtoull(text, nullptr, 16) : 0;
}

const char* LoRaWanService::resultName(int16_t state) {
  switch (state) {
    case RADIOLIB_ERR_NONE: return "OK";
    case RADIOLIB_LORAWAN_NEW_SESSION: return "new session";
    case RADIOLIB_LORAWAN_SESSION_RESTORED: return "session restored";
    case RADIOLIB_ERR_CHIP_NOT_FOUND: return "chip not found";
    case RADIOLIB_ERR_NO_JOIN_ACCEPT: return "no join accept";
    case RADIOLIB_ERR_NETWORK_NOT_JOINED: return "not joined";
    case RADIOLIB_ERR_PACKET_TOO_LONG: return "payload too long";
    case RADIOLIB_ERR_INVALID_PORT: return "invalid port";
    case RADIOLIB_ERR_UPLINK_UNAVAILABLE: return "duty cycle wait";
    case RADIOLIB_ERR_RX_TIMEOUT: return "RX timeout";
    case RADIOLIB_ERR_MIC_MISMATCH: return "MIC mismatch";
    case RADIOLIB_ERR_DOWNLINK_MALFORMED: return "malformed downlink";
    case RADIOLIB_ERR_JOIN_NONCE_INVALID: return "JoinNonce rejected";
    default: return "RadioLib error";
  }
}
