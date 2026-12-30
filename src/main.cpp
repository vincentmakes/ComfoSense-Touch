#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <Wire.h>
#include "TouchDrvGT911.hpp"

#include "serial_logger.h"
#define Serial LogSerial 

// ============================================================================
// CRITICAL: Board detection MUST come first!
// ============================================================================
#include "board_config.h"  // Auto-detects Touch LCD V3/V4 vs RS485-CAN board

// Configuration: secrets.h (optional) and built-in values, then the settings
// saved in NVS (config_store.h)
#include "config/build_defaults.h"
#include "config/config_store.h"
#include "mqtt/topic.h"

// Your app modules
#include "wifi/wifi.h"
#include "comfoair/comfoair.h"
#include "comfoair/sensor_data.h"
#include "comfoair/filter_data.h"
#include "comfoair/control_manager.h"
#include "comfoair/error_data.h"
#include "comfoair/fan_data.h"
#include "screen/screen_manager.h"
#include "mqtt/mqtt.h"
#include "mqtt/main_feed_guard.h"
#include "mqtt/presence_service.h"
#include "ota/ota.h"
#include "portal/portal.h"

#include "time/time_manager.h"
#include <Preferences.h>
#include "lvgl.h"
#include "ui/GUI.h"
#include "ui/swipe_detector.h"
#include "version.h"
#include "ui/touch_point.h"


// Touch presses seen, and those held for at least MIN_PRESS_DURATION_MS
static uint32_t touch_read_counter = 0;
static uint32_t event_fire_counter = 0;

// Display configuration
#define SCREEN_WIDTH   480
#define SCREEN_HEIGHT  480

// ============================================================================
// PIN DEFINITIONS - Now handled by board_config.h!
// The macros EXPA_I2C_SDA, EXPA_I2C_SCL, etc. are automatically configured
// based on detected board type. No more hardcoded pins!
// ============================================================================

// GT911 touch controller
TouchDrvGT911 touch;

// ============================================================================
// DISPLAY OBJECTS - Only created/initialized on Touch LCD board
// CRITICAL: These objects are NULL pointers on RS485-CAN board to prevent
// GPIO17/18/21 from being initialized by RGB panel constructor, as those
// pins are connected to RS485 transceiver hardware and must stay LOW.
// ============================================================================
Arduino_DataBus *bus = nullptr;
Arduino_ESP32RGBPanel *rgbpanel = nullptr;
Arduino_RGB_Display *gfx = nullptr;

// LVGL display buffers
static lv_color_t *lv_buf1 = nullptr;
static lv_color_t *lv_buf2 = nullptr;
static const size_t lv_buf_pixels = SCREEN_WIDTH * 60;

// Your subsystems
comfoair::ComfoAir *comfo = nullptr;
comfoair::WiFi *wifi = nullptr;
comfoair::MQTT *mqtt = nullptr;
comfoair::OTA *ota = nullptr;
comfoair::Portal *portal = nullptr;
comfoair::PresenceService *presence = nullptr;   // list of devices (MQTT), setup page
comfoair::TimeManager *timeMgr = nullptr;
comfoair::SensorDataManager *sensorData = nullptr;
comfoair::FilterDataManager *filterData = nullptr;
comfoair::ControlManager *controlMgr = nullptr;
comfoair::ErrorDataManager *errorData = nullptr;
comfoair::ScreenManager *screenMgr = nullptr;
comfoair::FanDataManager *fanData = nullptr;

// Track current IO expander GPIO output state
// V3: maps to TCA9554 output register 0x01 (default 0x0E = backlight on, LCD reset + SD CS high)
// V4: maps to CH32V003 output register 0x02 (set to 0xBF = all high except the buzzer)
static uint8_t current_io_output_state = 0x0E;

// C interface functions for GUI to call control manager
extern "C" {
  void control_manager_increase_fan_speed() {
    if (controlMgr) controlMgr->increaseFanSpeed();
  }
  
  void control_manager_decrease_fan_speed() {
    if (controlMgr) controlMgr->decreaseFanSpeed();
  }
  
  void control_manager_activate_boost() {
    if (controlMgr) controlMgr->activateBoost();
  }
  
  void control_manager_toggle_mode() {
    if (controlMgr) controlMgr->toggleMode();
  }
  
  void control_manager_set_temp_profile(uint8_t profile) {
    if (controlMgr) controlMgr->setTempProfile(profile);
  }

  // Backlight, for the brightness slider on the settings screen
  uint8_t screen_get_brightness(void) {
    return screenMgr ? screenMgr->getBrightness() : DIMMING_DEFAULT_BRIGHTNESS;
  }

  void screen_set_brightness(uint8_t brightness) {
    if (screenMgr) screenMgr->setBrightness(brightness);
  }

  void screen_save_brightness(void) {
    if (screenMgr) screenMgr->saveBrightness();
  }

  bool screen_dimming_available(void) {
    return screenMgr && screenMgr->isDimmingAvailable();
  }

  bool screen_uses_software_pwm(void) {
    return screenMgr && screenMgr->usesSoftwarePWM();
  }

  bool screen_is_on(void) {
    return !screenMgr || screenMgr->isScreenOn();
  }

  // Night mode controls on the settings screen (applied at once, saved later)
  bool screen_night_mode_enabled(void) {
    return screenMgr ? screenMgr->isNightTimeModeEnabled() : NTM_ENABLED;
  }

  void screen_set_night_mode_enabled(bool enabled) {
    if (screenMgr) screenMgr->setNightTimeModeEnabled(enabled);
  }

  // Window times in minutes of the day (0-1439)
  uint16_t screen_night_start_minute(void) {
    return screenMgr ? screenMgr->getNightStartMinute() : NTM_START_HOUR * 60;
  }

  uint16_t screen_night_end_minute(void) {
    return screenMgr ? screenMgr->getNightEndMinute() : NTM_END_HOUR * 60;
  }

  void screen_set_night_window(uint16_t start_min, uint16_t end_min) {
    if (screenMgr) screenMgr->setNightTimeWindow(start_min, end_min);
  }

  bool screen_night_mode_permanent(void) {
    return screenMgr ? screenMgr->isPermanentNightMode() : comfoair::config().ntm_permanent;
  }
}

// ============================================================================
// SCREEN LANGUAGE - NVS namespace "comfosense", key "lang" (code: en, de, ...).
// Read at boot, UI_LANGUAGE from secrets.h until one is stored. A change on
// the settings screen is applied at once and stored 3 s after the last tap,
// only if it differs from what loadLanguage() would read back (flash wear).
// ============================================================================
static const char* LANG_PREFS_NAMESPACE = "comfosense";
static const char* LANG_PREFS_KEY = "lang";
static const unsigned long LANG_SAVE_DELAY_MS = 3000;
static GUI_Lang lang_saved = GUI_LANG_EN;   // what loadLanguage() reads back
static bool lang_save_pending = false;
static unsigned long lang_changed_ms = 0;

static void loadLanguage() {
  GUI_Lang lang = GUI_lang_from_code(UI_LANGUAGE);
  Preferences prefs;
  if (prefs.begin(LANG_PREFS_NAMESPACE, false)) {
    if (prefs.isKey(LANG_PREFS_KEY)) {
      String code = prefs.getString(LANG_PREFS_KEY, "");
      GUI_Lang stored = GUI_lang_from_code(code.c_str());
      if (code == GUI_lang_code(stored)) {
        lang = stored;
      } else {
        Serial.printf("[LANG] Stored language '%s' unknown - using secrets.h\n", code.c_str());
      }
    }
    prefs.end();
  }
  lang_saved = lang;
  GUI_set_lang(lang);
  Serial.printf("[LANG] Screen language: %s\n", GUI_lang_code(lang));
}

static void saveLanguageIfDue() {
  if (!lang_save_pending || millis() - lang_changed_ms < LANG_SAVE_DELAY_MS) return;
  lang_save_pending = false;

  GUI_Lang lang = GUI_get_lang();
  if (lang == lang_saved) return;   // changed and changed back: nothing to write

  Preferences prefs;
  if (!prefs.begin(LANG_PREFS_NAMESPACE, false)) {
    Serial.println("[LANG] Could not open NVS - language not saved");
    return;
  }
  const char* code = GUI_lang_code(lang);
  bool ok = prefs.putString(LANG_PREFS_KEY, code) == strlen(code);
  prefs.end();
  if (ok) lang_saved = lang;
  Serial.printf("[LANG] Language %s %s\n", code, ok ? "saved" : "NOT saved");
}

extern "C" void screen_language_changed(void) {
  lang_save_pending = true;
  lang_changed_ms = millis();
}

