#include "DisplayManager.h"

#include <esp_heap_caps.h>

DisplayManager* DisplayManager::instance_ = nullptr;

namespace {
// How long a flush waits for the shared SPI bus before dropping the frame.
// Long enough to ride out the short holds of the SD card and the map renderer,
// far short of a LoRaWAN send/receive cycle.
constexpr uint32_t BUS_WAIT_MS = 20;
}  // namespace

bool DisplayManager::begin(SemaphoreHandle_t spiMutex) {
  instance_ = this;
  spiMutex_ = spiMutex;

  pinMode(Board::TFT_BACKLIGHT, OUTPUT);
  digitalWrite(Board::TFT_BACKLIGHT, LOW);

  bus_ = new Arduino_ESP32SPI(Board::TFT_DC, Board::TFT_CS, Board::SPI_SCK,
                              Board::SPI_MOSI, Board::SPI_MISO);
  // The T-Deck uses an IPS ST7789 panel.  Arduino_GFX needs the IPS flag so
  // the controller's display inversion is configured correctly; without it,
  // LVGL's dark palette is shown inverted (white background, black text).
  gfx_ = new Arduino_ST7789(bus_, GFX_NOT_DEFINED, 1, true);
  if (!bus_ || !gfx_ || !gfx_->begin(Board::DISPLAY_SPI_HZ)) return false;
  gfx_->fillScreen(RGB565_BLACK);

  lv_init();
  // LVGL renders pixel by pixel into this buffer, so it belongs in internal
  // SRAM: PSRAM is several times slower for that access pattern. A second
  // buffer would only help with an asynchronous flush; draw16bitBeRGBBitmap
  // blocks until the transfer is done, so one buffer is used and the internal
  // RAM saved. PSRAM remains the fallback if internal DMA memory is exhausted.
  constexpr size_t PIXELS = Board::DISPLAY_WIDTH * 24;
  constexpr size_t BYTES = PIXELS * sizeof(lv_color_t);
  buffer1_ = static_cast<lv_color_t*>(
      heap_caps_malloc(BYTES, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA));
  if (!buffer1_) {
    buffer1_ = static_cast<lv_color_t*>(heap_caps_malloc(BYTES, MALLOC_CAP_SPIRAM));
    Serial.println("Display: draw buffer fell back to PSRAM (slower rendering)");
  }
  if (!buffer1_) return false;

  lv_disp_draw_buf_init(&drawBuffer_, buffer1_, nullptr, PIXELS);
  lv_disp_drv_init(&displayDriver_);
  displayDriver_.hor_res = Board::DISPLAY_WIDTH;
  displayDriver_.ver_res = Board::DISPLAY_HEIGHT;
  displayDriver_.flush_cb = flushCallback;
  displayDriver_.draw_buf = &drawBuffer_;
  lv_disp_drv_register(&displayDriver_);

  previousTick_ = millis();
  setBrightness(powerSettings_.brightness);
  appliedBrightness_ = powerSettings_.brightness;
  return true;
}

uint32_t DisplayManager::loop(uint32_t lastActivityMs) {
  const uint32_t now = millis();
  lv_tick_inc(now - previousTick_);
  previousTick_ = now;
  // Dropped frames leave the panel showing stale content, so repaint everything
  // as soon as the bus is available. Testing the mutex without holding it is
  // enough: this is the only task that draws.
  if (redrawPending_ && (!spiMutex_ || xSemaphoreTake(spiMutex_, 0) == pdTRUE)) {
    if (spiMutex_) xSemaphoreGive(spiMutex_);
    redrawPending_ = false;
    lv_obj_invalidate(lv_scr_act());
  }
  const uint32_t nextTimerMs = lv_timer_handler();

  uint8_t target = powerSettings_.brightness;
  if (powerSettings_.energySaving) {
    const uint32_t idleMs = now - lastActivityMs;
    const uint32_t offMs = static_cast<uint32_t>(powerSettings_.screenOffSeconds) * 1000U;
    if (idleMs >= offMs) target = 0;
    else if (idleMs >= offMs / 2U) {
      target = powerSettings_.brightness / 4U;
      if (target < 1) target = 1;
    }
  }
  if (target != appliedBrightness_) {
    setBrightness(target);
    appliedBrightness_ = target;
  }
  return nextTimerMs;
}

void DisplayManager::setPowerSettings(const DisplaySettings& settings) {
  powerSettings_ = settings;
  if (powerSettings_.brightness < 1 || powerSettings_.brightness > 16) {
    powerSettings_.brightness = 12;
  }
  appliedBrightness_ = UINT8_MAX;  // Apply on the next loop iteration.
}

void DisplayManager::setBrightness(uint8_t value) {
  static uint8_t level = 0;
  constexpr uint8_t STEPS = 16;
  value = min(value, STEPS);
  if (value == 0) {
    digitalWrite(Board::TFT_BACKLIGHT, LOW);
    delay(3);
    level = 0;
    return;
  }
  if (level == 0) {
    digitalWrite(Board::TFT_BACKLIGHT, HIGH);
    level = STEPS;
    delayMicroseconds(30);
  }
  const int from = STEPS - level;
  const int to = STEPS - value;
  const int pulses = (STEPS + to - from) % STEPS;
  for (int i = 0; i < pulses; ++i) {
    digitalWrite(Board::TFT_BACKLIGHT, LOW);
    digitalWrite(Board::TFT_BACKLIGHT, HIGH);
  }
  level = value;
}

void DisplayManager::flushCallback(lv_disp_drv_t* display, const lv_area_t* area,
                                   lv_color_t* colors) {
  if (!instance_ || !instance_->gfx_) {
    lv_disp_flush_ready(display);
    return;
  }
  const uint16_t width = area->x2 - area->x1 + 1;
  const uint16_t height = area->y2 - area->y1 + 1;
  // The LoRaWAN task owns the shared SPI bus for a whole uplink cycle, which
  // includes waiting out RX1 and RX2 -- several seconds. Blocking here would
  // stall the entire main loop with it (input, web server, uplink feedback), so
  // give up on the frame instead and repaint once the bus is free again.
  // LVGL flushes one horizontal band at a time. Once a band has been given up,
  // the frame is incomplete anyway, so the remaining bands do not wait again.
  const TickType_t wait = instance_->redrawPending_ ? 0 : pdMS_TO_TICKS(BUS_WAIT_MS);
  if (instance_->spiMutex_ && xSemaphoreTake(instance_->spiMutex_, wait) != pdTRUE) {
    instance_->redrawPending_ = true;
    lv_disp_flush_ready(display);
    return;
  }
  // LV_COLOR_16_SWAP=1 means the buffer is already big-endian: push it as-is.
  instance_->gfx_->draw16bitBeRGBBitmap(area->x1, area->y1,
                                        reinterpret_cast<uint16_t*>(colors), width, height);
  if (instance_->spiMutex_) xSemaphoreGive(instance_->spiMutex_);
  lv_disp_flush_ready(display);
}
