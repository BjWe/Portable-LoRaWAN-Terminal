#include "Ui.h"

#include <cctype>
#include <cstring>

#include "AppInfo.h"
#include "BoardConfig.h"
#include "UiLayout.h"

Ui* Ui::instance_ = nullptr;

namespace {
lv_color_t BACKGROUND = LV_COLOR_MAKE(0x0B, 0x12, 0x20);
lv_color_t CARD = LV_COLOR_MAKE(0x16, 0x22, 0x35);
lv_color_t TEXT = LV_COLOR_MAKE(0xFF, 0xFF, 0xFF);
constexpr lv_color_t PRIMARY = LV_COLOR_MAKE(0x24, 0xC8, 0xB1);
constexpr lv_color_t ACCENT = LV_COLOR_MAKE(0x4F, 0x7C, 0xFF);
lv_color_t TEXT_MUTED = LV_COLOR_MAKE(0x98, 0xA7, 0xBC);
constexpr lv_color_t ERROR = LV_COLOR_MAKE(0xF0, 0x5D, 0x6C);

void setPalette(bool dark) {
  BACKGROUND = dark ? lv_color_hex(0x0B1220) : lv_color_hex(0xF3F6FA);
  CARD = dark ? lv_color_hex(0x162235) : lv_color_hex(0xFFFFFF);
  TEXT = dark ? lv_color_hex(0xFFFFFF) : lv_color_hex(0x172033);
  TEXT_MUTED = dark ? lv_color_hex(0x98A7BC) : lv_color_hex(0x526078);
}

bool encodeTxBoardValue(const char* text, PayloadMode mode, uint8_t* output, uint8_t& length) {
  if (mode == PayloadMode::ASCII) {
    const size_t size = strlen(text);
    if (size > 255) return false;
    memcpy(output, text, size);
    length = static_cast<uint8_t>(size);
    return true;
  }
  length = 0;
  int high = -1;
  for (const char* cursor = text; *cursor; ++cursor) {
    if (isspace(static_cast<unsigned char>(*cursor)) || *cursor == ':' || *cursor == '-') continue;
    if (!isxdigit(static_cast<unsigned char>(*cursor))) return false;
    const int nibble = isdigit(static_cast<unsigned char>(*cursor)) ? *cursor - '0'
                       : toupper(static_cast<unsigned char>(*cursor)) - 'A' + 10;
    if (high < 0) high = nibble;
    else {
      output[length++] = static_cast<uint8_t>((high << 4) | nibble);
      high = -1;
    }
  }
  return high < 0;
}

// Tab order created in createInterface(); used to refresh only what is visible.
enum Tab : uint16_t {
  TAB_HOME = 0, TAB_TRANSMIT, TAB_BOARD, TAB_RECEIVE, TAB_GPS, TAB_MAP, TAB_SYSTEM
};

// Sub-tabs of the System tab, created in createSystem().
enum SystemTab : uint16_t {
  SYSTEM_TAB_LORA = 0, SYSTEM_TAB_WIFI, SYSTEM_TAB_DISPLAY, SYSTEM_TAB_SD, SYSTEM_TAB_LOG
};

// LVGL invalidates (and therefore redraws + re-flushes over SPI) on every
// set_text/set_style call, even when the value is unchanged. The periodic
// refreshes rewrite the same values several times per second, so compare first.
void setLabelText(lv_obj_t* label, const char* text) {
  if (!label || !text) return;
  const char* current = lv_label_get_text(label);
  if (current && strcmp(current, text) == 0) return;
  lv_label_set_text(label, text);
}

void setTextColor(lv_obj_t* object, lv_color_t color) {
  if (!object) return;
  if (lv_obj_get_style_text_color(object, LV_PART_MAIN).full == color.full) return;
  lv_obj_set_style_text_color(object, color, 0);
}

void setBgColor(lv_obj_t* object, lv_color_t color) {
  if (!object) return;
  if (lv_obj_get_style_bg_color(object, LV_PART_MAIN).full == color.full) return;
  lv_obj_set_style_bg_color(object, color, 0);
}

void styleCard(lv_obj_t* object) {
  lv_obj_set_style_bg_color(object, CARD, 0);
  lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(object, 0, 0);
  lv_obj_set_style_radius(object, 10, 0);
  lv_obj_set_style_pad_all(object, 8, 0);
  lv_obj_set_style_shadow_width(object, 0, 0);
  // Cards hold fixed content and must never scroll themselves; otherwise they
  // trap gestures inside the tab's scroll view (a scroll view in a scroll view).
  lv_obj_clear_flag(object, LV_OBJ_FLAG_SCROLLABLE);
}

lv_obj_t* label(lv_obj_t* parent, const char* text, const lv_font_t* font,
                lv_color_t color) {
  lv_obj_t* object = lv_label_create(parent);
  lv_label_set_text(object, text);
  lv_obj_set_style_text_font(object, font, 0);
  lv_obj_set_style_text_color(object, color, 0);
  return object;
}
lv_obj_t* label(lv_obj_t* parent, const char* text, const lv_font_t* font) {
  return label(parent, text, font, TEXT);
}
}  // namespace

Ui::Ui(ConfigStore& store, PacketLog& log, LoRaWanService& radio, GpsService& gps,
       MapService& map)
    : store_(store), log_(log), radio_(radio), gps_(gps), map_(map) {}

bool Ui::begin(const AppConfig& config) {
  instance_ = this;
  config_ = config;
  wifiSettings_ = store_.loadWifiSettings();
  displaySettings_ = store_.loadDisplaySettings();
  txBoardSettings_ = store_.loadTxBoardSettings();
  pinMode(Board::BATTERY_ADC, INPUT);
  analogReadResolution(12);
  analogSetPinAttenuation(Board::BATTERY_ADC, ADC_11db);
  group_ = lv_group_create();
  if (!group_) return false;
  lv_group_set_default(group_);

  showSplash();
  createInterface();
  return true;
}

void Ui::showSplash() {
  lv_obj_t* screen = lv_scr_act();
  lv_obj_set_style_bg_color(screen, lv_color_hex(0x07101D), 0);
  lv_obj_set_style_bg_grad_color(screen, lv_color_hex(0x102844), 0);
  lv_obj_set_style_bg_grad_dir(screen, LV_GRAD_DIR_VER, 0);
  lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);

  lv_obj_t* panel = lv_obj_create(screen);
  lv_obj_set_size(panel, 292, 192);
  lv_obj_center(panel);
  lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(panel, lv_color_hex(0x102238), 0);
  lv_obj_set_style_bg_grad_color(panel, lv_color_hex(0x132D48), 0);
  lv_obj_set_style_bg_grad_dir(panel, LV_GRAD_DIR_HOR, 0);
  lv_obj_set_style_bg_opa(panel, LV_OPA_90, 0);
  lv_obj_set_style_border_color(panel, lv_color_hex(0x27516D), 0);
  lv_obj_set_style_border_width(panel, 1, 0);
  lv_obj_set_style_radius(panel, 18, 0);
  lv_obj_set_style_shadow_color(panel, lv_color_hex(0x000000), 0);
  lv_obj_set_style_shadow_opa(panel, LV_OPA_30, 0);
  lv_obj_set_style_shadow_width(panel, 18, 0);

  lv_obj_t* mark = lv_obj_create(panel);
  lv_obj_set_size(mark, 62, 62);
  lv_obj_align(mark, LV_ALIGN_TOP_MID, 0, 8);
  lv_obj_clear_flag(mark, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(mark, PRIMARY, 0);
  lv_obj_set_style_bg_grad_color(mark, ACCENT, 0);
  lv_obj_set_style_bg_grad_dir(mark, LV_GRAD_DIR_HOR, 0);
  lv_obj_set_style_border_width(mark, 0, 0);
  lv_obj_set_style_radius(mark, 18, 0);
  lv_obj_set_style_shadow_color(mark, PRIMARY, 0);
  lv_obj_set_style_shadow_opa(mark, LV_OPA_30, 0);
  lv_obj_set_style_shadow_width(mark, 14, 0);
  lv_obj_t* markText = label(mark, "LoRa", &lv_font_montserrat_16,
                             lv_color_hex(0x06131A));
  lv_obj_center(markText);

  lv_obj_t* title = label(panel, "PORTABLE", &lv_font_montserrat_20,
                          lv_color_white());
  lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 82);
  lv_obj_t* subtitle = label(panel, "LoRaWAN TERMINAL", &lv_font_montserrat_12,
                             lv_color_hex(0x98A7BC));
  lv_obj_set_style_text_letter_space(subtitle, 2, 0);
  lv_obj_align(subtitle, LV_ALIGN_TOP_MID, 0, 111);

  lv_obj_t* rule = lv_obj_create(panel);
  lv_obj_remove_style_all(rule);
  lv_obj_set_size(rule, 94, 2);
  lv_obj_set_style_bg_color(rule, PRIMARY, 0);
  lv_obj_set_style_bg_opa(rule, LV_OPA_60, 0);
  lv_obj_set_style_radius(rule, LV_RADIUS_CIRCLE, 0);
  lv_obj_align(rule, LV_ALIGN_TOP_MID, 0, 137);

  lv_obj_t* version = label(panel, "BUILD v" APP_VERSION_FULL, &lv_font_montserrat_10,
                            lv_color_hex(0x6F829A));
  lv_obj_set_style_text_letter_space(version, 1, 0);
  lv_obj_align(version, LV_ALIGN_BOTTOM_MID, 0, -5);

  lv_refr_now(lv_disp_get_default());
  delay(1000);
  lv_obj_clean(screen);
}

