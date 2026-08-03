# Changelog

## Unreleased

- Snackbar feedback for uplinks sent from the TX tab and the TX Board: shows
  the acknowledgement state of a confirmed uplink, the receive window a
  downlink arrived in, and its RSSI/SNR. Tracker and web uplinks are unaffected.
- The display flush no longer waits indefinitely for the shared SPI bus. An
  uplink holds the bus for seconds; the Arduino loop (input, web server, uplink
  feedback) now keeps running and the screen is repainted afterwards.

## 1.0.0

- init
