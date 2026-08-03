# Architecture

## Runtime components

| Component | Responsibility |
|---|---|
| `ConfigStore` | NVS configuration, profiles, sessions, nonces, and revisions |
| `DisplayManager` | ST7789, LVGL draw buffers, brightness, and timeout |
| `InputManager` | Trackball, keyboard, optional GT911 touch, activity tracking |
| `LoRaWanService` | SX1262, OTAA, Class A/C, uplinks, downlinks |
| `GpsService` | MIA-M10Q parsing and periodic tracker uplinks |
| `PacketLog` | RAM ring buffer, serial log, SD CSV, YAML backup/import |
| `WifiWebService` | AP/station networking, HTTP UI, JSON API |
| `Ui` | LVGL tabs, editors, status refresh, and user actions |

## Tasks

- The Arduino loop services LVGL, GPS, Wi-Fi, UI refresh, and settings changes.
- LoRaWAN runs in its own FreeRTOS task.
- SD logging and YAML backup run in a low-priority background task.

## Shared SPI bus

The display, SX1262, and SD card share the SPI bus. A common FreeRTOS mutex
serializes all transfers. Chip-select pins must remain high for inactive
devices:

- TFT CS: GPIO 12
- LoRa CS: GPIO 9
- SD CS: GPIO 39

An uplink holds the bus for the complete send/receive cycle, including the wait
for RX1 and RX2 — several seconds for a confirmed uplink. The display flush
therefore waits only briefly for the bus and otherwise drops the frame instead
of stalling the Arduino loop with it; `DisplayManager::loop()` repaints the
screen as soon as the bus is free again. The panel content is frozen for the
duration of the uplink, but input, the web server, and the GPS task keep
running.

Because nothing reaches the panel once the radio owns the bus, the UI draws the
"sending" snackbar synchronously (`lv_refr_now`) *before* it queues the uplink.

## Storage

NVS is authoritative during normal operation:

- Application and LoRaWAN profiles
- Wi-Fi profiles
- Tracker settings
- Display and energy settings
- TX Board
- Per-profile nonce/session blobs

The SD card provides:

- Append-only `/lorawan_log.csv`
- Human-readable config files in `/configs/*.yaml`

Config files are written only on an explicit Save; there is no automatic backup.
The System → SD tab is a small file browser for saving and loading named config
files.

## Source layout

```text
include/
  BoardConfig.h
  Models.h
  lv_conf.h
src/
  ConfigStore.*
  DisplayManager.*
  GpsService.*
  InputManager.*
  LoRaWanService.*
  PacketLog.*
  Ui.*
  WifiWebService.*
  main.cpp
```

## Resource constraints

The display uses two PSRAM-backed LVGL buffers. Packet payloads can be up to 255
bytes. The RAM log retains 32 entries, while the SD logger uses a bounded queue
so radio processing does not wait on filesystem writes.
