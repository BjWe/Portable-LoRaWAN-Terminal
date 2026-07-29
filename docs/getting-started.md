# Getting Started

## Requirements

- A supported device — currently the LilyGO T-Deck Plus (the original T-Deck
  works too)
- USB-C data cable
- Visual Studio Code with PlatformIO, or PlatformIO Core
- A LoRaWAN network account and OTAA device credentials
- Optional FAT32-formatted microSD card

The T-Deck Plus does not have a touchscreen. Use the trackball and physical
keyboard. The original T-Deck can use its GT911 touchscreen when present.

## Build

From the repository root:

```sh
pio run
```

The build environment is `tdeck-plus`. Dependencies are pinned in
`platformio.ini`.

## Flash

```sh
pio run -t upload
```

If upload does not start:

1. Hold the trackball center button (`BOOT` / GPIO 0).
2. Press and release `RESET`.
3. Start the upload.
4. Release `BOOT`.
5. Press `RESET` after flashing if the application does not start.

Serial output is available at 115200 baud:

```sh
pio device monitor -b 115200
```

## First LoRaWAN connection

1. Open the **System** tab and select the **LoRa** sub-tab.
2. Select one of the four LoRaWAN profiles.
3. Enter a profile name, DevEUI, JoinEUI/AppEUI, and AppKey.
4. Select ADR as required.
5. Press **Save profile**.
6. Open **Home** and choose Class A or Class C.
7. Press **Join**.

The Home dashboard shows the active profile, DevAddr, class, data rate, frame
counters, link quality, Wi-Fi status, and IP address.

## Send a test uplink

1. Open **TX**.
2. Select ASCII or HEX.
3. Enter an FPort from 1 to 223.
4. Select confirmed or unconfirmed.
5. Enter the payload and press **Send payload**.

For HEX, use complete byte pairs. Spaces, colons, and hyphens can be used as
separators, for example `01 02 A0 FF`.

## Optional Wi-Fi setup

Open **System → WiFi**, choose Access Point or Station mode, configure credentials, and
press **Save & apply WiFi**. The current address appears on Home and in the
Wi-Fi tab.

Default credentials:

- AP SSID: `PortableLoRaWAN`
- AP password: `lorawan868`
- Web user: `admin`
- Web password: `lorawan868`

Change the defaults before using the terminal outside a controlled test
environment.
