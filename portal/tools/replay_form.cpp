// applyForm() (src/portal/portal_logic.h) fed with POST /api/save bodies,
// for portal/tools/replay_save.mjs (compares with the mock's answers).
//
//   g++ -std=c++11 -Wall -Wextra -o /tmp/replay_form portal/tools/replay_form.cpp
//
// stdin, one case per line:  <scenario> TAB <prefix or -> TAB <urlencoded body>
// scenario: first | home | box (the device states of mock_device.mjs)
// stdout, one JSON line per case: {"ok":..,"errors":[..],"restart":..,"join":..,"name":..}
// (name: the stored name after the save, the old one when it was refused)

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <iostream>
#include "../../src/portal/portal_logic.h"

using namespace comfoair;
using namespace comfoair::portal;

static std::string urlDecode(const std::string& s) {
  std::string out;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '+') out += ' ';
    else if (s[i] == '%' && i + 2 < s.size()) {
      out += (char)strtol(s.substr(i + 1, 2).c_str(), NULL, 16);
      i += 2;
    } else out += s[i];
  }
  return out;
}

// The mock's scenario() as a DeviceConfig + screen settings
static void scenario(const std::string& name, const std::string& prefix, DeviceConfig& c,
                     ScreenSettings& s, bool& display, bool& sta) {
  memset(&c, 0, sizeof(c));
  memset(&s, 0, sizeof(s));
  display = name != "box";
  c.wifi_on = true;
  c.mqtt_on = true;
  c.mqtt_port = 1883;
  configCopy(c.mqtt_prefix, sizeof(c.mqtt_prefix), "comfoair");
  configCopy(c.tz, sizeof(c.tz), "CET-1CEST,M3.5.0,M10.5.0/3");
  c.dim_on = display;
  c.ntm_wake_s = 30;
  c.filter_warn_days = 21;
  configCopy(s.lang, sizeof(s.lang), "en");
  s.brightness = 60;
  s.night_start = 1320;
  s.night_end = 360;
  sta = false;
  if (name == "home") {
    c.configured = true;
    sta = true;
    configCopy(c.wifi_ssid, sizeof(c.wifi_ssid), "MyHome");
    configCopy(c.wifi_pass, sizeof(c.wifi_pass), "home-secret-1");
    configCopy(c.mqtt_host, sizeof(c.mqtt_host), "192.168.1.10");
    configCopy(c.mqtt_user, sizeof(c.mqtt_user), "ha");
    configCopy(c.mqtt_pass, sizeof(c.mqtt_pass), "mqtt-secret-1");
    configCopy(s.lang, sizeof(s.lang), "de");
    s.night_on = true;
  }
  if (prefix != "-") configCopy(c.mqtt_prefix, sizeof(c.mqtt_prefix), prefix.c_str());
}

int main() {
  std::string line;
  while (std::getline(std::cin, line)) {
    size_t t1 = line.find('\t'), t2 = line.find('\t', t1 + 1);
    if (t1 == std::string::npos || t2 == std::string::npos) continue;
    std::string name = line.substr(0, t1), prefix = line.substr(t1 + 1, t2 - t1 - 1);
    std::string body = line.substr(t2 + 1);
    std::vector<std::string> keys, vals;
    size_t pos = 0;
    while (pos <= body.size() && !body.empty()) {
      size_t amp = body.find('&', pos);
      std::string kv = body.substr(pos, amp == std::string::npos ? std::string::npos : amp - pos);
      size_t eq = kv.find('=');
      if (eq != std::string::npos) {
        keys.push_back(urlDecode(kv.substr(0, eq)));
        vals.push_back(urlDecode(kv.substr(eq + 1)));
      }
      if (amp == std::string::npos) break;
      pos = amp + 1;
    }
    FormFields f;
    for (size_t i = 0; i < keys.size(); i++) f.add(keys[i].c_str(), vals[i].c_str());
    DeviceConfig c;
    ScreenSettings s;
    bool display, sta;
    scenario(name, prefix, c, s, display, sta);
    FormResult r = applyForm(f, c, s, display, sta, false);
    char buf[1024];
    JsonWriter w(buf, sizeof(buf));
    w.beginObject().flag("ok", r.ok).key("errors").beginArray();
    for (int i = 0; i < r.error_count; i++) w.str(r.errors[i]);
    w.endArray().flag("restart", r.answer_restart).flag("join", r.answer_join).field("name", r.cfg.dev_name).endObject();
    printf("%s\n", w.c_str());
  }
  return 0;
}
