# Portable LoRaWAN Terminal

A portable LoRaWAN debug terminal. The firmware drives the SX1262 as an EU868 end
device, joins via OTAA, and can send arbitrary payloads in Class A or Class C
while displaying downlinks. The **first supported device** is the LilyGO T-Deck
Plus (the original T-Deck works too); support for further boards can be added
alongside it.

Detailed guides: [`docs/README.md`](docs/README.md)

## Features

- EU868, OTAA (LoRaWAN 1.0.x) with editable DevEUI, JoinEUI/AppEUI, and AppKey
- Up to four named LoRaWAN profiles, each with its own credentials, class, and
  ADR setting, for quickly switching between network operators
- Session restore plus persistent DevNonce/frame-counter data per profile in NVS
- Join, disconnect, and switching between Class A and Class C
- ASCII or HEX uplinks, FPort 1–223, confirmed/unconfirmed
- Persistent TX board with up to ten coloured quick-send buttons (name, FPort,
  ASCII/HEX, confirmed/unconfirmed, and value), manageable on the device and on
  the web interface
- Class A downlinks in RX1/RX2 and continuous Class C downlinks
- Snackbar feedback for every uplink sent on the device: acknowledgement state
  of a confirmed uplink, the receive window it arrived in, and RSSI/SNR
- Display of DevAddr, FCntUp/Down, data rate, ADR, RSSI, and SNR as far as they
  are available for the most recent event
- Compact battery indicator with voltage and estimated charge level, plus a bar
  symbol for the signal quality of the last downlink
- Ring-buffer packet log with time since boot, plus complete serial logs
- Persistent CSV packet log on the SD card with uplink/downlink metadata
- Dedicated RX view with FPort, frame counter, RSSI/SNR, and HEX/ASCII display
- Optional EU868 uplink sniffer with channel/DR selection, raw frames, RSSI/SNR,
  and visible LoRaWAN header fields
- Configuration and last TX options stored in `Preferences`/NVS
- Wi-Fi either as its own access point or as a station with four stored SSID
  profiles
- Password-protected web server for status, packet log, uplinks, join, and
  configuration, with a bilingual UI (English default, German optional)
- Integrated MIA-M10Q GPS of the T-Deck Plus with fix, satellites, HDOP,
  altitude, and speed, switchable off (u-blox backup mode) to save power
- Persistent GPS tracker: compact position uplinks only with a valid fix and an
  active LoRaWAN join
- Offline map with cached OSM tiles, own position, POI markers, distance
  measurement, POI creation, and per-server attribution from `servers.yaml`
- LVGL interface, trackball cursor, physical keyboard, and optional GT911
  touchscreen
- Persistent light/dark mode for the device interface, switchable under
  System → Display
- Persistent power management with brightness selection, automatic dimming,
  screen blanking, and wake on input

## Important hardware note: the T-Deck Plus has no touchscreen

LilyGO's current product documentation explicitly states **"no touch screen"**
for the **T-Deck Plus**. Operation there is via trackball and keyboard. The
source additionally detects a GT911 at runtime, so touch works on the original
T-Deck variant if its touch controller is populated. The UI itself is fully
touch-capable; the Plus simply lacks the hardware.

Sources:

