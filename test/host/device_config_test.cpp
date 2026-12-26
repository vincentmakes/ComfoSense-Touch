// Host-side test for the device settings rules (defaults from secrets.h /
// built-in values, template placeholders, validators, sanitize, restart).
//
// Build and run from the repository root (no PlatformIO needed):
//   g++ -std=c++11 -Wall -Wextra -o /tmp/device_config_test test/host/device_config_test.cpp && /tmp/device_config_test

#include <cstdio>
#include <cstring>
#include "../../src/config/device_config.h"

using namespace comfoair;

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; printf("  FAIL line %d: %s\n", __LINE__, #cond); } \
  } while (0)

#define TEST(name) printf("%s\n", name)

// The values of src/secrets_template.h
static ConfigDefaults templateDefaults() {
  ConfigDefaults d;
  d.wifi_ssid = "*****";
  d.wifi_pass = "*****";
  d.client_mode = false;
  d.mqtt_on = true;
  d.mqtt_host = "******";
  d.mqtt_port = 1883;
  d.mqtt_user = "*****";
  d.mqtt_pass = "*****";
  d.mqtt_prefix = "comfoair";
  d.tz = "CET-1CEST,M3.5.0,M10.5.0/3";
  d.filter_warn_days = 21;
  d.ntm_permanent = false;
  d.ntm_wake_s = 30;
  d.dim_on = true;
  return d;
}

// A filled-in secrets.h
static ConfigDefaults ownerDefaults() {
  ConfigDefaults d = templateDefaults();
  d.wifi_ssid = "HomeNet";
  d.wifi_pass = "secret-pass";
  d.mqtt_host = "192.168.1.10";
  d.mqtt_user = "mqttuser";
  d.mqtt_pass = "mqttpass";
  return d;
}

static DeviceConfig sane() {
  DeviceConfig c;
  configFromDefaults(ownerDefaults(), c);
  configSanitize(c, true);
  return c;
}

static void fill(char* buf, size_t n, char ch) {
  memset(buf, ch, n);
  buf[n] = '\0';
}

