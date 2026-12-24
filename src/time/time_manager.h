#ifndef TIME_MANAGER_H
#define TIME_MANAGER_H

#include <Arduino.h>
#include "time.h"
#include "time_source.h"

namespace comfoair {

// Forward declarations
class ComfoAir;
class WiFi;

// The clock: internet time (SNTP) or, without it, the ventilation unit's
// clock (bridge). Never blocks. Rules: time_source.h.
class TimeManager {
public:
    TimeManager();
    void setup();      // at boot, without waiting for Wi-Fi: time zone, unit clock timer
    void loop();       // always (also without Wi-Fi)
    void updateDisplay();
    void setComfoAir(ComfoAir* comfo_ptr);
    void setWiFi(WiFi* wifi_ptr);

    // Callback for when device time is received from CAN bus
    void onDeviceTimeReceived(uint32_t device_seconds);

    // Where the clock comes from now (NETWORK screen); NONE = not set
    timesrc::Source source();

    // Local time as the screen shows it; false (out untouched) while the
    // source is NONE. clockText(): "14:32", as on the screen.
    bool shownTime(struct tm* out);
    static void clockText(const struct tm& timeinfo, char* buf, size_t size);

    // config().tz changed (setup portal): new TZ at once, clock and date
    // redrawn on the next loop(). loop() context only.
    void applyTimeZone();

private:
    static void onSntpSync(struct timeval* tv);
    static volatile bool sntp_event;     // set in the SNTP callback (lwIP task)

    ComfoAir* comfoair;
    WiFi* wifi;

    bool sntp_started;
    bool ntp_valid;          // an SNTP sync in this boot, and the clock not set from the unit since
    bool prev_sta;
    bool prev_wifi_on;

    bool unit_known;         // a reading of the unit's clock after 2020-01-01
    bool unit_asked_once;
    bool unit_answered;
    bool unit_ask_now;
    bool waiting_for_device_time;
    bool timeout_logged;
    unsigned long unit_last_ask;

    timesrc::Source last_source;
    bool display_due;
    unsigned long last_update;

    static const unsigned long UPDATE_INTERVAL = 10000;      // clock and date on the screen
    static const unsigned long DEVICE_TIME_TIMEOUT = 5000;
    static const int TIME_DIFFERENCE_THRESHOLD = 10;         // unit's clock written when further off (s)
    static const int ADOPT_THRESHOLD = 2;                    // system clock set from the unit when further off (s)

    bool bridge();
    bool wifiOn();
    void startSntp(const char* why);
    void consumeSntp();
    void askUnit();
    void setDeviceTime(time_t utc);
    int32_t utcOffsetNow(time_t t);
};

} // namespace comfoair

#endif
