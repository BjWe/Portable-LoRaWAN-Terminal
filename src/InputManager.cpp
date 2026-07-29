#include "InputManager.h"

#include <Wire.h>

InputManager* InputManager::instance_ = nullptr;

bool InputManager::begin(lv_group_t* group) {
  instance_ = this;
  lastActivityMs_ = millis();

  pinMode(Board::TRACKBALL_RIGHT, INPUT_PULLUP);
  pinMode(Board::TRACKBALL_UP, INPUT_PULLUP);
  pinMode(Board::TRACKBALL_LEFT, INPUT_PULLUP);
  pinMode(Board::TRACKBALL_DOWN, INPUT_PULLUP);
  pinMode(Board::TRACKBALL_CLICK, INPUT_PULLUP);
  pinMode(Board::KEYBOARD_INT, INPUT_PULLUP);
  pinMode(Board::TOUCH_INT, INPUT);

  Wire.begin(Board::I2C_SDA, Board::I2C_SCL, 400000);
  delay(50);

  Wire.beginTransmission(Board::KEYBOARD_ADDR);
  keyboardAvailable_ = Wire.endTransmission() == 0;

  touch_.setPins(-1, Board::TOUCH_INT);
  touchAvailable_ = touch_.begin(Wire, GT911_SLAVE_ADDRESS_L);
  if (touchAvailable_) {
    touch_.setMaxCoordinates(Board::DISPLAY_WIDTH, Board::DISPLAY_HEIGHT);
    touch_.setSwapXY(true);
    touch_.setMirrorXY(false, true);
  }

  static lv_indev_drv_t trackballDriver;
  lv_indev_drv_init(&trackballDriver);
  trackballDriver.type = LV_INDEV_TYPE_POINTER;
  trackballDriver.read_cb = trackballRead;
  lv_indev_t* trackball = lv_indev_drv_register(&trackballDriver);
  lv_indev_set_group(trackball, group);

  lv_obj_t* cursor = lv_obj_create(lv_scr_act());
  lv_obj_remove_style_all(cursor);
  lv_obj_set_size(cursor, 9, 9);
  lv_obj_set_style_radius(cursor, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(cursor, lv_color_hex(0xF7FBFF), 0);
  lv_obj_set_style_bg_opa(cursor, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(cursor, lv_color_hex(0x1F2937), 0);
  lv_obj_set_style_border_width(cursor, 2, 0);
  lv_indev_set_cursor(trackball, cursor);

  if (touchAvailable_) {
    static lv_indev_drv_t touchDriver;
    lv_indev_drv_init(&touchDriver);
    touchDriver.type = LV_INDEV_TYPE_POINTER;
    touchDriver.read_cb = touchRead;
    lv_indev_t* touch = lv_indev_drv_register(&touchDriver);
    lv_indev_set_group(touch, group);
  }

  if (keyboardAvailable_) {
    static lv_indev_drv_t keyboardDriver;
    lv_indev_drv_init(&keyboardDriver);
    keyboardDriver.type = LV_INDEV_TYPE_KEYPAD;
    keyboardDriver.read_cb = keyboardRead;
    lv_indev_t* keyboard = lv_indev_drv_register(&keyboardDriver);
    lv_indev_set_group(keyboard, group);
  }
  return true;
}

void InputManager::trackballRead(lv_indev_drv_t*, lv_indev_data_t* data) {
  if (!instance_) return;
  constexpr uint8_t pins[4] = {Board::TRACKBALL_RIGHT, Board::TRACKBALL_UP,
                                Board::TRACKBALL_LEFT, Board::TRACKBALL_DOWN};
  constexpr int8_t dx[4] = {8, 0, -8, 0};
  constexpr int8_t dy[4] = {0, -8, 0, 8};
  for (uint8_t i = 0; i < 4; ++i) {
    const bool current = digitalRead(pins[i]);
    if (!current && instance_->lastDirections_[i]) {
      instance_->pointerX_ = constrain(instance_->pointerX_ + dx[i], 0, Board::DISPLAY_WIDTH - 1);
      instance_->pointerY_ = constrain(instance_->pointerY_ + dy[i], 0, Board::DISPLAY_HEIGHT - 1);
      instance_->lastActivityMs_ = millis();
    }
    instance_->lastDirections_[i] = current;
  }
  data->point.x = instance_->pointerX_;
  data->point.y = instance_->pointerY_;
  const bool pressed = digitalRead(Board::TRACKBALL_CLICK) == LOW;
  if (pressed && !instance_->lastTrackballPressed_) instance_->lastActivityMs_ = millis();
  instance_->lastTrackballPressed_ = pressed;
  data->state = pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

void InputManager::touchRead(lv_indev_drv_t*, lv_indev_data_t* data) {
  data->state = LV_INDEV_STATE_RELEASED;
  if (!instance_ || !instance_->touchAvailable_ || !instance_->touch_.isPressed()) return;
  int16_t x = 0;
  int16_t y = 0;
  if (instance_->touch_.getPoint(&x, &y, 1) > 0) {
    instance_->lastActivityMs_ = millis();
    data->point.x = constrain(x, 0, Board::DISPLAY_WIDTH - 1);
    data->point.y = constrain(y, 0, Board::DISPLAY_HEIGHT - 1);
    data->state = LV_INDEV_STATE_PRESSED;
  }
}

uint32_t InputManager::readKeyboardKey() {
  if (!keyboardAvailable_ || millis() - lastKeyboardPoll_ < 12) return 0;
  lastKeyboardPoll_ = millis();
  Wire.requestFrom(Board::KEYBOARD_ADDR, static_cast<uint8_t>(1));
  if (!Wire.available()) return 0;
  const uint8_t value = Wire.read();
  if (value == '\r' || value == '\n') return LV_KEY_ENTER;
  if (value == 0x08) return LV_KEY_BACKSPACE;
  if (value == 0x0C) return LV_KEY_ESC;  // ALT+C from LilyGO keyboard firmware.
  return value;
}

void InputManager::keyboardRead(lv_indev_drv_t*, lv_indev_data_t* data) {
  static uint32_t lastKey = 0;
  const uint32_t key = instance_ ? instance_->readKeyboardKey() : 0;
  if (key) {
    instance_->lastActivityMs_ = millis();
    lastKey = key;
    data->state = LV_INDEV_STATE_PRESSED;
  } else {
    data->state = LV_INDEV_STATE_RELEASED;
  }
  data->key = lastKey;
}
