# LoRaWAN Operation

## Supported mode

The firmware currently operates as an EU868 LoRaWAN end device using OTAA and
LoRaWAN 1.0.x credentials:

- DevEUI
- JoinEUI/AppEUI
- AppKey

LoRaWAN 1.1 with a separate NwkKey and ABP activation are not currently
supported.

## Profiles

Four independent LoRaWAN profiles are stored in NVS. Each profile contains:

- Name
- OTAA credentials
- Target class
- ADR setting
- Independent nonce and session data

Changing the active profile disconnects a session associated with the previous
network. Join again after switching.

Nonce and session state are stored per profile. Disconnecting clears the
current session but preserves OTAA nonce state. Changing credentials clears
the old session for that profile.

## Class A and Class C

- **Class A** opens RX1/RX2 after an uplink.
- **Class C** continuously checks for downlinks while joined.

Class C uses more power and must also be enabled in the network server's device
profile.

## Uplinks

The TX tab and TX Board support:

- FPort 1–223
- ASCII or HEX payloads
- Confirmed or unconfirmed uplinks

A confirmed uplink requests acknowledgement from the network. It does not
guarantee application-level processing by the destination.

## Uplink feedback

Every uplink triggered on the device (TX tab or TX Board) reports back in a
snackbar that appears above the bottom navigation bar. It first shows that the
uplink is on air, then the result once the radio task has closed both receive
windows:

| Snackbar | Meaning |
| --- | --- |
| `ACK received in RX1/RX2` | The confirmed uplink was acknowledged by the network. |
| `No ACK received` | Confirmed uplink, but neither receive window delivered an acknowledgement. |
| `No ACK (RXn downlink)` | A downlink arrived, but without the ACK bit. |
| `Sent / downlink in RXn` | Unconfirmed uplink that happened to receive a downlink. |
| `Uplink sent (unconfirmed)` | Nothing was expected back, so delivery is unknown. |
| `Send failed` | The uplink itself failed; the RadioLib reason is shown. |

While the uplink is on air the radio owns the shared SPI bus, so the panel keeps
showing the "sending" snackbar unchanged until the result is in — that is the
radio working, not a hung interface. See
[Shared SPI bus](architecture.md#shared-spi-bus).

The second line carries the uplink FPort and data rate, plus RSSI and SNR of
the downlink whenever one was received. Without a downlink there is no signal
measurement to show, because RSSI and SNR describe reception on the device, not
at the gateway.

Uplinks from the GPS tracker or the web interface do not raise a snackbar; they
are visible in **System → Log** as before.

## Downlinks and counters

The Home, RX, and System → Log tabs expose the latest available:

- FPort
- Frame counter
- Data rate
- RSSI
- SNR
- HEX and printable ASCII representation

The RAM log contains the most recent 32 entries. With an SD card inserted, all
entries are also appended to `/lorawan_log.csv`.

## Network-server checklist

- Region/frequency plan: EU868
- Activation: OTAA
- MAC version: LoRaWAN 1.0.x, preferably 1.0.4
- Regional parameters: match the server profile
- Class C: enable when required
- DevEUI, JoinEUI, and AppKey: exact hexadecimal values

The terminal is an end device, not a LoRaWAN gateway.

For diagnostic reception of frames addressed to other devices, see
[Promiscuous receive mode](promiscuous-mode.md).
