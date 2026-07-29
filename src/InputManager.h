#pragma once

#include <TouchDrvGT911.hpp>
#include <lvgl.h>

#include "BoardConfig.h"

class InputManager {
 public:
  bool begin(lv_group_t* group);
  bool touchAvailable() const { return touchAvailable_; }
  bool keyboardAvailable() const { return keyboardAvailable_; }
  uint32_t lastActivityMs() const { return lastActivityMs_; }

 private:
  static void trackballRead(lv_indev_drv_t* driver, lv_indev_data_t* data);
  static void touchRead(lv_indev_drv_t* driver, lv_indev_data_t* data);
  static void keyboardRead(lv_indev_drv_t* driver, lv_indev_data_t* data);
  uint32_t readKeyboardKey();

  TouchDrvGT911 touch_;
  bool touchAvailable_ = false;
  bool keyboardAvailable_ = false;
  int16_t pointerX_ = Board::DISPLAY_WIDTH / 2;
  int16_t pointerY_ = Board::DISPLAY_HEIGHT / 2;
  bool lastDirections_[4] = {true, true, true, true};
  uint32_t lastKeyboardPoll_ = 0;
  uint32_t lastActivityMs_ = 0;
  bool lastTrackballPressed_ = false;
  static InputManager* instance_;
};
