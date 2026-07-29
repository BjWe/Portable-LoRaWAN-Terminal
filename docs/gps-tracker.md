# GPS Tracker

The T-Deck Plus MIA-M10Q receiver supplies position, satellites, HDOP,
altitude, speed, and fix age.

## Power switch

The switch at the top right of the **GPS** tab turns the receiver off to save
energy when you do not need positioning. The state is persistent, so the GPS
stays off across reboots until switched back on. There is no dedicated GPS power
rail on the T-Deck Plus, so "off" sends the u-blox module into its backup
low-power mode over UART (UBX-RXM-PMREQ); switching it back on wakes and
re-initialises it, and a fresh fix then takes the usual acquisition time. While
off, the tracker does not send and the GPS view shows "GPS off". The web
interface reflects the state but does not toggle it.

## Setup

1. Open **GPS**.
2. Enable **TRACK**.
3. Select an interval from 5 minutes to 24 hours.
4. Select an FPort.
5. Press **Save**.

The tracker only sends when:

- LoRaWAN is joined.
- A valid GPS fix exists.
- The fix is no more than 15 seconds old.

The first valid fix after joining is sent immediately. Later uplinks follow the
configured interval and are unconfirmed.

## Receiver diagnostics

The device GPS tab and the web interface expose the receiver state separately
from the tracker state:

| Display | Meaning |
|---|---|
| UART bytes | Total bytes received from the GPS module since boot |
| NMEA OK / ERR | Sentences with a valid or invalid checksum |
| Fix sentences | Valid NMEA sentences that contained a position fix |
| Last data | Time since the most recent UART byte |
| Satellites | Satellites currently used or reported by the receiver |
| HDOP | Horizontal dilution of precision; lower values indicate better geometry |
| GPS UTC | Date and time parsed directly from the receiver |
| Fix age | Time since the position was last updated |

The firmware uses UART1 at 9600 baud, RX GPIO 44, and TX GPIO 43.

## No-fix troubleshooting

- **No UART data:** the module is not delivering serial data. Check the GPS
  module connection and power, then reboot the device.
- **NMEA stream stalled:** data was received earlier but no new byte arrived
  for more than three seconds.
- **NMEA checksum errors:** the most recent batch of sentences all failed their
  checksum, so the stream is present but corrupted right now. This is judged on
  the current batch, not lifetime totals, so it clears as soon as clean
  sentences arrive. If it appears specifically under open sky (when the module
  emits the most data), it points at dropped UART bytes rather than a bad
  module; the driver uses a 2 KB RX buffer to absorb bursts. Otherwise recheck
  the module connection and UART settings.
- **No satellites detected:** move outdoors with the antenna facing the sky and
  keep the device stationary.
- **One to three satellites:** reception works, but the receiver usually still
  lacks enough measurements for a position solution.
- **Fix present with a high HDOP:** the position is usable but poorly
  constrained; wait for more satellites or a clearer sky view.

After a cold start, leave the device outdoors for several minutes. Buildings,
coated windows, and indoor operation can prevent a fix even when valid NMEA
data and GPS time are available.

## Binary payload

The tracker sends 14 bytes in network byte order:

| Bytes | Value |
|---:|---|
| 0 | Format version, currently `1` |
| 1 | Flags: altitude, HDOP, and satellite validity |
| 2–5 | Signed latitude × 10,000,000 |
| 6–9 | Signed longitude × 10,000,000 |
| 10–11 | Signed altitude in metres |
| 12 | HDOP × 10 |
| 13 | Satellite count |

## JavaScript decoder

```javascript
function decodeUplink(input) {
  const b = input.bytes;
  if (b.length !== 14 || b[0] !== 1) {
    return { errors: ["Unsupported T-Deck position payload"] };
  }
  const s32 = i =>
    (b[i] << 24) | (b[i + 1] << 16) | (b[i + 2] << 8) | b[i + 3];
  const s16 = i => ((b[i] << 8) | b[i + 1]) << 16 >> 16;
  return {
    data: {
      latitude: s32(2) / 1e7,
      longitude: s32(6) / 1e7,
      altitude_m: b[1] & 1 ? s16(10) : null,
      hdop: b[1] & 2 ? b[12] / 10 : null,
      satellites: b[1] & 4 ? b[13] : null
    }
  };
}
```

For the first fix, place the device outdoors with a clear view of the sky.