// ============================================================================
// SETUP PORTAL - a save applied while running (Portal::loop(), after the
// answer was sent; loop() context). Each value through its owner, as the
// settings screen does it; the screen parts only with a display.
// ============================================================================
void comfoair::portalApplySettings(const comfoair::PortalApply& a) {
  if (a.tz && timeMgr) timeMgr->applyTimeZone();
  if (screenMgr) {
    if (a.permanent) screenMgr->setPermanentNightMode(comfoair::config().ntm_permanent);
    if (a.wake) screenMgr->setWakeDuration(comfoair::config().ntm_wake_s * 1000UL);
  }
  if (!hasDisplay()) return;

  bool redraw = false;
  if (a.lang) {
    GUI_set_lang(GUI_lang_from_code(a.lang_code));
    GUI_apply_language();
    screen_language_changed();   // stored 3 s later, as a tap on the screen
    Serial.printf("[LANG] Screen language: %s (setup page)\n", a.lang_code);
  }
  if (a.brightness && screenMgr) {
    screenMgr->setBrightness(a.brightness_value);
    screenMgr->saveBrightness();
    GUI_settings_init_brightness();
    Serial.printf("[Dimming] Brightness %u%% (setup page)\n", (unsigned)a.brightness_value);
    redraw = true;
  }
  if (screenMgr && (a.night_window || a.night_on || a.permanent)) {
    // Window first: switching on takes the window state as it is then
    if (a.night_window) screenMgr->setNightTimeWindow(a.night_start, a.night_end);
    if (a.night_on) screenMgr->setNightTimeModeEnabled(a.night_on_value);
    GUI_settings_init_night_mode();
    redraw = true;
  }
  if (a.filter_days && filterData) filterData->thresholdChanged();
  if (redraw) GUI_request_display_refresh();
}

// ============================================================================
// WEB APP (/app, bridge only) - what its page shows, and its presses. Called
// from the web server's handlers (loop() context). With or without a display:
// nothing here touches LVGL, ControlManager's GUI calls check hasDisplay().
// ============================================================================
static int appShownMode() {
  switch (controlMgr->getShownMode()) {
    case comfoair::ControlManager::SHOWN_MODE_AUTO: return comfoair::APP_MODE_AUTO;
    case comfoair::ControlManager::SHOWN_MODE_TEMP:   // MANUAL with the clock, see appShownTemp()
    case comfoair::ControlManager::SHOWN_MODE_MANUAL: return comfoair::APP_MODE_MANUAL;
    default: return comfoair::APP_MODE_UNKNOWN;
  }
}

static bool appShownTemp() {
  return controlMgr->getShownMode() == comfoair::ControlManager::SHOWN_MODE_TEMP;
}

void comfoair::appFillLive(comfoair::AppLive& out, const char* lang_code) {
  static char filter_line[comfoair::APP_FILTER_LINE_LEN];
  static char clock_text[8];
  static char date_text[comfoair::APP_DATE_LEN];
  static char error_line[comfoair::ErrorSet::LINES_MAX_LEN + 1];
  filter_line[0] = clock_text[0] = date_text[0] = error_line[0] = '\0';

  GUI_Lang lang = GUI_get_lang();
  if (lang_code) {
    // GUI_lang_from_code() answers English for an unknown code
    GUI_Lang wanted = GUI_lang_from_code(lang_code);
    if (strcmp(lang_code, GUI_lang_code(wanted)) == 0) lang = wanted;
  }

  out.fw = FIRMWARE_VERSION;
  out.name = comfoair::config().dev_name;
  out.lang = GUI_lang_code(lang);

  if (controlMgr) {
    out.speed = controlMgr->getCurrentFanSpeed();
    out.boost = controlMgr->isBoostActive();
    out.boost_min = controlMgr->getRemainingBoostMinutes();
    out.mode = appShownMode();
    out.mode_temp = appShownTemp();
    // Not reported yet (255): normal, as the screen's button shows it
    uint8_t profile = controlMgr->getCurrentTempProfile();
    out.profile = profile <= 2 ? profile : 0;
  }

  if (comfo) {
    comfoair::LiveState& s = comfo->liveState();
    out.has_in_temp = s.hasInTemp();
    out.in_temp = s.inTemp();
    out.has_in_hum = s.hasInHum();
    out.in_hum = s.inHum();
    out.has_out_temp = s.hasOutTemp();
    out.out_temp = s.outTemp();
    out.has_out_hum = s.hasOutHum();
    out.out_hum = s.outHum();
    out.has_filter_days = s.hasFilterDays();
    out.filter_days = s.filterDays();
    out.error = s.anyError(millis());
    if (s.shownFault()) comfoair::ErrorSet::screenLines(s.shownFault(), error_line, sizeof(error_line));
    out.unit = s.unitHeard(millis());
  }
  if (out.has_filter_days) {
    GUI_format_filter_line_lang(lang, filter_line, sizeof(filter_line), out.filter_days);
  }
  out.filter_threshold = comfoair::config().filter_warn_days;   // as FilterDataManager
  out.filter_line = filter_line;
  out.error_line = error_line;

  struct tm now;
  if (timeMgr && timeMgr->shownTime(&now)) {
    comfoair::TimeManager::clockText(now, clock_text, sizeof(clock_text));
    GUI_format_date_lang(lang, date_text, sizeof(date_text), now.tm_mday, now.tm_mon + 1,
                         now.tm_year + 1900);
  }
  out.time = clock_text;
  out.date = date_text;

  int level = wifi ? wifi->iconLevel() : 0;
  out.wifi = level > 0 ? level : 0;   // -1 = not connected
  out.screen = hasDisplay();
  if (fanData) fanData->snapshot(&out.perf);
}

// The functions the touch events call. None of them waits, except in the CAN
// driver: twai_transmit() blocks at most 5 ms per frame, and only while its
// 32-frame queue is full (twai_wrapper.h), as for a touch or MQTT command.
void comfoair::appPress(const comfoair::AppPress& p) {
  if (!controlMgr) return;
  switch (p.button) {
    case comfoair::APP_MINUS: control_manager_decrease_fan_speed(); break;
    case comfoair::APP_PLUS: control_manager_increase_fan_speed(); break;
    case comfoair::APP_BOOST: control_manager_activate_boost(); break;
    case comfoair::APP_PROFILE: control_manager_set_temp_profile((uint8_t)p.value); break;
    case comfoair::APP_MODE:
      if (comfoair::appModeToggleNeeded(appShownMode(), appShownTemp(), p.value)) controlMgr->setMode(p.value != 0);
      break;
  }
}

// ============================================================================
// PAGE SHOWN (GUI_Navigation.c, from GUI_process_navigation() in loop()).
// Remote client: the 12 performance topics are only subscribed while the
// PERFORMANCE page is shown. The hook only notes the page; loop() switches
// the MQTT group (applyPageChange()). A wired screen gets its values from
// CAN and does nothing here.
// ============================================================================
static volatile int shown_page = GUI_PAGE_MAIN;
static volatile bool page_change_pending = false;

extern "C" void screen_page_changed(int page) {
  shown_page = page;
  page_change_pending = true;
}

// Remote client only. Connection on which the bridge was last asked for the
// performance values (0 = not asked since the page was opened)
static uint32_t performance_asked_on = 0;

static void applyPageChange() {
  if (!page_change_pending) return;
  page_change_pending = false;
  if (!comfoair::clientMode()) return;   // a wired screen ignores the hook
  bool performance = (shown_page == GUI_PAGE_ADVANCED);
  if (mqtt && mqtt->setGroupActive(comfoair::MQTT::GROUP_PERFORMANCE, performance)) {
    performance_asked_on = 0;
    if (!performance) {
      // Left the page: forget its values, so it never shows old figures. The
      // tiles show "--" until fresh values arrive after the next opening.
      if (fanData) fanData->forgetRemoteValues();
    }
  }
}

// Remote client only (called from loop() in client mode).
// PERFORMANCE page shown: ask the bridge once per connection for the values
// it knows (comfoair/commands/publish_performance), so the tiles fill at once
// and not only when a value changes at the unit. Sent from loop(), after the
// group was subscribed, so the answers arrive after the subscriptions. An
// older bridge does not answer; the tiles then fill as the values arrive.
static void requestPerformanceValues() {
  if (!mqtt || !mqtt->isConnected()) return;
  if (!mqtt->isGroupActive(comfoair::MQTT::GROUP_PERFORMANCE)) return;
  uint32_t connects = mqtt->connectCount();
  if (performance_asked_on == connects) return;
  performance_asked_on = connects;
  char t[comfoair::topic::SIZE];
  mqtt->writeToTopic(comfoair::topic::command(t, sizeof(t), "publish_performance"), "");
}

// ============================================================================
// MAIN-SCREEN FEED (remote client; compiled in every build, used in client
// mode only). fan_speed, the two mode topics, the
// temperature profile and the filter days come once per change. Every 60 s
// the client subscribes again to the main-screen topics, so the broker
// re-sends their retained values (what a restart did); if fan_speed stays
// silent through three refreshes, the connection is dropped and made again.
// See mqtt/main_feed_guard.h.
// ============================================================================
static comfoair::MainFeedGuard feedGuard;
static uint32_t feed_guard_connects = 0;
static bool feed_guard_connected = false;
static unsigned refresh_corrections = 0;   // refresh answers that changed the screen

static const char* const MAIN_SCREEN_NAMES[] = {
  "fan_speed",
  "operating_mode",
  "ventilation_mode",
  "temp_profile",
  "remaining_days_filter_replacement",
  "extract_air_temp",
  "outdoor_air_temp",
  "extract_air_humidity",
  "outdoor_air_humidity",
  "errors",
};
static const size_t MAIN_SCREEN_TOPIC_COUNT = sizeof(MAIN_SCREEN_NAMES) / sizeof(MAIN_SCREEN_NAMES[0]);

