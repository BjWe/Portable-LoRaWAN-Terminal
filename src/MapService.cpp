#include "MapService.h"

#include <HTTPClient.h>
#include <JPEGDEC.h>
#undef INTELSHORT
#undef INTELLONG
#undef MOTOSHORT
#undef MOTOLONG
#include <PNGdec.h>
#include <SD.h>
#include <SPI.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_heap_caps.h>
#include <math.h>

#include "BoardConfig.h"

namespace {
constexpr double PI_D = 3.14159265358979323846;
constexpr int TILE_SIZE = 256;
MapService* decoderOwner = nullptr;
File jpegFile;
File pngFile;
int16_t jpegOriginX = 0;
int16_t jpegOriginY = 0;
int16_t pngOriginX = 0;
int16_t pngOriginY = 0;
PNG pngDecoder;
JPEGDEC jpegDecoder;
WiFiClientSecure tileSecureClient;
HTTPClient tileHttp;
uint16_t pngLine[TILE_SIZE];

String valueAfterColon(const String& line) {
  const int colon = line.indexOf(':');
  if (colon < 0) return "";
  String value = line.substring(colon + 1);
  value.trim();
  if (value.length() >= 2 &&
      ((value[0] == '"' && value[value.length() - 1] == '"') ||
       (value[0] == '\'' && value[value.length() - 1] == '\''))) {
    value = value.substring(1, value.length() - 1);
  }
  return value;
}

void copyText(char* destination, size_t size, const String& value) {
  snprintf(destination, size, "%s", value.c_str());
}

void* jpegOpen(const char* filename, int32_t* size) {
  jpegFile = SD.open(filename, FILE_READ);
  *size = jpegFile ? jpegFile.size() : 0;
  return &jpegFile;
}

void jpegClose(void* handle) {
  static_cast<File*>(handle)->close();
}

int32_t jpegRead(JPEGFILE* file, uint8_t* buffer, int32_t length) {
  return static_cast<File*>(file->fHandle)->read(buffer, length);
}

int32_t jpegSeek(JPEGFILE* file, int32_t position) {
  return static_cast<File*>(file->fHandle)->seek(position) ? position : -1;
}

int jpegDraw(JPEGDRAW* draw) {
  if (!decoderOwner || !decoderOwner->pixels()) return 0;
  lv_color_t* target = decoderOwner->pixels();
  for (int row = 0; row < draw->iHeight; ++row) {
    const int y = jpegOriginY + draw->y + row;
    if (y < 0 || y >= MapService::HEIGHT) continue;
    for (int column = 0; column < draw->iWidth; ++column) {
      const int x = jpegOriginX + draw->x + column;
      if (x < 0 || x >= MapService::WIDTH) continue;
      target[y * MapService::WIDTH + x].full = draw->pPixels[row * draw->iWidth + column];
    }
  }
  return 1;
}

void* pngOpen(const char* filename, int32_t* size) {
  pngFile = SD.open(filename, FILE_READ);
  *size = pngFile ? pngFile.size() : 0;
  return &pngFile;
}

void pngClose(void* handle) {
  static_cast<File*>(handle)->close();
}

int32_t pngRead(PNGFILE* file, uint8_t* buffer, int32_t length) {
  return static_cast<File*>(file->fHandle)->read(buffer, length);
}

int32_t pngSeek(PNGFILE* file, int32_t position) {
  return static_cast<File*>(file->fHandle)->seek(position) ? position : -1;
}

int pngDraw(PNGDRAW* draw) {
  if (!decoderOwner || !decoderOwner->pixels() || draw->iWidth > TILE_SIZE) return 0;
  // Big-endian to match LV_COLOR_16_SWAP=1, so decoded pixels can be stored
  // into the LVGL canvas buffer without any per-pixel conversion.
  pngDecoder.getLineAsRGB565(draw, pngLine, PNG_RGB565_BIG_ENDIAN, 0xFFFFFFFF);
  const int y = pngOriginY + draw->y;
  if (y < 0 || y >= MapService::HEIGHT) return 1;
  lv_color_t* target = decoderOwner->pixels();
  for (int column = 0; column < draw->iWidth; ++column) {
    const int x = pngOriginX + column;
    if (x >= 0 && x < MapService::WIDTH) {
      target[y * MapService::WIDTH + x].full = pngLine[column];
    }
  }
  return 1;
}

bool ensureDirectory(const String& path) {
  if (SD.exists(path)) return true;
  return SD.mkdir(path);
}
}  // namespace

