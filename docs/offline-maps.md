# Offline Maps and POIs

The Map tab renders 256 × 256 PNG or baseline JPEG Web Mercator tiles from the
SD card. Missing tiles in the current user-visible viewport are downloaded one
at a time whenever station Wi-Fi has Internet access. It does not prefetch
regions or zoom levels. Already cached tiles are not downloaded again.

## SD card layout

```text
/maps/
  servers.yaml
  terrain/{z}/{x}/{y}.jpg
  streets/{z}/{x}/{y}.jpg
/poi/
  gateways.yaml
  repeaters.yaml
```

Each tile server has an independent folder. Temporary downloads use a `.part`
suffix and are renamed only after the complete response has been written.

## Tile server configuration

Ready-to-use starting points ship in [`examples/sd/`](../examples/sd/): copy
`examples/sd/maps/servers.yaml` and `examples/sd/poi/gateways.yaml` onto the SD
card and edit them.

Create `/maps/servers.yaml`:

```yaml
servers:
  - name: "OpenStreetMap"
    folder: "osm"
    url: "https://tile.openstreetmap.org/{z}/{x}/{y}.png"
    attribution: "© OpenStreetMap contributors"
    format: "png"
    min_zoom: 2
    max_zoom: 19
    enabled: true

  - name: "Streets"
    folder: "streets"
    url: "https://maps.example.net/streets/{z}/{x}/{y}.jpg"
    attribution: "© Example Maps"
    format: "jpg"
    min_zoom: 5
    max_zoom: 17
    enabled: true
```

URLs must use `{z}`, `{x}`, and `{y}`. Set `format` to `png` or `jpg`. JPEG
responses must be baseline JPEGs; progressive JPEG and vector tiles are not
supported. Up to six servers are loaded at boot.

Each provider requires its own attribution, so the credit line is a per-server
field: `attribution` sets the text overlaid at the bottom-left of the map for
that server (it switches with the active server). Leave it empty to show no
credit — but respect each provider's attribution requirements.

The public OpenStreetMap tile server can be used for this interactive mode
because the firmware requests only the tiles the user is currently viewing.
It identifies itself with a User-Agent, keeps downloaded tiles in its cache,
does not bypass caching, and displays attribution. Do not use this feature to
prefetch an area, seed multiple zoom levels, or build an offline tile archive.

## POI files

Every `.yaml` or `.yml` file in `/poi/` is loaded:

```yaml
pois:
  - name: "Gateway Bonn"
    latitude: 50.73743
    longitude: 7.09821
    color: "E05252"

  - name: "Gateway Cologne"
    latitude: 50.93753
    longitude: 6.96028
    color: "4F7CFF"
```

Up to 32 POIs are loaded at boot. POIs are colored markers and the current GPS
position is turquoise.

## Controls

- `+` and `−`: zoom within the active server limits.
- Refresh: switch tile server.
- GPS symbol: center on the current valid GPS position.

Only tiles required by the current viewport are requested. Removing a server's
folder clears only its cache; other maps and POI files remain untouched.

HTTPS is supported. The embedded downloader currently does not validate the
server certificate, so tile-server URLs and SD configuration must be treated as
trusted configuration.
