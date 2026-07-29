#pragma once

#include <Arduino.h>

namespace Board {
constexpr uint8_t POWER_ENABLE = 10;
constexpr uint8_t BATTERY_ADC = 4;

constexpr uint8_t I2C_SDA = 18;
constexpr uint8_t I2C_SCL = 8;
constexpr uint8_t KEYBOARD_INT = 46;
constexpr uint8_t KEYBOARD_ADDR = 0x55;
constexpr uint8_t TOUCH_INT = 16;  // GT911 on the original T-Deck; absent on T-Deck Plus.

constexpr uint8_t SPI_MOSI = 41;
constexpr uint8_t SPI_MISO = 38;
constexpr uint8_t SPI_SCK = 40;
constexpr uint8_t TFT_CS = 12;
constexpr uint8_t TFT_DC = 11;
constexpr uint8_t TFT_BACKLIGHT = 42;
constexpr uint8_t SD_CS = 39;

constexpr uint8_t LORA_CS = 9;
constexpr uint8_t LORA_DIO1 = 45;
constexpr uint8_t LORA_RST = 17;
constexpr uint8_t LORA_BUSY = 13;

// T-Deck Plus MIA-M10Q: module TX feeds ESP RX on 44; ESP TX feeds module RX on 43.
constexpr uint8_t GPS_RX = 44;
constexpr uint8_t GPS_TX = 43;
constexpr uint32_t GPS_BAUD = 9600;

// LilyGO's factory test maps these as right, up, left, down.
constexpr uint8_t TRACKBALL_RIGHT = 2;  // BOARD_TBOX_G02
constexpr uint8_t TRACKBALL_UP = 3;     // BOARD_TBOX_G01
constexpr uint8_t TRACKBALL_LEFT = 1;   // BOARD_TBOX_G04
constexpr uint8_t TRACKBALL_DOWN = 15;  // BOARD_TBOX_G03
constexpr uint8_t TRACKBALL_CLICK = 0;  // Also the ESP32-S3 BOOT strap.

constexpr uint16_t DISPLAY_WIDTH = 320;
constexpr uint16_t DISPLAY_HEIGHT = 240;
// ST7789 SPI clock. 80 MHz halves the flush time versus the conservative
// 40 MHz. If the panel shows tearing, noise or wrong colours, drop this back
// to 40000000 first -- it is the most likely culprit of any display artefact.
constexpr uint32_t DISPLAY_SPI_HZ = 80000000;
}  // namespace Board