bool MapService::begin(SemaphoreHandle_t spiMutex) {
  spiMutex_ = spiMutex;
  pixels_ = static_cast<lv_color_t*>(heap_caps_malloc(
      WIDTH * HEIGHT * sizeof(lv_color_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!pixels_) pixels_ = static_cast<lv_color_t*>(malloc(WIDTH * HEIGHT * sizeof(lv_color_t)));
  if (!pixels_) return false;
  for (size_t i = 0; i < WIDTH * HEIGHT; ++i) pixels_[i] = lv_color_hex(0x1B2738);
  if (!mount()) return true;
  loadServers();
  loadPois();
  snprintf(status_, sizeof(status_), serverCount_ ? "%s | %u POIs" : "No /maps/servers.yaml",
           serverCount_ ? servers_[activeServer_].name : "", static_cast<unsigned>(poiCount_));
  return true;
}

bool MapService::mount() {
  if (spiMutex_) xSemaphoreTake(spiMutex_, portMAX_DELAY);
  if (!SD.cardSize()) sdMounted_ = SD.begin(Board::SD_CS, SPI, 8000000);
  else sdMounted_ = true;
  if (sdMounted_) {
    ensureDirectory("/maps");
    ensureDirectory("/poi");
  }
  if (spiMutex_) xSemaphoreGive(spiMutex_);
  if (!sdMounted_) snprintf(status_, sizeof(status_), "No SD card");
  return sdMounted_;
}

bool MapService::loadServers() {
  serverCount_ = 0;
  if (spiMutex_) xSemaphoreTake(spiMutex_, portMAX_DELAY);
  File file = SD.open("/maps/servers.yaml", FILE_READ);
  TileServer* current = nullptr;
  while (file && file.available()) {
    String line = file.readStringUntil('\n');
    line.trim();
    if (!line.length() || line[0] == '#') continue;
    if ((line.startsWith("- name:") || line.startsWith("name:")) && serverCount_ < MAX_SERVERS) {
      current = &servers_[serverCount_++];
      *current = TileServer{};
      copyText(current->name, sizeof(current->name), valueAfterColon(line));
    } else if (current && line.startsWith("folder:")) {
      copyText(current->folder, sizeof(current->folder), valueAfterColon(line));
    } else if (current && line.startsWith("url:")) {
      copyText(current->url, sizeof(current->url), valueAfterColon(line));
    } else if (current && line.startsWith("attribution:")) {
      copyText(current->attribution, sizeof(current->attribution), valueAfterColon(line));
    } else if (current && line.startsWith("format:")) {
      String format = valueAfterColon(line);
      format.toLowerCase();
      copyText(current->format, sizeof(current->format), format == "png" ? "png" : "jpg");
    } else if (current && line.startsWith("min_zoom:")) {
      current->minZoom = constrain(valueAfterColon(line).toInt(), 0, 20);
    } else if (current && line.startsWith("max_zoom:")) {
      current->maxZoom = constrain(valueAfterColon(line).toInt(), 0, 20);
    } else if (current && line.startsWith("enabled:")) {
      const String value = valueAfterColon(line);
      current->enabled = value == "true" || value == "yes" || value == "1";
    }
  }
  if (file) file.close();
  if (spiMutex_) xSemaphoreGive(spiMutex_);
  for (uint8_t i = 0; i < serverCount_; ++i) {
    if (!servers_[i].folder[0]) snprintf(servers_[i].folder, sizeof(servers_[i].folder), "map%u", i + 1);
    if (!servers_[i].url[0] || !servers_[i].enabled) continue;
    activeServer_ = i;
    zoom_ = constrain(zoom_, servers_[i].minZoom, servers_[i].maxZoom);
    return true;
  }
  serverCount_ = 0;
  return false;
}

bool MapService::loadPois() {
  poiCount_ = 0;
  if (spiMutex_) xSemaphoreTake(spiMutex_, portMAX_DELAY);
  File directory = SD.open("/poi");
  File file = directory ? directory.openNextFile() : File();
  while (file && poiCount_ < MAX_POIS) {
    String filename = file.name();
    if (!file.isDirectory() && (filename.endsWith(".yaml") || filename.endsWith(".yml"))) {
      Poi current{};
      bool hasCoordinates = false;
      while (file.available() && poiCount_ < MAX_POIS) {
        String line = file.readStringUntil('\n');
        line.trim();
        if (!line.length() || line[0] == '#') continue;
        if (line.startsWith("- name:") || line.startsWith("name:")) {
          if (hasCoordinates && current.name[0]) pois_[poiCount_++] = current;
          current = Poi{};
          copyText(current.name, sizeof(current.name), valueAfterColon(line));
          hasCoordinates = false;
        } else if (line.startsWith("latitude:")) {
          current.latitude = valueAfterColon(line).toDouble();
          hasCoordinates = true;
        } else if (line.startsWith("longitude:")) {
          current.longitude = valueAfterColon(line).toDouble();
          hasCoordinates = true;
        } else if (line.startsWith("color:")) {
          String color = valueAfterColon(line);
          if (color.startsWith("#")) color.remove(0, 1);
          current.color = strtoul(color.c_str(), nullptr, 16);
        }
      }
      if (hasCoordinates && current.name[0] && poiCount_ < MAX_POIS) pois_[poiCount_++] = current;
    }
    file.close();
    file = directory.openNextFile();
  }
  if (directory) directory.close();
  if (spiMutex_) xSemaphoreGive(spiMutex_);
  return true;
}

const char* MapService::serverName() const {
  return serverCount_ ? servers_[activeServer_].name : "No map";
}

const char* MapService::attribution() const {
  return serverCount_ ? servers_[activeServer_].attribution : "";
}

double MapService::longitudeToWorld(double longitude, uint8_t zoom) {
  return (longitude + 180.0) / 360.0 * TILE_SIZE * (1UL << zoom);
}

double MapService::latitudeToWorld(double latitude, uint8_t zoom) {
  latitude = constrain(latitude, -85.05112878, 85.05112878);
  const double radians = latitude * PI_D / 180.0;
  return (1.0 - log(tan(radians) + 1.0 / cos(radians)) / PI_D) / 2.0 *
         TILE_SIZE * (1UL << zoom);
}

double MapService::worldToLongitude(double worldX, uint8_t zoom) {
  return worldX / (TILE_SIZE * (1UL << zoom)) * 360.0 - 180.0;
}

double MapService::worldToLatitude(double worldY, uint8_t zoom) {
  const double n = PI_D - 2.0 * PI_D * worldY / (TILE_SIZE * (1UL << zoom));
  return 180.0 / PI_D * atan(sinh(n));
}

String MapService::tilePath(int32_t tileX, int32_t tileY) const {
  if (!serverCount_) return "";
  char path[96];
  snprintf(path, sizeof(path), "/maps/%s/%u/%ld/%ld.%s", servers_[activeServer_].folder,
           zoom_, static_cast<long>(tileX), static_cast<long>(tileY),
           servers_[activeServer_].format);
  return path;
}

String MapService::tileUrl(int32_t tileX, int32_t tileY) const {
  String result = servers_[activeServer_].url;
  result.replace("{z}", String(zoom_));
  result.replace("{x}", String(tileX));
  result.replace("{y}", String(tileY));
  return result;
}

bool MapService::renderTile(int32_t tileX, int32_t tileY, int16_t screenX, int16_t screenY) {
  const String path = tilePath(tileX, tileY);
  bool exists;
  if (spiMutex_) xSemaphoreTake(spiMutex_, portMAX_DELAY);
  exists = SD.exists(path);
  if (exists) {
    decoderOwner = this;
    if (!strcmp(servers_[activeServer_].format, "png")) {
      pngOriginX = screenX;
      pngOriginY = screenY;
      if (pngDecoder.open(path.c_str(), pngOpen, pngClose, pngRead, pngSeek, pngDraw) == PNG_SUCCESS) {
        exists = pngDecoder.decode(nullptr, PNG_FAST_PALETTE) == PNG_SUCCESS;
        pngDecoder.close();
      } else {
        exists = false;
      }
    } else {
      jpegOriginX = screenX;
      jpegOriginY = screenY;
      if (jpegDecoder.open(path.c_str(), jpegOpen, jpegClose, jpegRead, jpegSeek, jpegDraw)) {
        jpegDecoder.setPixelType(RGB565_BIG_ENDIAN);  // Matches LV_COLOR_16_SWAP=1.
        exists = jpegDecoder.decode(0, 0, 0);
        jpegDecoder.close();
      } else {
        exists = false;
      }
    }
    decoderOwner = nullptr;
  }
  if (spiMutex_) xSemaphoreGive(spiMutex_);
  return exists;
}

bool MapService::downloadTile(int32_t tileX, int32_t tileY) {
  if (!serverCount_ || WiFi.status() != WL_CONNECTED) return false;
  const String url = tileUrl(tileX, tileY);
  if (!url.startsWith("https://") && !url.startsWith("http://")) return false;
  tileSecureClient.setInsecure();
  tileHttp.setConnectTimeout(5000);
  tileHttp.setTimeout(7000);
  if (!tileHttp.begin(tileSecureClient, url)) return false;
  tileHttp.addHeader("User-Agent", "Portable-LoRaWAN-Terminal/1.0");
  const int code = tileHttp.GET();
  if (code != HTTP_CODE_OK) {
    snprintf(status_, sizeof(status_), "Tile HTTP %d", code);
    tileHttp.end();
    return false;
  }
  String root = String("/maps/") + servers_[activeServer_].folder;
  String zoomDirectory = root + "/" + zoom_;
  String xDirectory = zoomDirectory + "/" + tileX;
  if (spiMutex_) xSemaphoreTake(spiMutex_, portMAX_DELAY);
  ensureDirectory(root);
  ensureDirectory(zoomDirectory);
  ensureDirectory(xDirectory);
  const String finalPath = tilePath(tileX, tileY);
  const String temporaryPath = finalPath + ".part";
  SD.remove(temporaryPath);
  File output = SD.open(temporaryPath, FILE_WRITE);
  int written = output ? tileHttp.writeToStream(&output) : -1;
  if (output) {
    output.flush();
    output.close();
  }
  bool ok = written > 0;
  if (ok) {
    SD.remove(finalPath);
    ok = SD.rename(temporaryPath, finalPath);
  } else {
    SD.remove(temporaryPath);
  }
  if (spiMutex_) xSemaphoreGive(spiMutex_);
  tileHttp.end();
  snprintf(status_, sizeof(status_), ok ? "%s | tile cached" : "Tile write failed", serverName());
  return ok;
}

bool MapService::gpsMarkerMoved(const GpsStatus& gps) const {
  if (!gps.fixValid) return false;
  if (isnan(renderedLatitude_) || isnan(renderedLongitude_)) return true;
  return lround(longitudeToWorld(gps.longitude, zoom_)) !=
             lround(longitudeToWorld(renderedLongitude_, zoom_)) ||
         lround(latitudeToWorld(gps.latitude, zoom_)) !=
             lround(latitudeToWorld(renderedLatitude_, zoom_));
}

bool MapService::render(const GpsStatus& gps, bool force) {
  if (!pixels_ || !serverCount_) return false;
  if (!centeredFromGps_ && gps.fixValid) centerOnGps(gps);  // Marks the view dirty.

  // Only redraw when the view actually changed. Rendering on a timer meant six
  // tile decodes from SD plus a full 60k-pixel repaint every single second,
  // which is what made the map look like it repaints on every cursor move.
  if (!force) {
    if (!viewDirty_ && !gpsMarkerMoved(gps)) return false;
    // Coalesce bursts (drag panning, WASD key repeat) into a few frames.
    constexpr uint32_t MIN_RENDER_INTERVAL_MS = 250;
    if (millis() - lastRenderAt_ < MIN_RENDER_INTERVAL_MS) return false;
  }
  lastRenderAt_ = millis();
  viewDirty_ = false;
  renderedLatitude_ = gps.fixValid ? gps.latitude : NAN;
  renderedLongitude_ = gps.fixValid ? gps.longitude : NAN;

  const lv_color_t background = lv_color_hex(0x1B2738);
  for (size_t i = 0; i < WIDTH * HEIGHT; ++i) pixels_[i] = background;

  const double centerX = longitudeToWorld(centerLongitude_, zoom_);
  const double centerY = latitudeToWorld(centerLatitude_, zoom_);
  const int32_t left = static_cast<int32_t>(floor(centerX - WIDTH / 2.0));
  const int32_t top = static_cast<int32_t>(floor(centerY - HEIGHT / 2.0));
  const int32_t firstTileX = static_cast<int32_t>(floor(left / static_cast<double>(TILE_SIZE)));
  const int32_t firstTileY = static_cast<int32_t>(floor(top / static_cast<double>(TILE_SIZE)));
  // Enough tiles to cover the canvas plus the partial ones at both edges.
  const int columns = WIDTH / TILE_SIZE + 2;
  const int rows = HEIGHT / TILE_SIZE + 2;
  bool missingQueued = false;
  for (int row = 0; row < rows; ++row) {
    for (int column = 0; column < columns; ++column) {
      const int32_t tileX = firstTileX + column;
      const int32_t tileY = firstTileY + row;
      const int16_t screenX = tileX * TILE_SIZE - left;
      const int16_t screenY = tileY * TILE_SIZE - top;
      if (!renderTile(tileX, tileY, screenX, screenY) && !missingQueued) {
        pendingX_ = tileX;
        pendingY_ = tileY;
        downloadPending_ = true;
        missingQueued = true;
      }
    }
  }
  drawMarkers(gps);
  drawMeasure();
  ++revision_;
  return true;
}

void MapService::loop(const GpsStatus& gps) {
  if (downloadPending_ && WiFi.status() == WL_CONNECTED) {
    const int32_t x = pendingX_;
    const int32_t y = pendingY_;
    downloadPending_ = false;
    if (downloadTile(x, y)) render(gps, true);
  }
}

void MapService::drawMarker(int16_t x, int16_t y, uint16_t color, bool ownPosition) {
  const int radius = ownPosition ? 5 : 4;
  for (int dy = -radius; dy <= radius; ++dy) {
    for (int dx = -radius; dx <= radius; ++dx) {
      if (dx * dx + dy * dy > radius * radius) continue;
      const int px = x + dx;
      const int py = y + dy;
      if (px >= 0 && px < WIDTH && py >= 0 && py < HEIGHT) pixels_[py * WIDTH + px].full = color;
    }
  }
}

void MapService::drawMarkers(const GpsStatus& gps) {
  const double centerX = longitudeToWorld(centerLongitude_, zoom_);
  const double centerY = latitudeToWorld(centerLatitude_, zoom_);
  for (size_t i = 0; i < poiCount_; ++i) {
    const int16_t x = lround(longitudeToWorld(pois_[i].longitude, zoom_) - centerX + WIDTH / 2.0);
    const int16_t y = lround(latitudeToWorld(pois_[i].latitude, zoom_) - centerY + HEIGHT / 2.0);
    drawMarker(x, y, lv_color_hex(pois_[i].color).full, false);
  }
  if (gps.fixValid) {
    const int16_t x = lround(longitudeToWorld(gps.longitude, zoom_) - centerX + WIDTH / 2.0);
    const int16_t y = lround(latitudeToWorld(gps.latitude, zoom_) - centerY + HEIGHT / 2.0);
    drawMarker(x, y, lv_color_hex(0x24C8B1).full, true);
  }
}

void MapService::zoomBy(int8_t delta) {
  if (!serverCount_) return;
  zoom_ = constrain(static_cast<int>(zoom_) + delta,
                    servers_[activeServer_].minZoom, servers_[activeServer_].maxZoom);
  clearMeasure();  // Any view change discards a measurement.
  viewDirty_ = true;
}

void MapService::coordinateToPixel(double latitude, double longitude,
                                   int16_t& x, int16_t& y) const {
  x = static_cast<int16_t>(lround(longitudeToWorld(longitude, zoom_) -
                                  longitudeToWorld(centerLongitude_, zoom_) + WIDTH / 2.0));
  y = static_cast<int16_t>(lround(latitudeToWorld(latitude, zoom_) -
                                  latitudeToWorld(centerLatitude_, zoom_) + HEIGHT / 2.0));
}

void MapService::startMeasure() {
  measureActive_ = true;
  measureCount_ = 0;
  viewDirty_ = true;
  snprintf(status_, sizeof(status_), "Measure: pick the first point");
}

void MapService::clearMeasure() {
  if (!measureActive_ && !measureCount_) return;
  measureActive_ = false;
  measureCount_ = 0;
  viewDirty_ = true;
}

void MapService::addMeasurePoint(int16_t x, int16_t y) {
  if (!measureActive_) return;
  if (measureCount_ >= 2) measureCount_ = 0;  // A third click starts over.
  pixelToCoordinate(x, y, measureLatitude_[measureCount_], measureLongitude_[measureCount_]);
  ++measureCount_;
  viewDirty_ = true;
  if (measureCount_ < 2) {
    snprintf(status_, sizeof(status_), "Measure: pick the second point");
  } else {
    measureActive_ = false;  // Complete; the result stays until the view moves.
    snprintf(status_, sizeof(status_), "Distance %.0f m", measureDistanceMeters());
  }
}

double MapService::measureDistanceMeters() const {
  if (measureCount_ < 2) return 0.0;
  constexpr double EARTH_RADIUS_M = 6371008.8;  // IUGG mean radius.
  const double lat1 = measureLatitude_[0] * PI_D / 180.0;
  const double lat2 = measureLatitude_[1] * PI_D / 180.0;
  const double deltaLat = lat2 - lat1;
  const double deltaLon = (measureLongitude_[1] - measureLongitude_[0]) * PI_D / 180.0;
  const double a = sin(deltaLat / 2) * sin(deltaLat / 2) +
                   cos(lat1) * cos(lat2) * sin(deltaLon / 2) * sin(deltaLon / 2);
  return 2.0 * EARTH_RADIUS_M * atan2(sqrt(a), sqrt(1.0 - a));
}

bool MapService::measureMidpointPixel(int16_t& x, int16_t& y) const {
  if (measureCount_ < 2) return false;
  int16_t x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  coordinateToPixel(measureLatitude_[0], measureLongitude_[0], x0, y0);
  coordinateToPixel(measureLatitude_[1], measureLongitude_[1], x1, y1);
  x = static_cast<int16_t>((x0 + x1) / 2);
  y = static_cast<int16_t>((y0 + y1) / 2);
  return true;
}

void MapService::drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color) {
  // Bresenham; the canvas buffer has no drawing primitives of its own.
  int dx = abs(x1 - x0);
  int dy = -abs(y1 - y0);
  int stepX = x0 < x1 ? 1 : -1;
  int stepY = y0 < y1 ? 1 : -1;
  int error = dx + dy;
  while (true) {
    if (x0 >= 0 && x0 < WIDTH && y0 >= 0 && y0 < HEIGHT) {
      pixels_[y0 * WIDTH + x0].full = color;
      // Two pixels wide so the line stays visible on the map texture.
      if (y0 + 1 < HEIGHT) pixels_[(y0 + 1) * WIDTH + x0].full = color;
    }
    if (x0 == x1 && y0 == y1) break;
    const int doubled = 2 * error;
    if (doubled >= dy) { error += dy; x0 += stepX; }
    if (doubled <= dx) { error += dx; y0 += stepY; }
  }
}

void MapService::drawMeasure() {
  if (!measureCount_) return;
  const uint16_t color = lv_color_hex(0xFFD166).full;
  int16_t x0 = 0, y0 = 0;
  coordinateToPixel(measureLatitude_[0], measureLongitude_[0], x0, y0);
  if (measureCount_ >= 2) {
    int16_t x1 = 0, y1 = 0;
    coordinateToPixel(measureLatitude_[1], measureLongitude_[1], x1, y1);
    drawLine(x0, y0, x1, y1, color);
    drawMarker(x1, y1, color, false);
  }
  drawMarker(x0, y0, color, false);
}

void MapService::pixelToCoordinate(int16_t x, int16_t y, double& latitude,
                                   double& longitude) const {
  const double worldX = longitudeToWorld(centerLongitude_, zoom_) + (x - WIDTH / 2.0);
  const double worldY = latitudeToWorld(centerLatitude_, zoom_) + (y - HEIGHT / 2.0);
  longitude = worldToLongitude(worldX, zoom_);
  latitude = worldToLatitude(worldY, zoom_);
}

bool MapService::addPoi(const char* name, double latitude, double longitude, uint32_t color) {
  if (!name || !name[0] || poiCount_ >= MAX_POIS) {
    snprintf(status_, sizeof(status_), "POI list is full");
    return false;
  }
  Poi entry{};
  // Quotes and backslashes would break the simple YAML reader, so drop them.
  size_t written = 0;
  for (const char* p = name; *p && written + 1 < sizeof(entry.name); ++p) {
    if (*p == '"' || *p == '\\') continue;
    entry.name[written++] = *p;
  }
  entry.name[written] = '\0';
  if (!entry.name[0]) return false;
  entry.latitude = latitude;
  entry.longitude = longitude;
  entry.color = color;
  pois_[poiCount_++] = entry;
  viewDirty_ = true;

  bool ok = false;
  if (sdMounted_ || mount()) {
    if (spiMutex_) xSemaphoreTake(spiMutex_, portMAX_DELAY);
    ensureDirectory("/poi");
    File file = SD.open("/poi/user.yaml", FILE_APPEND);
    if (file) {
      file.print("- name: \"");
      file.print(entry.name);
      file.println("\"");
      file.print("  latitude: ");
      file.println(String(entry.latitude, 6));
      file.print("  longitude: ");
      file.println(String(entry.longitude, 6));
      char colorText[12];
      snprintf(colorText, sizeof(colorText), "\"#%06lX\"",
               static_cast<unsigned long>(entry.color & 0xFFFFFF));
      file.print("  color: ");
      file.println(colorText);
      file.flush();
      ok = file.getWriteError() == 0;
      file.close();
    }
    if (spiMutex_) xSemaphoreGive(spiMutex_);
  }
  snprintf(status_, sizeof(status_), ok ? "POI saved: %s" : "POI added, SD write failed: %s",
           entry.name);
  return ok;
}

void MapService::zoomAtPixel(int16_t x, int16_t y, int8_t delta) {
  if (!serverCount_) return;
  // Shift the centre onto the requested pixel first, then zoom around it.
  const double worldX = longitudeToWorld(centerLongitude_, zoom_) + (x - WIDTH / 2.0);
  const double worldY = latitudeToWorld(centerLatitude_, zoom_) + (y - HEIGHT / 2.0);
  centerLongitude_ = worldToLongitude(worldX, zoom_);
  centerLatitude_ = worldToLatitude(worldY, zoom_);
  centeredFromGps_ = true;
  zoomBy(delta);  // Marks the view dirty.
}

void MapService::nextServer() {
  if (serverCount_ < 2) return;
  const uint8_t previous = activeServer_;
  do {
    activeServer_ = (activeServer_ + 1) % serverCount_;
  } while (activeServer_ != previous &&
           (!servers_[activeServer_].enabled || !servers_[activeServer_].url[0]));
  zoom_ = constrain(zoom_, servers_[activeServer_].minZoom, servers_[activeServer_].maxZoom);
  clearMeasure();  // Any view change discards a measurement.
  viewDirty_ = true;
}

void MapService::centerOnGps(const GpsStatus& gps) {
  if (!gps.fixValid) return;
  centerLatitude_ = gps.latitude;
  centerLongitude_ = gps.longitude;
  centeredFromGps_ = true;
  clearMeasure();  // Any view change discards a measurement.
  viewDirty_ = true;
}

void MapService::panPixels(int16_t dx, int16_t dy) {
  double x = longitudeToWorld(centerLongitude_, zoom_) + dx;
  double y = latitudeToWorld(centerLatitude_, zoom_) + dy;
  centerLongitude_ = worldToLongitude(x, zoom_);
  centerLatitude_ = worldToLatitude(y, zoom_);
  centeredFromGps_ = true;
  clearMeasure();  // Any view change discards a measurement.
  viewDirty_ = true;
}
