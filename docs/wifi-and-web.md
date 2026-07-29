# Wi-Fi and Web Interface

## Modes

- **Off** — Wi-Fi radio and web server are disabled.
- **Access Point** — the terminal creates its own network.
- **Station** — the terminal connects to a configured network.

Four station profiles can be stored. If Station mode cannot connect within 15
seconds, the terminal starts a fallback access point while continuing periodic
station reconnect attempts.

The Home dashboard and Wi-Fi tab show the current mode and IP address.

## Scanning for networks

Both the device Wi-Fi tab (System → WiFi) and the web interface have a **Scan**
button that lists nearby networks so you can pick an SSID instead of typing it.
The scan runs asynchronously (it never blocks the UI) and the list is
deduplicated by name, so a multi-cell/mesh network appears once rather than once
per access point. On the device, pick an entry from the dropdown to fill the
SSID field; on the web, the results populate the SSID field's drop-down list.
Scanning briefly enables the station radio, which the next **Save & apply** call
reconciles with the configured mode.

## Web login

Open the displayed IP address in a browser and authenticate with:

- User: `admin`
- Password: the configured web password

The web interface provides status, logs, uplink transmission, Join/Disconnect,
LoRaWAN profiles, Wi-Fi configuration, GPS tracker settings, and TX Board
management.

## Language

The interface is available in English (the default) and German. Use the language
selector in the top right to switch; the choice is stored in the browser's
`localStorage`. On the first visit a browser whose language starts with `de` is
shown German automatically, otherwise English. All translations are built into
the page — no network access is needed.

## Security

The server uses HTTP Basic Authentication over plain HTTP. It does not encrypt
traffic. AppKeys and passwords must only be edited on a trusted local network.

Recommended precautions:

- Change all default passwords.
- Do not expose port 80 to the internet.
- Avoid untrusted shared Wi-Fi networks.
- Treat `config.yaml` on the SD card as secret because it contains credentials.

## Defaults

- AP SSID: `PortableLoRaWAN`
- AP password: `lorawan868`
- Web password: `lorawan868`

AP passwords must be empty or 8–63 characters. The web password must contain at
least eight characters.