// Full topics, built once at boot with the prefix (refreshTopics() needs
// them to live while it runs)
static char main_screen_topic_buf[MAIN_SCREEN_TOPIC_COUNT][comfoair::topic::SIZE];
static const char* MAIN_SCREEN_TOPICS[MAIN_SCREEN_TOPIC_COUNT];

static void buildMainScreenTopics() {
  for (size_t i = 0; i < MAIN_SCREEN_TOPIC_COUNT; i++) {
    MAIN_SCREEN_TOPICS[i] = comfoair::topic::state(main_screen_topic_buf[i],
                                                   sizeof(main_screen_topic_buf[i]),
                                                   MAIN_SCREEN_NAMES[i]);
  }
}

// A new connection is noticed here, also from inside a callback: the retained
// values arrive while MQTT::loop() is still subscribing
static void syncFeedGuardConnection() {
  if (!mqtt) return;
  uint32_t connects = mqtt->connectCount();
  if (connects != feed_guard_connects) {
    feed_guard_connects = connects;
    feedGuard.onConnected(millis());
  }
}

static void runFeedGuard() {
  if (!mqtt) return;
  syncFeedGuardConnection();
  bool connected = mqtt->isConnected();
  if (feed_guard_connected && !connected) feedGuard.onDisconnected();
  feed_guard_connected = connected;

  bool in_flight = controlMgr && controlMgr->commandInFlight();
  switch (feedGuard.tick(millis(), connected, in_flight)) {
    case comfoair::MainFeedGuard::REFRESH:
      mqtt->refreshTopics(MAIN_SCREEN_TOPICS, MAIN_SCREEN_TOPIC_COUNT);
      break;
    case comfoair::MainFeedGuard::RECONNECT:
      Serial.printf("MQTT: no fan_speed after %d refreshes - reconnecting\n",
                    (int)comfoair::MainFeedGuard::MAX_SILENT_REFRESHES);
      mqtt->reconnect();
      break;
    default:
      break;
  }
}

// A refresh answer that changed the screen: a live update was missed
static void noteRefreshCorrection(const char* topic, const char* from, const char* to) {
  if (!feedGuard.isRefreshAnswer(millis())) return;
  refresh_corrections++;
  Serial.printf("MQTT: refresh corrected %s %s -> %s (live update was missed, #%u)\n",
                topic, from, to, refresh_corrections);
}

// Global touch input device for manual polling
static lv_indev_t *global_touch_indev = nullptr;
static bool touch_initialized = false;

// ============================================================================
// IO EXPANDER ABSTRACTION
// Routes writes to correct I2C address based on detected board version
// ============================================================================
static void io_expander_write(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(getIOExpanderAddr());
  Wire.write(reg);
  Wire.write(val);
  Wire.endTransmission();
}

// ============================================================================
// BACKLIGHT CONTROL - version-aware
// V3: Toggle BL_EN bit (bit 1) in TCA9554 output register
// V4: Write PWM duty to CH32V003 register 0x05
// INVERTED: Higher duty = more FB pull-down = DIMMER
// Useful visible range: duty 30 (bright) to 240 (dim)
// 80% brightness = 240 - (80 * 210 / 100) = 72
#define V4_PWM_DEFAULT_DUTY  72   // ~80% brightness
// ============================================================================
static void control_backlight(bool on) {
  if (isTouchLCDv3()) {
    // V3: Toggle EXIO2/BL_EN (bit 1) in TCA9554 output register
    if (on) {
      current_io_output_state |= (1 << V3_BIT_BL_EN);
      Serial.println("[Backlight V3] ON");
    } else {
      current_io_output_state &= ~(1 << V3_BIT_BL_EN);
      Serial.println("[Backlight V3] OFF");
    }
    io_expander_write(TCA9554_REG_OUTPUT, current_io_output_state);
    
  } else if (isTouchLCDv4()) {
    // V4: Backlight is controlled via dedicated PWM register (0x05)
    // NOT a bit in the GPIO output register!
    if (on) {
      io_expander_write(CH32V003_REG_PWM, V4_PWM_DEFAULT_DUTY);  // Restore default brightness
      Serial.printf("[Backlight V4] ON (PWM=%d, inverted)\n", V4_PWM_DEFAULT_DUTY);
    } else {
      io_expander_write(CH32V003_REG_PWM, CH32V003_PWM_MAX);  // Max duty = backlight off (inverted)
      Serial.println("[Backlight V4] OFF (PWM=0)");
    }
  }
}

// ============================================================================
// IO EXPANDER INITIALIZATION - version-aware
// V3: TCA9554 reset sequence with staged power-on
// V4: CH32V003 all outputs high except the buzzer + direction config + PWM init
// ============================================================================
static void init_expander() {
  // Use board-detected I2C pins (EXPA_I2C_SDA and EXPA_I2C_SCL are auto-configured)
  Wire.begin(EXPA_I2C_SDA, EXPA_I2C_SCL, 400000);
  delay(50);
  
  if (isTouchLCDv3()) {
    // ---- V3: TCA9554 at 0x20 ----
    // Configure EXIO2-5 as outputs
    // Bit pattern: 1=input, 0=output (bit 0 = EXIO1)
    // 0xE1 = 0b11100001 = EXIO2,3,4,5 as outputs, EXIO1,6,7,8 as inputs
    io_expander_write(TCA9554_REG_CONFIG, 0xE1);
    
    // Power-on sequence (same as before - proven working on V3)
    io_expander_write(TCA9554_REG_OUTPUT, 0x00);  // All outputs low
    delay(50);
    io_expander_write(TCA9554_REG_OUTPUT, 0x08);   // SD CS high (bit 3)
    delay(50);
    io_expander_write(TCA9554_REG_OUTPUT, 0x0C);   // + LCD reset high (bit 2)
    current_io_output_state = 0x0C;  // Track state
    delay(50);
    io_expander_write(TCA9554_REG_OUTPUT, 0x0E);   // + Backlight on (bit 1)
    current_io_output_state = 0x0E;  // Track state
    delay(150);  // Delay for GT911 to initialize
    
    Serial.println("  IO Expander: TCA9554 @ 0x20 (V3)");
    Serial.printf("  Output state: 0x%02X\n", current_io_output_state);
    
  } else if (isTouchLCDv4()) {
    // ---- V4: CH32V003 at 0x24 ----
    // MUST match factory demo sequence: OUTPUT first, then DIRECTION
    // This latches output values before enabling pins as outputs,
    // ensuring TP_RST goes HIGH (releasing GT911) at the exact moment
    // the direction register enables it.
    
    // Step 1: Set output state FIRST - all HIGH except buzzer (BEE_EN LOW)
    // Setting BEE_EN LOW before direction register enables it as output
    // prevents any buzzer activation during init
    io_expander_write(CH32V003_REG_OUTPUT, 0xBF);  // 0xFF with bit 6 (BEE) OFF
    current_io_output_state = 0xBF;
    
    // Step 2: THEN set direction - which pins are outputs
    // 0x7A = EXIO1(TP_RST), EXIO3(LCD_RST), EXIO4(SDCS), EXIO5(SYS_EN), EXIO6(BEE) as outputs
    io_expander_write(CH32V003_REG_DIR, CH32V003_DIR_MASK);
    
    // Step 3: Set initial backlight brightness via hardware PWM
    io_expander_write(CH32V003_REG_PWM, V4_PWM_DEFAULT_DUTY);  // ~80% brightness (inverted)
    delay(150);  // GT911 boot time after TP_RST release
    
    Serial.println("  IO Expander: CH32V003 @ 0x24 (V4)");
    Serial.printf("  Output: 0x%02X → Direction: 0x%02X (factory sequence)\n", 
                  current_io_output_state, CH32V003_DIR_MASK);
    Serial.printf("  Backlight: Hardware PWM initialized (duty=%d, inverted)\n", V4_PWM_DEFAULT_DUTY);
  }
}

// LVGL flush callback
static void lvgl_flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
  uint32_t w = (area->x2 - area->x1 + 1);
  uint32_t h = (area->y2 - area->y1 + 1);
  
  gfx->draw16bitRGBBitmap(area->x1, area->y1, (uint16_t *)px_map, w, h);
  lv_display_flush_ready(disp);
}