int main() {
  TEST("configCopy: always terminated, cut when too long, NULL = empty");
  {
    char buf[5];
    memset(buf, 'x', sizeof(buf));
    CHECK(configCopy(buf, sizeof(buf), "abcd"));
    CHECK(strcmp(buf, "abcd") == 0);
    CHECK(!configCopy(buf, sizeof(buf), "abcdefgh"));
    CHECK(strcmp(buf, "abcd") == 0);
    CHECK(configCopy(buf, sizeof(buf), NULL));
    CHECK(buf[0] == '\0');
    CHECK(!configCopy(buf, 0, "a"));
    CHECK(!configCopy(NULL, 4, "a"));
    char one[1] = { 'x' };
    CHECK(!configCopy(one, 1, "a"));
    CHECK(one[0] == '\0');
  }

  TEST("placeholders: only stars, not empty");
  {
    CHECK(configIsPlaceholder("*"));
    CHECK(configIsPlaceholder("*****"));
    CHECK(!configIsPlaceholder(""));
    CHECK(!configIsPlaceholder(NULL));
    CHECK(!configIsPlaceholder("**a**"));
    CHECK(!configIsPlaceholder("pass*"));
  }

  TEST("defaults from the untouched template: no Wi-Fi, no server, not configured");
  {
    DeviceConfig c;
    configFromDefaults(templateDefaults(), c);
    configSanitize(c, true);
    CHECK(!c.configured);
    CHECK(c.wifi_on);
    CHECK(c.wifi_ssid[0] == '\0');
    CHECK(c.wifi_pass[0] == '\0');
    CHECK(c.mqtt_host[0] == '\0');
    CHECK(c.mqtt_user[0] == '\0');
    CHECK(c.mqtt_pass[0] == '\0');
    CHECK(c.mqtt_on);
    CHECK(c.mqtt_port == 1883);
    CHECK(strcmp(c.mqtt_prefix, "comfoair") == 0);
    CHECK(strcmp(c.tz, "CET-1CEST,M3.5.0,M10.5.0/3") == 0);
    CHECK(c.filter_warn_days == 21);
    CHECK(!c.ntm_permanent);
    CHECK(c.ntm_wake_s == 30);
    CHECK(c.dim_on);
    CHECK(!c.client_mode);
  }

  TEST("defaults from a filled-in secrets.h: taken as they are, configured");
  {
    DeviceConfig c = sane();
    CHECK(c.configured);
    CHECK(strcmp(c.wifi_ssid, "HomeNet") == 0);
    CHECK(strcmp(c.wifi_pass, "secret-pass") == 0);
    CHECK(strcmp(c.mqtt_host, "192.168.1.10") == 0);
    CHECK(strcmp(c.mqtt_user, "mqttuser") == 0);
    CHECK(strcmp(c.mqtt_pass, "mqttpass") == 0);

    ConfigDefaults d = ownerDefaults();
    d.client_mode = true;
    d.mqtt_on = false;
    d.mqtt_port = 8883;
    d.filter_warn_days = 100;    // a secrets.h without WARNING_THRESHOLD_DAYS
    d.ntm_permanent = true;
    d.ntm_wake_s = 180;
    d.dim_on = false;
    d.tz = "UTC0";
    configFromDefaults(d, c);
    CHECK(c.client_mode && !c.mqtt_on && c.mqtt_port == 8883);
    CHECK(c.filter_warn_days == 100 && c.ntm_permanent && c.ntm_wake_s == 180 && !c.dim_on);
    CHECK(strcmp(c.tz, "UTC0") == 0);
  }

  TEST("defaults: bad port, wake seconds and filter days of a secrets.h are brought in range");
  {
    ConfigDefaults d = ownerDefaults();
    d.mqtt_port = 0;
    d.ntm_wake_s = 1;
    d.filter_warn_days = 1000;
    DeviceConfig c;
    configFromDefaults(d, c);
    CHECK(c.mqtt_port == 1883);
    CHECK(c.ntm_wake_s == 5);
    CHECK(c.filter_warn_days == 365);
    d.mqtt_port = 70000;
    d.ntm_wake_s = 99999;
    d.filter_warn_days = -3;
    configFromDefaults(d, c);
    CHECK(c.mqtt_port == 1883);
    CHECK(c.ntm_wake_s == 3600);
    CHECK(c.filter_warn_days == 0);
  }

  TEST("defaults: an over-long value is cut and terminated");
  {
    char longname[100];
    fill(longname, 99, 'n');
    ConfigDefaults d = ownerDefaults();
    d.wifi_ssid = longname;
    d.mqtt_prefix = longname;
    DeviceConfig c;
    configFromDefaults(d, c);
    CHECK(strlen(c.wifi_ssid) == 32);
    CHECK(strlen(c.mqtt_prefix) == 32);
    CHECK(validPrefix(c.mqtt_prefix));

    char psk[65];
    fill(psk, 64, 'b');
    d.wifi_pass = psk;
    configFromDefaults(d, c);
    CHECK(strcmp(c.wifi_pass, psk) == 0);   // a 64-hex-digit PSK is kept whole
    char p65[66];
    fill(p65, 65, 'b');
    d.wifi_pass = p65;
    configFromDefaults(d, c);
    CHECK(strlen(c.wifi_pass) == 64);
  }

  TEST("validSsid: 1-32 bytes");
  {
    char s[40];
    CHECK(!validSsid(NULL));
    CHECK(!validSsid(""));
    CHECK(validSsid("a"));
    fill(s, 32, 'a'); CHECK(validSsid(s));
    fill(s, 33, 'a'); CHECK(!validSsid(s));
    CHECK(validSsid("My Home Wi-Fi"));
  }

  TEST("validWifiPass: empty, 8-63, or 64 hex digits");
  {
    char s[70];
    CHECK(!validWifiPass(NULL));
    CHECK(validWifiPass(""));
    fill(s, 1, 'p'); CHECK(!validWifiPass(s));
    fill(s, 7, 'p'); CHECK(!validWifiPass(s));
    fill(s, 8, 'p'); CHECK(validWifiPass(s));
    fill(s, 63, 'p'); CHECK(validWifiPass(s));
    fill(s, 64, 'p'); CHECK(!validWifiPass(s));
    fill(s, 64, 'a'); CHECK(validWifiPass(s));        // a PSK
    fill(s, 64, 'F'); CHECK(validWifiPass(s));
    fill(s, 64, '0'); s[10] = 'g'; CHECK(!validWifiPass(s));
    fill(s, 65, 'a'); CHECK(!validWifiPass(s));
    fill(s, 63, 'a'); CHECK(validWifiPass(s));
  }

  TEST("validHost: 1-63 printable ASCII, no space or control character");
  {
    char s[70];
    CHECK(!validHost(NULL));
    CHECK(!validHost(""));
    CHECK(validHost("a"));
    CHECK(validHost("192.168.1.10"));
    CHECK(validHost("broker.local"));
    fill(s, 63, 'h'); CHECK(validHost(s));
    fill(s, 64, 'h'); CHECK(!validHost(s));
    CHECK(!validHost("my broker"));
    CHECK(!validHost("host\t"));
    CHECK(!validHost("ho\nst"));
    CHECK(!validHost("host\x7f"));
    CHECK(!validHost("br\xc3\xb6k.lan"));   // brök.lan: printable ASCII only
    CHECK(!validHost("\x80"));
    CHECK(validHost("!~"));
  }

  TEST("validPort: 1-65535");
  {
    CHECK(!validPort(0));
    CHECK(validPort(1));
    CHECK(validPort(1883));
    CHECK(validPort(65535));
    CHECK(!validPort(65536));
    CHECK(!validPort(-1));
  }

  TEST("validPrefix: 1-32 printable ASCII, no '+' or '#'");
  {
    char s[40];
    CHECK(!validPrefix(NULL));
    CHECK(!validPrefix(""));
    CHECK(validPrefix("comfoair"));
    CHECK(validPrefix("a"));
    CHECK(validPrefix("home/comfoair"));
    CHECK(validPrefix("Home_2/MVHR-q350/x"));
    CHECK(validPrefix("comfo.air"));
    CHECK(validPrefix("home.vent/comfoair"));
    CHECK(validPrefix("/comfoair"));
    CHECK(validPrefix("comfoair/"));
    CHECK(validPrefix("a//b"));
    CHECK(validPrefix("/"));
    CHECK(validPrefix("me@home:1~x"));
    fill(s, 32, 'p'); CHECK(validPrefix(s));
    fill(s, 33, 'p'); CHECK(!validPrefix(s));
    CHECK(!validPrefix("comfo+air"));
    CHECK(!validPrefix("comfo#"));
    CHECK(!validPrefix("comfo air"));
    CHECK(!validPrefix("comfo\tair"));
    CHECK(!validPrefix("comfo\x01"));
    CHECK(!validPrefix("comfo\x7f"));
    CHECK(!validPrefix("caf\xc3\xa9"));
  }

  TEST("validTz: 1-47 printable ASCII, no space");
  {
    char s[60];
    CHECK(!validTz(NULL));
    CHECK(!validTz(""));
    CHECK(validTz("UTC0"));
    CHECK(validTz("CET-1CEST,M3.5.0,M10.5.0/3"));
    CHECK(validTz("IST-5:30"));
    CHECK(validTz("<+0330>-3:30"));
    fill(s, 47, 'Z'); CHECK(validTz(s));
    fill(s, 48, 'Z'); CHECK(!validTz(s));
    CHECK(!validTz("CET -1"));
    CHECK(!validTz("CET\x01"));
    CHECK(!validTz("CET\xc3\xa9"));
  }

  TEST("validWakeSeconds 5-3600, validFilterDays 0-365");
  {
    CHECK(!validWakeSeconds(4));
    CHECK(validWakeSeconds(5));
    CHECK(validWakeSeconds(3600));
    CHECK(!validWakeSeconds(3601));
    CHECK(!validFilterDays(-1));
    CHECK(validFilterDays(0));
    CHECK(validFilterDays(365));
    CHECK(!validFilterDays(366));
  }

  TEST("sanitize: a remote client needs a display, and forces Wi-Fi and MQTT on");
  {
    DeviceConfig c = sane();
    c.client_mode = true;
    c.wifi_on = false;
    c.mqtt_on = false;
    configSanitize(c, false);
    CHECK(!c.client_mode);
    CHECK(c.wifi_on);        // no display: Wi-Fi is the only way to reach it
    CHECK(!c.mqtt_on);       // a bridge may run without MQTT

    c.client_mode = true;
    configSanitize(c, true);
    CHECK(c.client_mode);
    CHECK(c.wifi_on);
    CHECK(c.mqtt_on);
  }

  TEST("sanitize: a board without a display always has Wi-Fi on, a bridge with one may switch it off");
  {
    DeviceConfig c = sane();
    c.client_mode = false;
    c.wifi_on = false;
    configSanitize(c, true);
    CHECK(!c.wifi_on);
    configSanitize(c, false);
    CHECK(c.wifi_on);
    CHECK(!c.client_mode);
  }

  TEST("bridge_off: off by default, kept only on a bridge without a display");
  {
    DeviceConfig c;
    memset(&c, 0xFF, sizeof(c));
    configFromDefaults(ownerDefaults(), c);
    CHECK(!c.bridge_off);
    configSanitize(c, false);
    CHECK(!c.bridge_off);

    c.bridge_off = true;
    configSanitize(c, false);
    CHECK(c.bridge_off);
    CHECK(c.wifi_on);          // the setup page stays reachable
    configSanitize(c, true);   // a bridge with a display
    CHECK(!c.bridge_off);

    c.bridge_off = true;
    c.client_mode = true;
    configSanitize(c, true);   // a remote client
    CHECK(c.client_mode && !c.bridge_off);

    c.bridge_off = true;
    c.client_mode = true;
    configSanitize(c, false);  // no display: never a client, so a box in bridge mode
    CHECK(!c.client_mode && c.bridge_off);
  }

  TEST("sanitize: bad prefix, tz, port, host; values clamped");
  {
    DeviceConfig c = sane();
    configCopy(c.mqtt_prefix, sizeof(c.mqtt_prefix), "bad+");
    configCopy(c.tz, sizeof(c.tz), "not a tz");
    c.mqtt_port = 0;
    c.ntm_wake_s = 0;
    c.filter_warn_days = 999;
    configSanitize(c, true);
    CHECK(strcmp(c.mqtt_prefix, "comfoair") == 0);
    CHECK(strcmp(c.tz, "CET-1CEST,M3.5.0,M10.5.0/3") == 0);
    CHECK(c.mqtt_port == 1883);
    CHECK(c.ntm_wake_s == 5);
    CHECK(c.filter_warn_days == 365);

    c.ntm_wake_s = 60000;
    c.mqtt_prefix[0] = '\0';
    c.tz[0] = '\0';
    configCopy(c.mqtt_host, sizeof(c.mqtt_host), "my broker");
    configSanitize(c, true);
    CHECK(c.ntm_wake_s == 3600);
    CHECK(strcmp(c.mqtt_prefix, "comfoair") == 0);
    CHECK(strcmp(c.tz, "CET-1CEST,M3.5.0,M10.5.0/3") == 0);
    CHECK(c.mqtt_host[0] == '\0');
  }

  TEST("sanitize: good values stay; an unterminated struct is terminated");
  {
    DeviceConfig c = sane();
    DeviceConfig before = c;
    configSanitize(c, true);
    CHECK(memcmp(&c, &before, sizeof(c)) == 0);

    memset(&c, 'A', sizeof(c));   // garbage everywhere, no terminator
    configSanitize(c, true);
    CHECK(strlen(c.wifi_ssid) == sizeof(c.wifi_ssid) - 1);
    CHECK(strlen(c.wifi_pass) == sizeof(c.wifi_pass) - 1);
    CHECK(strlen(c.mqtt_host) < sizeof(c.mqtt_host));
    CHECK(strlen(c.mqtt_user) == sizeof(c.mqtt_user) - 1);
    CHECK(strlen(c.mqtt_pass) == sizeof(c.mqtt_pass) - 1);
    CHECK(validPrefix(c.mqtt_prefix));
    CHECK(validTz(c.tz));
    CHECK(validWakeSeconds(c.ntm_wake_s));
    CHECK(validFilterDays(c.filter_warn_days));
    CHECK(c.mqtt_port != 0);
  }

  TEST("needs restart: mode, MQTT settings, dimming and bridge off; not Wi-Fi, tz, filter, night");
  {
    const DeviceConfig a = sane();
    DeviceConfig b = a;
    CHECK(!configNeedsRestart(a, b));

    b = a; b.client_mode = !a.client_mode; CHECK(configNeedsRestart(a, b));
    b = a; b.mqtt_on = !a.mqtt_on; CHECK(configNeedsRestart(a, b));
    b = a; configCopy(b.mqtt_host, sizeof(b.mqtt_host), "other"); CHECK(configNeedsRestart(a, b));
    b = a; b.mqtt_port = 1884; CHECK(configNeedsRestart(a, b));
    b = a; configCopy(b.mqtt_user, sizeof(b.mqtt_user), "other"); CHECK(configNeedsRestart(a, b));
    b = a; configCopy(b.mqtt_pass, sizeof(b.mqtt_pass), "other"); CHECK(configNeedsRestart(a, b));
    b = a; configCopy(b.mqtt_prefix, sizeof(b.mqtt_prefix), "other"); CHECK(configNeedsRestart(a, b));
    b = a; b.dim_on = !a.dim_on; CHECK(configNeedsRestart(a, b));
    b = a; b.bridge_off = !a.bridge_off; CHECK(configNeedsRestart(a, b)); CHECK(configNeedsRestart(b, a));

    b = a; b.configured = !a.configured; CHECK(!configNeedsRestart(a, b));
    b = a; b.wifi_on = !a.wifi_on; CHECK(!configNeedsRestart(a, b));
    b = a; configCopy(b.wifi_ssid, sizeof(b.wifi_ssid), "OtherNet"); CHECK(!configNeedsRestart(a, b));
    b = a; configCopy(b.wifi_pass, sizeof(b.wifi_pass), "other-pass"); CHECK(!configNeedsRestart(a, b));
    b = a; configCopy(b.tz, sizeof(b.tz), "UTC0"); CHECK(!configNeedsRestart(a, b));
    b = a; b.filter_warn_days = 30; CHECK(!configNeedsRestart(a, b));
    b = a; b.ntm_permanent = !a.ntm_permanent; CHECK(!configNeedsRestart(a, b));
    b = a; b.ntm_wake_s = 60; CHECK(!configNeedsRestart(a, b));
    b = a; configCopy(b.dev_name, sizeof(b.dev_name), "Living room"); CHECK(!configNeedsRestart(a, b));
  }

  TEST("Device name: empty by default, 24 bytes of UTF-8, no control character, no space at an end");
  {
    DeviceConfig c = sane();
    CHECK(c.dev_name[0] == '\0');
    CHECK(validDeviceName(""));
    CHECK(validDeviceName("Living room"));
    CHECK(validDeviceName("K\xC3\xBC" "che"));                       // Küche
    CHECK(validDeviceName("\xF0\x9F\x8F\xA0 Home"));                // emoji, 4 bytes
    CHECK(validDeviceName("<img src=x onerror=1>"));               // text: the page shows it as text
    CHECK(validDeviceName("012345678901234567890123"));            // 24 bytes
    CHECK(!validDeviceName("0123456789012345678901234"));          // 25 bytes
    CHECK(validDeviceName("\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9"));   // 12 x é = 24 bytes
    CHECK(!validDeviceName("\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9" "a"));   // 25 bytes, 13 letters
    CHECK(!validDeviceName("a\tb"));
    CHECK(!validDeviceName("a\nb"));
    CHECK(!validDeviceName("a\x7f"));
    CHECK(!validDeviceName("a\xC2\x85"));                          // C1 control
    CHECK(validDeviceName("a\xC2\xA0" "b"));                       // no-break space is a letter here
    CHECK(!validDeviceName("a\xFF"));                               // not UTF-8
    CHECK(!validDeviceName("a\xC3"));                               // cut
    CHECK(!validDeviceName(" a"));
    CHECK(!validDeviceName("a "));
    CHECK(!validDeviceName(NULL));

    TEST("Device name: sanitize empties a stored name that breaks the rule");
    configCopy(c.dev_name, sizeof(c.dev_name), "a\x01");
    configSanitize(c, true);
    CHECK(c.dev_name[0] == '\0');
    configCopy(c.dev_name, sizeof(c.dev_name), "Kitchen");
    configSanitize(c, true);
    CHECK(strcmp(c.dev_name, "Kitchen") == 0);
    memset(c.dev_name, 'x', sizeof(c.dev_name));                   // not terminated
    configSanitize(c, true);
    CHECK(strlen(c.dev_name) == 24);
  }

  printf("\n%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
