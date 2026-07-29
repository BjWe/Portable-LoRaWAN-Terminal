# SD Storage

Use a FAT32-formatted microSD card. Logging is optional: the terminal continues
to operate when no card is present and retries mounting every 30 seconds.

## Persistent CSV log

All system, uplink, and downlink events are appended to:

```text
/lorawan_log.csv
```

Columns:

```text
boot_ms,direction,fport,fcnt,dr,confirmed,length,payload_hex,rssi,snr,result,message
```

Each record is flushed immediately to reduce data loss after unexpected power
removal. The **Clear** action only clears the 32-entry RAM ring buffer; it does
not erase the CSV file.

`boot_ms` is elapsed time since the current boot, not wall-clock UTC time.

## YAML configuration

Configuration files live in a dedicated directory on the SD card:

```text
/configs/<name>.yaml
```

Each file contains the complete configuration:

- LoRaWAN profiles and AppKeys
- TX defaults
- Wi-Fi profiles and passwords
- Tracker settings
- Display and power settings
- TX Board buttons

Config files are written only when you press **Save**; the firmware never writes
or overwrites them on its own. A file you place in `/configs` by hand stays
untouched until you explicitly **Load** it.

## Manual save and restore

The System → SD tab is a small file browser for `/configs`:

- **Config file** — the file name to save to or load from (a `.yaml` extension
  is added automatically). The default is `config.yaml`.
- **FILES** — a dropdown of the existing `*.yaml`/`*.yml` files in `/configs`;
  picking one fills the name field.
- **Save** — writes the active configuration to `/configs/<name>.yaml`.
- **Load** — validates and imports `/configs/<name>.yaml`.

The result is shown on the SD tab: a confirmation on success, or a specific
reason on failure (no SD card, file not found, or an invalid/incomplete file).
An invalid file is rejected before any configuration value is applied. After a
successful import, Wi-Fi, GPS tracker, display settings, and the UI are reloaded,
and the view returns to the SD tab. An active LoRaWAN session is disconnected
because credentials or the selected profile may have changed.

A config file must contain all four LoRaWAN profiles with valid hex credentials,
so the most reliable way to edit one is to **Save** first and change values in
the generated file rather than writing one from scratch.

## Atomic update

Configuration writes use temporary and backup files alongside the target:

1. Write `<path>.tmp`.
2. Move any previous file to `<path>.bak`.
3. Rename the completed temporary file to `<path>`.
4. Remove the backup after success.

## Security warning

`config.yaml` contains AppKeys and passwords in clear text. Protect the card,
do not publish the file, and remove it before transferring the device to
another person.
