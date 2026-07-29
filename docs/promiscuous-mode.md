# Promiscuous Receive Mode

The RX tab provides a diagnostic Raw-LoRa receiver for EU868 LoRaWAN uplinks.
It can observe radio frames without possessing the target device's session
keys.

## Operation

1. Open **RX**.
2. Select one of the standard EU868 uplink frequencies.
3. Select DR0–DR5.
4. Enable **SNIFF**.

The receiver displays and logs:

- Frequency and data rate
- Raw PHYPayload in HEX
- Packet length
- RSSI and SNR
- LoRaWAN message type
- DevAddr, truncated frame counter, and FPort when present in the clear header

FRMPayload remains encrypted. The MIC is not authenticated because the session
keys are unknown.

## Radio limitations

LoRa is not a broadband protocol. The SX1262 must be configured for one
frequency, bandwidth, spreading factor, coding rate, sync word, and IQ
direction at a time. This mode therefore listens to one selected EU868 uplink
channel and one DR:

| DR | Modulation |
|---:|---|
| DR0 | SF12 / 125 kHz |
| DR1 | SF11 / 125 kHz |
| DR2 | SF10 / 125 kHz |
| DR3 | SF9 / 125 kHz |
| DR4 | SF8 / 125 kHz |
| DR5 | SF7 / 125 kHz |

It is not an all-channel, all-SF gateway and will miss packets transmitted on
other channel/DR combinations.

The current implementation uses normal uplink IQ polarity. It is intended for
end-device uplinks and join requests, not gateway downlinks.

## Interaction with the local LoRaWAN session

The SX1262 cannot maintain normal LoRaWAN operation and raw receive mode
simultaneously:

- Enabling SNIFF pauses and persists the current session.
- TX, Join, class changes, and GPS tracker uplinks are unavailable while
  sniffing.
- Disabling SNIFF reinitializes the radio and restores the saved session when
  possible.

The Home button changes to **Stop sniff** while the mode is active.

## Logs

Captured frames appear as `RAW` in the RX and System → Log tabs, `sniff` in the web log,
and `sniff` rows in `/lorawan_log.csv`.

## Privacy and legal use

Only monitor radio traffic where you are authorized to do so. Although LoRaWAN
application payloads remain encrypted, identifiers and traffic patterns can
still be sensitive metadata.