static void touch_read_state(lv_indev_t *indev, lv_indev_data_t *data) {
  static int16_t last_x = 0;
  static int16_t last_y = 0;
  static bool touch_active = false;
  static unsigned long last_touch_seen = 0;
  static unsigned long touch_start_time = 0;
  
  // TIMING - Faster response!
  static const unsigned long RELEASE_DELAY_MS = 20;      // Reduced from 30ms
  static const unsigned long MIN_PRESS_DURATION_MS = 50; // Reduced from 80ms
  
  int16_t x[5], y[5];
  uint8_t touched = touch.getPoint(x, y, 5);
  bool finger_detected_now = (touched > 0);
  unsigned long now = millis();
  
  // Update last seen time whenever we detect touch
  if (finger_detected_now) {
    last_touch_seen = now;
    // Flip for V4 (180°). Note: LVGL 9.1.0 then transforms the returned point
    // by the display rotation again (indev_pointer_proc()); taps work on the
    // owner's board this way, so it stays. See ui/touch_point.h.
    if (getDisplayRotation() == 2) {
      last_x = (SCREEN_WIDTH - 1) - x[0];
      last_y = (SCREEN_HEIGHT - 1) - y[0];
    } else {
      last_x = x[0];
      last_y = y[0];
    }
    
    // Notify screen manager of touch (for NTM wake)
    if (screenMgr) {
      screenMgr->onTouchDetected();
    }
  }
  
  unsigned long time_since_touch = now - last_touch_seen;
  
  // ============================================================================
  // STATE MACHINE WITH FAST HYSTERESIS
  // ============================================================================
  
  if (finger_detected_now && !touch_active) {
    // NEW PRESS - Report immediately!
    
    touch_active = true;
    touch_start_time = now;
    
    data->state = LV_INDEV_STATE_PRESSED;
    data->point.x = last_x;
    data->point.y = last_y;
    
    touch_read_counter++;
    return;
  }
  
  if (touch_active && time_since_touch < RELEASE_DELAY_MS) {
    // STILL PRESSED (or recently pressed) - Continue reporting press
    
    data->state = LV_INDEV_STATE_PRESSED;
    data->point.x = last_x;
    data->point.y = last_y;
    return;
  }
  
  if (touch_active && time_since_touch >= RELEASE_DELAY_MS) {
    // RELEASE CONFIRMED - Finger definitely gone
    
    unsigned long press_duration = now - touch_start_time;
    
    // Only count as valid press if held long enough (debouncing)
    if (press_duration >= MIN_PRESS_DURATION_MS) {
      event_fire_counter++;
    }
    
    touch_active = false;
    
    data->state = LV_INDEV_STATE_RELEASED;
    data->point.x = last_x;
    data->point.y = last_y;
    return;
  }
  
  // DEFAULT: Not pressed
  data->state = LV_INDEV_STATE_RELEASED;
  data->point.x = last_x;
  data->point.y = last_y;
}

// Swipe left = next page, swipe right = previous page (main, performance,
// settings). Recognised here from the final coordinates rather than with
// LVGL's gesture event, see swipe_detector.h. The page is loaded later from loop().
static comfoair::SwipeDetector swipe_detector;
static bool click_cancelled = false;  // lv_indev_wait_release() called for this press

static void lvgl_touch_read_cb(lv_indev_t *indev, lv_indev_data_t *data) {
  // Before touch_read_state(): a touch that wakes the screen turns it on there
  bool screen_was_on = !screenMgr || screenMgr->isScreenOn();

  touch_read_state(indev, data);

  bool pressed = (data->state == LV_INDEV_STATE_PRESSED);
  if (pressed) GUI_navigation_note_touch();

  // LVGL takes the pressed look off a cancelled press (PRESS_LOST) after
  // this callback, but nothing else redraws it: if a refresh drew the
  // button pressed meanwhile, it would stay so until the next refresh
  if (!pressed && click_cancelled) {
    click_cancelled = false;
    GUI_request_display_refresh();
  }

  // Swipe and hit test in the coordinates the widgets use (see touch_point.h)
  lv_point_t pt = lvgl_widget_point(indev, data->point);
  switch (swipe_detector.update(pressed, pt.x, pt.y, millis())) {
    case comfoair::SwipeDetector::PRESS_STARTED:
      // No swipe from a press that woke the screen or started on the brightness slider
      if (!screen_was_on || GUI_swipe_blocked_at(pt.x, pt.y)) {
        swipe_detector.blockPress();
      }
      return;
    case comfoair::SwipeDetector::SWIPE_LEFT:
      GUI_request_page_step(1);   // nothing after the last page
      break;
    case comfoair::SwipeDetector::SWIPE_RIGHT:
      GUI_request_page_step(-1);  // nothing before the main page
      break;
    case comfoair::SwipeDetector::SLOW_DRAG:
      break;                      // too slow to change page, but still not a tap
    default:
      return;
  }

  // Every swipe, also one towards a page that does not exist, and a slow
  // drag: the finger is still down on whatever it started on (plus, minus,
  // BOOST, mode, dropdown), and that must not get a click on release
  lv_indev_wait_release(indev);
  click_cancelled = true;
}

