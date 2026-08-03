#pragma once

#include "BoardConfig.h"

// Central layout metrics for the LVGL interface. Everything that depends on the
// navigation bar heights is derived here, so changing a bar height reflows the
// map canvas, the log view and the tab pages without touching them by hand.
namespace UiLayout {

// Bottom navigation bar (Home / TX / Board / RX / GPS / Map / System).
constexpr uint16_t TAB_BAR_HEIGHT = 26;

// Sub-tab bar inside the System tab (LoRa / WiFi / Log).
constexpr uint16_t SUB_TAB_BAR_HEIGHT = 24;

// Padding used inside ordinary tab pages.
constexpr uint16_t TAB_PADDING = 7;

// Usable area of a top-level tab page.
constexpr uint16_t TAB_CONTENT_WIDTH = Board::DISPLAY_WIDTH;
constexpr uint16_t TAB_CONTENT_HEIGHT = Board::DISPLAY_HEIGHT - TAB_BAR_HEIGHT;

// Usable area of a System sub-tab page.
constexpr uint16_t SUB_TAB_CONTENT_HEIGHT = TAB_CONTENT_HEIGHT - SUB_TAB_BAR_HEIGHT;

// Height of the buttons on the bottom row of a page (Clear, Save, ...).
constexpr uint16_t ACTION_BUTTON_HEIGHT = 32;

// Transient uplink notification floating above the tab bar. Two text lines
// (montserrat 12 + 10) plus the card padding.
constexpr uint16_t SNACKBAR_HEIGHT = 46;

// Gap between the snackbar and the tab bar below it.
constexpr uint16_t SNACKBAR_MARGIN = 6;

// The log text area fills its sub-tab minus padding, the action button row and
// the SD status line below it.
constexpr uint16_t LOG_AREA_HEIGHT =
    SUB_TAB_CONTENT_HEIGHT - 2 * TAB_PADDING - ACTION_BUTTON_HEIGHT - 8;

// Catch bar heights that would leave nothing to draw in, at compile time
// instead of as a broken layout on the device.
static_assert(TAB_BAR_HEIGHT + SUB_TAB_BAR_HEIGHT < Board::DISPLAY_HEIGHT,
              "Navigation bars leave no room for tab content");
static_assert(TAB_CONTENT_HEIGHT >= 120, "Bottom navigation bar is too tall");
static_assert(LOG_AREA_HEIGHT >= 40, "Bar heights leave the log view unusably small");

}  // namespace UiLayout
