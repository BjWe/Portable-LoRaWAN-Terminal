#pragma once

#include <Arduino.h>
#include <lvgl.h>

#include "Models.h"
#include "UiLayout.h"

class MapService {
 public:
  // The canvas fills the whole tab page so the attribution and status overlays
  // sit on the map instead of below it; both follow the navigation bar height.
  static constexpr uint16_t WIDTH = UiLayout::TAB_CONTENT_WIDTH;
  static constexpr uint16_t HEIGHT = UiLayout::TAB_CONTENT_HEIGHT;
  static constexpr uint8_t MAX_SERVERS = 6;
  static constexpr uint8_t MAX_POIS = 32;

  struct TileServer {
    char name[24] = "";
    char folder[24] = "";
    char url[160] = "";
    char format[5] = "jpg";
    // Per-server attribution line: every provider has its own required credit,
    // so it is read from servers.yaml rather than hardcoded.
    char attribution[64] = "";
    uint8_t minZoom = 2;
    uint8_t maxZoom = 18;
    bool enabled = true;
  };

  struct Poi {
    char name[32] = "";
    double latitude = 0;
    double longitude = 0;
    uint32_t color = 0xE05252;
  };

  bool begin(SemaphoreHandle_t spiMutex);
  // True only while a tile download is queued; lets the caller skip loop()
  // (and building a GpsStatus for it) on the overwhelmingly common idle path.
  bool hasPendingWork() const { return downloadPending_; }
  void loop(const GpsStatus& gps);
  bool render(const GpsStatus& gps, bool force = false);
  void zoomBy(int8_t delta);
  // Recentres on the canvas pixel (x, y) and then zooms, so a double click
  // pulls the spot under the cursor into view instead of the current centre.
  void zoomAtPixel(int16_t x, int16_t y, int8_t delta);
  void nextServer();
  void centerOnGps(const GpsStatus& gps);
  void panPixels(int16_t dx, int16_t dy);
  void pixelToCoordinate(int16_t x, int16_t y, double& latitude, double& longitude) const;

  // Distance measurement: pick two points, get a line plus the great-circle
  // distance. Any view change (pan, zoom, server) discards it again.
  void startMeasure();
  void clearMeasure();
  void addMeasurePoint(int16_t x, int16_t y);
  bool measureActive() const { return measureActive_; }
  uint8_t measurePointCount() const { return measureCount_; }
  double measureDistanceMeters() const;
  bool measureMidpointPixel(int16_t& x, int16_t& y) const;
  // Appends to /poi/user.yaml so the marker survives a restart. Returns false
  // when the list is full or the SD write failed (the POI is still shown).
  bool addPoi(const char* name, double latitude, double longitude, uint32_t color);

  lv_color_t* pixels() const { return pixels_; }
  uint32_t revision() const { return revision_; }
  uint8_t zoom() const { return zoom_; }
  uint8_t serverCount() const { return serverCount_; }
  const char* serverName() const;
  const char* attribution() const;
  const char* statusText() const { return status_; }
  size_t poiCount() const { return poiCount_; }
  double centerLatitude() const { return centerLatitude_; }
  double centerLongitude() const { return centerLongitude_; }

 private:
  bool mount();
  bool loadServers();
  bool loadPois();
  bool renderTile(int32_t tileX, int32_t tileY, int16_t screenX, int16_t screenY);
  bool downloadTile(int32_t tileX, int32_t tileY);
  String tilePath(int32_t tileX, int32_t tileY) const;
  String tileUrl(int32_t tileX, int32_t tileY) const;
  void drawMarkers(const GpsStatus& gps);
  void drawMarker(int16_t x, int16_t y, uint16_t color, bool ownPosition);
  // True when the own-position marker would land on a different pixel than in
  // the last rendered frame -- the only GPS change that is actually visible.
  bool gpsMarkerMoved(const GpsStatus& gps) const;
  void coordinateToPixel(double latitude, double longitude, int16_t& x, int16_t& y) const;
  void drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color);
  void drawMeasure();
  static double longitudeToWorld(double longitude, uint8_t zoom);
  static double latitudeToWorld(double latitude, uint8_t zoom);
  static double worldToLongitude(double worldX, uint8_t zoom);
  static double worldToLatitude(double worldY, uint8_t zoom);

  SemaphoreHandle_t spiMutex_ = nullptr;
  lv_color_t* pixels_ = nullptr;
  TileServer servers_[MAX_SERVERS]{};
  Poi pois_[MAX_POIS]{};
  uint8_t serverCount_ = 0;
  uint8_t activeServer_ = 0;
  uint8_t zoom_ = 13;
  size_t poiCount_ = 0;
  double centerLatitude_ = 50.0;
  double centerLongitude_ = 8.0;
  bool centeredFromGps_ = false;
  bool sdMounted_ = false;
  bool downloadPending_ = false;
  int32_t pendingX_ = 0;
  int32_t pendingY_ = 0;
  uint32_t revision_ = 0;
  uint32_t lastRenderAt_ = 0;
  // Rendering is driven by actual view changes, not by a timer: a full frame
  // re-decodes six tiles from SD and repaints 60k pixels in PSRAM.
  bool viewDirty_ = true;
  double renderedLatitude_ = NAN;
  double renderedLongitude_ = NAN;
  bool measureActive_ = false;
  uint8_t measureCount_ = 0;
  double measureLatitude_[2]{};
  double measureLongitude_[2]{};
  char status_[80] = "Map starting...";
};