// Device panel on the settings screen: firmware, IP, Wi-Fi signal, MQTT.
// Called from loop() with a display; reads only local state.
static void updateDeviceInfo() {
  static unsigned long last_update = 0;
  static bool first = true;
  unsigned long now = millis();
  if (!first && now - last_update < 5000) return;
  first = false;
  last_update = now;

  GUI_DeviceInfo_t info;
  memset(&info, 0, sizeof(info));
  if (comfoair::clientMode()) {
    snprintf(info.firmware, sizeof(info.firmware), "%s (remote client)", FIRMWARE_VERSION);
  } else {
    snprintf(info.firmware, sizeof(info.firmware), "%s (bridge)", FIRMWARE_VERSION);
  }
  info.wifi_connected = wifi && wifi->isConnected();
  if (info.wifi_connected) {
    IPAddress ip = ::WiFi.localIP();
    snprintf(info.ip, sizeof(info.ip), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
    info.rssi = wifi->getSignalStrength();
  }
  info.mqtt_connected = info.wifi_connected && mqtt && mqtt->isConnected();
  GUI_update_device_info(&info);
}

// NETWORK screen: carries out the screen's request (Wi-Fi switch, portal
// START / STOP), then hands over what it shows, every 500 ms and at once
// after a request. Called from loop() with a display, never from LVGL. At the
// first call of an unconfigured device the NETWORK page is asked for once, so
// the access point's name, password and QR code are shown at once.
static void updateNetworkScreen() {
  static unsigned long last_update = 0;
  static bool first = true;
  if (!wifi) return;

  bool now_due = first;
  if (first && !comfoair::config().configured) GUI_request_page(GUI_PAGE_NETWORK);
  first = false;

  switch (GUI_take_network_request()) {
    case GUI_NET_REQ_WIFI_ON:      wifi->setEnabled(true);     now_due = true; break;
    case GUI_NET_REQ_WIFI_OFF:     wifi->setEnabled(false);    now_due = true; break;
    case GUI_NET_REQ_PORTAL_START: wifi->requestPortal(true);  now_due = true; break;
    case GUI_NET_REQ_PORTAL_STOP:  wifi->requestPortal(false); now_due = true; break;
    default: break;
  }

  unsigned long now = millis();
  if (!now_due && now - last_update < 500) return;
  last_update = now;

  const comfoair::DeviceConfig& cfg = comfoair::config();
  GUI_NetworkView_t v;
  memset(&v, 0, sizeof(v));
  v.wifi_on = wifi->isEnabled();
  v.wifi_locked = comfoair::clientMode();
  if (!v.wifi_on) v.wifi_state = GUI_NET_WIFI_OFF;
  else if (!cfg.wifi_ssid[0]) v.wifi_state = GUI_NET_WIFI_NOT_SET;
  else if (wifi->isConnected()) v.wifi_state = GUI_NET_WIFI_CONNECTED;
  else v.wifi_state = GUI_NET_WIFI_NOT_CONNECTED;
  snprintf(v.ssid, sizeof(v.ssid), "%s", cfg.wifi_ssid);
  v.portal_open = wifi->portalOpen();
  bool user_portal = wifi->portalReason() == comfoair::NetPolicy::REASON_USER;
  v.portal_can_stop = user_portal;
  if (user_portal) v.portal_minutes_left = (uint16_t)((wifi->portalSecondsLeft() + 59) / 60);
  snprintf(v.ap_name, sizeof(v.ap_name), "%s", wifi->apName());
  snprintf(v.ap_pass, sizeof(v.ap_pass), "%s", wifi->apPassword());
  wifi->apAddress(v.portal_addr, sizeof(v.portal_addr));
  v.client_mode = comfoair::clientMode();
  comfoair::timesrc::Source src = timeMgr ? timeMgr->source() : comfoair::timesrc::NONE;
  v.time_source = src == comfoair::timesrc::NET  ? GUI_NET_TIME_INTERNET
                : src == comfoair::timesrc::UNIT ? GUI_NET_TIME_UNIT
                                                 : GUI_NET_TIME_NONE;
  GUI_update_network_view(&v);
}

// ============================================================================
// SETUP - WITH AUTO BOARD DETECTION!
// ============================================================================

void setup() {
  // ========================================================================
  // Silence CH32V003 buzzer IMMEDIATELY on power-up!
  // The CH32V003 powers up with all outputs HIGH, including BEE_EN (bit 6),
  // which drives the buzzer. The factory firmware silences it instantly because
  // setup() goes straight to I2C writes. We must do the same - before Serial,
  // before delay, before ANYTHING. This adds ~5ms at boot.
  // ========================================================================
  // Attempt 1 - immediate (CH32V003 may still be booting)
  Wire.begin(15, 7);
  Wire.beginTransmission(0x24);
  Wire.write(0x02); Wire.write(0xBF);  // Output: all HIGH except bit 6 (buzzer OFF)
  Wire.endTransmission();
  Wire.beginTransmission(0x24);
  Wire.write(0x03); Wire.write(0x3A);  // Direction: BEE_EN as input (can't buzz)
  Wire.endTransmission();
  Wire.end();

  delay(50);  // Give CH32V003 time to finish its own boot

  // Attempt 2 - CH32V003 likely ready by now
  Wire.begin(15, 7);
  Wire.beginTransmission(0x24);
  Wire.write(0x02); Wire.write(0xBF);
  Wire.endTransmission();
  Wire.beginTransmission(0x24);
  Wire.write(0x03); Wire.write(0x3A);
  Wire.endTransmission();
  Wire.end();

  delay(50);

  // Attempt 3 - final safety
  Wire.begin(15, 7);
  Wire.beginTransmission(0x24);
  Wire.write(0x02); Wire.write(0xBF);
  Wire.endTransmission();
  Wire.beginTransmission(0x24);
  Wire.write(0x03); Wire.write(0x3A);
  Wire.endTransmission();
  Wire.end();

  // If this board isn't V4, these writes are harmless (no device at 0x24).
  // ========================================================================
  
  Serial.begin(115200);
  delay(500);
  
  Serial.println("\n\n");
  Serial.println("╔════════════════════════════════════════╗");
  Serial.println("║   ComfoSense-Touch - Starting...      ║");
  Serial.println("╚════════════════════════════════════════╝");
  // Owner's rule: his name stays in this line (CLAUDE.md)
  Serial.println("ComfoSense Touch " FIRMWARE_VERSION " by Vincent Verdet (github.com/vincentmakes/ComfoSense-Touch)");
  Serial.println("");
  
  // ========================================================================
  // STEP 1: AUTO-DETECT BOARD TYPE - MUST BE FIRST!
  // This configures ALL pins (I2C, CAN, Touch) based on detected hardware
  // ========================================================================
  initBoardConfig();

  // Settings (secrets.h / built-in values, then NVS) before any subsystem
  comfoair::configLoad(hasDisplay());
  comfoair::topic::setPrefix(comfoair::config().mqtt_prefix);
  if (comfoair::clientMode()) {
    buildMainScreenTopics();
  }
  
  // ========================================================================
  // STEP 2: CONDITIONAL DISPLAY INITIALIZATION
  // Only initialize display hardware if we're on Touch LCD board (V3 or V4)
  // ========================================================================
  
  if (hasDisplay()) {
    Serial.println("\n🖥️  DISPLAY INITIALIZATION (Touch LCD Board)");
    Serial.println("════════════════════════════════════════");
    
    if (isTouchLCDv4()) {
      // ================================================================
      // V4: MUST match factory init sequence EXACTLY
      // Factory order: CH32V003 init -> touch init -> display init
      // Critical: Touch BEFORE display. gfx->begin() may interfere.
      // ================================================================
      
      // Step 1: CH32V003 init - match factory registers exactly
      // Factory uses 100kHz, writes output THEN direction, mask 0x3A
      Wire.begin(EXPA_I2C_SDA, EXPA_I2C_SCL);  // 100kHz default like factory
      delay(50);
      
      // Factory sequence: reg 0x02 = 0xFF (output), reg 0x03 = 0x3A (direction)
      // BUT: We set bit 6 (BEE_EN) LOW from the start to prevent buzzer activation
      // when direction later changes to 0x7A (making BEE_EN an output)
      io_expander_write(CH32V003_REG_OUTPUT, 0xBF);  // 0xFF with bit 6 (buzzer) OFF
      current_io_output_state = 0xBF;
      io_expander_write(CH32V003_REG_DIR, 0x3A);  // Factory mask, NOT 0x7A
      
      Serial.println("  IO Expander: CH32V003 @ 0x24 (V4)");
      Serial.printf("  Output: 0xBF → Direction: 0x3A (factory + buzzer off)\n");
      
      // Step 2: Touch init - BEFORE display, matching factory
      // Factory does: Wire.begin -> delay(100) -> i2c_scan -> setPins(-1,-1) -> begin
      Wire.begin(EXPA_I2C_SDA, EXPA_I2C_SCL);  // Re-init like factory does
      delay(100);  // Factory delay
      
      Serial.println("  [V4] I2C bus scan:");
      uint8_t gt911_found_addr = 0;
      for (uint8_t addr = 0x08; addr < 0x78; addr++) {
        Wire.beginTransmission(addr);
        if (Wire.endTransmission() == 0) {
          Serial.printf("    0x%02X — %s\n", addr,
            addr == 0x24 ? "CH32V003" :
            addr == 0x51 ? "PCF8563 RTC" :
            addr == 0x5D ? "GT911 (0x5D)" :
            addr == 0x14 ? "GT911 (0x14)" :
            "unknown");
          if (addr == 0x5D || addr == 0x14) gt911_found_addr = addr;
        }
      }
      
      touch.setPins(-1, -1);
      
      bool touch_ok = false;
      if (gt911_found_addr) {
        Serial.printf("  GT911 found at 0x%02X — attempting init...\n", gt911_found_addr);
        touch_ok = touch.begin(Wire, gt911_found_addr, TOUCH_SDA, TOUCH_SCL);
      }
      if (!touch_ok) {
        touch_ok = touch.begin(Wire, GT911_SLAVE_ADDRESS_L, TOUCH_SDA, TOUCH_SCL);
      }
      if (!touch_ok) {
        Serial.println("  GT911 not at 0x5D, trying 0x14...");
        touch_ok = touch.begin(Wire, GT911_I2C_ADDR_H, TOUCH_SDA, TOUCH_SCL);
      }
      
      if (touch_ok) {
        Serial.println("✅ GT911 touch controller initialized (V4)");
        touch_initialized = true;
        
        // Read current GT911 config
        uint8_t gt_a = gt911_found_addr ? gt911_found_addr : 0x5D;
        uint8_t cfg_header[6];
        Wire.beginTransmission(gt_a);
        Wire.write(0x80); Wire.write(0x47);
        Wire.endTransmission(false);
        Wire.requestFrom(gt_a, (uint8_t)6);
        for (int i = 0; i < 6 && Wire.available(); i++) cfg_header[i] = Wire.read();
        uint16_t rx = cfg_header[1]|(cfg_header[2]<<8), ry = cfg_header[3]|(cfg_header[4]<<8);
        Serial.printf("  Config: ver=0x%02X, X=%d, Y=%d, touches=%d\n", 
                      cfg_header[0], rx, ry, cfg_header[5]);
        
        // Manual reloadConfig: replicate what setMaxTouchPoint()+reloadConfig() does
        // without using SensorLib (which crashes due to stale I2C handle from Wire.end())
        // Read entire 186-byte config, patch Touch_Number + resolution, write back.
        bool need_config_update = (rx == 0 || ry == 0 || cfg_header[5] == 0);
        
        if (need_config_update) {
          Serial.println("  Config needs update — performing manual reloadConfig...");
          
          // Read full config (186 bytes: 0x8047 to 0x8100)
          uint8_t full_cfg[186];
          memset(full_cfg, 0, sizeof(full_cfg));
          for (uint16_t offset = 0; offset < 184; offset += 28) {
            uint8_t chunk = min((uint16_t)28, (uint16_t)(184 - offset));
            uint16_t reg = 0x8047 + offset;
            Wire.beginTransmission(gt_a);
            Wire.write((uint8_t)(reg >> 8));
            Wire.write((uint8_t)(reg & 0xFF));
            Wire.endTransmission(false);
            Wire.requestFrom(gt_a, chunk);
            for (uint8_t i = 0; i < chunk && Wire.available(); i++) {
              full_cfg[offset + i] = Wire.read();
            }
          }
          
          Serial.printf("  Raw config[0-9]: %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X\n",
                        full_cfg[0],full_cfg[1],full_cfg[2],full_cfg[3],full_cfg[4],
                        full_cfg[5],full_cfg[6],full_cfg[7],full_cfg[8],full_cfg[9]);
          
          // Patch config: set resolution and touch count
          // Offset 0 = Config_Version (0x8047)
          full_cfg[0] = cfg_header[0] + 1;  // Increment version so GT911 accepts it
          if (full_cfg[0] == 0) full_cfg[0] = 1;
          // Offset 1-2 = X_Output_Max (0x8048-49, little-endian)
          full_cfg[1] = 0xE0; full_cfg[2] = 0x01;  // 480
          // Offset 3-4 = Y_Output_Max (0x804A-4B, little-endian)
          full_cfg[3] = 0xE0; full_cfg[4] = 0x01;  // 480
          // Offset 5 = Touch_Number (0x804C)
          full_cfg[5] = 5;
          // Offset 6 = Module_Switch1 (0x804D) - set INT trigger mode
          if (full_cfg[6] == 0) full_cfg[6] = 0x0D;  // X2Y | INT rising
          
          // Calculate checksum over bytes 0-183 (config area 0x8047-0x80FE)
          uint8_t checksum = 0;
          for (int i = 0; i < 184; i++) checksum += full_cfg[i];
          checksum = (~checksum) + 1;
          full_cfg[184] = checksum;   // 0x80FF
          full_cfg[185] = 0x01;       // 0x8100 config_fresh flag
          
          // Write full config back in chunks
          for (uint16_t offset = 0; offset < 186; offset += 28) {
            uint8_t chunk = min((uint16_t)28, (uint16_t)(186 - offset));
            uint16_t reg = 0x8047 + offset;
            Wire.beginTransmission(gt_a);
            Wire.write((uint8_t)(reg >> 8));
            Wire.write((uint8_t)(reg & 0xFF));
            Wire.write(&full_cfg[offset], chunk);
            Wire.endTransmission();
          }
          
          delay(100);  // GT911 processes config
          
          // Verify config was applied
          Wire.beginTransmission(gt_a);
          Wire.write(0x80); Wire.write(0x47);
          Wire.endTransmission(false);
          Wire.requestFrom(gt_a, (uint8_t)6);
          for (int i = 0; i < 6 && Wire.available(); i++) cfg_header[i] = Wire.read();
          rx = cfg_header[1]|(cfg_header[2]<<8); ry = cfg_header[3]|(cfg_header[4]<<8);
          Serial.printf("  After update: ver=0x%02X, X=%d, Y=%d, touches=%d, cksum=0x%02X\n", 
                        cfg_header[0], rx, ry, cfg_header[5], checksum);
        }
        
        // Touch test - 3 seconds with detailed logging
        // First clear any stale status from begin()
        Wire.beginTransmission(gt_a);
        Wire.write(0x81); Wire.write(0x4E); Wire.write(0x00);
        Wire.endTransmission();
        delay(50);  // Let GT911 process
        
        Serial.println("  Touch test (3s) — tap the screen now...");
        unsigned long test_start = millis();
        bool got_touch = false;
        uint8_t last_status = 0xFF;
        int reads = 0;
        while (millis() - test_start < 3000) {
          Wire.beginTransmission(gt_a);
          Wire.write(0x81); Wire.write(0x4E);
          Wire.endTransmission(false);
          Wire.requestFrom(gt_a, (uint8_t)1);
          uint8_t status = Wire.available() ? Wire.read() : 0;
          reads++;
          if (status != last_status) {
            Serial.printf("  Status 0x814E = 0x%02X (read #%d, t=%lums)\n", 
                          status, reads, millis() - test_start);
            last_status = status;
          }
          if ((status & 0x80) && (status & 0x0F) > 0) {
            uint8_t num = status & 0x0F;
            Wire.beginTransmission(gt_a);
            Wire.write(0x81); Wire.write(0x4F);
            Wire.endTransmission(false);
            uint8_t tp[6];
            Wire.requestFrom(gt_a, (uint8_t)6);
            for (int i = 0; i < 6 && Wire.available(); i++) tp[i] = Wire.read();
            Serial.printf("  ✅ TOUCH! n=%d, X=%d, Y=%d\n", 
                          num, tp[1]|(tp[2]<<8), tp[3]|(tp[4]<<8));
            got_touch = true;
          }
          // Always clear status
          Wire.beginTransmission(gt_a);
          Wire.write(0x81); Wire.write(0x4E); Wire.write(0x00);
          Wire.endTransmission();
          if (got_touch) break;
          delay(20);
        }
        Serial.printf("  Test: %d reads, touch=%s\n", reads, got_touch ? "YES" : "NO");
      } else {
        Serial.println("⚠️  GT911 touch init failed (V4) — continuing without touch");
      }
      
      // Step 3: NOW init display (after touch is working)
      // Need 400kHz for display SPI init
      Wire.begin(EXPA_I2C_SDA, EXPA_I2C_SCL, 400000);
      
      // Set backlight and buzzer NOW (after touch init is safe)
      io_expander_write(CH32V003_REG_PWM, V4_PWM_DEFAULT_DUTY);  // Backlight on (inverted)
      // CRITICAL: Ensure buzzer bit is LOW in output BEFORE changing direction
      // to include BEE_EN as output - prevents any buzzer pulse
      current_io_output_state &= ~(1 << V4_BIT_BEE_EN);  // Buzzer off in output first
      io_expander_write(CH32V003_REG_OUTPUT, current_io_output_state);
      // Now safe to make BEE_EN an output pin
      io_expander_write(CH32V003_REG_DIR, CH32V003_DIR_MASK);  // 0x7A
      
      Serial.println("Creating RGB panel objects...");
      
    } else {
      // V3: Original sequence - init_expander then display
      init_expander();
    
      Serial.println("Creating RGB panel objects...");
    }
    
    // Create display objects (common for V3 and V4)
    bus = new Arduino_SWSPI(
        GFX_NOT_DEFINED /* DC */, 42 /* CS */,
        2 /* SCK */, 1 /* MOSI */, GFX_NOT_DEFINED /* MISO */);
    
    rgbpanel = new Arduino_ESP32RGBPanel(
        40 /* DE */, 39 /* VSYNC */, 38 /* HSYNC */, 41 /* PCLK */,
        46 /* R0 */, 3 /* R1 */, 8 /* R2 */, 18 /* R3 */, 17 /* R4 */,
        14 /* G0 */, 13 /* G1 */, 12 /* G2 */, 11 /* G3 */, 10 /* G4 */, 9 /* G5 */,
        5 /* B0 */, 45 /* B1 */, 48 /* B2 */, 47 /* B3 */, 21 /* B4 */,
        1 /* hsync_polarity */, 10 /* hsync_front_porch */, 8 /* hsync_pulse_width */, 50 /* hsync_back_porch */,
        1 /* vsync_polarity */, 10 /* vsync_front_porch */, 8 /* vsync_pulse_width */, 20 /* vsync_back_porch */);
    
    // CRITICAL: Always use rotation=0 for Arduino_RGB_Display!
    // Software rotation in the RGB driver causes artifacts with LVGL partial rendering
    // (dark lines over changing elements, remnant lines after closing menus).
    // Instead, rotation is handled by LVGL's display rotation which works correctly
    // with partial rendering mode.
    gfx = new Arduino_RGB_Display(
        480 /* width */, 480 /* height */, rgbpanel, 0 /* rotation - ALWAYS 0 */, true /* auto_flush */,
        bus, GFX_NOT_DEFINED /* RST */, st7701_type1_init_operations, sizeof(st7701_type1_init_operations));
    Serial.println("✅ RGB panel objects created (rotation=0, LVGL handles orientation)");
    
    // Initialize display
    gfx->begin();
    gfx->fillScreen(BLACK);
    Serial.println("✅ Display initialized");
    
    // V3 touch init (after display, same as original)
    if (isTouchLCDv3()) {
      touch.setPins(-1, 16);
      if (!touch.begin(Wire, GT911_SLAVE_ADDRESS_L, TOUCH_SDA, TOUCH_SCL)) {
        Serial.println("❌ GT911 touch initialization failed (V3)!");
        while (1) delay(1000);
      }
      Serial.println("✅ GT911 touch controller initialized (V3)");
      touch_initialized = true;
    }
    Serial.println("✅ Touch init phase complete");
    
    // Allocate LVGL buffers in PSRAM
    lv_buf1 = (lv_color_t *)heap_caps_malloc(lv_buf_pixels * sizeof(lv_color_t), MALLOC_CAP_SPIRAM);
    lv_buf2 = (lv_color_t *)heap_caps_malloc(lv_buf_pixels * sizeof(lv_color_t), MALLOC_CAP_SPIRAM);
    
    if (!lv_buf1 || !lv_buf2) {
      Serial.println("❌ Failed to allocate LVGL buffers in PSRAM!");
      while (1) delay(1000);
    }
    Serial.println("✅ LVGL buffers allocated in PSRAM");
    
    // Initialize LVGL
    lv_init();
    
    // Create LVGL display
    lv_display_t *disp = lv_display_create(SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_display_set_flush_cb(disp, lvgl_flush_cb);
    lv_display_set_buffers(disp, lv_buf1, lv_buf2, lv_buf_pixels * sizeof(lv_color_t), LV_DISPLAY_RENDER_MODE_PARTIAL);
    
    // V4 needs 180° rotation - handle in LVGL, not Arduino_GFX
    // LVGL rotation works correctly with partial rendering (no dark line artifacts)
    if (getDisplayRotation() == 2) {
      lv_display_set_rotation(disp, LV_DISPLAY_ROTATION_180);
      Serial.println("✅ LVGL display rotation set to 180° (V4)");
    }
    
    // Create LVGL touch input device (only if touch init succeeded)
    if (touch_initialized) {
      lv_indev_t *indev = lv_indev_create();
      lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
      lv_indev_set_read_cb(indev, lvgl_touch_read_cb);
      global_touch_indev = indev;
      Serial.println("✅ LVGL touch input registered");
    } else {
      Serial.println("⚠️  LVGL touch input SKIPPED (touch not available)");
    }
    
    Serial.println("✅ LVGL initialized");
    
    // Initialize GUI
    GUI_init();
    // Texts in the stored language before the first frame (loop())
    loadLanguage();
    GUI_apply_language();
    Serial.println("✅ GUI loaded");
    
  } else {
    Serial.println("\n⊘  NO DISPLAY (RS485-CAN Board - Bridge Mode)");
    Serial.println("════════════════════════════════════════");
    Serial.println("Running in headless mode - display initialization skipped");
    
    // CRITICAL: Re-initialize I2C on correct pins for RS485-CAN board
    // The board detection left I2C in Wire.end() state, which can interfere with WiFi
    Serial.println("Re-initializing I2C on RS485-CAN pins...");
    Wire.begin(EXPA_I2C_SDA, EXPA_I2C_SCL, 400000);
    Serial.printf("✅ I2C re-initialized: SDA=GPIO%d, SCL=GPIO%d\n", EXPA_I2C_SDA, EXPA_I2C_SCL);
    Serial.println("");
  }
  
  // ========================================================================
  // STEP 3: INITIALIZE SUBSYSTEMS (common to all boards)
  // ========================================================================
  
  Serial.println("\n🔧 SUBSYSTEM INITIALIZATION");
  Serial.println("════════════════════════════════════════");
  
  // Create subsystem instances
  comfo = new comfoair::ComfoAir();
  wifi = new comfoair::WiFi();
  ota = new comfoair::OTA();
  timeMgr = new comfoair::TimeManager();
  timeMgr->setWiFi(wifi);
  sensorData = new comfoair::SensorDataManager();
  filterData = new comfoair::FilterDataManager();
  controlMgr = new comfoair::ControlManager();
  errorData = new comfoair::ErrorDataManager();
  screenMgr = new comfoair::ScreenManager();
  fanData = new comfoair::FanDataManager();
  portal = new comfoair::Portal();
  presence = new comfoair::PresenceService();
  
  // MQTT if switched on (configSanitize() switches it on in client mode) and a
  // server is set; never on a bridge that is disabled on the setup page
  bool mqtt_wanted = comfoair::config().mqtt_on && !comfoair::bridgeOff();
  if (mqtt_wanted && comfoair::config().mqtt_host[0]) {
    mqtt = new comfoair::MQTT();
  } else if (mqtt_wanted) {
    Serial.println("MQTT: no server set - MQTT not started");
  }
  
  // ========================================================================
  // TIME MANAGER CONFIGURATION (Remote Client vs Normal Mode)
  // ========================================================================
  if (comfoair::clientMode()) {
    // In remote client mode: NTP only (no device time sync via CAN)
    Serial.println("⚠️  REMOTE CLIENT MODE: NTP time only (no CAN time sync)");
  } else if (comfoair::bridgeOff()) {
    // No CAN: internet time only, the unit's clock is neither asked for nor set
    Serial.println("Bridge disabled: internet time only (no CAN time sync)");
  } else {
    // In normal mode: NTP + device time sync via CAN
    // CRITICAL: Link TimeManager to ComfoAir for time sync
    timeMgr->setComfoAir(comfo);
    comfo->setTimeManager(timeMgr);
  }
  
  // Link data managers to ComfoAir (for CAN -> display routing in normal mode)
  comfo->setSensorDataManager(sensorData);
  comfo->setFilterDataManager(filterData);
  comfo->setErrorDataManager(errorData);
  errorData->setScreenManager(screenMgr);   // a new fault wakes the screen at night (not 78)
  comfo->setControlManager(controlMgr);
  comfo->setFanDataManager(fanData);

  // Link ComfoAir to control manager (for sending commands)
  controlMgr->setComfoAir(comfo);

  // Link MQTT to control manager for remote client mode
  if (comfoair::clientMode()) {
    if (mqtt) {
      controlMgr->setMQTT(mqtt);
      Serial.println("ControlManager: MQTT linked for remote command sending");
    }
  }
  
  // Initialize managers
  // Note: without a display the data managers' setup() is not called either; they
  // still get the CAN values, but must not call any LVGL functions (they check
  // hasDisplay())
  
  if (comfoair::clientMode()) {
    // Remote client mode: the managers' setup() is not called; their values come
    // from the MQTT subscriptions below and are shown like CAN values
    Serial.println("📊 Initializing data managers for MQTT (no display updates)");
    Serial.println("⚠️  Manager setup skipped - will receive data via MQTT subscriptions");
  } else {
    // Normal mode: Full manager initialization with display updates
    if (hasDisplay()) {
      sensorData->setup();
      filterData->setup();
      Serial.println("✅ Display-dependent managers initialized");
    } else {
      Serial.println("⚠️  Display-dependent managers skipped (headless mode)");
    }
  }
  
  // Control manager works in both modes; with a display it draws the start speed
  // (after GUI_init())
  controlMgr->setup();
  
  // ========================================================================
  // SCREEN MANAGER - pass version-aware IO write function
  // ========================================================================
  if (hasDisplay()) {
    screenMgr->begin(control_backlight, io_expander_write);
    GUI_settings_init_brightness();  // slider shows the brightness read from NVS
    GUI_settings_init_night_mode();  // switch and hours as read from NVS
  } else {
    // Still initialize screen manager but with null callbacks (no hardware control)
    screenMgr->begin(nullptr, nullptr);
  }
  
  // Start Wi-Fi (returns at once; joins in the background, see wifi.h)
  Serial.println("\n📡 STARTING WIFI");
  if (comfoair::clientMode()) {
    Serial.println("   Mode: remote client");
  } else {
    Serial.println("   Mode: bridge");
  }
  
  // Small delay to let peripherals settle after I2C init
  // Critical for reliability - I2C and WiFi share system resources
  delay(200);  // 200ms ensures stable peripheral state
  
  wifi->setup();
  Serial.println("");
  // Setup portal: its routes go onto the web server in ota->setup()
  portal->begin(wifi, mqtt, timeMgr, screenMgr, presence);
  
  // Services do not depend on Wi-Fi at boot: MQTT only stores its settings
  // and subscriptions here (it connects from loop() once the station is
  // connected), the CAN bus does not need the network. The web server needs
  // the network stack: started from loop().
  {
    // MQTT setup (required in remote client mode, optional otherwise)
    // List of devices: client id, last will and "<prefix>/devices/+" (before
    // the first connect); without MQTT only this device is listed
    if (mqtt) mqtt->setup();
    presence->setup(mqtt);
    if (mqtt) {
      Serial.println("MQTT ready");
      
      // ========================================================================
      // MQTT DATA SUBSCRIPTIONS (Remote Client Mode)
      // ========================================================================
      if (comfoair::clientMode()) {
        Serial.println("Setting up MQTT subscriptions for sensor data...");
        // Topic of each subscription; subscribeTo() copies it
        char t[comfoair::topic::SIZE];
        
        // Subscribe to sensor data from bridge. Each message is logged once
        // by the MQTT wrapper ("MQTT rx <topic> = <value>").
        mqtt->subscribeTo(comfoair::topic::state(t, sizeof(t), "extract_air_temp"), [](char const * _1, uint8_t const * _2, int _3) {
          if (sensorData) sensorData->updateInsideTemp(atof((char*)_2));
          if (fanData) fanData->onValue("extract_air_temp", (const char*)_2);
        });
        
        mqtt->subscribeTo(comfoair::topic::state(t, sizeof(t), "outdoor_air_temp"), [](char const * _1, uint8_t const * _2, int _3) {
          if (sensorData) sensorData->updateOutsideTemp(atof((char*)_2));
          if (fanData) fanData->onValue("outdoor_air_temp", (const char*)_2);
        });
        
        mqtt->subscribeTo(comfoair::topic::state(t, sizeof(t), "extract_air_humidity"), [](char const * _1, uint8_t const * _2, int _3) {
          if (sensorData) sensorData->updateInsideHumidity(atof((char*)_2));
        });
        
        mqtt->subscribeTo(comfoair::topic::state(t, sizeof(t), "outdoor_air_humidity"), [](char const * _1, uint8_t const * _2, int _3) {
          if (sensorData) sensorData->updateOutsideHumidity(atof((char*)_2));
        });
        
        mqtt->subscribeTo(comfoair::topic::state(t, sizeof(t), "remaining_days_filter_replacement"), [](char const * _1, uint8_t const * _2, int _3) {
          if (filterData) filterData->updateFilterDays(atoi((char*)_2));
        });
        
        // Fan speed: also the feed guard's sign of life. An empty or other
        // payload (a cleared retained topic) is not a speed and is ignored.
        mqtt->subscribeTo(comfoair::topic::state(t, sizeof(t), "fan_speed"), [](char const * _1, uint8_t const * _2, int _3) {
          syncFeedGuardConnection();
          feedGuard.onFanSpeed(millis());
          if (!controlMgr || _3 < 1 || _2[0] < '0' || _2[0] > '3') return;
          uint8_t before = controlMgr->getCurrentFanSpeed();
          uint8_t speed = _2[0] - '0';
          if (controlMgr->updateFanSpeedFromCAN(speed)) {
            char from[4], to[4];
            snprintf(from, sizeof(from), "%u", before);
            snprintf(to, sizeof(to), "%u", speed);
            noteRefreshCorrection("fan_speed", from, to);
          }
        });
        
        mqtt->subscribeTo(comfoair::topic::state(t, sizeof(t), "temp_profile"), [](char const * _1, uint8_t const * _2, int _3) {
          if (controlMgr) {
            uint8_t profile = 0;
            if (strcmp((char*)_2, "cold") == 0) profile = 1;
            else if (strcmp((char*)_2, "warm") == 0) profile = 2;
            controlMgr->updateTempProfileFromCAN(profile);
          }
        });

        // Unit's ventilation mode (PDO 56, retained by the bridge): manual or
        // auto. Drives the AUTO / MANUAL button.
        mqtt->subscribeTo(comfoair::topic::state(t, sizeof(t), "ventilation_mode"), [](char const * _1, uint8_t const * _2, int _3) {
          if (controlMgr && _3 > 0) {
            int8_t flag = comfoair::ModeCommand::manualFlagFromName((char*)_2);
            if (flag != comfoair::ModeCommand::FLAG_UNKNOWN) {
              bool was_manual = controlMgr->isManualMode();
              bool manual = (flag == comfoair::ModeCommand::FLAG_MANUAL);
              if (controlMgr->updateManualModeFromCAN(manual)) {
                noteRefreshCorrection("ventilation_mode", was_manual ? "manual" : "auto",
                                      manual ? "manual" : "auto");
              }
            }
          }
        });

        // Unit's operating mode (PDO 49, retained by the bridge): the active
        // preset timer. Tells whether the unit follows the schedule; drives the
        // button only with a bridge that does not publish ventilation_mode.
        mqtt->subscribeTo(comfoair::topic::state(t, sizeof(t), "operating_mode"), [](char const * _1, uint8_t const * _2, int _3) {
          if (controlMgr && _3 > 0) {
            controlMgr->updateOperatingModeFromCAN(comfoair::ModeCommand::modeFromName((char*)_2));
          }
        });

        // Performance screen: fan, power, bypass, supply air and energy values, all
        // through one callback that takes the value name from the topic
        // (extract and outdoor temperature are forwarded by the callbacks above).
        // Subscribed only while the PERFORMANCE page is shown (applyPageChange()),
        // not logged (several messages a second).
        {
          static const char* const fan_names[] = {
            "supply_fan_duty",
            "exhaust_fan_duty",
            "supply_fan_flow",
            "exhaust_fan_flow",
            "supply_fan_speed",
            "exhaust_fan_speed",
            "power_consumption_current",
            "bypass_state",
            "post_heater_temp_after",
            "ah_actual",
            "power_consumption_ytd",
            "ah_ytd",
          };
          for (size_t i = 0; i < sizeof(fan_names) / sizeof(fan_names[0]); i++) {
            mqtt->subscribeTo(comfoair::topic::state(t, sizeof(t), fan_names[i]), [](char const * _1, uint8_t const * _2, int _3) {
              if (!fanData || _3 <= 0) return;
              const char* name = comfoair::topic::nameOf(_1);
              if (!name) return;
              fanData->onValue(name, (const char*)_2);
            }, comfoair::MQTT::GROUP_PERFORMANCE, true);
          }
        }

        // The unit's active errors, retained by the bridge: "none", ids
        // ("27,43") or "unknown". Anything else changes nothing.
        mqtt->subscribeTo(comfoair::topic::state(t, sizeof(t), "errors"), [](char const * _1, uint8_t const * _2, int _3) {
          if (!errorData || _3 <= 0) return;
          comfoair::ErrorSet set;
          if (_3 == 7 && memcmp(_2, "unknown", 7) == 0) {
            errorData->setErrors(set, false);
          } else if (comfoair::ErrorSet::parseIds((const char*)_2, (size_t)_3, &set)) {
            errorData->setErrors(set, true);
          }
        });
        
        Serial.println("MQTT sensor data subscriptions complete");
      }
      // ========================================================================
    }
    
    // ============================================================================
    // CAN BUS INITIALIZATION (only in non-remote client mode)
    // ============================================================================
    if (comfoair::clientMode()) {
      Serial.println("CAN bus initialization SKIPPED (Remote Client Mode)");
    } else if (comfoair::bridgeOff()) {
      // As if unplugged: no driver, nothing sent, nothing acknowledged
      CAN0.holdIdle();
      Serial.println("Bridge disabled on the setup page: no CAN, no MQTT");
    } else {
      // Initialize CAN bus with MQTT subscriptions if available
      if (mqtt) {
        Serial.println("MQTT ready - initializing CAN bus with MQTT subscriptions");
      } else {
        Serial.println("MQTT disabled - initializing CAN bus without MQTT subscriptions");
      }
      comfo->setup();
    }
    
    // Time zone now; internet time once the station is connected, the
    // unit's clock (bridge) from about 10 s after boot. Never waits.
    if (timeMgr) {
      timeMgr->setup();
    }
  }

  Serial.println("\n=== System Ready ===");
  Serial.printf("Free heap: %d KB\n", ESP.getFreeHeap() / 1024);
  Serial.printf("Free PSRAM: %d KB\n", ESP.getFreePsram() / 1024);

}

// ============================================================================
// MAIN LOOP - OPTIMIZED FOR TOUCH RESPONSIVENESS + NTM
// ============================================================================

void loop() {
  static unsigned long last_touch_read = 0;

  // Language chosen on the settings screen: to NVS 3 s after the last tap
  saveLanguageIfDue();

  // Early MQTT drain - process pending messages BEFORE LVGL blocks (10-50ms redraws)
  // Only needed with display; headless loop is fast enough with the single mqtt->loop() below
  if (hasDisplay() && wifi && wifi->isConnected() && mqtt) mqtt->loop();

  // ============================================================================
  // CONDITIONAL DISPLAY UPDATES (only on Touch LCD board - V3 or V4)
  // ============================================================================
  if (hasDisplay()) {
    // PRIORITY 1: LVGL timer handler (MUST be called frequently)
    lv_timer_handler();

    // Page change asked for by a swipe, idle / night mode return to the main screen
    GUI_process_navigation();
    applyPageChange();   // remote client: performance topics on / off
    updateDeviceInfo();
    updateNetworkScreen();   // NETWORK page: its requests, then what it shows
    
    // PRIORITY 2: Process display refreshes (instant for button presses)
    GUI_process_display_refresh();
    
    // PRIORITY 3: Touch polling every 5ms (CRITICAL for responsiveness)
    unsigned long now = millis();
    if (now - last_touch_read >= 5) {  // <- 5ms = 200Hz polling
      if (global_touch_indev) {
        lv_indev_read(global_touch_indev);
      }
      last_touch_read = now;
    }
    
    // Screen manager loop (handles NTM state transitions)
    if (screenMgr) screenMgr->loop();
    // BUZZER SAFETY NET (V4 only)
    // Re-asserts BEE_EN=LOW every 5 seconds. If the emergency boot silencing
    // failed (CH32V003 not ready, I2C glitch), this guarantees recovery.
    // Since the buzzer is never intentionally activated, this is always safe.
    if (isTouchLCDv4()) {
       static unsigned long last_buzzer_check = 0;
       unsigned long now_ms = millis();
       if (now_ms - last_buzzer_check >= 5000) {
       last_buzzer_check = now_ms;
         current_io_output_state &= ~(1 << V4_BIT_BEE_EN);
         io_expander_write(CH32V003_REG_OUTPUT, current_io_output_state);
       }
     }

  }
  
  // ============================================================================
  // PRIORITY 4: CAN PROCESSING (only in non-remote client mode, not on a disabled bridge)
  // ============================================================================
  if (!comfoair::clientMode() && !comfoair::bridgeOff()) {
    // No throttle - comfo->loop() drains all queued RX frames in a while loop.
    // The old 10ms throttle let the 32-frame TWAI RX queue overflow during
    // LVGL redraws (10-50ms), dropping CAN frames from the MVHR.
    if (comfo) comfo->loop();
  }
  
  // PRIORITY 5: Manager loops (these handle batched updates)
  // Display-dependent managers only run if display exists
  if (hasDisplay()) {
    if (sensorData) sensorData->loop();      // Batches display updates to 2 sec
    if (filterData) filterData->loop();
    if (fanData) fanData->loop();
  }
  if (controlMgr) controlMgr->loop();  // Works in both modes
  
  // PRIORITY 6: Network services (lower priority)
  if (wifi) wifi->loop();
  
  // Web log / update page: needs the network stack, which exists only once
  // the Wi-Fi driver was started; started the first time the station has an
  // address or the setup access point is up, then served while the radio is on
  // (with the setup portal's routes, see portal.h)
  static bool ota_started = false;
  if (ota && wifi && !ota_started && wifi->networkUp()) {
    ota->setup(portal);
    ota_started = true;
    Serial.println("Web log / update page started");
  }
  if (ota && wifi && ota_started && wifi->radioOn()) ota->loop();
  // Setup portal: captive DNS while the access point is open, and what a
  // request asked for after its answer (apply, join test, restart)
  if (portal) portal->loop();

  // MQTT only while the station is connected
  if (wifi && wifi->isConnected()) {
    // MQTT loop (critical in remote client mode)
    if (mqtt) mqtt->loop();
    if (presence) presence->loop();   // this device on <prefix>/devices/<id>

    if (comfoair::clientMode()) {
      runFeedGuard();   // re-read the main screen's retained values every 60 s
      requestPerformanceValues();   // PERFORMANCE page opened, or reconnected while shown
    }
  }

  // Clock: internet time or the unit's clock, also without Wi-Fi
  if (timeMgr) timeMgr->loop();
  
  // Small delay to allow other tasks
  delay(1);

}