- [Official T-Deck Plus documentation and pinout](https://wiki.lilygo.cc/products/t-deck-series/t-deck-plus/)
- [Official LilyGO T-Deck/T-Deck-Plus repository](https://github.com/Xinyuan-LilyGO/T-Deck)
- [RadioLib LoRaWAN Class C example](https://github.com/jgromes/RadioLib/tree/7.7.1/examples/LoRaWAN/LoRaWAN_Class_C)
- [RadioLib LoRaWAN API](https://jgromes.github.io/RadioLib/class_lo_ra_w_a_n_node.html)

## Building and flashing

### PlatformIO in VS Code

1. Extract the archive and open the `Portable-LoRaWAN-Terminal` folder in VS Code.
2. Install the **PlatformIO IDE** extension.
3. Run **PlatformIO: Build** once. The pinned libraries are downloaded on the
   first build.
4. Connect the T-Deck Plus via USB-C and switch it on.
5. Run **PlatformIO: Upload**.
6. Optionally open **PlatformIO: Serial Monitor** (115200 baud).

Command line:

```text
pio run
pio run -t upload
pio device monitor -b 115200
```

If the upload does not start: hold the middle trackball button (BOOT/GPIO0),
briefly press RESET, start the upload, then release BOOT. Press RESET after
flashing.

### Installing via Launcher

This firmware can also be installed with **[Launcher](https://bmorcelli.github.io/Launcher/)**
by bmorcelli — an on-device app launcher for ESP32 boards (T-Deck and many
others) that can flash and manage firmware directly from the device, without a
build toolchain. It's a great project and a convenient way to try this terminal
on a T-Deck Plus; see its site for supported devices and instructions.

### Build version string

`scripts/git_version.py` runs before every compile and passes the current commit
into the firmware as `GIT_REVISION`. The splash screen and the serial boot
message therefore show the exact source state:

```text
Portable LoRaWAN Terminal 1.0.0+4bea9d7
```

A `-dirty` suffix (`1.0.0+4bea9d7-dirty`) means tracked files were modified since
that commit, so the binary cannot be reproduced from the hash alone. Outside a
git checkout the revision falls back to `nogit` and the build still succeeds. The
release number itself lives in `include/AppInfo.h`.

### Loop profiling

For performance analysis there is a second build environment with identical
functionality plus main-loop timing:

```text
pio run -e tdeck-plus-profile -t upload
pio device monitor -b 115200
```

Every 5 seconds a line appears with the iteration count, total time
(mean/min/max), and the per-stage mean in microseconds:

```text
loop: n=1043 avg=812us min=140us max=9910us | lvgl=624 gps=11 map=0 web=38 ui=139
```

In the normal build (`tdeck-plus`) the measurement is compiled out entirely.

### Debug logging

A third environment prints verbose diagnostics to the serial console:

```text
pio run -e tdeck-plus-debug -t upload
pio device monitor -b 115200
```

It covers two areas:

- **Config/SD** — every NVS config read/write and, on **Load**, each parsed line
  of the config file plus the parse and per-section save results.
- **GPS/NMEA** — each sentence is checksum-verified in the driver; failing
  sentences are dumped raw (`NMEA BAD (len=…) [$G…]`) and a summary line prints
  every 2 s (`NMEA summary: lines=… bad=… | TinyGPS ok=… fail=… chars=… sat=…`).
  Truncated `NMEA BAD` lines point at dropped UART bytes; intact but rejected
  ones point at an unexpected sentence type or a baud mismatch.

Like the profiling build it is compiled out of the normal `tdeck-plus` build
(guarded by `-DCONFIG_DEBUG_LOG=1` / `include/DebugLog.h`).

## First-time setup

1. Open **System** in the bottom navigation and select the **LoRa** sub-tab.
2. Pick one of the four profiles from the **PROFILE** dropdown at the top and
   optionally give it a name (for example `TTN` or `ChirpStack`).
3. Enter DevEUI (16 hex characters), JoinEUI (16 hex characters), and AppKey
   (32 hex characters).
4. Enable ADR if desired and choose **Save profile**.
5. Under **Home**, preselect Class A or Class C and press **Join**.
6. Under **TX**, choose ASCII or HEX, set the port and confirmed switch, and
   send. A snackbar reports whether the uplink was acknowledged, in which
   receive window, and with what signal quality.
7. Downlinks and radio values appear on **Home** and under **System → Log**.

### LoRaWAN profiles

Each profile stores its own DevEUI, JoinEUI, AppKey, class, and ADR setting.
This lets you test the same device against several network operators without
retyping credentials. Importantly, the join state (OTAA nonces and session) is
also kept **separately per profile** in NVS. The DevNonce counter therefore
keeps advancing per network, so switching back does not trigger a
"DevNonce already used" rejection.

The profile selected in the dropdown is the active one: it is used for **Join**,
**TX**, and the GPS tracker. Switching profiles while connected disconnects
automatically, because the running session belongs to the previous network; join
again afterwards. The Class A/C preselection on **Home** applies to the active
profile.

### GPS tracker

The **GPS** tab shows latitude/longitude, satellite count, HDOP, altitude, and
speed. The device should have a clear view of the sky for the first fix. The
tracker is switched off on first start.

To enable it, turn on **TRACK**, choose an interval between 5 minutes and 24
hours plus an FPort, and press **Save**. The first current fix after a
successful LoRaWAN join is sent immediately; unconfirmed uplinks then follow at
the chosen interval. Without a join, or with a fix older than 15 seconds, the
tracker waits. The settings persist in NVS.

#### Binary format of the position uplink

The tracker sends 14 bytes in network byte order:

| Byte | Content |
|---:|---|
| 0 | Format version, currently `1` |
| 1 | Flags: bit 0 altitude valid, bit 1 HDOP valid, bit 2 satellite count valid |
| 2–5 | Latitude, signed int32, degrees × 10,000,000 |
| 6–9 | Longitude, signed int32, degrees × 10,000,000 |
| 10–11 | Altitude in metres, signed int16 |
| 12 | HDOP × 10, uint8 |
| 13 | Satellite count, uint8 |

Example decoder for TTN/ChirpStack in JavaScript:

```javascript
function decodeUplink(input) {
  const b = input.bytes;
  if (b.length !== 14 || b[0] !== 1) {
    return { errors: ["Unsupported T-Deck position payload"] };
  }
  const s32 = i => (b[i] << 24) | (b[i + 1] << 16) | (b[i + 2] << 8) | b[i + 3];
  const s16 = i => ((b[i] << 8) | b[i + 1]) << 16 >> 16;
  return { data: {
    latitude: s32(2) / 1e7,
    longitude: s32(6) / 1e7,
    altitude_m: b[1] & 1 ? s16(10) : null,
    hdop: b[1] & 2 ? b[12] / 10 : null,
    satellites: b[1] & 4 ? b[13] : null
  }};
}
```

### Map

The **Map** tab shows cached OSM tiles from the SD card together with the own
position and POI markers.

| Action | Control |
|---|---|
| Pan (drag gesture) | Hold the trackball click and roll; on devices with touch, swipe normally |
| Pan (keyboard) | **W / A / S / D** — the map tab takes the keyboard focus automatically when opened |
| Zoom (keyboard) | **R** in, **F** out |
| Zoom to a spot | Double click — the point under the cursor is centred and zoomed in one step |
| Create a POI | Long press on the map — small dialog for name and colour |
| Measure distance | **M** at the top right, then click two points — line plus straight-line distance in metres; **M** again clears it |
| Zoom | **+** / **−** on the right edge |
| Centre on GPS | Crosshair symbol at the bottom right |
| Switch tile server | Symbol at the top right |

Distance measurement uses the haversine formula on a sphere with the mean Earth
radius (6,371,008.8 m) — pure straight-line distance without elevation. Any view
change (pan, zoom, server switch) discards the measurement.

Newly created POIs are appended to `/poi/user.yaml` on the SD card and reloaded
on the next start. Without an SD card the marker persists until restart; the
status line then reports the failed write.

The map is redrawn only when the view actually changes (pan, zoom, server
switch, newly downloaded tile) or when the own position marker moves by at least
one pixel. Rapid input such as dragging or held WASD keys is coalesced into a
few frames.

### Wi-Fi and web interface

1. Open **System** in the bottom navigation and select the **WiFi** sub-tab.
2. Choose **Access Point** or **Station**. For station mode, select one of the
   four profiles and enter SSID/password. **Scan** lists nearby networks
   (deduplicated by name); pick one to fill in the SSID instead of typing it.
3. Adjust the AP SSID, AP password, and web password, then choose
   **Save & apply WiFi**.
4. Open the IP address shown in the WiFi tab in a browser and log in with user
   `admin` and the configured web password.

The defaults on first start are AP SSID `PortableLoRaWAN` and web/AP password
`lorawan868`. In station mode this AP additionally starts as a fallback after 15
seconds without a connection, so the configuration stays reachable while the
station connection attempt continues.

The web interface shows radio status and the last 32 messages, can send uplinks,
trigger join/disconnect, and edit LoRaWAN profiles (including selection, name,
and credentials) as well as Wi-Fi profiles. It is available in English (default)
and German, switchable with the language selector in the top right; the choice is
remembered in the browser. In the LoRaWAN section the dropdown selects the
profile to edit; **Save & activate** writes it and makes it the active profile.
The AppKey is **never sent to the browser** during a normal page load; the field
stays empty, and an empty AppKey field on save keeps the stored key. For
debugging it can be fetched explicitly with **Show AppKey** — that click requests
the selected profile's key from the device once (authenticated) and displays it,
rather than shipping it unprompted on every page load. HTTP basic authentication
protects the interface against accidental access but does not encrypt the
traffic. Wi-Fi passwords should therefore only be edited on a trusted local
network.

### TX board

The **Board** tab holds up to ten freely definable quick-send buttons, two per
row. A short press sends the stored ASCII or HEX value on the configured FPort,
either confirmed or unconfirmed. A long press opens the on-device editor for
changing or deleting; **+ Add** creates a new entry. Name, colour, FPort,
format, confirmed setting, and value are stored in NVS. The same entries can be
created, edited, deleted, and triggered directly in the **TX Board** section of
the web interface.

### Uplink feedback

Sending from **TX** or **Board** shows a snackbar above the navigation bar:
first that the uplink is on air, then the outcome once both receive windows are
closed. For a confirmed uplink this is the acknowledgement state (`ACK received
in RX1` / `No ACK received`), for an unconfirmed one whether a downlink came
back at all. The second line adds the FPort, the data rate, and the RSSI/SNR of
the downlink when one was received. Failures show the RadioLib reason, for
example `duty cycle wait` or `not joined`.

While the uplink is on air, the radio holds the shared SPI bus and the panel
keeps showing the "sending" snackbar unchanged; the screen is repainted once the
send is over. Input and the web interface stay responsive throughout.

The snackbar is limited to sends the user triggers on the device. GPS tracker
and web-interface uplinks stay silent and are only recorded in the packet log.
See [docs/lorawan.md](docs/lorawan.md#uplink-feedback) for the full message
list.

Trackball: movement drives the cursor, a middle press clicks. The keyboard types
into the currently focused text field; Enter confirms, Backspace deletes. On
hardware with a GT911, tapping a text field additionally brings up the LVGL
on-screen keyboard.

### Power management

Under **System → Display** you can configure energy saving, the normal display
brightness, and a blanking timeout between 30 seconds and 5 minutes. With energy
saving enabled, the backlight dims after half the chosen time and switches off
completely once it elapses. Trackball, keyboard, or touch turn it back on
immediately. LoRaWAN, GPS, and Wi-Fi keep running while the display is off so
that sessions, Class C downlinks, and tracking are not interrupted.

## Network server

The device operates as an ordinary LoRaWAN end device, not as a gateway. At
minimum these values should match in the ChirpStack/TTN device profile:

- Region/frequency plan: EU868
- Activation: OTAA
- LoRaWAN MAC version: 1.0.x (1.0.4 recommended)
- Regional parameters: matching the server profile
- Allow Class C in the device profile if downlinks should be deliverable at any
  time
- DevEUI, JoinEUI, and AppKey exactly as in the terminal

The implemented three-field dialog corresponds to LoRaWAN 1.0.x. LoRaWAN 1.1
additionally requires a separate NwkKey and is not configurable in this UI.

## Persistence and disconnect

Besides the visible configuration, the firmware stores the nonce and session
buffers provided by RadioLib, **separately for each of the four profiles** (NVS
keys `nonces0…3` and `session0…3`). This matters because DevNonce and frame
counters must not be reset after a restart or a profile switch. **Disconnect**
parks the radio and discards only the running (RAM) session; the profile's
stored session and nonces are retained, so a later join of that profile can
restore the session instead of joining afresh. A profile's stored session is
discarded only when its keys are changed.

LoRaWAN keys and Wi-Fi profiles are stored unencrypted in the ESP32 NVS. For
production devices, flash encryption, secure boot, and a secure provisioning
process should be used.

An additional LittleFS/SPIFFS partition is not required: profiles and keys are
stored compactly in NVS, and the web interface is embedded in the firmware. The
app therefore also works in launcher installations with a small NVS partition. A
separate filesystem would only become worthwhile for large web assets,
certificates, or a persistent message history.

## Packet log and timestamps

The log keeps the last 32 entries in RAM. Timestamps are `hh:mm:ss.mmm` since
boot; GPS time is currently not adopted as system time. Serial logs contain the
complete payload; the small on-screen view truncates long payloads.

In addition, all system events, uplinks, and downlinks are logged persistently to
`/lorawan_log.csv` on the SD card. The file contains boot time, direction, FPort,
frame counter, data rate, confirmed status, length, complete HEX payload, RSSI,
SNR, result code, and message. Every entry is written and flushed immediately. If
the SD card is missing, the terminal keeps working normally and retries mounting
every 30 seconds. **Clear** empties only the RAM ring buffer; the persistent CSV
file is preserved.

The device configuration can be saved to and loaded from named files in
`/configs` on the SD card. **System → SD** is a small file browser: type a file
name (or pick an existing one from the dropdown), then **Save** writes the
configuration to `/configs/<name>.yaml` and **Load** imports it. This happens
**only** on an explicit Save/Load — the firmware never writes or overwrites a
config file on its own, so a file you place in `/configs` by hand survives
untouched until you load it. Writes go through a temporary file and an atomic
rename. Config files contain AppKeys as well as Wi-Fi and web passwords, so they
are sensitive plaintext backups and the SD card should be protected accordingly.
Before importing, the version, field lengths, keys, FPorts, and values are
validated; on error the active configuration stays unchanged. After a successful
import, Wi-Fi, tracker, display, and interface are reloaded. An existing LoRaWAN
connection is disconnected, since the active profile or its credentials may have
changed.

## Project structure

```text
Portable-LoRaWAN-Terminal/
├── boards/T-Deck.json       Board definition (16 MB flash, 8 MB OPI PSRAM)
├── scripts/
│   └── git_version.py       Injects the git revision into the build
├── include/
│   ├── BoardConfig.h        Verified LilyGO pins
│   ├── Models.h             Configuration, status, and commands
│   ├── UiLayout.h           Bar heights and the dimensions derived from them
│   ├── DebugLog.h           Opt-in serial diagnostics flag (CONFIG_DEBUG_LOG)
│   └── lv_conf.h            LVGL 8 configuration
├── src/
│   ├── ConfigStore.*        NVS configuration and RadioLib persistence
│   ├── DisplayManager.*     ST7789, Arduino_GFX, and the LVGL port
│   ├── GpsService.*         MIA-M10Q, NMEA fix, and periodic position uplink
│   ├── InputManager.*       Trackball, keyboard, and optional GT911
│   ├── LoRaWanService.*     RadioLib, OTAA, Class A/C, and the FreeRTOS task
│   ├── MapService.*         Tile cache, rendering, POIs, and measurement
│   ├── PacketLog.*          Ring buffer, SD log, and serial output
│   ├── Ui.*                 Interface and input validation
│   ├── WifiWebService.*     AP/station, profiles, HTTP interface, and API
│   └── main.cpp             Initialisation
└── platformio.ini
```

## Pin assignment and assumptions

The following values come from LilyGO's current documentation and the official
repository:

| Function | GPIO |
|---|---:|
| Peripheral power enable | 10 |
| SPI SCK / MOSI / MISO | 40 / 41 / 38 |
| TFT CS / DC / backlight | 12 / 11 / 42 |
| SX1262 CS / DIO1 / RST / BUSY | 9 / 45 / 17 / 13 |
| SD CS | 39 |
| I2C SDA / SCL | 18 / 8 |
| Keyboard INT / address | 46 / `0x55` |
| Trackball right / up / left / down | 2 / 3 / 1 / 15 |
| Trackball click / BOOT | 0 |
| Optional GT911 INT | 16 |
| GPS module TX / module RX | 44 / 43 |
| Battery voltage measurement (ADC) | 4 |

Display, SD, and SX1262 share the SPI bus. The firmware therefore drives all CS
lines inactive before initialisation and protects display and radio access with a
mutex. GPIO10 is always driven HIGH because LilyGO requires this for battery
operation.

The battery indicator averages the calibrated ADC value and approximates the
typical LiPo discharge curve as a percentage. Load and temperature can affect the
reading. If the voltage at the measuring point is above the normal LiPo range,
the interface shows `USB` instead of a misleading charge level. The signal symbol
stays grey until the first downlink is received and then uses its RSSI.

T-Deck revisions can differ. If trackball directions are swapped, adjust only the
four `TRACKBALL_*` constants in `include/BoardConfig.h`. A missing GT911 is
normal on the T-Deck Plus.

The navigation bar heights live in `include/UiLayout.h`: `TAB_BAR_HEIGHT` for the
bottom main bar and `SUB_TAB_BAR_HEIGHT` for the sub-bar inside the System tab.
All dependent dimensions — map canvas, usable tab area, and the height of the log
view — are derived from them and grow or shrink automatically. `static_assert`
checks fail at compile time if the bars become so tall that no sensible content
area remains.

The display runs at 80 MHz SPI (`DISPLAY_SPI_HZ` in `include/BoardConfig.h`). If
the panel shows banding, noise, or dropouts, this value is the first candidate:
set it back to `40000000`.

## Library versions

- Espressif32 PlatformIO platform 6.9.0 (Arduino-ESP32 2.x)
- RadioLib 7.7.1
- LVGL 8.4.0
- GFX Library for Arduino 1.6.0
- SensorLib 0.3.3
- TinyGPSPlus 1.0.3
- JPEGDEC 1.7.x and PNGdec 1.1.x (map tile decoding)

The versions are pinned deliberately. Arduino_GFX is used instead of the old
TFT_eSPI patched by LilyGO; LilyGO's own Arduino_GFX example declares the same
ST7789 with rotation 1 and the same bus pins.

## Build verification

The project was compiled successfully for the T-Deck Plus (`tdeck-plus`
environment) with PlatformIO Core 6.1.19 on 3 August 2026:

- Firmware: 1,538,085 bytes (23.5 % of the app partition)
- Static RAM: 224,244 bytes (68.4 %)
- Result: `SUCCESS`

The build confirms APIs, linker resolution, and dependencies. It does not replace
testing on the specific board revision; radio, display, inputs, and the antenna
path must be verified on the device.

## Radio regulations and operating limits

EU868 uplinks are subject to duty-cycle limits and possibly network operator
limits. RadioLib keeps the regional duty-cycle rules enabled. Class C keeps the
receiver open almost continuously and is correspondingly power-hungry for battery
operation. Use only your own networks and keys, or ones you have been explicitly
authorised to use.

## Contributing

Contributions of every size are welcome, and it is meant to be easy to join in
via GitHub — fork, branch, build with `pio run`, and open a pull request. See
[`CONTRIBUTING.md`](CONTRIBUTING.md) for the details. Everything is MIT licensed;
by contributing you agree your changes are released under the same license.

## License

Project code: MIT. Dependencies are downloaded at build time and retain their
respective licenses.
