# Portable LoRaWAN Terminal Documentation

This directory contains the in-depth documentation for the Portable LoRaWAN
Terminal firmware, whose first supported device is the LilyGO T-Deck Plus.

## User guides

- [Getting started](getting-started.md) — build, flash, first boot, and initial
  LoRaWAN setup
- [LoRaWAN operation](lorawan.md) — profiles, joins, classes, uplinks,
  downlinks, and payload formats
- [Promiscuous receive mode](promiscuous-mode.md) — inspect raw EU868 uplinks
  and radio metadata without decryption
- [TX Board](tx-board.md) — create and use reusable quick-transmit buttons
- [Wi-Fi and web interface](wifi-and-web.md) — AP/station modes, login, and
  security considerations
- [GPS tracker](gps-tracker.md) — tracker configuration and binary payload
  format
- [Offline maps and POIs](offline-maps.md) — tile-server configuration,
  per-source SD caches, and gateway markers
- [SD storage](sd-storage.md) — persistent CSV logs and YAML configuration
  backup/restore
- [Display and power](display-and-power.md) — themes, brightness, dimming, and
  screen timeout
- [Troubleshooting](troubleshooting.md) — common hardware, radio, Wi-Fi, GPS,
  SD, and build problems

## Developer documentation

- [Architecture](architecture.md) — services, tasks, shared resources, storage,
  and source layout

The main project [README](../README.md) remains the short reference for
features, build commands, pin assignments, and project status.

Want to help out? See [Contributing](../CONTRIBUTING.md) — it is meant to be an
easy, MIT-licensed project to join in on via GitHub.
