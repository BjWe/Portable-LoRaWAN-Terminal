# TX Board

The TX Board provides reusable quick-transmit buttons. Up to ten buttons are
stored in NVS and shown two per row on the device.

## Stored properties

Each button stores:

- Name, up to 16 characters
- Color
- FPort, 1–223
- Value
- ASCII or HEX format
- Confirmed or unconfirmed mode

## Device operation

- Short press: send the stored uplink
- Long press: open the editor
- **+ Add**: create a new button

The editor supports Save, Delete, format selection, Confirmed mode, color, and
FPort adjustment.

Button captions include the FPort, format, and `CONF` or `UNCONF` state.

A short press also raises a snackbar above the navigation bar: first while the
uplink is on air, then with the result — acknowledgement state for a confirmed
uplink, receive window, RSSI, and SNR. See
[Uplink feedback](lorawan.md#uplink-feedback) for the individual messages.

## Web operation

The **TX Board** section in the web interface can create, edit, delete, and
send the same buttons. Changes are stored immediately and synchronized back to
the device UI.

## Payload rules

ASCII sends the stored text bytes directly.

HEX accepts complete byte pairs with optional spaces, colons, or hyphens:

```text
01 02 A0 FF
01:02:A0:FF
01-02-A0-FF
```

Invalid characters and incomplete byte pairs are rejected.

## Operational caution

A quick button sends immediately. Use clearly distinguishable names and colors
for commands that control remote equipment. Confirmed mode only confirms
LoRaWAN delivery; it is not a substitute for an application-level response.
