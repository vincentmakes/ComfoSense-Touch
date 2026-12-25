#include "time_manager.h"
#include "../comfoair/comfoair.h"
#include "../wifi/wifi.h"
#include "../ui/GUI.h"
#include "../config/config_store.h"
#include <time.h>
#include <sys/time.h>
#include "esp_sntp.h"
#include "../board_config.h"  // For hasDisplay()

#include "../serial_logger.h"
#define Serial LogSerial

namespace comfoair {

volatile bool TimeManager::sntp_event = false;

static const char* sourceName(timesrc::Source s) {
    switch (s) {
        case timesrc::NET: return "internet";
        case timesrc::UNIT: return "ventilation unit";
        default: return "none";
    }
}

static void formatLocal(time_t t, char* buf, size_t size) {
    struct tm tm_local;
    localtime_r(&t, &tm_local);
    strftime(buf, size, "%Y-%m-%d %H:%M:%S %Z", &tm_local);
}

TimeManager::TimeManager()
    : comfoair(nullptr),
      wifi(nullptr),
      sntp_started(false),
      ntp_valid(false),
      prev_sta(false),
      prev_wifi_on(true),
      unit_known(false),
      unit_asked_once(false),
      unit_answered(false),
      unit_ask_now(false),
      waiting_for_device_time(false),
      timeout_logged(false),
      unit_last_ask(0),
      last_source(timesrc::NONE),
      display_due(false),
      last_update(0) {
}

void TimeManager::setComfoAir(ComfoAir* comfo_ptr) {
    comfoair = comfo_ptr;
    Serial.println("TimeManager: ComfoAir instance linked");
}

void TimeManager::setWiFi(WiFi* wifi_ptr) {
    wifi = wifi_ptr;
}

// SNTP callback (lwIP task): a flag only, read in loop()
void TimeManager::onSntpSync(struct timeval* tv) {
    (void)tv;
    sntp_event = true;
}

bool TimeManager::bridge() {
    return !clientMode() && comfoair != nullptr;
}

bool TimeManager::wifiOn() {
    return wifi ? wifi->isEnabled() : config().wifi_on;
}

void TimeManager::setup() {
    // Time zone at boot, so a clock from the unit shows local time too
    setenv("TZ", config().tz, 1);
    tzset();
    prev_wifi_on = wifiOn();
    unit_last_ask = millis();   // first ask about 10 s from now (CAN bus is up)
    Serial.printf("TimeManager: Time zone %s; internet time once Wi-Fi is connected%s\n",
                  config().tz, bridge() ? ", else the unit's clock" : "");
}

void TimeManager::applyTimeZone() {
    setenv("TZ", config().tz, 1);
    tzset();
    display_due = true;
    Serial.printf("TimeManager: Time zone %s\n", config().tz);
}

void TimeManager::startSntp(const char* why) {
    sntp_set_time_sync_notification_cb(onSntpSync);
    // configTzTime(), not configTime(0, 0, ...): that one resets TZ to UTC
    configTzTime(config().tz, "time.google.com", "pool.ntp.org");
    sntp_started = true;
    Serial.printf("TimeManager: Internet time (SNTP) %s\n", why);
}

// "Synced" only from the SNTP notification, never from the year (the clock
// may have been set from the unit)
void TimeManager::consumeSntp() {
    if (!sntp_event) return;
    sntp_event = false;
    bool was_valid = ntp_valid;
    ntp_valid = true;
    display_due = true;
    if (!was_valid) {
        char str[40];
        time_t t;
        time(&t);
        formatLocal(t, str, sizeof(str));
        Serial.printf("TimeManager: Internet time received - %s\n", str);
        if (bridge()) unit_ask_now = true;   // compare the unit's clock with it
    }
}

timesrc::Source TimeManager::source() {
    return timesrc::pick(wifiOn(), ntp_valid, bridge(), unit_known);
}

int32_t TimeManager::utcOffsetNow(time_t t) {
    struct tm tm_local;
    localtime_r(&t, &tm_local);
    return timesrc::utcOffset(tm_local.tm_year + 1900, tm_local.tm_mon + 1, tm_local.tm_mday,
                              tm_local.tm_hour, tm_local.tm_min, tm_local.tm_sec, (int64_t)t);
}

void TimeManager::askUnit() {
    unit_last_ask = millis();
    unit_asked_once = true;
    unit_ask_now = false;
    waiting_for_device_time = true;
    comfoair->requestDeviceTime();
}

void TimeManager::onDeviceTimeReceived(uint32_t device_seconds) {
    if (!bridge()) return;
    consumeSntp();   // an SNTP sync not yet seen by loop() comes first
    waiting_for_device_time = false;
    timeout_logged = false;
    unit_answered = true;

    time_t now_timestamp;
    time(&now_timestamp);
    int64_t unit_unix = timesrc::unitToUnix(device_seconds, utcOffsetNow(now_timestamp));
    char unit_str[40], local_str[40];
    formatLocal((time_t)unit_unix, unit_str, sizeof(unit_str));

    if (!timesrc::unitReadingKnown(unit_unix)) {
        Serial.printf("TimeManager: Unit's clock is not set (%s)\n", unit_str);
        // Only from a clock that came from the internet in this boot
        if (wifiOn() && ntp_valid) setDeviceTime(now_timestamp);
        return;
    }
    unit_known = true;

    int64_t d = (int64_t)now_timestamp - unit_unix;
    if (d < 0) d = -d;
    long diff = d > 2000000000ll ? 2000000000l : (long)d;   // seconds, for the log and the thresholds
    if (wifiOn() && ntp_valid) {
        // Internet time: the unit's clock follows it
        formatLocal(now_timestamp, local_str, sizeof(local_str));
        Serial.printf("TimeManager: Unit's clock %s, internet time %s, difference %ld s\n",
                      unit_str, local_str, diff);
        if (diff > TIME_DIFFERENCE_THRESHOLD) {
            setDeviceTime(now_timestamp);
        }
    } else if (diff > ADOPT_THRESHOLD) {
        // The unit's clock is the clock. Never written back from here.
        struct timeval tv;
        tv.tv_sec = (time_t)unit_unix;
        tv.tv_usec = 0;
        settimeofday(&tv, nullptr);
        ntp_valid = false;
        display_due = true;
        Serial.printf("TimeManager: Clock set from the unit: %s (was %ld s off)\n", unit_str, diff);
    }
}

void TimeManager::setDeviceTime(time_t utc) {
    if (!bridge()) return;
    char str[40];
    formatLocal(utc, str, sizeof(str));
    Serial.printf("TimeManager: Setting the unit's clock to %s\n", str);
    comfoair->setDeviceTime(timesrc::unixToUnit((int64_t)utc, utcOffsetNow(utc)));
}

void TimeManager::clockText(const struct tm& timeinfo, char* buf, size_t size) {
    if (strftime(buf, size, "%H:%M", &timeinfo) == 0 && size) buf[0] = '\0';
}

bool TimeManager::shownTime(struct tm* out) {
    if (source() == timesrc::NONE) return false;
    // Local system clock (VERY fast, no NTP calls)
    time_t now;
    time(&now);
    localtime_r(&now, out);
    return true;
}

void TimeManager::updateDisplay() {
    struct tm timeinfo;
    if (!shownTime(&timeinfo)) return;
    char time_str[16];
    clockText(timeinfo, time_str, sizeof(time_str));

    // ✅ **STRATEGY 5 PATTERN** (but optimized to reduce refresh frequency)
    // 1. Set the text (the date in the screen's language, set only when it changes)
    lv_label_set_text(GUI_Label__screen__time, time_str);
    GUI_set_date(timeinfo.tm_mday, timeinfo.tm_mon + 1, timeinfo.tm_year + 1900);

    // 2. Request display refresh (this calls lv_refr_now())
    GUI_request_display_refresh();

    // 3. Invalidate the objects
    lv_obj_invalidate(GUI_Label__screen__time);
    lv_obj_invalidate(GUI_Label__screen__date);
}

void TimeManager::loop() {
    unsigned long now = millis();
    bool wifi_on = wifiOn();
    bool sta = wifi && wifi->isConnected();

    // SNTP: started the first time the station is connected; restarted on a
    // reconnect while there is no valid internet time (asks at once)
    if (sta && !prev_sta) {
        if (!sntp_started) startSntp("started");
        else if (!ntp_valid) startSntp("restarted after a reconnect");
    }
    prev_sta = sta;

    consumeSntp();

    // Wi-Fi switched off: the unit's clock takes over at its next reading
    if (prev_wifi_on && !wifi_on && bridge()) {
        Serial.println("TimeManager: Wi-Fi off - asking the unit for its clock");
        unit_ask_now = true;
    }
    prev_wifi_on = wifi_on;

    // The unit's clock: about 10 s after boot, every 30 s until it answers,
    // then hourly (this hourly ask also does the old 8-hour check against
    // internet time)
    if (bridge()) {
        if (waiting_for_device_time && now - unit_last_ask > DEVICE_TIME_TIMEOUT) {
            waiting_for_device_time = false;
            if (!timeout_logged) {
                Serial.printf("TimeManager: Unit did not answer the clock request%s\n",
                              unit_answered ? "" : " - asking again every 30 s");
                timeout_logged = true;
            }
        }
        if (!waiting_for_device_time &&
            (unit_ask_now || timesrc::unitAskDue((uint32_t)now, (uint32_t)unit_last_ask,
                                                 unit_asked_once, unit_answered))) {
            askUnit();
        }
    }

    timesrc::Source src = source();
    if (src != last_source) {
        Serial.printf("TimeManager: Clock source: %s\n", sourceName(src));
        last_source = src;
        display_due = true;
    }

    // Clock and date on the screen whenever there is a source
    if (src != timesrc::NONE && hasDisplay() &&
        (display_due || now - last_update >= UPDATE_INTERVAL)) {
        display_due = false;
        last_update = now;
        updateDisplay();
    }
}

} // namespace comfoair