void Ui::createInterface() {
  setPalette(displaySettings_.darkMode);
  lv_theme_t* theme = lv_theme_default_init(nullptr, PRIMARY, ACCENT,
                                             displaySettings_.darkMode,
                                             &lv_font_montserrat_12);
  lv_disp_set_theme(nullptr, theme);
  lv_obj_set_style_bg_color(lv_scr_act(), BACKGROUND, 0);
  lv_obj_set_style_text_color(lv_scr_act(), TEXT, 0);

  lv_obj_t* tabs = lv_tabview_create(lv_scr_act(), LV_DIR_BOTTOM, UiLayout::TAB_BAR_HEIGHT);
  rootTabs_ = tabs;
  lv_obj_set_size(tabs, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_bg_color(tabs, BACKGROUND, 0);
  lv_obj_set_style_bg_opa(tabs, LV_OPA_COVER, 0);
  lv_obj_t* tabContent = lv_tabview_get_content(tabs);
  lv_obj_set_style_pad_all(tabContent, 0, 0);
  // The tabview content is a horizontally scrolling snap container (swipe to
  // change tabs). It would claim any drag that starts on a child once the
  // scroll threshold is passed, killing the map's pan gesture. Tabs are
  // selected via the tab bar / trackball anyway, so drop the swipe.
  lv_obj_clear_flag(tabContent, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t* tabButtons = lv_tabview_get_tab_btns(tabs);
  lv_obj_set_style_text_font(tabButtons, &lv_font_montserrat_10, LV_PART_ITEMS);
  lv_obj_set_style_pad_all(tabButtons, 0, LV_PART_ITEMS);
  lv_obj_add_event_cb(tabs, tabChangeEvent, LV_EVENT_VALUE_CHANGED, nullptr);

  lv_obj_t* home = lv_tabview_add_tab(tabs, "Home");
  lv_obj_t* transmit = lv_tabview_add_tab(tabs, "TX");
  lv_obj_t* txBoard = lv_tabview_add_tab(tabs, "Board");
  lv_obj_t* receive = lv_tabview_add_tab(tabs, "RX");
  lv_obj_t* gps = lv_tabview_add_tab(tabs, "GPS");
  lv_obj_t* map = lv_tabview_add_tab(tabs, "Map");
  lv_obj_t* system = lv_tabview_add_tab(tabs, "System");

  createHome(home);
  createTransmit(transmit);
  createTxBoard(txBoard);
  createReceive(receive);
  createGps(gps);
  createMap(map);
  createSystem(system);
#if UI_ENABLE_ONSCREEN_KEYBOARD
  createKeyboard();
#endif
  refreshStatus(true);
  refreshBattery(true);
  refreshReceive(true);
  refreshLog(true);
  refreshGps(true);
  refreshMap(true);
}

void Ui::loop() {
  if (themeChangePending_) {
    themeChangePending_ = false;
#if UI_ENABLE_ONSCREEN_KEYBOARD
    if (keyboardPanel_) lv_obj_del(keyboardPanel_);
    keyboardPanel_ = nullptr;
    keyboard_ = nullptr;
    activeTextarea_ = nullptr;
#endif
    // Overlays live on the screen, not under the tabs: close them before the
    // rebuild so they cannot outlive the widgets they refer to.
    closePoiEditor();
    closeTxBoardEditor();
    destroySnackbar();  // Carries theme colours; rebuilt on the next uplink.
    // Keep screen-level input objects such as the trackball cursor alive.
    if (rootTabs_) lv_obj_del(rootTabs_);
    rootTabs_ = nullptr;
    createInterface();
    // After an SD config load the rebuild would otherwise land on Home; return
    // to System -> SD so the user sees the result where they pressed Load.
    if (restoreSystemSdTab_) {
      restoreSystemSdTab_ = false;
      if (rootTabs_) lv_tabview_set_act(rootTabs_, TAB_SYSTEM, LV_ANIM_OFF);
      if (systemTabs_) lv_tabview_set_act(systemTabs_, SYSTEM_TAB_SD, LV_ANIM_OFF);
    }
  }
  // Uplink feedback is independent of the visible tab: the radio task may take
  // seconds to finish, by which time the user can be anywhere in the interface.
  pollTxOutcome();
  // Only the visible tab is refreshed. Formatting the log/RX text and rendering
  // the map are by far the most expensive periodic work, and none of it is
  // observable while another tab is on screen.
  switch (rootTabs_ ? lv_tabview_get_tab_act(rootTabs_) : TAB_HOME) {
    case TAB_HOME:
      refreshStatus();
      refreshBattery();
      break;
    case TAB_RECEIVE: refreshReceive(); break;
    case TAB_GPS: refreshGps(); break;
    case TAB_MAP: refreshMap(); break;
    case TAB_SYSTEM:
      if (systemTabs_) {
        const uint16_t sub = lv_tabview_get_tab_act(systemTabs_);
        if (sub == SYSTEM_TAB_LOG) refreshLog();
        else if (sub == SYSTEM_TAB_WIFI) pollWifiScan();
      }
      break;
    default: break;
  }
}

bool Ui::consumeWifiSettingsChanged() {
  const bool changed = wifiSettingsChanged_;
  wifiSettingsChanged_ = false;
  return changed;
}

bool Ui::consumeDisplaySettingsChanged() {
  const bool changed = displaySettingsChanged_;
  displaySettingsChanged_ = false;
  return changed;
}

void Ui::reloadStoredSettings() {
  config_ = store_.loadConfig();
  wifiSettings_ = store_.loadWifiSettings();
  displaySettings_ = store_.loadDisplaySettings();
  txBoardSettings_ = store_.loadTxBoardSettings();
  refreshLoraProfileOptions();
  loadLoraFields();
  refreshWifiProfileOptions();
  loadWifiFields();
  if (txBoardTab_) createTxBoard(txBoardTab_);
  if (trackerSwitch_ && trackerInterval_ && trackerPortSpinbox_) {
    const TrackerSettings tracker = gps_.settings();
    if (tracker.enabled) lv_obj_add_state(trackerSwitch_, LV_STATE_CHECKED);
    else lv_obj_clear_state(trackerSwitch_, LV_STATE_CHECKED);
    static const uint16_t intervals[] = {5, 15, 30, 60, 180, 360, 1440};
    uint16_t selected = 1;
    for (uint16_t i = 0; i < sizeof(intervals) / sizeof(intervals[0]); ++i) {
      if (tracker.intervalMinutes == intervals[i]) selected = i;
    }
    lv_dropdown_set_selected(trackerInterval_, selected);
    lv_spinbox_set_value(trackerPortSpinbox_, tracker.port);
  }
}

void Ui::setWifiStatus(const char* status) {
  const char* text = status ? status : "WiFi off";
  setLabelText(wifiStatus_, text);
  if (homeWifiStatus_) {
    char homeText[80];
    snprintf(homeText, sizeof(homeText), LV_SYMBOL_WIFI " %s", text);
    setLabelText(homeWifiStatus_, homeText);
  }
}

void Ui::createHome(lv_obj_t* parent) {
  lv_obj_set_style_bg_color(parent, BACKGROUND, 0);
  lv_obj_set_style_pad_all(parent, 7, 0);
  lv_obj_set_layout(parent, LV_LAYOUT_FLEX);
  lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(parent, 4, 0);

  lv_obj_t* header = lv_obj_create(parent);
  lv_obj_set_size(header, LV_PCT(100), 32);
  styleCard(header);
  statusTitle_ = label(header, "LoRaWAN Terminal", &lv_font_montserrat_14);
  lv_obj_align(statusTitle_, LV_ALIGN_LEFT_MID, 0, 0);
  statusPill_ = label(header, "OFFLINE", &lv_font_montserrat_10);
  lv_obj_set_style_bg_opa(statusPill_, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(statusPill_, ERROR, 0);
  lv_obj_set_style_radius(statusPill_, 8, 0);
  lv_obj_set_style_pad_hor(statusPill_, 7, 0);
  lv_obj_set_style_pad_ver(statusPill_, 4, 0);
  lv_obj_align(statusPill_, LV_ALIGN_RIGHT_MID, 0, 0);

  lv_obj_t* row = lv_obj_create(parent);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, LV_PCT(100), 72);
  lv_obj_set_layout(row, LV_LAYOUT_FLEX);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(row, 6, 0);

  lv_obj_t* network = lv_obj_create(row);
  lv_obj_set_size(network, 150, LV_PCT(100));
  styleCard(network);
  networkCaption_ = label(network, "NETWORK", &lv_font_montserrat_10, TEXT_MUTED);
  lv_obj_set_width(networkCaption_, 132);
  lv_label_set_long_mode(networkCaption_, LV_LABEL_LONG_DOT);
  networkValues_ = label(network, "DevAddr  --\nClass    A\nDR / ADR -- / ON", &lv_font_montserrat_12);
  lv_obj_align(networkValues_, LV_ALIGN_BOTTOM_LEFT, 0, 0);

  lv_obj_t* radio = lv_obj_create(row);
  lv_obj_set_size(radio, 150, LV_PCT(100));
  styleCard(radio);
  label(radio, "LINK", &lv_font_montserrat_10, TEXT_MUTED);
  radioValues_ = label(radio, "RSSI  -- dBm\nSNR   -- dB\nUp/Down 0 / 0", &lv_font_montserrat_12);
  lv_obj_align(radioValues_, LV_ALIGN_BOTTOM_LEFT, 0, 0);

  for (uint8_t i = 0; i < 4; ++i) {
    signalBars_[i] = lv_obj_create(radio);
    lv_obj_remove_style_all(signalBars_[i]);
    lv_obj_set_size(signalBars_[i], 4, 4 + i * 3);
    lv_obj_set_style_bg_opa(signalBars_[i], LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(signalBars_[i], TEXT_MUTED, 0);
    lv_obj_align(signalBars_[i], LV_ALIGN_TOP_RIGHT, -static_cast<int16_t>((3 - i) * 7), 13 - i * 3);
  }

  lv_obj_t* info = lv_obj_create(parent);
  lv_obj_remove_style_all(info);
  lv_obj_set_size(info, LV_PCT(100), 16);
  statusMessage_ = label(info, "Starting...", &lv_font_montserrat_10, TEXT_MUTED);
  lv_obj_set_width(statusMessage_, 205);
  lv_label_set_long_mode(statusMessage_, LV_LABEL_LONG_DOT);
  lv_obj_align(statusMessage_, LV_ALIGN_LEFT_MID, 0, 0);
  batteryLabel_ = label(info, "BAT --", &lv_font_montserrat_10, TEXT_MUTED);
  lv_obj_align(batteryLabel_, LV_ALIGN_RIGHT_MID, 0, 0);

  lv_obj_t* wifiInfo = lv_obj_create(parent);
  lv_obj_remove_style_all(wifiInfo);
  lv_obj_set_size(wifiInfo, LV_PCT(100), 14);
  homeWifiStatus_ = label(wifiInfo, LV_SYMBOL_WIFI " WiFi off",
                          &lv_font_montserrat_10, TEXT_MUTED);
  lv_obj_set_width(homeWifiStatus_, LV_PCT(100));
  lv_label_set_long_mode(homeWifiStatus_, LV_LABEL_LONG_DOT);
  lv_obj_align(homeWifiStatus_, LV_ALIGN_LEFT_MID, 0, 0);

  lv_obj_t* actions = lv_obj_create(parent);
  lv_obj_remove_style_all(actions);
  lv_obj_set_size(actions, LV_PCT(100), 34);
  lv_obj_set_layout(actions, LV_LAYOUT_FLEX);
  lv_obj_set_flex_flow(actions, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(actions, 6, 0);
  joinButton_ = createButton(actions, "Join", joinEvent, 112, 34);
  joinButtonLabel_ = lv_obj_get_child(joinButton_, 0);
  classAButton_ = createButton(actions, "Class A", classEvent, 92, 34);
  lv_obj_set_user_data(classAButton_, reinterpret_cast<void*>(static_cast<uintptr_t>(TargetClass::A)));
  classCButton_ = createButton(actions, "Class C", classEvent, 92, 34);
  lv_obj_set_user_data(classCButton_, reinterpret_cast<void*>(static_cast<uintptr_t>(TargetClass::C)));
}

void Ui::createTransmit(lv_obj_t* parent) {
  lv_obj_set_style_bg_color(parent, BACKGROUND, 0);
  lv_obj_set_style_pad_all(parent, 7, 0);

  lv_obj_t* controls = lv_obj_create(parent);
  lv_obj_set_size(controls, LV_PCT(100), 50);
  styleCard(controls);

  payloadMode_ = lv_dropdown_create(controls);
  lv_dropdown_set_options(payloadMode_, "ASCII\nHEX");
  lv_dropdown_set_selected(payloadMode_, config_.payloadMode == PayloadMode::Hex ? 1 : 0);
  lv_obj_set_size(payloadMode_, 78, 34);
  lv_obj_align(payloadMode_, LV_ALIGN_LEFT_MID, 0, 0);
  addToGroup(payloadMode_);

  portSpinbox_ = lv_spinbox_create(controls);
  lv_spinbox_set_range(portSpinbox_, 1, 223);
  lv_spinbox_set_digit_format(portSpinbox_, 3, 0);
  lv_spinbox_set_value(portSpinbox_, config_.port);
  lv_obj_set_size(portSpinbox_, 52, 34);
  lv_obj_align(portSpinbox_, LV_ALIGN_LEFT_MID, 85, 0);
  addToGroup(portSpinbox_);

  lv_obj_t* minus = createButton(controls, LV_SYMBOL_MINUS, spinEvent, 30, 34);
  lv_obj_set_user_data(minus, reinterpret_cast<void*>(static_cast<intptr_t>(-1)));
  lv_obj_align(minus, LV_ALIGN_LEFT_MID, 142, 0);
  lv_obj_t* plus = createButton(controls, LV_SYMBOL_PLUS, spinEvent, 30, 34);
  lv_obj_set_user_data(plus, reinterpret_cast<void*>(static_cast<intptr_t>(1)));
  lv_obj_align(plus, LV_ALIGN_LEFT_MID, 176, 0);

  confirmedSwitch_ = lv_switch_create(controls);
  lv_obj_set_size(confirmedSwitch_, 40, 22);
  lv_obj_align(confirmedSwitch_, LV_ALIGN_RIGHT_MID, 0, 6);
  if (config_.confirmed) lv_obj_add_state(confirmedSwitch_, LV_STATE_CHECKED);
  label(controls, "CONF", &lv_font_montserrat_10, TEXT_MUTED);
  lv_obj_align(lv_obj_get_child(controls, lv_obj_get_child_cnt(controls) - 1), LV_ALIGN_TOP_RIGHT, 0, -3);
  addToGroup(confirmedSwitch_);

  payloadArea_ = lv_textarea_create(parent);
  lv_textarea_set_placeholder_text(payloadArea_, "Payload: text or DE AD BE EF");
  lv_textarea_set_max_length(payloadArea_, 255);
  lv_obj_set_size(payloadArea_, LV_PCT(100), 82);
  lv_obj_align(payloadArea_, LV_ALIGN_TOP_MID, 0, 57);
  lv_obj_set_user_data(payloadArea_, reinterpret_cast<void*>(static_cast<uintptr_t>(FieldKind::PAYLOAD)));
#if UI_ENABLE_ONSCREEN_KEYBOARD
  lv_obj_add_event_cb(payloadArea_, textareaEvent, LV_EVENT_FOCUSED, nullptr);
#endif
  addToGroup(payloadArea_);

  lv_obj_t* sendButton = createButton(parent, LV_SYMBOL_UPLOAD " Send payload", sendEvent, 170, 38);
  lv_obj_align(sendButton, LV_ALIGN_BOTTOM_MID, 0, -1);
}

void Ui::createTxBoard(lv_obj_t* parent) {
  txBoardTab_ = parent;
  lv_obj_clean(parent);
  lv_obj_set_style_bg_color(parent, BACKGROUND, 0);
  lv_obj_set_style_pad_all(parent, 7, 0);
  lv_obj_set_layout(parent, LV_LAYOUT_FLEX);
  lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_ROW_WRAP);
  lv_obj_set_style_pad_row(parent, 7, 0);
  lv_obj_set_style_pad_column(parent, 7, 0);

  for (size_t i = 0; i < TX_BOARD_BUTTON_COUNT; ++i) {
    const TxBoardButton& entry = txBoardSettings_.buttons[i];
    if (!entry.used) continue;
    lv_obj_t* button = lv_btn_create(parent);
    lv_obj_set_size(button, 149, 50);
    lv_obj_set_style_radius(button, 10, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(entry.color), 0);
    lv_obj_set_user_data(button, reinterpret_cast<void*>(i));
    lv_obj_add_event_cb(button, txBoardEvent, LV_EVENT_SHORT_CLICKED, nullptr);
    lv_obj_add_event_cb(button, txBoardEvent, LV_EVENT_LONG_PRESSED, nullptr);
    lv_obj_t* title = label(button, entry.name[0] ? entry.name : "Unnamed",
                            &lv_font_montserrat_12, lv_color_white());
    lv_obj_set_width(title, 130);
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, -2);
    char detail[32];
    snprintf(detail, sizeof(detail), "FPort %u / %s / %s", entry.port,
             entry.mode == PayloadMode::Hex ? "HEX" : "ASCII",
             entry.confirmed ? "CONF" : "UNCONF");
    lv_obj_t* port = label(button, detail, &lv_font_montserrat_10, lv_color_white());
    lv_obj_set_style_text_opa(port, LV_OPA_80, 0);
    lv_obj_align(port, LV_ALIGN_BOTTOM_MID, 0, 2);
    addToGroup(button);
  }

  bool hasFreeSlot = false;
  for (const auto& entry : txBoardSettings_.buttons) hasFreeSlot |= !entry.used;
  if (hasFreeSlot) {
    lv_obj_t* add = createButton(parent, LV_SYMBOL_PLUS " Add", txBoardEvent, 149, 50);
    lv_obj_set_user_data(add, reinterpret_cast<void*>(static_cast<intptr_t>(-1)));
  }
}

void Ui::openTxBoardEditor(int8_t index) {
  if (txBoardEditor_) return;
  if (index < 0) {
    for (size_t i = 0; i < TX_BOARD_BUTTON_COUNT; ++i) {
      if (!txBoardSettings_.buttons[i].used) { index = static_cast<int8_t>(i); break; }
    }
  }
  if (index < 0 || index >= static_cast<int8_t>(TX_BOARD_BUTTON_COUNT)) return;
  txBoardEditIndex_ = index;
  const TxBoardButton& entry = txBoardSettings_.buttons[index];

  txBoardEditor_ = lv_obj_create(lv_scr_act());
  lv_obj_set_size(txBoardEditor_, 310, 205);
  lv_obj_center(txBoardEditor_);
  lv_obj_set_style_bg_color(txBoardEditor_, CARD, 0);
  lv_obj_set_style_border_color(txBoardEditor_, PRIMARY, 0);
  lv_obj_set_style_border_width(txBoardEditor_, 2, 0);
  lv_obj_set_style_pad_all(txBoardEditor_, 8, 0);
  lv_obj_move_foreground(txBoardEditor_);

  label(txBoardEditor_, "Edit TX button", &lv_font_montserrat_14);
  txBoardConfirmed_ = lv_switch_create(txBoardEditor_);
  lv_obj_set_size(txBoardConfirmed_, 40, 22);
  lv_obj_align(txBoardConfirmed_, LV_ALIGN_TOP_RIGHT, 0, -2);
  if (entry.confirmed) lv_obj_add_state(txBoardConfirmed_, LV_STATE_CHECKED);
  addToGroup(txBoardConfirmed_);
  lv_obj_t* confirmedLabel = label(txBoardEditor_, "CONF", &lv_font_montserrat_10, TEXT_MUTED);
  lv_obj_align(confirmedLabel, LV_ALIGN_TOP_RIGHT, -46, 3);
  txBoardNameArea_ = lv_textarea_create(txBoardEditor_);
  lv_textarea_set_one_line(txBoardNameArea_, true);
  lv_textarea_set_max_length(txBoardNameArea_, 16);
  lv_textarea_set_placeholder_text(txBoardNameArea_, "Name");
  lv_textarea_set_text(txBoardNameArea_, entry.name);
  lv_obj_set_size(txBoardNameArea_, 142, 34);
  lv_obj_align(txBoardNameArea_, LV_ALIGN_TOP_LEFT, 0, 25);
  addToGroup(txBoardNameArea_);

  txBoardValueArea_ = lv_textarea_create(txBoardEditor_);
  lv_textarea_set_one_line(txBoardValueArea_, true);
  lv_textarea_set_max_length(txBoardValueArea_, 64);
  lv_textarea_set_placeholder_text(txBoardValueArea_, "Value (text)");
  lv_textarea_set_text(txBoardValueArea_, entry.value);
  lv_obj_set_size(txBoardValueArea_, 142, 34);
  lv_obj_align(txBoardValueArea_, LV_ALIGN_TOP_RIGHT, 0, 25);
  addToGroup(txBoardValueArea_);

  txBoardPortSpinbox_ = lv_spinbox_create(txBoardEditor_);
  lv_spinbox_set_range(txBoardPortSpinbox_, 1, 223);
  lv_spinbox_set_digit_format(txBoardPortSpinbox_, 3, 0);
  lv_spinbox_set_value(txBoardPortSpinbox_, entry.port);
  lv_obj_set_size(txBoardPortSpinbox_, 70, 34);
  lv_obj_align(txBoardPortSpinbox_, LV_ALIGN_TOP_LEFT, 0, 69);
  addToGroup(txBoardPortSpinbox_);
  lv_obj_t* portMinus = createButton(txBoardEditor_, LV_SYMBOL_MINUS, txBoardPortEvent, 31, 34);
  lv_obj_set_user_data(portMinus, reinterpret_cast<void*>(static_cast<intptr_t>(-1)));
  lv_obj_align(portMinus, LV_ALIGN_TOP_LEFT, 76, 69);
  lv_obj_t* portPlus = createButton(txBoardEditor_, LV_SYMBOL_PLUS, txBoardPortEvent, 31, 34);
  lv_obj_set_user_data(portPlus, reinterpret_cast<void*>(static_cast<intptr_t>(1)));
  lv_obj_align(portPlus, LV_ALIGN_TOP_LEFT, 111, 69);

  txBoardColor_ = lv_dropdown_create(txBoardEditor_);
  lv_dropdown_set_options(txBoardColor_, "Blue\nGreen\nRed\nPurple\nOrange\nGray");
  static const uint32_t colors[] = {0x4F7CFF, 0x168C78, 0xC74352, 0x8056C7, 0xB86717, 0x526078};
  uint16_t selected = 0;
  for (uint16_t i = 0; i < 6; ++i) if (entry.color == colors[i]) selected = i;
  lv_dropdown_set_selected(txBoardColor_, selected);
  lv_obj_set_size(txBoardColor_, 142, 34);
  lv_obj_align(txBoardColor_, LV_ALIGN_TOP_RIGHT, 0, 108);
  addToGroup(txBoardColor_);

  txBoardMode_ = lv_dropdown_create(txBoardEditor_);
  lv_dropdown_set_options(txBoardMode_, "ASCII\nHEX");
  lv_dropdown_set_selected(txBoardMode_, entry.mode == PayloadMode::Hex ? 1 : 0);
  lv_obj_set_size(txBoardMode_, 142, 34);
  lv_obj_align(txBoardMode_, LV_ALIGN_TOP_LEFT, 0, 108);
  addToGroup(txBoardMode_);

  lv_obj_t* save = createButton(txBoardEditor_, LV_SYMBOL_SAVE " Save", txBoardSaveEvent, 92, 34);
  lv_obj_align(save, LV_ALIGN_BOTTOM_LEFT, 0, 0);
  lv_obj_t* remove = createButton(txBoardEditor_, LV_SYMBOL_TRASH " Delete", txBoardDeleteEvent, 92, 34);
  lv_obj_set_style_bg_color(remove, ERROR, 0);
  lv_obj_align(remove, LV_ALIGN_BOTTOM_MID, 0, 0);
  if (!entry.used) lv_obj_add_state(remove, LV_STATE_DISABLED);
  lv_obj_t* close = createButton(txBoardEditor_, LV_SYMBOL_CLOSE, txBoardCloseEvent, 52, 34);
  lv_obj_set_style_bg_color(close, lv_color_hex(0x526078), 0);
  lv_obj_align(close, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
}

void Ui::closeTxBoardEditor() {
  if (txBoardEditor_) lv_obj_del(txBoardEditor_);
  txBoardEditor_ = nullptr;
  txBoardNameArea_ = nullptr;
  txBoardValueArea_ = nullptr;
  txBoardPortSpinbox_ = nullptr;
  txBoardColor_ = nullptr;
  txBoardMode_ = nullptr;
  txBoardConfirmed_ = nullptr;
  txBoardEditIndex_ = -1;
}

void Ui::createLog(lv_obj_t* parent) {
  lv_obj_set_style_bg_color(parent, BACKGROUND, 0);
  lv_obj_set_style_pad_all(parent, 7, 0);
  logArea_ = lv_textarea_create(parent);
  lv_textarea_set_text(logArea_, "No packets yet.");
  lv_textarea_set_cursor_click_pos(logArea_, false);
  lv_obj_clear_flag(logArea_, LV_OBJ_FLAG_CLICK_FOCUSABLE);
  lv_obj_set_size(logArea_, LV_PCT(100), UiLayout::LOG_AREA_HEIGHT);
  lv_obj_set_style_text_font(logArea_, &lv_font_montserrat_10, 0);
  lv_obj_align(logArea_, LV_ALIGN_TOP_MID, 0, 0);

  lv_obj_t* clear = createButton(parent, LV_SYMBOL_TRASH " Clear", clearLogEvent, 105,
                                 UiLayout::ACTION_BUTTON_HEIGHT);
  lv_obj_align(clear, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
  sdLogStatus_ = label(parent, "SD log starting...", &lv_font_montserrat_10, TEXT_MUTED);
  lv_obj_set_width(sdLogStatus_, 195);
  lv_label_set_long_mode(sdLogStatus_, LV_LABEL_LONG_DOT);
  lv_obj_align(sdLogStatus_, LV_ALIGN_BOTTOM_LEFT, 2, -8);
}

void Ui::createReceive(lv_obj_t* parent) {
  lv_obj_set_style_bg_color(parent, BACKGROUND, 0);
  lv_obj_set_style_pad_all(parent, 7, 0);
  lv_obj_set_layout(parent, LV_LAYOUT_FLEX);
  lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(parent, 6, 0);

  lv_obj_t* controls = lv_obj_create(parent);
  lv_obj_set_size(controls, LV_PCT(100), 44);
  styleCard(controls);
  promiscuousSwitch_ = lv_switch_create(controls);
  lv_obj_set_size(promiscuousSwitch_, 38, 22);
  lv_obj_align(promiscuousSwitch_, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_add_event_cb(promiscuousSwitch_, promiscuousEvent, LV_EVENT_VALUE_CHANGED, nullptr);
  addToGroup(promiscuousSwitch_);
  promiscuousStatus_ = label(controls, "SNIFF", &lv_font_montserrat_10, TEXT_MUTED);
  lv_obj_align(promiscuousStatus_, LV_ALIGN_LEFT_MID, 43, 0);

  promiscuousFrequency_ = lv_dropdown_create(controls);
  lv_dropdown_set_options(promiscuousFrequency_,
                          "868.1\n868.3\n868.5\n867.1\n867.3\n867.5\n867.7\n867.9");
  lv_obj_set_size(promiscuousFrequency_, 88, 30);
  lv_obj_align(promiscuousFrequency_, LV_ALIGN_RIGHT_MID, -70, 0);
  lv_obj_add_event_cb(promiscuousFrequency_, promiscuousEvent, LV_EVENT_VALUE_CHANGED, nullptr);
  addToGroup(promiscuousFrequency_);
  promiscuousDataRate_ = lv_dropdown_create(controls);
  lv_dropdown_set_options(promiscuousDataRate_, "DR0\nDR1\nDR2\nDR3\nDR4\nDR5");
  lv_dropdown_set_selected(promiscuousDataRate_, 5);
  lv_obj_set_size(promiscuousDataRate_, 64, 30);
  lv_obj_align(promiscuousDataRate_, LV_ALIGN_RIGHT_MID, 0, 0);
  lv_obj_add_event_cb(promiscuousDataRate_, promiscuousEvent, LV_EVENT_VALUE_CHANGED, nullptr);
  addToGroup(promiscuousDataRate_);

  receiveArea_ = lv_textarea_create(parent);
  lv_textarea_set_text(receiveArea_, "No downlinks received yet.");
  lv_textarea_set_cursor_click_pos(receiveArea_, false);
  lv_obj_clear_flag(receiveArea_, LV_OBJ_FLAG_CLICK_FOCUSABLE);
  lv_obj_set_size(receiveArea_, LV_PCT(100), 150);
  lv_obj_set_style_text_font(receiveArea_, &lv_font_montserrat_10, 0);
}

void Ui::createGps(lv_obj_t* parent) {
  lv_obj_set_style_bg_color(parent, BACKGROUND, 0);
  lv_obj_set_style_pad_all(parent, 7, 0);
  lv_obj_set_layout(parent, LV_LAYOUT_FLEX);
  lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(parent, 6, 0);

  lv_obj_t* fixCard = lv_obj_create(parent);
  lv_obj_set_size(fixCard, LV_PCT(100), 88);
  styleCard(fixCard);
  gpsFixStatus_ = label(fixCard, "GPS: waiting for data", &lv_font_montserrat_10, TEXT_MUTED);
  lv_obj_set_width(gpsFixStatus_, 200);
  lv_label_set_long_mode(gpsFixStatus_, LV_LABEL_LONG_DOT);
  lv_obj_align(gpsFixStatus_, LV_ALIGN_TOP_LEFT, 0, 0);
  // GPS power switch: turn the receiver off to save energy when not needed.
  gpsPowerSwitch_ = lv_switch_create(fixCard);
  lv_obj_set_size(gpsPowerSwitch_, 40, 22);
  lv_obj_align(gpsPowerSwitch_, LV_ALIGN_TOP_RIGHT, 0, -2);
  if (gps_.enabled()) lv_obj_add_state(gpsPowerSwitch_, LV_STATE_CHECKED);
  lv_obj_add_event_cb(gpsPowerSwitch_, gpsPowerEvent, LV_EVENT_VALUE_CHANGED, nullptr);
  addToGroup(gpsPowerSwitch_);
  gpsCoordinates_ = label(fixCard, "--.------\n--.------", &lv_font_montserrat_14);
  lv_obj_align(gpsCoordinates_, LV_ALIGN_LEFT_MID, 0, 5);
  gpsDetails_ = label(fixCard, "Sat --  HDOP --  Alt --", &lv_font_montserrat_10, TEXT_MUTED);
  lv_obj_align(gpsDetails_, LV_ALIGN_BOTTOM_LEFT, 0, 0);

  lv_obj_t* diagnosticsCard = lv_obj_create(parent);
  lv_obj_set_size(diagnosticsCard, LV_PCT(100), 76);
  styleCard(diagnosticsCard);
  gpsDiagnostics_ = label(diagnosticsCard,
      "UART RX44 TX43 @ 9600 8N1\nBytes 0  NMEA ok 0 / err 0\nFix sentences 0  Last data --\nUTC --",
      &lv_font_montserrat_10, TEXT_MUTED);
  lv_obj_align(gpsDiagnostics_, LV_ALIGN_LEFT_MID, 0, 0);

  lv_obj_t* trackerCard = lv_obj_create(parent);
  lv_obj_set_size(trackerCard, LV_PCT(100), 66);
  styleCard(trackerCard);
  trackerSwitch_ = lv_switch_create(trackerCard);
  lv_obj_set_size(trackerSwitch_, 40, 22);
  lv_obj_align(trackerSwitch_, LV_ALIGN_TOP_LEFT, 0, 0);
  addToGroup(trackerSwitch_);
  label(trackerCard, "TRACK", &lv_font_montserrat_10, TEXT_MUTED);
  lv_obj_align(lv_obj_get_child(trackerCard, 1), LV_ALIGN_TOP_LEFT, 46, 3);

  trackerInterval_ = lv_dropdown_create(trackerCard);
  lv_dropdown_set_options(trackerInterval_, "5 min\n15 min\n30 min\n60 min\n180 min\n360 min\n1440 min");
  lv_obj_set_size(trackerInterval_, 94, 32);
  lv_obj_align(trackerInterval_, LV_ALIGN_BOTTOM_LEFT, 0, 0);
  addToGroup(trackerInterval_);

  trackerPortSpinbox_ = lv_spinbox_create(trackerCard);
  lv_spinbox_set_range(trackerPortSpinbox_, 1, 223);
  lv_spinbox_set_digit_format(trackerPortSpinbox_, 3, 0);
  lv_obj_set_size(trackerPortSpinbox_, 50, 32);
  lv_obj_align(trackerPortSpinbox_, LV_ALIGN_BOTTOM_LEFT, 102, 0);
  addToGroup(trackerPortSpinbox_);
  lv_obj_t* minus = createButton(trackerCard, LV_SYMBOL_MINUS, trackerPortEvent, 30, 32);
  lv_obj_set_user_data(minus, reinterpret_cast<void*>(static_cast<intptr_t>(-1)));
  lv_obj_align(minus, LV_ALIGN_BOTTOM_LEFT, 158, 0);
  lv_obj_t* plus = createButton(trackerCard, LV_SYMBOL_PLUS, trackerPortEvent, 30, 32);
  lv_obj_set_user_data(plus, reinterpret_cast<void*>(static_cast<intptr_t>(1)));
  lv_obj_align(plus, LV_ALIGN_BOTTOM_LEFT, 194, 0);
  label(trackerCard, "FPort", &lv_font_montserrat_10, TEXT_MUTED);
  lv_obj_align(lv_obj_get_child(trackerCard, lv_obj_get_child_cnt(trackerCard) - 1),
               LV_ALIGN_TOP_RIGHT, 0, 3);

  lv_obj_t* bottom = lv_obj_create(parent);
  lv_obj_remove_style_all(bottom);
  lv_obj_set_size(bottom, LV_PCT(100), 34);
  trackerStatus_ = label(bottom, "Tracker off", &lv_font_montserrat_10, TEXT_MUTED);
  lv_obj_set_width(trackerStatus_, 170);
  lv_label_set_long_mode(trackerStatus_, LV_LABEL_LONG_DOT);
  lv_obj_align(trackerStatus_, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_t* save = createButton(bottom, LV_SYMBOL_SAVE " Save", saveTrackerEvent, 112, 34);
  lv_obj_align(save, LV_ALIGN_RIGHT_MID, 0, 0);

  const TrackerSettings tracker = gps_.settings();
  if (tracker.enabled) lv_obj_add_state(trackerSwitch_, LV_STATE_CHECKED);
  static const uint16_t intervals[] = {5, 15, 30, 60, 180, 360, 1440};
  uint16_t selected = 1;
  for (uint16_t i = 0; i < sizeof(intervals) / sizeof(intervals[0]); ++i) {
    if (tracker.intervalMinutes == intervals[i]) selected = i;
  }
  lv_dropdown_set_selected(trackerInterval_, selected);
  lv_spinbox_set_value(trackerPortSpinbox_, tracker.port);
}

void Ui::createMap(lv_obj_t* parent) {
  lv_obj_set_style_bg_color(parent, lv_color_hex(0x1B2738), 0);
  lv_obj_set_style_pad_all(parent, 0, 0);
  lv_obj_clear_flag(parent, LV_OBJ_FLAG_SCROLLABLE);

  mapCanvas_ = lv_canvas_create(parent);
  lv_canvas_set_buffer(mapCanvas_, map_.pixels(), MapService::WIDTH, MapService::HEIGHT,
                       LV_IMG_CF_TRUE_COLOR);
  lv_obj_align(mapCanvas_, LV_ALIGN_TOP_MID, 0, 0);
  // Drag to pan (trackball: hold the click and roll; touch: swipe) and W/A/S/D
  // while the canvas holds the keyboard focus.
  lv_obj_add_flag(mapCanvas_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(mapCanvas_, mapDragEvent, LV_EVENT_PRESSED, nullptr);
  lv_obj_add_event_cb(mapCanvas_, mapDragEvent, LV_EVENT_PRESSING, nullptr);
  lv_obj_add_event_cb(mapCanvas_, mapClickEvent, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(mapCanvas_, mapLongPressEvent, LV_EVENT_LONG_PRESSED, nullptr);
  lv_obj_add_event_cb(mapCanvas_, mapKeyEvent, LV_EVENT_KEY, nullptr);
  addToGroup(mapCanvas_);

  mapStatus_ = label(parent, "Map", &lv_font_montserrat_10, lv_color_white());
  lv_obj_set_style_bg_color(mapStatus_, lv_color_hex(0x101820), 0);
  lv_obj_set_style_bg_opa(mapStatus_, LV_OPA_80, 0);
  lv_obj_set_style_pad_hor(mapStatus_, 5, 0);
  lv_obj_set_style_pad_ver(mapStatus_, 3, 0);
  lv_obj_set_style_radius(mapStatus_, 4, 0);
  lv_obj_align(mapStatus_, LV_ALIGN_TOP_LEFT, 4, 4);

  // Distance readout, shown at the midpoint of the measuring line.
  mapMeasure_ = label(parent, "", &lv_font_montserrat_12, lv_color_hex(0xFFD166));
  lv_obj_set_style_bg_color(mapMeasure_, lv_color_hex(0x101820), 0);
  lv_obj_set_style_bg_opa(mapMeasure_, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(mapMeasure_, 5, 0);
  lv_obj_set_style_pad_ver(mapMeasure_, 3, 0);
  lv_obj_set_style_radius(mapMeasure_, 4, 0);
  lv_obj_add_flag(mapMeasure_, LV_OBJ_FLAG_HIDDEN);

  lv_obj_t* source = createButton(parent, LV_SYMBOL_REFRESH, mapServerEvent, 30, 28);
  lv_obj_align(source, LV_ALIGN_TOP_RIGHT, -4, 4);
  lv_obj_t* measure = createButton(parent, "M", mapMeasureEvent, 30, 28);
  lv_obj_align(measure, LV_ALIGN_TOP_RIGHT, -4, 36);
  lv_obj_t* plus = createButton(parent, LV_SYMBOL_PLUS, mapZoomInEvent, 30, 28);
  lv_obj_align(plus, LV_ALIGN_RIGHT_MID, -4, -18);
  lv_obj_t* minus = createButton(parent, LV_SYMBOL_MINUS, mapZoomOutEvent, 30, 28);
  lv_obj_align(minus, LV_ALIGN_RIGHT_MID, -4, 16);
  lv_obj_t* center = createButton(parent, LV_SYMBOL_GPS, mapCenterEvent, 30, 28);
  lv_obj_align(center, LV_ALIGN_BOTTOM_RIGHT, -4, -4);

  // Filled per active tile server from servers.yaml in refreshMap().
  mapAttribution_ = label(parent, "", &lv_font_montserrat_10, lv_color_white());
  lv_obj_set_style_bg_color(mapAttribution_, lv_color_hex(0x101820), 0);
  lv_obj_set_style_bg_opa(mapAttribution_, LV_OPA_70, 0);
  lv_obj_set_style_pad_hor(mapAttribution_, 3, 0);
  lv_obj_align(mapAttribution_, LV_ALIGN_BOTTOM_LEFT, 3, -3);
}

void Ui::createSystem(lv_obj_t* parent) {
  lv_obj_set_style_bg_color(parent, BACKGROUND, 0);
  lv_obj_set_style_pad_all(parent, 0, 0);
  lv_obj_clear_flag(parent, LV_OBJ_FLAG_SCROLLABLE);

  systemTabs_ = lv_tabview_create(parent, LV_DIR_TOP, UiLayout::SUB_TAB_BAR_HEIGHT);
  lv_obj_set_size(systemTabs_, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_bg_color(systemTabs_, BACKGROUND, 0);
  lv_obj_set_style_bg_opa(systemTabs_, LV_OPA_COVER, 0);
  lv_obj_t* content = lv_tabview_get_content(systemTabs_);
  lv_obj_set_style_pad_all(content, 0, 0);
  // Same reason as the outer tabview: the snap container would swallow drags
  // aimed at its children. The sub-tabs are picked from the bar above.
  lv_obj_clear_flag(content, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t* buttons = lv_tabview_get_tab_btns(systemTabs_);
  lv_obj_set_style_text_font(buttons, &lv_font_montserrat_10, LV_PART_ITEMS);
  lv_obj_set_style_pad_all(buttons, 0, LV_PART_ITEMS);

  // The pages stay scrollable: the LoRa and WiFi forms are taller than the tab.
  createSettings(lv_tabview_add_tab(systemTabs_, "LoRa"));
  createWifi(lv_tabview_add_tab(systemTabs_, "WiFi"));
  createDisplaySettings(lv_tabview_add_tab(systemTabs_, "Display"));
  createSdConfig(lv_tabview_add_tab(systemTabs_, "SD"));
  createLog(lv_tabview_add_tab(systemTabs_, "Log"));
}

void Ui::createSettings(lv_obj_t* parent) {
  lv_obj_set_style_bg_color(parent, BACKGROUND, 0);
  lv_obj_set_style_pad_all(parent, 7, 0);
  lv_obj_set_layout(parent, LV_LAYOUT_FLEX);
  lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(parent, 7, 0);

  lv_obj_t* profileCard = lv_obj_create(parent);
  lv_obj_set_size(profileCard, LV_PCT(100), 48);
  styleCard(profileCard);
  label(profileCard, "PROFILE", &lv_font_montserrat_10, TEXT_MUTED);
  loraProfile_ = lv_dropdown_create(profileCard);
  lv_obj_set_size(loraProfile_, 160, 34);
  lv_obj_align(loraProfile_, LV_ALIGN_RIGHT_MID, 0, 0);
  lv_obj_add_event_cb(loraProfile_, loraProfileEvent, LV_EVENT_VALUE_CHANGED, nullptr);
  addToGroup(loraProfile_);

  loraNameArea_ = createField(parent, "Profile name", "", 16, FieldKind::TEXT);
  devEuiArea_ = createField(parent, "DevEUI (16 hex)", "", 16, FieldKind::Hex);
  joinEuiArea_ = createField(parent, "JoinEUI / AppEUI (16 hex)", "", 16, FieldKind::Hex);
  appKeyArea_ = createField(parent, "AppKey (32 hex, LoRaWAN 1.0.x)", "", 32, FieldKind::Hex, true);

  lv_obj_t* options = lv_obj_create(parent);
  lv_obj_set_size(options, LV_PCT(100), 48);
  styleCard(options);
  label(options, "ADR", &lv_font_montserrat_12);
  adrSwitch_ = lv_switch_create(options);
  lv_obj_set_size(adrSwitch_, 42, 24);
  lv_obj_align(adrSwitch_, LV_ALIGN_LEFT_MID, 40, 0);
  addToGroup(adrSwitch_);

  label(options, "Show key", &lv_font_montserrat_10, TEXT_MUTED);
  lv_obj_align(lv_obj_get_child(options, 2), LV_ALIGN_RIGHT_MID, -52, 0);
  showKeySwitch_ = lv_switch_create(options);
  lv_obj_set_size(showKeySwitch_, 42, 24);
  lv_obj_align(showKeySwitch_, LV_ALIGN_RIGHT_MID, 0, 0);
  lv_obj_add_event_cb(showKeySwitch_, showKeyEvent, LV_EVENT_VALUE_CHANGED, nullptr);
  addToGroup(showKeySwitch_);

  lv_obj_t* save = createButton(parent, LV_SYMBOL_SAVE " Save profile", saveEvent, 195, 38);
  lv_obj_set_style_bg_color(save, PRIMARY, 0);
  lv_obj_set_style_text_color(save, lv_color_hex(0x06131A), 0);

  refreshLoraProfileOptions();
  loadLoraFields();
}

void Ui::createSdConfig(lv_obj_t* parent) {
  lv_obj_set_style_bg_color(parent, BACKGROUND, 0);
  lv_obj_set_style_pad_all(parent, 7, 0);
  lv_obj_set_layout(parent, LV_LAYOUT_FLEX);
  lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(parent, 7, 0);

  // File name to save to / load from, under /configs on the SD card.
  sdFileNameArea_ = createField(parent, "Config file (/configs)", "config.yaml", 32,
                                FieldKind::TEXT);

  // Browser: existing config files; picking one fills the name field.
  lv_obj_t* listCard = lv_obj_create(parent);
  lv_obj_set_size(listCard, LV_PCT(100), 48);
  styleCard(listCard);
  label(listCard, "FILES", &lv_font_montserrat_10, TEXT_MUTED);
  sdFileList_ = lv_dropdown_create(listCard);
  lv_obj_set_size(sdFileList_, 190, 34);
  lv_obj_align(sdFileList_, LV_ALIGN_RIGHT_MID, 0, 0);
  lv_obj_add_event_cb(sdFileList_, sdFileSelectEvent, LV_EVENT_VALUE_CHANGED, nullptr);
  addToGroup(sdFileList_);

  lv_obj_t* card = lv_obj_create(parent);
  lv_obj_set_size(card, LV_PCT(100), 44);
  styleCard(card);
  lv_obj_t* loadSd = createButton(card, LV_SYMBOL_DOWNLOAD " Load", loadSdConfigEvent, 132, 34);
  lv_obj_align(loadSd, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_t* saveSd = createButton(card, LV_SYMBOL_UPLOAD " Save", saveSdConfigEvent, 132, 34);
  lv_obj_align(saveSd, LV_ALIGN_RIGHT_MID, 0, 0);

  sdConfigStatus_ = label(parent, "", &lv_font_montserrat_12, PRIMARY);
  lv_obj_set_width(sdConfigStatus_, LV_PCT(100));
  lv_label_set_long_mode(sdConfigStatus_, LV_LABEL_LONG_WRAP);

  lv_obj_t* hint = label(parent,
                         "Save/Load config to /configs/<name>.yaml. The file holds keys and\n"
                         "passwords in clear text; Load validates it before applying.",
                         &lv_font_montserrat_10, TEXT_MUTED);
  lv_obj_set_width(hint, LV_PCT(100));
  lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);

  refreshSdFileList();

  // Surface a result that survived a config-load rebuild (see Ui::loop).
  if (pendingSdMessage_[0]) {
    setLabelText(sdConfigStatus_, pendingSdMessage_);
    pendingSdMessage_[0] = '\0';
  }
}

void Ui::refreshSdFileList() {
  if (!sdFileList_) return;
  String files[16];
  const size_t count = log_.listConfigFiles(files, 16);
  String options;
  if (!count) {
    options = "(no files)";
  } else {
    for (size_t i = 0; i < count; ++i) {
      if (i) options += '\n';
      options += files[i];
    }
  }
  lv_dropdown_set_options(sdFileList_, options.c_str());
}

String Ui::sdConfigPath() const {
  String name = sdFileNameArea_ ? String(lv_textarea_get_text(sdFileNameArea_)) : String();
  name.trim();
  const int slash = name.lastIndexOf('/');  // Keep the base name only.
  if (slash >= 0) name = name.substring(slash + 1);
  if (name.isEmpty()) name = "config.yaml";
  String lower = name;
  lower.toLowerCase();
  if (!lower.endsWith(".yaml") && !lower.endsWith(".yml")) name += ".yaml";
  return String(PacketLog::CONFIG_DIR) + "/" + name;
}

void Ui::sdFileSelectEvent(lv_event_t*) {
  if (!instance_ || !instance_->sdFileList_ || !instance_->sdFileNameArea_) return;
  char selected[40];
  lv_dropdown_get_selected_str(instance_->sdFileList_, selected, sizeof(selected));
  if (selected[0] == '(') return;  // The "(no files)" placeholder.
  lv_textarea_set_text(instance_->sdFileNameArea_, selected);
}

void Ui::createDisplaySettings(lv_obj_t* parent) {
  lv_obj_set_style_bg_color(parent, BACKGROUND, 0);
  lv_obj_set_style_pad_all(parent, 7, 0);
  lv_obj_set_layout(parent, LV_LAYOUT_FLEX);
  lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(parent, 7, 0);

  lv_obj_t* appearance = lv_obj_create(parent);
  lv_obj_set_size(appearance, LV_PCT(100), 112);
  styleCard(appearance);
  label(appearance, "Dark mode", &lv_font_montserrat_12);
  themeSwitch_ = lv_switch_create(appearance);
  lv_obj_set_size(themeSwitch_, 42, 24);
  lv_obj_align(themeSwitch_, LV_ALIGN_TOP_LEFT, 82, 0);
  if (displaySettings_.darkMode) lv_obj_add_state(themeSwitch_, LV_STATE_CHECKED);
  lv_obj_add_event_cb(themeSwitch_, themeEvent, LV_EVENT_VALUE_CHANGED, nullptr);
  addToGroup(themeSwitch_);

  lv_obj_t* energyLabel = label(appearance, "Energy", &lv_font_montserrat_12);
  lv_obj_align(energyLabel, LV_ALIGN_TOP_RIGHT, -50, 3);
  energySavingSwitch_ = lv_switch_create(appearance);
  lv_obj_set_size(energySavingSwitch_, 42, 24);
  lv_obj_align(energySavingSwitch_, LV_ALIGN_TOP_RIGHT, 0, 0);
  if (displaySettings_.energySaving) lv_obj_add_state(energySavingSwitch_, LV_STATE_CHECKED);
  lv_obj_add_event_cb(energySavingSwitch_, powerSettingsEvent, LV_EVENT_VALUE_CHANGED, nullptr);
  addToGroup(energySavingSwitch_);

  lv_obj_t* brightnessLabel = label(appearance, "BRIGHTNESS", &lv_font_montserrat_10, TEXT_MUTED);
  lv_obj_align(brightnessLabel, LV_ALIGN_TOP_LEFT, 0, 35);
  brightnessDropdown_ = lv_dropdown_create(appearance);
  lv_dropdown_set_options(brightnessDropdown_, "25%\n50%\n75%\n100%");
  uint16_t brightnessIndex = 2;
  if (displaySettings_.brightness <= 4) brightnessIndex = 0;
  else if (displaySettings_.brightness <= 8) brightnessIndex = 1;
  else if (displaySettings_.brightness >= 16) brightnessIndex = 3;
  lv_dropdown_set_selected(brightnessDropdown_, brightnessIndex);
  lv_obj_set_size(brightnessDropdown_, 112, 34);
  lv_obj_align(brightnessDropdown_, LV_ALIGN_BOTTOM_LEFT, 0, 0);
  lv_obj_add_event_cb(brightnessDropdown_, powerSettingsEvent, LV_EVENT_VALUE_CHANGED, nullptr);
  addToGroup(brightnessDropdown_);

  lv_obj_t* timeoutLabel = label(appearance, "SCREEN OFF", &lv_font_montserrat_10, TEXT_MUTED);
  lv_obj_align(timeoutLabel, LV_ALIGN_TOP_RIGHT, -54, 35);
  screenOffDropdown_ = lv_dropdown_create(appearance);
  lv_dropdown_set_options(screenOffDropdown_, "30 sec\n1 min\n2 min\n5 min");
  uint16_t timeoutIndex = displaySettings_.screenOffSeconds == 30 ? 0
                          : displaySettings_.screenOffSeconds == 60 ? 1
                          : displaySettings_.screenOffSeconds == 300 ? 3 : 2;
  lv_dropdown_set_selected(screenOffDropdown_, timeoutIndex);
  lv_obj_set_size(screenOffDropdown_, 112, 34);
  lv_obj_align(screenOffDropdown_, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
  lv_obj_add_event_cb(screenOffDropdown_, powerSettingsEvent, LV_EVENT_VALUE_CHANGED, nullptr);
  addToGroup(screenOffDropdown_);
}

void Ui::loadLoraFields() {
  const LoRaWanProfile& profile = config_.active();
  if (loraNameArea_) lv_textarea_set_text(loraNameArea_, profile.name);
  if (devEuiArea_) lv_textarea_set_text(devEuiArea_, profile.devEui);
  if (joinEuiArea_) lv_textarea_set_text(joinEuiArea_, profile.joinEui);
  if (appKeyArea_) lv_textarea_set_text(appKeyArea_, profile.appKey);
  if (adrSwitch_) {
    if (profile.adr) lv_obj_add_state(adrSwitch_, LV_STATE_CHECKED);
    else lv_obj_clear_state(adrSwitch_, LV_STATE_CHECKED);
  }
}

void Ui::refreshLoraProfileOptions() {
  if (!loraProfile_) return;
  String options;
  for (size_t i = 0; i < LORAWAN_PROFILE_COUNT; ++i) {
    if (i) options += '\n';
    options += String(i + 1) + ": ";
    options += config_.profiles[i].name[0] ? config_.profiles[i].name : "<empty>";
  }
  lv_dropdown_set_options(loraProfile_, options.c_str());
  lv_dropdown_set_selected(loraProfile_, config_.profileIndex());
}

void Ui::createWifi(lv_obj_t* parent) {
  lv_obj_set_style_bg_color(parent, BACKGROUND, 0);
  lv_obj_set_style_pad_all(parent, 7, 0);
  lv_obj_set_layout(parent, LV_LAYOUT_FLEX);
  lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(parent, 7, 0);

  lv_obj_t* controls = lv_obj_create(parent);
  lv_obj_set_size(controls, LV_PCT(100), 72);
  styleCard(controls);
  label(controls, "MODE", &lv_font_montserrat_10, TEXT_MUTED);
  wifiMode_ = lv_dropdown_create(controls);
  lv_dropdown_set_options(wifiMode_, "Off\nAccess Point\nStation");
  lv_obj_set_size(wifiMode_, 138, 34);
  lv_obj_align(wifiMode_, LV_ALIGN_BOTTOM_LEFT, 0, 0);
  addToGroup(wifiMode_);
  label(controls, "PROFILE", &lv_font_montserrat_10, TEXT_MUTED);
  lv_obj_align(lv_obj_get_child(controls, 2), LV_ALIGN_TOP_RIGHT, -45, 0);
  wifiProfile_ = lv_dropdown_create(controls);
  lv_obj_set_size(wifiProfile_, 138, 34);
  lv_obj_align(wifiProfile_, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
  lv_obj_add_event_cb(wifiProfile_, wifiProfileEvent, LV_EVENT_VALUE_CHANGED, nullptr);
  addToGroup(wifiProfile_);

  wifiStatus_ = label(parent, "WiFi off", &lv_font_montserrat_10, PRIMARY);

  lv_obj_t* scanCard = lv_obj_create(parent);
  lv_obj_set_size(scanCard, LV_PCT(100), 48);
  styleCard(scanCard);
  lv_obj_t* scanBtn = createButton(scanCard, LV_SYMBOL_REFRESH " Scan", wifiScanEvent, 92, 34);
  lv_obj_align(scanBtn, LV_ALIGN_LEFT_MID, 0, 0);
  wifiScanDropdown_ = lv_dropdown_create(scanCard);
  lv_dropdown_set_options(wifiScanDropdown_, "Scan for networks");
  lv_obj_set_size(wifiScanDropdown_, 150, 34);
  lv_obj_align(wifiScanDropdown_, LV_ALIGN_RIGHT_MID, 0, 0);
  lv_obj_add_event_cb(wifiScanDropdown_, wifiScanPickEvent, LV_EVENT_VALUE_CHANGED, nullptr);
  addToGroup(wifiScanDropdown_);

  wifiSsidArea_ = createField(parent, "Station profile SSID", "", 32, FieldKind::TEXT);
  wifiPasswordArea_ = createField(parent, "Station password", "", 64, FieldKind::TEXT, true);
  apSsidArea_ = createField(parent, "Fallback / AP SSID", "", 32, FieldKind::TEXT);
  apPasswordArea_ = createField(parent, "AP password (empty or 8..63)", "", 63, FieldKind::TEXT, true);
  webPasswordArea_ = createField(parent, "Web password for user admin", "", 32, FieldKind::TEXT, true);
  lv_obj_t* save = createButton(parent, LV_SYMBOL_SAVE " Save & apply WiFi", saveWifiEvent, 190, 38);
  lv_obj_set_style_bg_color(save, PRIMARY, 0);
  lv_obj_set_style_text_color(save, lv_color_hex(0x06131A), 0);

  refreshWifiProfileOptions();
  loadWifiFields();
}

void Ui::refreshWifiProfileOptions() {
  if (!wifiProfile_) return;
  String options;
  for (size_t i = 0; i < WIFI_PROFILE_COUNT; ++i) {
    if (i) options += '\n';
    options += String(i + 1) + ": ";
    options += wifiSettings_.profiles[i].ssid[0] ? wifiSettings_.profiles[i].ssid : "<empty>";
  }
  lv_dropdown_set_options(wifiProfile_, options.c_str());
  lv_dropdown_set_selected(wifiProfile_, wifiSettings_.selectedProfile);
}

void Ui::loadWifiFields() {
  if (!wifiMode_ || !wifiProfile_) return;
  if (wifiSettings_.selectedProfile >= WIFI_PROFILE_COUNT) wifiSettings_.selectedProfile = 0;
  lv_dropdown_set_selected(wifiMode_, static_cast<uint16_t>(wifiSettings_.mode));
  lv_dropdown_set_selected(wifiProfile_, wifiSettings_.selectedProfile);
  const WifiProfile& profile = wifiSettings_.profiles[wifiSettings_.selectedProfile];
  lv_textarea_set_text(wifiSsidArea_, profile.ssid);
  lv_textarea_set_text(wifiPasswordArea_, profile.password);
  lv_textarea_set_text(apSsidArea_, wifiSettings_.apSsid);
  lv_textarea_set_text(apPasswordArea_, wifiSettings_.apPassword);
  lv_textarea_set_text(webPasswordArea_, wifiSettings_.webPassword);
}

bool Ui::readAndSaveWifiSettings() {
  const uint16_t profileIndex = lv_dropdown_get_selected(wifiProfile_);
  if (profileIndex >= WIFI_PROFILE_COUNT) return false;
  const char* stationSsid = lv_textarea_get_text(wifiSsidArea_);
  const char* stationPassword = lv_textarea_get_text(wifiPasswordArea_);
  const char* apSsid = lv_textarea_get_text(apSsidArea_);
  const char* apPassword = lv_textarea_get_text(apPasswordArea_);
  const char* webPassword = lv_textarea_get_text(webPasswordArea_);
  const size_t apPasswordLength = strlen(apPassword);
  if ((apPasswordLength > 0 && apPasswordLength < 8) || apPasswordLength > 63) {
    setWifiStatus("AP password must be empty or 8..63 characters");
    return false;
  }
  if (strlen(webPassword) < 8) {
    setWifiStatus("Web password must have at least 8 characters");
    return false;
  }
  const WifiMode mode = static_cast<WifiMode>(lv_dropdown_get_selected(wifiMode_));
  if (mode == WifiMode::STATION && !stationSsid[0]) {
    setWifiStatus("Selected station profile has no SSID");
    return false;
  }
  wifiSettings_.mode = mode;
  wifiSettings_.selectedProfile = profileIndex;
  strlcpy(wifiSettings_.profiles[profileIndex].ssid, stationSsid,
          sizeof(wifiSettings_.profiles[profileIndex].ssid));
  strlcpy(wifiSettings_.profiles[profileIndex].password, stationPassword,
          sizeof(wifiSettings_.profiles[profileIndex].password));
  strlcpy(wifiSettings_.apSsid, apSsid, sizeof(wifiSettings_.apSsid));
  strlcpy(wifiSettings_.apPassword, apPassword, sizeof(wifiSettings_.apPassword));
  strlcpy(wifiSettings_.webPassword, webPassword, sizeof(wifiSettings_.webPassword));
  if (!store_.saveWifiSettings(wifiSettings_)) {
    setWifiStatus("Could not save WiFi settings to NVS");
    return false;
  }
  wifiSettingsChanged_ = true;
  refreshWifiProfileOptions();
  setWifiStatus("Saved; applying WiFi settings...");
  return true;
}

#if UI_ENABLE_ONSCREEN_KEYBOARD
void Ui::createKeyboard() {
  keyboardPanel_ = lv_obj_create(lv_scr_act());
  lv_obj_set_size(keyboardPanel_, LV_PCT(100), 155);
  lv_obj_align(keyboardPanel_, LV_ALIGN_BOTTOM_MID, 0, 0);
  lv_obj_set_style_pad_all(keyboardPanel_, 2, 0);
  lv_obj_set_style_bg_color(keyboardPanel_, CARD, 0);
  lv_obj_set_style_border_color(keyboardPanel_, PRIMARY, 0);
  lv_obj_set_style_border_width(keyboardPanel_, 1, 0);
  keyboard_ = lv_keyboard_create(keyboardPanel_);
  lv_obj_set_size(keyboard_, LV_PCT(100), LV_PCT(100));
  lv_obj_center(keyboard_);
  lv_obj_add_event_cb(keyboard_, keyboardEvent, LV_EVENT_READY, nullptr);
  lv_obj_add_event_cb(keyboard_, keyboardEvent, LV_EVENT_CANCEL, nullptr);
  lv_obj_add_flag(keyboardPanel_, LV_OBJ_FLAG_HIDDEN);
}
#endif

lv_obj_t* Ui::createButton(lv_obj_t* parent, const char* text, lv_event_cb_t callback,
                           lv_coord_t width, lv_coord_t height) {
  lv_obj_t* button = lv_btn_create(parent);
  lv_obj_set_size(button, width, height);
  lv_obj_set_style_radius(button, 9, 0);
  lv_obj_set_style_bg_color(button, ACCENT, 0);
  lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, nullptr);
  lv_obj_t* buttonLabel = label(button, text, &lv_font_montserrat_12);
  lv_obj_center(buttonLabel);
  addToGroup(button);
  return button;
}

lv_obj_t* Ui::createField(lv_obj_t* parent, const char* caption, const char* value,
                          uint16_t maximum, FieldKind kind, bool password) {
  lv_obj_t* card = lv_obj_create(parent);
  lv_obj_set_size(card, LV_PCT(100), 62);
  styleCard(card);
  label(card, caption, &lv_font_montserrat_10, TEXT_MUTED);
  lv_obj_t* area = lv_textarea_create(card);
  lv_textarea_set_one_line(area, true);
  lv_textarea_set_max_length(area, maximum);
  lv_textarea_set_text(area, value);
  lv_textarea_set_password_mode(area, password);
  lv_obj_set_size(area, LV_PCT(100), 34);
  lv_obj_align(area, LV_ALIGN_BOTTOM_MID, 0, 1);
  lv_obj_set_user_data(area, reinterpret_cast<void*>(static_cast<uintptr_t>(kind)));
#if UI_ENABLE_ONSCREEN_KEYBOARD
  lv_obj_add_event_cb(area, textareaEvent, LV_EVENT_FOCUSED, nullptr);
#endif
  addToGroup(area);
  return area;
}

void Ui::addToGroup(lv_obj_t* object) {
  if (group_ && object) lv_group_add_obj(group_, object);
}

void Ui::refreshStatus(bool force) {
  if (!force && millis() - lastStatusRefresh_ < 200) return;
  lastStatusRefresh_ = millis();
  const RadioStatus status = radio_.status();

  if (networkCaption_) {
    char caption[48];
    const LoRaWanProfile& profile = config_.active();
    snprintf(caption, sizeof(caption), "NETWORK  P%u: %s",
             config_.profileIndex() + 1,
             profile.name[0] ? profile.name : "<unnamed>");
    setLabelText(networkCaption_, caption);
  }

  if (status.promiscuous) {
    setLabelText(statusPill_, "SNIFF");
    setBgColor(statusPill_, lv_color_hex(0xF0A84B));
    setTextColor(statusPill_, lv_color_hex(0x241706));
  } else if (status.joined) {
    setLabelText(statusPill_, status.activeClass == TargetClass::C ? "JOINED C" : "JOINED A");
    setBgColor(statusPill_, PRIMARY);
    setTextColor(statusPill_, lv_color_hex(0x06131A));
  } else if (status.joining) {
    setLabelText(statusPill_, "JOINING");
    setBgColor(statusPill_, lv_color_hex(0xF0A84B));
    setTextColor(statusPill_, lv_color_hex(0x241706));
  } else {
    setLabelText(statusPill_, status.radioReady ? "READY" : "NO RADIO");
    setBgColor(statusPill_, status.radioReady ? ACCENT : ERROR);
    setTextColor(statusPill_, lv_color_white());
  }

  char network[112];
  if (!status.joined) {
    snprintf(network, sizeof(network), "DevAddr  --\nClass    %c\nDR / ADR -- / %s",
             config_.active().targetClass == TargetClass::C ? 'C' : 'A',
             config_.active().adr ? "ON" : "OFF");
  }
  if (status.joined) {
    char dr[8];
    status.dataRate >= 0 ? snprintf(dr, sizeof(dr), "DR%d", status.dataRate)
                         : snprintf(dr, sizeof(dr), "--");
    snprintf(network, sizeof(network), "DevAddr  %08lX\nClass    %c\nDR / ADR %s / %s",
             static_cast<unsigned long>(status.devAddr),
             status.activeClass == TargetClass::C ? 'C' : 'A', dr, status.adr ? "ON" : "OFF");
  }
  setLabelText(networkValues_, network);

  char link[112];
  char rssi[16] = "--";
  char snr[16] = "--";
  if (!isnan(status.rssi)) snprintf(rssi, sizeof(rssi), "%.0f", status.rssi);
  if (!isnan(status.snr)) snprintf(snr, sizeof(snr), "%.1f", status.snr);
  snprintf(link, sizeof(link), "RSSI  %s dBm\nSNR   %s dB\nUp/Down %lu / %lu", rssi, snr,
           static_cast<unsigned long>(status.fCntUp), static_cast<unsigned long>(status.fCntDown));
  setLabelText(radioValues_, link);
  uint8_t signalLevel = 0;
  if (!isnan(status.rssi)) {
    if (status.rssi >= -70) signalLevel = 4;
    else if (status.rssi >= -85) signalLevel = 3;
    else if (status.rssi >= -100) signalLevel = 2;
    else signalLevel = 1;
  }
  for (uint8_t i = 0; i < 4; ++i) {
    setBgColor(signalBars_[i], i < signalLevel ? PRIMARY : TEXT_MUTED);
  }
  setLabelText(statusMessage_, status.message);

  setLabelText(joinButtonLabel_, status.promiscuous ? "Stop sniff"
                            : status.joining ? "Joining..."
                            : (status.joined ? "Disconnect" : "Join"));
  if (status.joining) lv_obj_add_state(joinButton_, LV_STATE_DISABLED);
  else lv_obj_clear_state(joinButton_, LV_STATE_DISABLED);

  setBgColor(classAButton_, status.activeClass == TargetClass::A ? PRIMARY : ACCENT);
  setBgColor(classCButton_, status.activeClass == TargetClass::C ? PRIMARY : ACCENT);
}

void Ui::refreshBattery(bool force) {
  if (!batteryLabel_ || (!force && millis() - lastBatteryRefresh_ < 5000)) return;
  lastBatteryRefresh_ = millis();
  uint32_t sum = 0;
  constexpr uint8_t samples = 12;
  for (uint8_t i = 0; i < samples; ++i) sum += analogReadMilliVolts(Board::BATTERY_ADC);
  const uint16_t millivolts = static_cast<uint16_t>((sum / samples) * 2U);
  char text[32];
  if (millivolts > 4350) {
    snprintf(text, sizeof(text), "USB %.2fV", millivolts / 1000.0f);
    setTextColor(batteryLabel_, ACCENT);
  } else if (millivolts < 2500) {
    snprintf(text, sizeof(text), "BAT --");
    setTextColor(batteryLabel_, TEXT_MUTED);
  } else {
    const uint8_t percent = batteryPercent(millivolts);
    snprintf(text, sizeof(text), "BAT %u%% %.2fV", percent, millivolts / 1000.0f);
    setTextColor(batteryLabel_, percent <= 15 ? ERROR : PRIMARY);
  }
  setLabelText(batteryLabel_, text);
}

uint8_t Ui::batteryPercent(uint16_t millivolts) {
  struct Point { uint16_t millivolts; uint8_t percent; };
  static constexpr Point curve[] = {
      {4200, 100}, {4100, 90}, {4000, 80}, {3900, 65}, {3800, 45},
      {3700, 25},  {3600, 10}, {3400, 0}};
  if (millivolts >= curve[0].millivolts) return 100;
  for (size_t i = 1; i < sizeof(curve) / sizeof(curve[0]); ++i) {
    if (millivolts >= curve[i].millivolts) {
      const uint16_t span = curve[i - 1].millivolts - curve[i].millivolts;
      const uint16_t offset = millivolts - curve[i].millivolts;
      const uint8_t percentSpan = curve[i - 1].percent - curve[i].percent;
      return curve[i].percent + static_cast<uint32_t>(offset) * percentSpan / span;
    }
  }
  return 0;
}

void Ui::refreshLog(bool force) {
  if (!logArea_ || (!force && millis() - lastLogRefresh_ < 600)) return;
  lastLogRefresh_ = millis();
  // Formatting allocates a full entry snapshot plus a multi-kB String, so only
  // do it when a packet was actually added or the log was cleared.
  const uint32_t revision = log_.revision();
  if (force || revision != lastLogRevision_) {
    lastLogRevision_ = revision;
    const String text = log_.formatForDisplay();
    if (strcmp(lv_textarea_get_text(logArea_), text.c_str()) != 0) {
      lv_textarea_set_text(logArea_, text.c_str());
      lv_obj_scroll_to_y(logArea_, LV_COORD_MAX, LV_ANIM_OFF);
    }
  }
  if (sdLogStatus_) setLabelText(sdLogStatus_, log_.sdStatusText().c_str());
}

void Ui::refreshReceive(bool force) {
  if (!receiveArea_ || (!force && millis() - lastReceiveRefresh_ < 600)) return;
  lastReceiveRefresh_ = millis();
  const uint32_t revision = log_.revision();
  if (force || revision != lastReceiveRevision_) {
    lastReceiveRevision_ = revision;
    const String text = log_.formatDownlinksForDisplay();
    if (strcmp(lv_textarea_get_text(receiveArea_), text.c_str()) != 0) {
      lv_textarea_set_text(receiveArea_, text.c_str());
      lv_obj_scroll_to_y(receiveArea_, LV_COORD_MAX, LV_ANIM_OFF);
    }
  }
  const RadioStatus status = radio_.status();
  if (promiscuousSwitch_) {
    if (status.promiscuous) lv_obj_add_state(promiscuousSwitch_, LV_STATE_CHECKED);
    else lv_obj_clear_state(promiscuousSwitch_, LV_STATE_CHECKED);
  }
  if (promiscuousStatus_) {
    if (status.promiscuous) {
      char text[48];
      snprintf(text, sizeof(text), "SNIFF %.1f DR%u",
               status.promiscuousFrequency, status.promiscuousDataRate);
      setLabelText(promiscuousStatus_, text);
      setTextColor(promiscuousStatus_, PRIMARY);
    } else {
      setLabelText(promiscuousStatus_, "SNIFF");
      setTextColor(promiscuousStatus_, TEXT_MUTED);
    }
  }
}

void Ui::refreshGps(bool force) {
  if (!gpsFixStatus_ || (!force && millis() - lastGpsRefresh_ < 500)) return;
  lastGpsRefresh_ = millis();
  const GpsStatus gps = gps_.status();
  if (!gps.enabled) {
    setLabelText(gpsFixStatus_, "GPS off (power saving)");
    setTextColor(gpsFixStatus_, TEXT_MUTED);
    setLabelText(gpsCoordinates_, "--.------\n--.------");
    setLabelText(gpsDetails_, "Receiver powered down");
    if (gpsDiagnostics_) setLabelText(gpsDiagnostics_, "GPS disabled to save energy.");
    setLabelText(trackerStatus_, gps_.trackerStatusText().c_str());
    return;
  }
  if (!gps.dataReceived) {
    setLabelText(gpsFixStatus_, "GPS: NO UART DATA");
    setTextColor(gpsFixStatus_, ERROR);
  } else if (gps.lastDataAgeMs > 3000) {
    setLabelText(gpsFixStatus_, "GPS: NMEA stream stalled");
    setTextColor(gpsFixStatus_, ERROR);
  } else if (gps.checksumErrors) {
    setLabelText(gpsFixStatus_, "GPS: NMEA checksum errors");
    setTextColor(gpsFixStatus_, ERROR);
  } else if (!gps.fixValid) {
    char searching[56];
    if (gps.satellites == 0) {
      snprintf(searching, sizeof(searching), "GPS: NMEA OK, no satellites");
    } else if (gps.satellites < 4) {
      snprintf(searching, sizeof(searching), "GPS: tracking %u sat, need more", gps.satellites);
    } else {
      snprintf(searching, sizeof(searching), "GPS: %u sat, waiting for fix", gps.satellites);
    }
    setLabelText(gpsFixStatus_, searching);
    setTextColor(gpsFixStatus_, lv_color_hex(0xF0A84B));
  } else {
    char fixed[48];
    snprintf(fixed, sizeof(fixed), "GPS FIX  age %.1fs", gps.fixAgeMs / 1000.0f);
    setLabelText(gpsFixStatus_, fixed);
    setTextColor(gpsFixStatus_, PRIMARY);
  }
  char coordinates[64];
  if (gps.fixValid) snprintf(coordinates, sizeof(coordinates), "%.6f\n%.6f", gps.latitude, gps.longitude);
  else snprintf(coordinates, sizeof(coordinates), "--.------\n--.------");
  setLabelText(gpsCoordinates_, coordinates);
  char details[80];
  char hdop[10] = "--", altitude[12] = "--", speed[12] = "--";
  if (!isnan(gps.hdop)) snprintf(hdop, sizeof(hdop), "%.1f", gps.hdop);
  if (!isnan(gps.altitudeMeters)) snprintf(altitude, sizeof(altitude), "%.0fm", gps.altitudeMeters);
  if (!isnan(gps.speedKmph)) snprintf(speed, sizeof(speed), "%.1fkm/h", gps.speedKmph);
  snprintf(details, sizeof(details), "Sat %u  HDOP %s  Alt %s  %s", gps.satellites, hdop, altitude, speed);
  setLabelText(gpsDetails_, details);
  if (gpsDiagnostics_) {
    char lastData[16] = "--";
    if (gps.lastDataAgeMs != UINT32_MAX) {
      if (gps.lastDataAgeMs < 10000) snprintf(lastData, sizeof(lastData), "%.1fs",
                                               gps.lastDataAgeMs / 1000.0f);
      else snprintf(lastData, sizeof(lastData), "%lus",
                    static_cast<unsigned long>(gps.lastDataAgeMs / 1000));
    }
    char utc[32] = "--";
    if (gps.utcValid) {
      snprintf(utc, sizeof(utc), "%04u-%02u-%02u %02u:%02u:%02u",
               gps.utcYear, gps.utcMonth, gps.utcDay,
               gps.utcHour, gps.utcMinute, gps.utcSecond);
    }
    char diagnostics[180];
    snprintf(diagnostics, sizeof(diagnostics),
             "UART RX%u TX%u @ %lu 8N1\nBytes %lu  NMEA ok %lu / err %lu\n"
             "Fix sentences %lu  Last data %s\nUTC %s",
             Board::GPS_RX, Board::GPS_TX, static_cast<unsigned long>(Board::GPS_BAUD),
             static_cast<unsigned long>(gps.charactersProcessed),
             static_cast<unsigned long>(gps.passedChecksum),
             static_cast<unsigned long>(gps.failedChecksum),
             static_cast<unsigned long>(gps.sentencesWithFix), lastData, utc);
    setLabelText(gpsDiagnostics_, diagnostics);
  }
  setLabelText(trackerStatus_, gps_.trackerStatusText().c_str());
}

void Ui::refreshMap(bool force) {
  if (!mapCanvas_) return;
  const GpsStatus gps = gps_.status();
  map_.render(gps, force);
  if (force || map_.revision() != lastMapRevision_) {
    lastMapRevision_ = map_.revision();
    lv_obj_invalidate(mapCanvas_);
  }
  if (mapMeasure_) {
    int16_t midX = 0;
    int16_t midY = 0;
    if (map_.measurePointCount() >= 2 && map_.measureMidpointPixel(midX, midY)) {
      char distance[24];
      snprintf(distance, sizeof(distance), "%.0f m", map_.measureDistanceMeters());
      setLabelText(mapMeasure_, distance);
      // Just below the midpoint of the line, clamped to stay on the canvas.
      const int16_t x = constrain(static_cast<int>(midX) - 26, 2, MapService::WIDTH - 60);
      const int16_t y = constrain(static_cast<int>(midY) + 8, 2, MapService::HEIGHT - 22);
      lv_obj_align_to(mapMeasure_, mapCanvas_, LV_ALIGN_TOP_LEFT, x, y);
      lv_obj_clear_flag(mapMeasure_, LV_OBJ_FLAG_HIDDEN);
    } else {
      lv_obj_add_flag(mapMeasure_, LV_OBJ_FLAG_HIDDEN);
    }
  }

  // The status line is refreshed unconditionally (setLabelText suppresses
  // no-op updates) so panning stays visible even when render() draws nothing,
  // e.g. because no tile server is configured or no tiles are cached yet.
  char status[128];
  // The centre is shown so panning stays verifiable even when no tiles are
  // cached yet and the map would otherwise look like a static background.
  snprintf(status, sizeof(status), "%s  z%u  %u POI\n%.5f, %.5f\n%s",
           map_.serverName(), map_.zoom(), static_cast<unsigned>(map_.poiCount()),
           map_.centerLatitude(), map_.centerLongitude(), map_.statusText());
  setLabelText(mapStatus_, status);

  if (mapAttribution_) {
    const char* credit = map_.attribution();
    setLabelText(mapAttribution_, credit);
    if (credit[0]) lv_obj_clear_flag(mapAttribution_, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(mapAttribution_, LV_OBJ_FLAG_HIDDEN);  // No credit configured.
  }
}

bool Ui::readAndSaveSettings() {
  char devEui[17];
  char joinEui[17];
  char appKey[33];
  if (!normalizeHex(lv_textarea_get_text(devEuiArea_), devEui, 16) ||
      !normalizeHex(lv_textarea_get_text(joinEuiArea_), joinEui, 16) ||
      !normalizeHex(lv_textarea_get_text(appKeyArea_), appKey, 32)) {
    showMessage("Credentials must contain exactly the requested hex digits.", true);
    return false;
  }
  LoRaWanProfile& profile = config_.active();
  const bool changed = strcmp(profile.devEui, devEui) || strcmp(profile.joinEui, joinEui) ||
                       strcmp(profile.appKey, appKey);
  snprintf(profile.name, sizeof(profile.name), "%s", lv_textarea_get_text(loraNameArea_));
  snprintf(profile.devEui, sizeof(profile.devEui), "%s", devEui);
  snprintf(profile.joinEui, sizeof(profile.joinEui), "%s", joinEui);
  snprintf(profile.appKey, sizeof(profile.appKey), "%s", appKey);
  profile.adr = lv_obj_has_state(adrSwitch_, LV_STATE_CHECKED);
  if (changed) store_.clearSession(config_.profileIndex());
  if (!store_.saveConfig(config_)) {
    showMessage("Could not write configuration to NVS.", true);
    return false;
  }
  if (changed && radio_.status().joined) radio_.requestDisconnect();
  lv_textarea_set_text(devEuiArea_, profile.devEui);
  lv_textarea_set_text(joinEuiArea_, profile.joinEui);
  lv_textarea_set_text(appKeyArea_, profile.appKey);
  refreshLoraProfileOptions();  // Name may have changed the dropdown label.
  showMessage(changed ? "Saved; prior session cleared." : "Profile saved.");
  return true;
}

bool Ui::buildPayload(uint8_t* output, uint8_t& length) {
  const char* text = lv_textarea_get_text(payloadArea_);
  if (lv_dropdown_get_selected(payloadMode_) == 0) {
    const size_t size = strlen(text);
    if (size > 255) return false;
    length = size;
    memcpy(output, text, size);
    return true;
  }
  length = 0;
  int highNibble = -1;
  for (const char* cursor = text; *cursor; ++cursor) {
    if (isspace(static_cast<unsigned char>(*cursor)) || *cursor == ':' || *cursor == '-') continue;
    if (!isxdigit(static_cast<unsigned char>(*cursor))) return false;
    const int nibble = isdigit(static_cast<unsigned char>(*cursor))
                           ? *cursor - '0'
                           : toupper(static_cast<unsigned char>(*cursor)) - 'A' + 10;
    if (highNibble < 0) {
      highNibble = nibble;
    } else {
      if (length == 255) return false;
      output[length++] = static_cast<uint8_t>((highNibble << 4) | nibble);
      highNibble = -1;
    }
  }
  return highNibble < 0;
}

void Ui::showMessage(const char* message, bool error) {
  if (!statusMessage_) return;
  lv_label_set_text(statusMessage_, message);
  lv_obj_set_style_text_color(statusMessage_, error ? ERROR : PRIMARY, 0);
}

void Ui::pollTxOutcome() {
  TxOutcome outcome{};
  if (radio_.consumeTxOutcome(outcome)) showTxOutcome(outcome);
  if (snackbar_ && !lv_obj_has_flag(snackbar_, LV_OBJ_FLAG_HIDDEN) &&
      millis() - snackbarShownAt_ >= snackbarDurationMs_) {
    hideSnackbar();
  }
}

void Ui::showTxPending(uint8_t port, bool confirmed) {
  char title[64];
  char detail[64];
  snprintf(title, sizeof(title), LV_SYMBOL_UPLOAD " Sending on FPort %u...", port);
  snprintf(detail, sizeof(detail), "%s uplink, waiting for RX1 / RX2",
           confirmed ? "Confirmed" : "Unconfirmed");
  // A confirmed uplink may be retransmitted before the ACK arrives, so keep
  // this up long enough to bridge the wait; the outcome replaces it as soon as
  // the radio task reports back.
  showSnackbar(title, detail, ACCENT, 15000);
  // Put it on the panel now. The caller queues the uplink immediately after,
  // and the radio task then owns the SPI bus for seconds -- an ordinary
  // invalidate would only be flushed once the send is already over.
  lv_refr_now(lv_disp_get_default());
}

void Ui::showTxOutcome(const TxOutcome& outcome) {
  // Shared detail line: uplink port and data rate, followed by the downlink
  // signal whenever one of the two Rx windows actually delivered something.
  char detail[64];
  char dataRate[8] = "DR--";
  if (outcome.dataRate >= 0) snprintf(dataRate, sizeof(dataRate), "DR%d", outcome.dataRate);
  if (outcome.rxWindow) {
    char rssi[12] = "-- dBm";
    char snr[16] = "SNR --";
    if (!isnan(outcome.rssi)) snprintf(rssi, sizeof(rssi), "%.0f dBm", outcome.rssi);
    if (!isnan(outcome.snr)) snprintf(snr, sizeof(snr), "SNR %.1f dB", outcome.snr);
    snprintf(detail, sizeof(detail), "FPort %u / %s / %s / %s", outcome.port, dataRate, rssi, snr);
  } else {
    snprintf(detail, sizeof(detail), "FPort %u / %s / no downlink", outcome.port, dataRate);
  }

  char title[64];
  lv_color_t color = PRIMARY;
  uint32_t durationMs = 4000;
  if (outcome.result < 0) {
    color = ERROR;
    durationMs = 6000;
    snprintf(title, sizeof(title), LV_SYMBOL_CLOSE " Send failed");
    snprintf(detail, sizeof(detail), "FPort %u / %s (%d)", outcome.port,
             LoRaWanService::resultName(outcome.result), outcome.result);
  } else if (outcome.confirmed && outcome.acknowledged) {
    snprintf(title, sizeof(title), LV_SYMBOL_OK " ACK received in RX%u", outcome.rxWindow);
  } else if (outcome.confirmed && outcome.rxWindow) {
    // A downlink arrived but without the ACK bit, so the uplink is unconfirmed.
    color = ERROR;
    durationMs = 6000;
    snprintf(title, sizeof(title), LV_SYMBOL_WARNING " No ACK (RX%u downlink)", outcome.rxWindow);
  } else if (outcome.confirmed) {
    color = ERROR;
    durationMs = 6000;
    snprintf(title, sizeof(title), LV_SYMBOL_WARNING " No ACK received");
  } else if (outcome.rxWindow) {
    snprintf(title, sizeof(title), LV_SYMBOL_OK " Sent / downlink in RX%u", outcome.rxWindow);
  } else {
    color = ACCENT;
    snprintf(title, sizeof(title), LV_SYMBOL_OK " Uplink sent (unconfirmed)");
  }
  showSnackbar(title, detail, color, durationMs);
}

void Ui::showSnackbar(const char* title, const char* detail, lv_color_t color,
                      uint32_t durationMs) {
  if (!snackbar_) {
    // The snackbar lives on the top layer so it floats above whichever tab is
    // on screen; it must not swallow touches meant for the widgets underneath.
    snackbar_ = lv_obj_create(lv_layer_top());
    lv_obj_set_size(snackbar_, UiLayout::TAB_CONTENT_WIDTH - 2 * UiLayout::TAB_PADDING,
                    UiLayout::SNACKBAR_HEIGHT);
    lv_obj_align(snackbar_, LV_ALIGN_BOTTOM_MID, 0,
                 -(UiLayout::TAB_BAR_HEIGHT + UiLayout::SNACKBAR_MARGIN));
    lv_obj_clear_flag(snackbar_, LV_OBJ_FLAG_CLICKABLE);
    styleCard(snackbar_);
    lv_obj_set_style_border_width(snackbar_, 2, 0);
    lv_obj_set_style_shadow_color(snackbar_, lv_color_black(), 0);
    lv_obj_set_style_shadow_opa(snackbar_, LV_OPA_40, 0);
    lv_obj_set_style_shadow_width(snackbar_, 12, 0);
    snackbarTitle_ = label(snackbar_, "", &lv_font_montserrat_12, TEXT);
    lv_obj_align(snackbarTitle_, LV_ALIGN_TOP_LEFT, 0, 0);
    snackbarDetail_ = label(snackbar_, "", &lv_font_montserrat_10, TEXT_MUTED);
    lv_obj_align(snackbarDetail_, LV_ALIGN_TOP_LEFT, 0, 16);
  }
  setLabelText(snackbarTitle_, title);
  setLabelText(snackbarDetail_, detail);
  setTextColor(snackbarTitle_, color);
  lv_obj_set_style_border_color(snackbar_, color, 0);
  lv_obj_clear_flag(snackbar_, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(snackbar_);
  snackbarShownAt_ = millis();
  snackbarDurationMs_ = durationMs;
}

void Ui::hideSnackbar() {
  if (snackbar_) lv_obj_add_flag(snackbar_, LV_OBJ_FLAG_HIDDEN);
}

void Ui::destroySnackbar() {
  if (snackbar_) lv_obj_del(snackbar_);
  snackbar_ = nullptr;
  snackbarTitle_ = nullptr;
  snackbarDetail_ = nullptr;
}

bool Ui::normalizeHex(const char* input, char* output, size_t digits) {
  if (!input || !output) return false;
  size_t written = 0;
  for (const char* cursor = input; *cursor; ++cursor) {
    if (isspace(static_cast<unsigned char>(*cursor)) || *cursor == ':' || *cursor == '-') continue;
    if (!isxdigit(static_cast<unsigned char>(*cursor)) || written >= digits) return false;
    output[written++] = toupper(static_cast<unsigned char>(*cursor));
  }
  output[written] = '\0';
  return written == digits;
}

void Ui::joinEvent(lv_event_t*) {
  if (!instance_) return;
  const RadioStatus status = instance_->radio_.status();
  if (status.promiscuous) {
    instance_->radio_.requestPromiscuous(false, 0, 5);
  } else if (status.joined) {
    instance_->radio_.requestDisconnect();
  } else if (instance_->readAndSaveSettings()) {
    if (!instance_->radio_.requestJoin(instance_->config_)) instance_->showMessage("Radio command queue is full.", true);
  }
}

void Ui::classEvent(lv_event_t* event) {
  if (!instance_) return;
  const TargetClass target = static_cast<TargetClass>(reinterpret_cast<uintptr_t>(lv_obj_get_user_data(lv_event_get_target(event))));
  instance_->config_.active().targetClass = target;
  instance_->store_.saveConfig(instance_->config_);
  if (instance_->radio_.status().joined) instance_->radio_.requestClass(target);
  else instance_->showMessage(target == TargetClass::C ? "Class C selected for next join." : "Class A selected for next join.");
}

void Ui::sendEvent(lv_event_t*) {
  if (!instance_) return;
  uint8_t payload[255];
  uint8_t length = 0;
  if (!instance_->buildPayload(payload, length)) {
    instance_->showMessage("Invalid HEX payload (use complete byte pairs).", true);
    return;
  }
  const uint8_t port = lv_spinbox_get_value(instance_->portSpinbox_);
  const bool confirmed = lv_obj_has_state(instance_->confirmedSwitch_, LV_STATE_CHECKED);
  instance_->config_.port = port;
  instance_->config_.confirmed = confirmed;
  instance_->config_.payloadMode = lv_dropdown_get_selected(instance_->payloadMode_) == 0
                                      ? PayloadMode::ASCII : PayloadMode::Hex;
  instance_->store_.saveConfig(instance_->config_);
  // Draw the pending state before the uplink is queued: from that moment on the
  // radio task holds the SPI bus and nothing reaches the display.
  instance_->showTxPending(port, confirmed);
  if (!instance_->radio_.requestSend(payload, length, port, confirmed, true)) {
    instance_->showMessage("Send request rejected or queue full.", true);
    instance_->showSnackbar(LV_SYMBOL_CLOSE " Send rejected", "Radio busy or command queue full",
                            ERROR, 5000);
  }
}

void Ui::saveEvent(lv_event_t*) {
  if (instance_) instance_->readAndSaveSettings();
}

void Ui::clearLogEvent(lv_event_t*) {
  if (!instance_) return;
  instance_->log_.clear();
  instance_->refreshLog(true);
  instance_->refreshReceive(true);
}

#if UI_ENABLE_ONSCREEN_KEYBOARD
void Ui::textareaEvent(lv_event_t* event) {
  if (!instance_ || !instance_->touchAvailable_) return;
  instance_->activeTextarea_ = lv_event_get_target(event);
  const FieldKind kind = static_cast<FieldKind>(reinterpret_cast<uintptr_t>(lv_obj_get_user_data(instance_->activeTextarea_)));
  lv_keyboard_set_textarea(instance_->keyboard_, instance_->activeTextarea_);
  if (kind == FieldKind::Hex ||
      (kind == FieldKind::PAYLOAD && lv_dropdown_get_selected(instance_->payloadMode_) == 1)) {
    lv_keyboard_set_mode(instance_->keyboard_, LV_KEYBOARD_MODE_TEXT_UPPER);
  } else {
    lv_keyboard_set_mode(instance_->keyboard_, LV_KEYBOARD_MODE_TEXT_LOWER);
  }
  lv_obj_clear_flag(instance_->keyboardPanel_, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(instance_->keyboardPanel_);
}

void Ui::keyboardEvent(lv_event_t*) {
  if (!instance_) return;
  lv_keyboard_set_textarea(instance_->keyboard_, nullptr);
  lv_obj_add_flag(instance_->keyboardPanel_, LV_OBJ_FLAG_HIDDEN);
  instance_->activeTextarea_ = nullptr;
}
#endif

void Ui::spinEvent(lv_event_t* event) {
  if (!instance_) return;
  const intptr_t delta = reinterpret_cast<intptr_t>(lv_obj_get_user_data(lv_event_get_target(event)));
  if (delta > 0) lv_spinbox_increment(instance_->portSpinbox_);
  else lv_spinbox_decrement(instance_->portSpinbox_);
}

void Ui::showKeyEvent(lv_event_t*) {
  if (!instance_) return;
  lv_textarea_set_password_mode(instance_->appKeyArea_,
      !lv_obj_has_state(instance_->showKeySwitch_, LV_STATE_CHECKED));
}

void Ui::themeEvent(lv_event_t*) {
  if (!instance_ || !instance_->themeSwitch_) return;
  instance_->displaySettings_.darkMode =
      lv_obj_has_state(instance_->themeSwitch_, LV_STATE_CHECKED);
  if (!instance_->store_.saveDisplaySettings(instance_->displaySettings_)) {
    instance_->showMessage("Could not save display mode", true);
    return;
  }
  // Rebuild on the next UI tick; deleting the switch from its own event
  // callback would invalidate LVGL's active event target.
  instance_->themeChangePending_ = true;
}

void Ui::powerSettingsEvent(lv_event_t*) {
  if (!instance_ || !instance_->energySavingSwitch_ ||
      !instance_->brightnessDropdown_ || !instance_->screenOffDropdown_) return;
  static const uint8_t brightnessLevels[] = {4, 8, 12, 16};
  static const uint16_t timeouts[] = {30, 60, 120, 300};
  uint16_t brightness = lv_dropdown_get_selected(instance_->brightnessDropdown_);
  uint16_t timeout = lv_dropdown_get_selected(instance_->screenOffDropdown_);
  if (brightness > 3) brightness = 2;
  if (timeout > 3) timeout = 2;
  instance_->displaySettings_.energySaving =
      lv_obj_has_state(instance_->energySavingSwitch_, LV_STATE_CHECKED);
  instance_->displaySettings_.brightness = brightnessLevels[brightness];
  instance_->displaySettings_.screenOffSeconds = timeouts[timeout];
  if (!instance_->store_.saveDisplaySettings(instance_->displaySettings_)) {
    instance_->showMessage("Could not save power settings", true);
    return;
  }
  instance_->displaySettingsChanged_ = true;
}

void Ui::loadSdConfigEvent(lv_event_t*) {
  if (!instance_) return;
  const String path = instance_->sdConfigPath();
  const PacketLog::ConfigLoad result = instance_->log_.loadConfigFromSd(path.c_str());
  if (result != PacketLog::ConfigLoad::Ok) {
    const char* reason = result == PacketLog::ConfigLoad::NoCard ? "No SD card detected"
                       : result == PacketLog::ConfigLoad::NoFile ? "File not found in /configs"
                       : "Config file is invalid or incomplete";
    instance_->setSdConfigStatus(reason, true);
    return;
  }
  if (instance_->radio_.status().joined) instance_->radio_.requestDisconnect();
  instance_->gps_.reloadSettings();
  instance_->wifiSettingsChanged_ = true;
  instance_->displaySettingsChanged_ = true;
  // Refresh the in-memory caches (config_, wifiSettings_, displaySettings_,
  // txBoardSettings_) from NVS so the rebuild below renders the freshly loaded
  // values instead of the stale pre-load copies. Without this the file lands in
  // NVS but the UI still shows the old (empty) profiles.
  instance_->reloadStoredSettings();
  // A full rebuild is needed so every tab (including Display) reflects the
  // loaded settings and any theme change. Remember to return to this tab and
  // show the confirmation once the rebuild is done, instead of dropping the
  // user on Home with no feedback.
  snprintf(instance_->pendingSdMessage_, sizeof(instance_->pendingSdMessage_),
           "Loaded %s", path.c_str());
  instance_->restoreSystemSdTab_ = true;
  instance_->themeChangePending_ = true;
}

void Ui::saveSdConfigEvent(lv_event_t*) {
  if (!instance_) return;
  const String path = instance_->sdConfigPath();
  if (instance_->log_.saveConfigToSd(path.c_str())) {
    instance_->setSdConfigStatus((String("Saved ") + path).c_str(), false);
    instance_->refreshSdFileList();  // A new file should appear in the browser.
  } else {
    instance_->setSdConfigStatus("Could not write config (SD card?)", true);
  }
}

void Ui::setSdConfigStatus(const char* message, bool error) {
  if (!sdConfigStatus_ || !message) return;
  setLabelText(sdConfigStatus_, message);
  setTextColor(sdConfigStatus_, error ? ERROR : PRIMARY);
}

void Ui::promiscuousEvent(lv_event_t*) {
  if (!instance_ || !instance_->promiscuousSwitch_ ||
      !instance_->promiscuousFrequency_ || !instance_->promiscuousDataRate_) return;
  const bool enabled =
      lv_obj_has_state(instance_->promiscuousSwitch_, LV_STATE_CHECKED);
  const uint8_t channel = lv_dropdown_get_selected(instance_->promiscuousFrequency_);
  const uint8_t dataRate = lv_dropdown_get_selected(instance_->promiscuousDataRate_);
  if (!instance_->radio_.requestPromiscuous(enabled, channel, dataRate)) {
    lv_obj_clear_state(instance_->promiscuousSwitch_, LV_STATE_CHECKED);
    instance_->showMessage("Could not queue sniffer mode.", true);
  } else if (enabled) {
    instance_->showMessage("Sniffer starts; LoRaWAN session pauses.");
  } else {
    instance_->showMessage("Stopping sniffer; restoring LoRaWAN.");
  }
}

void Ui::txBoardEvent(lv_event_t* event) {
  if (!instance_) return;
  const intptr_t rawIndex = reinterpret_cast<intptr_t>(
      lv_obj_get_user_data(lv_event_get_target(event)));
  const lv_event_code_t code = lv_event_get_code(event);
  if (rawIndex < 0) {
    if (code == LV_EVENT_CLICKED || code == LV_EVENT_SHORT_CLICKED) {
      instance_->openTxBoardEditor(-1);
    }
    return;
  }
  if (rawIndex >= static_cast<intptr_t>(TX_BOARD_BUTTON_COUNT)) return;
  if (code == LV_EVENT_LONG_PRESSED) {
    instance_->openTxBoardEditor(static_cast<int8_t>(rawIndex));
    return;
  }
  if (code != LV_EVENT_SHORT_CLICKED) return;
  const TxBoardButton& entry = instance_->txBoardSettings_.buttons[rawIndex];
  uint8_t payload[255];
  uint8_t length = 0;
  if (!entry.used || !encodeTxBoardValue(entry.value, entry.mode, payload, length)) {
    instance_->showMessage("TX button contains invalid HEX.", true);
    return;
  }
  instance_->showMessage("TX board uplink queued.");
  instance_->showTxPending(entry.port, entry.confirmed);
  if (!instance_->radio_.requestSend(payload, length, entry.port, entry.confirmed, true)) {
    instance_->showMessage("TX board send rejected; join first.", true);
    instance_->showSnackbar(LV_SYMBOL_CLOSE " Send rejected", "Radio busy or command queue full",
                            ERROR, 5000);
  }
}

void Ui::txBoardSaveEvent(lv_event_t*) {
  if (!instance_ || instance_->txBoardEditIndex_ < 0) return;
  const char* name = lv_textarea_get_text(instance_->txBoardNameArea_);
  const char* value = lv_textarea_get_text(instance_->txBoardValueArea_);
  if (!name[0]) {
    instance_->showMessage("TX button name is required.", true);
    return;
  }
  static const uint32_t colors[] = {0x4F7CFF, 0x168C78, 0xC74352,
                                     0x8056C7, 0xB86717, 0x526078};
  TxBoardButton& entry = instance_->txBoardSettings_.buttons[instance_->txBoardEditIndex_];
  entry.used = true;
  strlcpy(entry.name, name, sizeof(entry.name));
  strlcpy(entry.value, value, sizeof(entry.value));
  entry.port = lv_spinbox_get_value(instance_->txBoardPortSpinbox_);
  entry.mode = lv_dropdown_get_selected(instance_->txBoardMode_) == 1
                   ? PayloadMode::Hex : PayloadMode::ASCII;
  entry.confirmed = lv_obj_has_state(instance_->txBoardConfirmed_, LV_STATE_CHECKED);
  const uint16_t color = lv_dropdown_get_selected(instance_->txBoardColor_);
  entry.color = colors[color < 6 ? color : 0];
  uint8_t payload[255];
  uint8_t payloadLength = 0;
  if (!encodeTxBoardValue(entry.value, entry.mode, payload, payloadLength)) {
    instance_->showMessage("HEX value needs complete byte pairs.", true);
    return;
  }
  if (!instance_->store_.saveTxBoardSettings(instance_->txBoardSettings_)) {
    instance_->showMessage("Could not save TX board.", true);
    return;
  }
  instance_->closeTxBoardEditor();
  instance_->createTxBoard(instance_->txBoardTab_);
  instance_->showMessage("TX button saved.");
}

void Ui::txBoardDeleteEvent(lv_event_t*) {
  if (!instance_ || instance_->txBoardEditIndex_ < 0) return;
  instance_->txBoardSettings_.buttons[instance_->txBoardEditIndex_] = TxBoardButton{};
  if (!instance_->store_.saveTxBoardSettings(instance_->txBoardSettings_)) {
    instance_->showMessage("Could not delete TX button.", true);
    return;
  }
  instance_->closeTxBoardEditor();
  instance_->createTxBoard(instance_->txBoardTab_);
  instance_->showMessage("TX button deleted.");
}

void Ui::txBoardCloseEvent(lv_event_t*) {
  if (instance_) instance_->closeTxBoardEditor();
}

void Ui::txBoardPortEvent(lv_event_t* event) {
  if (!instance_ || !instance_->txBoardPortSpinbox_) return;
  const intptr_t delta = reinterpret_cast<intptr_t>(
      lv_obj_get_user_data(lv_event_get_target(event)));
  if (delta > 0) lv_spinbox_increment(instance_->txBoardPortSpinbox_);
  else lv_spinbox_decrement(instance_->txBoardPortSpinbox_);
}

void Ui::loraProfileEvent(lv_event_t*) {
  if (!instance_) return;
  const uint16_t selected = lv_dropdown_get_selected(instance_->loraProfile_);
  if (selected >= LORAWAN_PROFILE_COUNT || selected == instance_->config_.selectedProfile) return;
  instance_->config_.selectedProfile = selected;
  instance_->store_.saveConfig(instance_->config_);
  instance_->loadLoraFields();
  if (instance_->radio_.status().joined) {
    instance_->radio_.requestDisconnect();
    instance_->showMessage("Profile switched; disconnected from previous network.");
  } else {
    instance_->showMessage("Profile selected.");
  }
}

void Ui::wifiProfileEvent(lv_event_t*) {
  if (!instance_) return;
  const uint16_t selected = lv_dropdown_get_selected(instance_->wifiProfile_);
  if (selected >= WIFI_PROFILE_COUNT) return;
  instance_->wifiSettings_.selectedProfile = selected;
  instance_->loadWifiFields();
}

void Ui::saveWifiEvent(lv_event_t*) {
  if (instance_) instance_->readAndSaveWifiSettings();
}

void Ui::wifiScanEvent(lv_event_t*) {
  if (!instance_ || !instance_->wifiWeb_ || !instance_->wifiScanDropdown_) return;
  instance_->wifiWeb_->beginScan();
  instance_->wifiScanPending_ = true;
  instance_->wifiScanStartedAt_ = millis();
  lv_dropdown_set_options(instance_->wifiScanDropdown_, "Scanning...");
}

void Ui::wifiScanPickEvent(lv_event_t*) {
  if (!instance_ || !instance_->wifiScanDropdown_ || !instance_->wifiSsidArea_) return;
  if (lv_dropdown_get_selected(instance_->wifiScanDropdown_) == 0) return;  // Header row.
  char ssid[33];
  lv_dropdown_get_selected_str(instance_->wifiScanDropdown_, ssid, sizeof(ssid));
  lv_textarea_set_text(instance_->wifiSsidArea_, ssid);
}

void Ui::pollWifiScan() {
  if (!wifiScanPending_ || !wifiWeb_ || !wifiScanDropdown_) return;
  switch (wifiWeb_->scanState()) {
    case WifiWebService::ScanState::Running:
      if (millis() - wifiScanStartedAt_ > 8000) {
        wifiScanPending_ = false;
        lv_dropdown_set_options(wifiScanDropdown_, "Scan timed out");
      }
      return;
    case WifiWebService::ScanState::Idle:
      wifiScanPending_ = false;
      lv_dropdown_set_options(wifiScanDropdown_, "No networks found");
      return;
    case WifiWebService::ScanState::Done:
      break;
  }
  wifiScanPending_ = false;
  String ssids[24];
  const uint8_t count = wifiWeb_->scanResults(ssids, 24);
  if (!count) {
    lv_dropdown_set_options(wifiScanDropdown_, "No networks found");
    return;
  }
  String options = "Pick network...";
  for (uint8_t i = 0; i < count; ++i) {
    options += '\n';
    options += ssids[i];
  }
  lv_dropdown_set_options(wifiScanDropdown_, options.c_str());
}

void Ui::trackerPortEvent(lv_event_t* event) {
  if (!instance_) return;
  const intptr_t delta = reinterpret_cast<intptr_t>(lv_obj_get_user_data(lv_event_get_target(event)));
  if (delta > 0) lv_spinbox_increment(instance_->trackerPortSpinbox_);
  else lv_spinbox_decrement(instance_->trackerPortSpinbox_);
}

void Ui::saveTrackerEvent(lv_event_t*) {
  if (!instance_) return;
  static const uint16_t intervals[] = {5, 15, 30, 60, 180, 360, 1440};
  const uint16_t selected = lv_dropdown_get_selected(instance_->trackerInterval_);
  TrackerSettings settings;
  settings.enabled = lv_obj_has_state(instance_->trackerSwitch_, LV_STATE_CHECKED);
  settings.intervalMinutes = intervals[selected <= 6 ? selected : 6];
  settings.port = lv_spinbox_get_value(instance_->trackerPortSpinbox_);
  if (!instance_->store_.saveTrackerSettings(settings)) {
    lv_label_set_text(instance_->trackerStatus_, "Could not save tracker settings");
    return;
  }
  instance_->gps_.reloadSettings();
  instance_->refreshGps(true);
}

void Ui::gpsPowerEvent(lv_event_t*) {
  if (!instance_ || !instance_->gpsPowerSwitch_) return;
  instance_->gps_.setEnabled(lv_obj_has_state(instance_->gpsPowerSwitch_, LV_STATE_CHECKED));
  instance_->refreshGps(true);
}

void Ui::mapZoomInEvent(lv_event_t*) {
  if (!instance_) return;
  instance_->map_.zoomBy(1);
  instance_->refreshMap(true);
}

void Ui::mapZoomOutEvent(lv_event_t*) {
  if (!instance_) return;
  instance_->map_.zoomBy(-1);
  instance_->refreshMap(true);
}

void Ui::mapCenterEvent(lv_event_t*) {
  if (!instance_) return;
  instance_->map_.centerOnGps(instance_->gps_.status());
  instance_->refreshMap(true);
}

void Ui::mapServerEvent(lv_event_t*) {
  if (!instance_) return;
  instance_->map_.nextServer();
  instance_->refreshMap(true);
}

void Ui::mapDragEvent(lv_event_t* event) {
  if (!instance_) return;
  if (lv_event_get_code(event) == LV_EVENT_PRESSED) {
    instance_->mapDragged_ = false;
    return;
  }
  lv_indev_t* indev = lv_indev_get_act();
  if (!indev) return;
  lv_point_t vector;
  lv_indev_get_vect(indev, &vector);
  if (!vector.x && !vector.y) return;
  instance_->mapDragged_ = true;
  // The map follows the pointer, so the viewport moves the opposite way.
  // No forced render here: MapService coalesces the drag into a few frames and
  // the Map tab's periodic refresh picks them up.
  instance_->map_.panPixels(-vector.x, -vector.y);
}

void Ui::mapClickEvent(lv_event_t*) {
  if (!instance_ || !instance_->mapCanvas_) return;
  lv_indev_t* indev = lv_indev_get_act();
  if (!indev) return;
  lv_point_t point;
  lv_indev_get_point(indev, &point);

  // While measuring, every single click sets a point instead of zooming.
  if (instance_->map_.measureActive()) {
    lv_area_t canvas;
    lv_obj_get_coords(instance_->mapCanvas_, &canvas);
    instance_->map_.addMeasurePoint(static_cast<int16_t>(point.x - canvas.x1),
                                    static_cast<int16_t>(point.y - canvas.y1));
    instance_->lastMapClickAt_ = 0;
    instance_->refreshMap(true);
    return;
  }

  constexpr uint32_t DOUBLE_CLICK_MS = 450;
  constexpr int16_t DOUBLE_CLICK_SLOP = 12;  // Trackball moves in 8 px steps.
  const uint32_t now = millis();
  const bool isDouble =
      now - instance_->lastMapClickAt_ <= DOUBLE_CLICK_MS &&
      abs(point.x - instance_->lastMapClickPoint_.x) <= DOUBLE_CLICK_SLOP &&
      abs(point.y - instance_->lastMapClickPoint_.y) <= DOUBLE_CLICK_SLOP;
  instance_->lastMapClickAt_ = now;
  instance_->lastMapClickPoint_ = point;
  if (!isDouble) return;
  instance_->lastMapClickAt_ = 0;  // Do not chain a third click into another zoom.

  // Translate the screen position into canvas-local pixels.
  lv_area_t area;
  lv_obj_get_coords(instance_->mapCanvas_, &area);
  instance_->map_.zoomAtPixel(static_cast<int16_t>(point.x - area.x1),
                              static_cast<int16_t>(point.y - area.y1), 1);
  instance_->refreshMap(true);
}

void Ui::mapMeasureEvent(lv_event_t*) {
  if (!instance_) return;
  // Pressing the ruler again while a result is on screen clears it.
  if (instance_->map_.measureActive() || instance_->map_.measurePointCount()) {
    instance_->map_.clearMeasure();
  } else {
    instance_->map_.startMeasure();
  }
  instance_->refreshMap(true);
}

void Ui::mapLongPressEvent(lv_event_t*) {
  if (!instance_ || !instance_->mapCanvas_) return;
  // Holding the button down to pan also produces a long press; ignore those.
  if (instance_->mapDragged_ || instance_->poiEditor_) return;
  lv_indev_t* indev = lv_indev_get_act();
  if (!indev) return;
  lv_point_t point;
  lv_indev_get_point(indev, &point);
  lv_area_t area;
  lv_obj_get_coords(instance_->mapCanvas_, &area);
  double latitude = 0.0;
  double longitude = 0.0;
  instance_->map_.pixelToCoordinate(static_cast<int16_t>(point.x - area.x1),
                                    static_cast<int16_t>(point.y - area.y1),
                                    latitude, longitude);
  instance_->openPoiEditor(latitude, longitude);
}

void Ui::openPoiEditor(double latitude, double longitude) {
  if (poiEditor_) return;
  poiLatitude_ = latitude;
  poiLongitude_ = longitude;

  poiEditor_ = lv_obj_create(lv_scr_act());
  lv_obj_set_size(poiEditor_, 300, 150);
  lv_obj_center(poiEditor_);
  lv_obj_set_style_bg_color(poiEditor_, CARD, 0);
  lv_obj_set_style_border_color(poiEditor_, PRIMARY, 0);
  lv_obj_set_style_border_width(poiEditor_, 2, 0);
  lv_obj_set_style_pad_all(poiEditor_, 8, 0);
  lv_obj_clear_flag(poiEditor_, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_move_foreground(poiEditor_);

  char title[48];
  snprintf(title, sizeof(title), "New POI  %.5f, %.5f", latitude, longitude);
  lv_obj_t* caption = label(poiEditor_, title, &lv_font_montserrat_10, TEXT_MUTED);
  lv_obj_align(caption, LV_ALIGN_TOP_LEFT, 0, 0);

  poiNameArea_ = lv_textarea_create(poiEditor_);
  lv_textarea_set_one_line(poiNameArea_, true);
  lv_textarea_set_max_length(poiNameArea_, 24);
  lv_textarea_set_placeholder_text(poiNameArea_, "Name");
  lv_obj_set_size(poiNameArea_, 160, 34);
  lv_obj_align(poiNameArea_, LV_ALIGN_TOP_LEFT, 0, 20);
  addToGroup(poiNameArea_);

  poiColor_ = lv_dropdown_create(poiEditor_);
  lv_dropdown_set_options(poiColor_, "Red\nBlue\nGreen\nPurple\nOrange\nGray");
  lv_obj_set_size(poiColor_, 112, 34);
  lv_obj_align(poiColor_, LV_ALIGN_TOP_RIGHT, 0, 20);
  addToGroup(poiColor_);

  lv_obj_t* save = createButton(poiEditor_, LV_SYMBOL_SAVE " Save", poiSaveEvent, 130, 34);
  lv_obj_align(save, LV_ALIGN_BOTTOM_LEFT, 0, 0);
  lv_obj_t* cancel = createButton(poiEditor_, LV_SYMBOL_CLOSE " Cancel", poiCancelEvent, 130, 34);
  lv_obj_set_style_bg_color(cancel, lv_color_hex(0x526078), 0);
  lv_obj_align(cancel, LV_ALIGN_BOTTOM_RIGHT, 0, 0);

  lv_group_focus_obj(poiNameArea_);
}

void Ui::closePoiEditor() {
  if (poiEditor_) lv_obj_del(poiEditor_);
  poiEditor_ = nullptr;
  poiNameArea_ = nullptr;
  poiColor_ = nullptr;
  if (mapCanvas_) lv_group_focus_obj(mapCanvas_);
}

void Ui::poiSaveEvent(lv_event_t*) {
  if (!instance_ || !instance_->poiEditor_) return;
  static const uint32_t colors[] = {0xE05252, 0x4F7CFF, 0x168C78,
                                    0x8056C7, 0xB86717, 0x526078};
  const char* name = lv_textarea_get_text(instance_->poiNameArea_);
  if (!name[0]) {
    instance_->showMessage("POI name is required.", true);
    return;
  }
  const uint16_t selected = lv_dropdown_get_selected(instance_->poiColor_);
  instance_->map_.addPoi(name, instance_->poiLatitude_, instance_->poiLongitude_,
                         colors[selected < 6 ? selected : 0]);
  instance_->closePoiEditor();
  instance_->refreshMap(true);
}

void Ui::poiCancelEvent(lv_event_t*) {
  if (instance_) instance_->closePoiEditor();
}

void Ui::mapKeyEvent(lv_event_t* event) {
  if (!instance_) return;
  constexpr int16_t STEP = 24;
  switch (lv_event_get_key(event)) {
    case 'w': case 'W': instance_->map_.panPixels(0, -STEP); break;
    case 's': case 'S': instance_->map_.panPixels(0, STEP); break;
    case 'a': case 'A': instance_->map_.panPixels(-STEP, 0); break;
    case 'd': case 'D': instance_->map_.panPixels(STEP, 0); break;
    case 'r': case 'R': instance_->map_.zoomBy(1); break;
    case 'f': case 'F': instance_->map_.zoomBy(-1); break;
    default: return;
  }
  instance_->refreshMap(true);
}

void Ui::tabChangeEvent(lv_event_t*) {
  if (!instance_ || !instance_->rootTabs_) return;
  // Give the map the keyboard focus so W/A/S/D reach it without the user
  // having to select the canvas first.
  if (lv_tabview_get_tab_act(instance_->rootTabs_) == TAB_MAP && instance_->mapCanvas_) {
    lv_group_focus_obj(instance_->mapCanvas_);
  }
}
