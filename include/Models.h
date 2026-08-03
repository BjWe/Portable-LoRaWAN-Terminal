#pragma once

#include <Arduino.h>
#include <math.h>

enum class TargetClass : uint8_t { A = 0, C = 2 };
enum class PayloadMode : uint8_t { ASCII = 0, Hex = 1 };
enum class LogDirection : uint8_t { SYSTEM, UPLINK, DOWNLINK, SNIFF };
enum class WifiMode : uint8_t { OFF = 0, ACCESS_POINT = 1, STATION = 2 };

constexpr size_t WIFI_PROFILE_COUNT = 4;

struct WifiProfile {
  char ssid[33] = {};
  char password[65] = {};
};

struct WifiSettings {
  WifiMode mode = WifiMode::OFF;
  uint8_t selectedProfile = 0;
  char apSsid[33] = "PortableLoRaWAN";
  char apPassword[65] = "lorawan868";
  char webPassword[33] = "lorawan868";
  WifiProfile profiles[WIFI_PROFILE_COUNT]{};
};

struct GpsStatus {
  bool enabled = true;  // False when the receiver is powered down to save energy.
  bool dataReceived = false;
  bool fixValid = false;
  bool locationValid = false;
  bool utcValid = false;
  uint32_t fixAgeMs = UINT32_MAX;
  uint32_t lastDataAgeMs = UINT32_MAX;
  double latitude = 0.0;
  double longitude = 0.0;
  float altitudeMeters = NAN;
  float speedKmph = NAN;
  uint8_t satellites = 0;
  float hdop = NAN;
  uint32_t charactersProcessed = 0;
  uint32_t passedChecksum = 0;
  uint32_t failedChecksum = 0;
  uint32_t sentencesWithFix = 0;
  // True when the most recent batch of sentences all failed their checksum,
  // i.e. the link is corrupt *right now* -- unlike the cumulative counters this
  // recovers as soon as one good batch arrives.
  bool checksumErrors = false;
  uint16_t utcYear = 0;
  uint8_t utcMonth = 0;
  uint8_t utcDay = 0;
  uint8_t utcHour = 0;
  uint8_t utcMinute = 0;
  uint8_t utcSecond = 0;
};

struct TrackerSettings {
  bool enabled = false;
  uint16_t intervalMinutes = 15;
  uint8_t port = 10;
};

struct DisplaySettings {
  bool darkMode = true;
  bool energySaving = true;
  uint8_t brightness = 12;
  uint16_t screenOffSeconds = 120;
};

constexpr size_t TX_BOARD_BUTTON_COUNT = 10;

struct TxBoardButton {
  bool used = false;
  char name[17] = {};
  uint32_t color = 0x4F7CFF;
  uint8_t port = 1;
  PayloadMode mode = PayloadMode::ASCII;
  bool confirmed = false;
  char value[65] = {};
};

struct TxBoardSettings {
  TxBoardButton buttons[TX_BOARD_BUTTON_COUNT]{};
};

constexpr size_t LORAWAN_PROFILE_COUNT = 4;

// One LoRaWAN provider/network: its own OTAA credentials plus class/ADR, so the
// same device can be tested against several networks. Join state (nonces and
// session) is stored per profile in NVS as well.
struct LoRaWanProfile {
  char name[17] = "";
  char devEui[17] = "0000000000000000";
  char joinEui[17] = "0000000000000000";
  char appKey[33] = "00000000000000000000000000000000";
  TargetClass targetClass = TargetClass::C;
  bool adr = true;
};

struct AppConfig {
  uint8_t selectedProfile = 0;
  LoRaWanProfile profiles[LORAWAN_PROFILE_COUNT]{};
  // Global uplink composition preferences, shared across profiles.
  uint8_t port = 1;
  bool confirmed = false;
  PayloadMode payloadMode = PayloadMode::ASCII;

  uint8_t profileIndex() const {
    return selectedProfile < LORAWAN_PROFILE_COUNT ? selectedProfile : 0;
  }
  LoRaWanProfile& active() { return profiles[profileIndex()]; }
  const LoRaWanProfile& active() const { return profiles[profileIndex()]; }
};

struct RadioStatus {
  bool radioReady = false;
  bool joining = false;
  bool joined = false;
  TargetClass activeClass = TargetClass::A;
  bool adr = true;
  uint32_t devAddr = 0;
  uint32_t fCntUp = 0;
  uint32_t fCntDown = 0;
  int8_t dataRate = -1;
  float rssi = NAN;
  float snr = NAN;
  int16_t lastResult = 0;
  char message[96] = "Starting";
  bool promiscuous = false;
  float promiscuousFrequency = 868.1f;
  uint8_t promiscuousDataRate = 5;
};

// Result of one uplink attempt, reported back to whoever asked for feedback
// (see RadioCommand::notify). The device UI turns this into a short snackbar so
// a confirmed uplink can be judged on the spot instead of only in the log.
struct TxOutcome {
  bool confirmed = false;     // The uplink asked the network for an ACK.
  bool acknowledged = false;  // The downlink carried the ACK bit.
  uint8_t rxWindow = 0;       // 1 or 2; 0 when no downlink arrived at all.
  uint8_t port = 0;           // Uplink FPort.
  int8_t dataRate = -1;       // Uplink data rate.
  float rssi = NAN;           // Downlink signal, NaN without a downlink.
  float snr = NAN;
  int16_t result = 0;  // RadioLib state; negative means the uplink failed.
};

struct PacketLogEntry {
  uint32_t timestampMs = 0;
  LogDirection direction = LogDirection::SYSTEM;
  uint8_t port = 0;
  bool confirmed = false;
  uint32_t frameCounter = 0;
  int8_t dataRate = -1;
  float rssi = NAN;
  float snr = NAN;
  int16_t result = 0;
  uint8_t length = 0;
  uint8_t payload[255] = {};
  char message[80] = {};
};

enum class RadioCommandType : uint8_t {
  JOIN, DISCONNECT, SET_CLASS, SEND, START_PROMISCUOUS, STOP_PROMISCUOUS
};

struct RadioCommand {
  RadioCommandType type = RadioCommandType::JOIN;
  LoRaWanProfile profile{};    // Only used by JOIN.
  uint8_t profileIndex = 0;    // Only used by JOIN; selects the NVS nonce/session slot.
  TargetClass targetClass = TargetClass::A;
  uint8_t port = 1;
  bool confirmed = false;
  // Publish a TxOutcome once the uplink finished. Only set for sends the user
  // triggered on the device, so background uplinks (tracker, web) stay silent.
  bool notify = false;
  uint8_t length = 0;
  uint8_t payload[255] = {};
  uint8_t sniffChannel = 0;
  uint8_t sniffDataRate = 5;
};
