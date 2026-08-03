#pragma once

#include <Arduino_GFX_Library.h>
#include <lvgl.h>

#include "BoardConfig.h"
#include "Models.h"

class DisplayManager {
 public:
  bool begin(SemaphoreHandle_t spiMutex);
  // Returns LVGL's hint for how many ms may pass before the next timer is due.
  uint32_t loop(uint32_t lastActivityMs);
  void setBrightness(uint8_t level);
  void setPowerSettings(const DisplaySettings& settings);

 private:
  static void flushCallback(lv_disp_drv_t* display, const lv_area_t* area, lv_color_t* colors);

  Arduino_DataBus* bus_ = nullptr;
  Arduino_GFX* gfx_ = nullptr;
  SemaphoreHandle_t spiMutex_ = nullptr;
  lv_disp_draw_buf_t drawBuffer_{};
  lv_disp_drv_t displayDriver_{};
  lv_color_t* buffer1_ = nullptr;
  uint32_t previousTick_ = 0;
  // Set when a flush had to be dropped because another SPI user held the bus.
  bool redrawPending_ = false;
  DisplaySettings powerSettings_{};
  uint8_t appliedBrightness_ = UINT8_MAX;
  static DisplayManager* instance_;
};
