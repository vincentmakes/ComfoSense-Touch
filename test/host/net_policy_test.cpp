// Host-side test for the setup access point / station policy (net_policy.h).
//
// Build and run from the repository root (no PlatformIO needed):
//   g++ -std=c++11 -Wall -Wextra -o /tmp/net_policy_test test/host/net_policy_test.cpp && /tmp/net_policy_test

#include <cstdint>
#include <cstdio>
#include "../../src/wifi/net_policy.h"

using comfoair::NetPolicy;

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; printf("  FAIL line %d: %s\n", __LINE__, #cond); } \
  } while (0)

#define TEST(name) printf("%s\n", name)

static const uint32_t S = 1000;   // one second in ms

// A configured device with a screen, Wi-Fi on, a name set, not connected
static NetPolicy::Inputs screenDevice() {
  NetPolicy::Inputs in;
  in.configured = true;
  in.wifi_on = true;
  in.ssid_set = true;
  in.has_display = true;
  in.sta_connected = false;
  in.ap_clients = 0;
  in.join_trying = false;
  return in;
}

static NetPolicy::Inputs freshDevice() {
  NetPolicy::Inputs in = screenDevice();
  in.configured = false;
  in.ssid_set = false;
  return in;
}

static NetPolicy::Inputs bridgeBox() {
  NetPolicy::Inputs in = screenDevice();
  in.has_display = false;
  return in;
}

// tick() every second from `from` up to and including `to`
// (wrap-safe: counts steps, never compares times)
static void run(NetPolicy& p, const NetPolicy::Inputs& in, uint32_t from, uint32_t to) {
  uint32_t steps = (to - from) / S;
  for (uint32_t i = 0; i <= steps; i++) p.tick(from + i * S, in);
}

static void allStarts(uint32_t t0) {
  // Rule 1 at every start time, also just before the wrap of millis()
  NetPolicy p;
  NetPolicy::Inputs in = freshDevice();
  p.tick(t0, in);
  CHECK(p.portalOpen());
  CHECK(p.reason() == NetPolicy::REASON_UNCONFIGURED);
  CHECK(p.secondsLeft() == 0);
  run(p, in, t0 + S, t0 + 3600 * S);
  CHECK(p.portalOpen());
  p.requestClose();
  CHECK(p.portalOpen());
  CHECK(!p.staWanted());
  CHECK(!p.staMayRetry());
  CHECK(p.apWanted());
}

int main() {
  TEST("rule 1: not configured at boot -> open, no limit, STOP ignored");
  allStarts(0);
  allStarts(12345);
  allStarts(0xFFFFFFFFu - 30 * S);

  TEST("rule 1: also on the board without a display");
  {
    NetPolicy p;
    NetPolicy::Inputs in = freshDevice();
    in.has_display = false;
    p.tick(500, in);
    CHECK(p.portalOpen());
    CHECK(p.reason() == NetPolicy::REASON_UNCONFIGURED);
  }

  TEST("rule 1: configured at boot -> closed");
  {
    NetPolicy p;
    p.tick(0, screenDevice());
    CHECK(!p.portalOpen());
    CHECK(p.reason() == NetPolicy::REASON_NONE);
    CHECK(p.staWanted());
    CHECK(p.staMayRetry());
    CHECK(!p.apWanted());
  }

  TEST("rule 1 -> 2: saved while open continues as USER, timer from the save");
  {
    NetPolicy p;
    NetPolicy::Inputs in = freshDevice();
    run(p, in, 0, 2000 * S);
    in.configured = true;          // saved with Wi-Fi off: no name needed
    in.wifi_on = false;
    p.tick(2000 * S + 1, in);
    CHECK(p.portalOpen());
    CHECK(p.reason() == NetPolicy::REASON_USER);
    CHECK(p.secondsLeft() == 600);
    run(p, in, 2001 * S, 2599 * S);
    CHECK(p.portalOpen());
    p.tick(2600 * S + 1, in);
    CHECK(!p.portalOpen());
  }

  TEST("rule 2: START opens USER, closes after 600 s without a phone");
  {
    NetPolicy p;
    NetPolicy::Inputs in = screenDevice();
    p.tick(0, in);
    p.requestOpen(10 * S);
    CHECK(p.portalOpen());
    CHECK(p.reason() == NetPolicy::REASON_USER);
    p.tick(10 * S, in);
    CHECK(p.secondsLeft() == 600);
    p.tick(10 * S + 1, in);
    CHECK(p.secondsLeft() == 600);   // rounded up
    p.tick(11 * S, in);
    CHECK(p.secondsLeft() == 599);
    p.tick(609 * S + 1, in);
    CHECK(p.secondsLeft() == 1);
    CHECK(p.portalOpen());
    p.tick(610 * S - 1, in);
    CHECK(p.portalOpen());
    CHECK(p.secondsLeft() == 1);
    p.tick(610 * S, in);
    CHECK(!p.portalOpen());
    CHECK(p.secondsLeft() == 0);
  }

  TEST("rule 2: the 600 s restart from the last moment a phone was connected");
  {
    NetPolicy p;
    NetPolicy::Inputs in = screenDevice();
    p.tick(0, in);
    p.requestOpen(0);
    run(p, in, 0, 300 * S);
    in.ap_clients = 1;
    run(p, in, 301 * S, 2000 * S);       // a phone for a long time
    CHECK(p.portalOpen());
    CHECK(p.secondsLeft() == 600);
    in.ap_clients = 0;
    p.tick(2000 * S + 1, in);            // last moment with the phone: 2000 s
    run(p, in, 2001 * S, 2599 * S);
    CHECK(p.portalOpen());
    in.ap_clients = 2;                   // back just in time
    p.tick(2599 * S + 500, in);
    in.ap_clients = 0;
    run(p, in, 2600 * S, 3199 * S);
    CHECK(p.portalOpen());
    p.tick(3199 * S + 500, in);
    CHECK(!p.portalOpen());
  }

  TEST("rule 2: timer across the wrap of millis()");
  {
    NetPolicy p;
    NetPolicy::Inputs in = screenDevice();
    uint32_t t0 = 0xFFFFFFFFu - 100 * S;
    p.tick(t0, in);
    p.requestOpen(t0);
    run(p, in, t0, t0 + 599 * S);        // wraps at about 100 s
    CHECK(p.portalOpen());
    CHECK(p.secondsLeft() == 1);
    p.tick(t0 + 600 * S, in);
    CHECK(!p.portalOpen());
  }

  TEST("rule 3: bridge box, no connection for 180 s from boot -> NO_WIFI, no limit");
  {
    NetPolicy p;
    NetPolicy::Inputs in = bridgeBox();
    run(p, in, 0, 179 * S);
    CHECK(!p.portalOpen());
    p.tick(180 * S, in);
    CHECK(p.portalOpen());
    CHECK(p.reason() == NetPolicy::REASON_NO_WIFI);
    CHECK(p.secondsLeft() == 0);
    run(p, in, 181 * S, 5000 * S);
    CHECK(p.portalOpen());
    p.requestClose();                    // STOP closes USER only
    CHECK(p.portalOpen());
  }

  TEST("rule 3: 180 s in a row, counted from the loss");
  {
    NetPolicy p;
    NetPolicy::Inputs in = bridgeBox();
    in.sta_connected = true;
    run(p, in, 0, 1000 * S);
    in.sta_connected = false;            // lost at 1001 s
    run(p, in, 1001 * S, 1100 * S);
    in.sta_connected = true;             // back for a moment
    p.tick(1101 * S, in);
    in.sta_connected = false;            // lost again at 1102 s
    run(p, in, 1102 * S, 1281 * S);
    CHECK(!p.portalOpen());
    p.tick(1282 * S, in);
    CHECK(p.portalOpen());
    CHECK(p.reason() == NetPolicy::REASON_NO_WIFI);
  }

  TEST("rule 3: not with a display, not without a Wi-Fi name");
  {
    NetPolicy p;
    run(p, screenDevice(), 0, 3600 * S);
    CHECK(!p.portalOpen());
    NetPolicy q;
    NetPolicy::Inputs in = bridgeBox();
    in.ssid_set = false;
    run(q, in, 0, 3600 * S);
    CHECK(!q.portalOpen());
  }

  TEST("rule 3: across the wrap of millis()");
  {
    NetPolicy p;
    NetPolicy::Inputs in = bridgeBox();
    uint32_t t0 = 0xFFFFFFFFu - 60 * S;
    run(p, in, t0, t0 + 179 * S);
    CHECK(!p.portalOpen());
    p.tick(t0 + 180 * S, in);
    CHECK(p.portalOpen());
  }

  TEST("rule 4: no retries while a phone is on the open portal, except during a join test");
  {
    NetPolicy p;
    NetPolicy::Inputs in = screenDevice();
    p.tick(0, in);
    CHECK(p.staMayRetry());
    p.requestOpen(S);
    p.tick(S, in);
    CHECK(p.staMayRetry());              // open, no phone: retries as normal
    in.ap_clients = 1;
    p.tick(2 * S, in);
    CHECK(!p.staMayRetry());
    in.join_trying = true;
    p.tick(3 * S, in);
    CHECK(p.staMayRetry());
    in.join_trying = false;
    p.tick(4 * S, in);
    CHECK(!p.staMayRetry());
    in.ap_clients = 0;
    p.tick(5 * S, in);
    CHECK(p.staMayRetry());
    in.wifi_on = false;                  // Wi-Fi off: never
    in.join_trying = true;
    p.tick(6 * S, in);
    CHECK(!p.staMayRetry());
    CHECK(!p.staWanted());
    CHECK(p.apWanted());
  }

  TEST("rule 5: joined while open -> closes 60 s later, for every reason");
  {
    // USER
    NetPolicy p;
    NetPolicy::Inputs in = screenDevice();
    p.tick(0, in);
    p.requestOpen(0);
    in.ap_clients = 1;
    run(p, in, 0, 100 * S);
    in.sta_connected = true;
    p.tick(101 * S, in);
    CHECK(p.portalOpen());
    CHECK(p.secondsLeft() == 60);
    run(p, in, 102 * S, 160 * S);
    CHECK(p.portalOpen());
    p.tick(161 * S, in);
    CHECK(!p.portalOpen());              // a phone still connected: closes anyway

    // NO_WIFI
    NetPolicy q;
    NetPolicy::Inputs b = bridgeBox();
    run(q, b, 0, 200 * S);
    CHECK(q.reason() == NetPolicy::REASON_NO_WIFI);
    b.sta_connected = true;
    q.tick(201 * S, b);
    CHECK(q.secondsLeft() == 60);
    run(q, b, 202 * S, 260 * S);
    CHECK(q.portalOpen());
    q.tick(261 * S, b);
    CHECK(!q.portalOpen());

    // UNCONFIGURED (a station that connects while nothing was saved)
    NetPolicy r;
    NetPolicy::Inputs f = freshDevice();
    r.tick(0, f);
    f.sta_connected = true;
    r.tick(S, f);
    r.tick(61 * S, f);
    CHECK(!r.portalOpen());
  }

  TEST("rule 5: a drop within the 60 s keeps it open");
  {
    NetPolicy p;
    NetPolicy::Inputs in = bridgeBox();
    run(p, in, 0, 200 * S);
    in.sta_connected = true;
    p.tick(201 * S, in);
    in.sta_connected = false;
    run(p, in, 230 * S, 1000 * S);
    CHECK(p.portalOpen());
    CHECK(p.reason() == NetPolicy::REASON_NO_WIFI);
    CHECK(p.secondsLeft() == 0);
  }

  TEST("rule 5: already connected when it opened is not a transition");
  {
    NetPolicy p;
    NetPolicy::Inputs in = screenDevice();
    in.sta_connected = true;
    run(p, in, 0, 10 * S);
    p.requestOpen(10 * S);
    run(p, in, 10 * S, 200 * S);
    CHECK(p.portalOpen());
    CHECK(p.reason() == NetPolicy::REASON_USER);
    run(p, in, 201 * S, 609 * S);
    CHECK(p.portalOpen());
    p.tick(610 * S, in);
    CHECK(!p.portalOpen());
  }

  TEST("rule 6: START while open ignored (keeps reason and timer); STOP closes USER only");
  {
    NetPolicy p;
    NetPolicy::Inputs in = screenDevice();
    p.tick(0, in);
    p.requestOpen(0);
    run(p, in, 0, 500 * S);
    p.requestOpen(500 * S);
    p.tick(500 * S, in);
    CHECK(p.secondsLeft() == 100);
    p.requestClose();
    CHECK(!p.portalOpen());
    p.requestClose();                    // closed: nothing happens
    CHECK(!p.portalOpen());

    NetPolicy q;
    NetPolicy::Inputs f = freshDevice();
    q.tick(0, f);
    q.requestOpen(S);
    CHECK(q.reason() == NetPolicy::REASON_UNCONFIGURED);
  }

  TEST("rule 7: radio wanted");
  {
    NetPolicy p;
    NetPolicy::Inputs in = screenDevice();
    in.wifi_on = false;
    p.tick(0, in);
    CHECK(!p.apWanted());
    CHECK(!p.staWanted());               // radio off
    p.requestOpen(0);
    p.tick(S, in);
    CHECK(p.apWanted());
    CHECK(!p.staWanted());               // access point only
    in.wifi_on = true;
    p.tick(2 * S, in);
    CHECK(p.apWanted());
    CHECK(p.staWanted());                // both
    in.ssid_set = false;
    p.tick(3 * S, in);
    CHECK(!p.staWanted());
  }

  TEST("sequence: first start -> save -> join -> closed");
  {
    NetPolicy p;
    NetPolicy::Inputs in = freshDevice();
    in.ap_clients = 1;
    run(p, in, 0, 120 * S);
    CHECK(p.reason() == NetPolicy::REASON_UNCONFIGURED);
    CHECK(!p.staMayRetry());
    in.configured = true;                // the phone saved name and password
    in.ssid_set = true;
    in.join_trying = true;
    p.tick(121 * S, in);
    CHECK(p.reason() == NetPolicy::REASON_USER);
    CHECK(p.staMayRetry());              // join test, despite the phone
    in.sta_connected = true;
    p.tick(130 * S, in);
    in.join_trying = false;              // test done: JOIN_OK
    run(p, in, 131 * S, 189 * S);
    CHECK(p.portalOpen());               // the page can still show the result
    p.tick(190 * S, in);
    CHECK(!p.portalOpen());
    CHECK(p.staMayRetry());
  }

  TEST("sequence: first start -> save with Wi-Fi off -> closes after 10 min");
  {
    NetPolicy p;
    NetPolicy::Inputs in = freshDevice();
    in.ap_clients = 1;
    run(p, in, 0, 60 * S);
    in.configured = true;
    in.wifi_on = false;
    p.tick(61 * S, in);
    run(p, in, 62 * S, 100 * S);         // phone still there
    in.ap_clients = 0;                   // phone leaves after 100 s
    run(p, in, 101 * S, 699 * S);
    CHECK(p.portalOpen());
    p.tick(700 * S, in);
    CHECK(!p.portalOpen());
    CHECK(!p.apWanted());
    CHECK(!p.staWanted());               // radio off
  }

  TEST("sequence: bridge box 3 min -> open -> home Wi-Fi back -> closed");
  {
    NetPolicy p;
    NetPolicy::Inputs in = bridgeBox();
    in.sta_connected = true;
    run(p, in, 0, 3600 * S);
    in.sta_connected = false;            // router off
    run(p, in, 3601 * S, 3780 * S);
    CHECK(!p.portalOpen());
    p.tick(3781 * S, in);
    CHECK(p.portalOpen());
    CHECK(p.staMayRetry());              // nobody on it: keeps trying
    run(p, in, 3782 * S, 7200 * S);
    in.sta_connected = true;             // router back
    p.tick(7201 * S, in);
    run(p, in, 7202 * S, 7260 * S);
    CHECK(p.portalOpen());
    p.tick(7261 * S, in);
    CHECK(!p.portalOpen());
    // Lost again later: 180 s from that loss
    in.sta_connected = false;
    run(p, in, 8000 * S, 8179 * S);
    CHECK(!p.portalOpen());
    p.tick(8180 * S, in);
    CHECK(p.portalOpen());
  }

  TEST("sequence: START while connected does not close after 60 s");
  {
    NetPolicy p;
    NetPolicy::Inputs in = screenDevice();
    in.sta_connected = true;
    run(p, in, 0, 100 * S);
    p.requestOpen(100 * S);
    run(p, in, 100 * S, 161 * S);
    CHECK(p.portalOpen());
    CHECK(p.secondsLeft() == 539);
  }

  TEST("sequence: STOP");
  {
    NetPolicy p;
    NetPolicy::Inputs in = screenDevice();
    in.sta_connected = true;
    p.tick(0, in);
    p.requestOpen(0);
    in.ap_clients = 1;
    run(p, in, 0, 30 * S);
    p.requestClose();
    CHECK(!p.portalOpen());
    p.tick(31 * S, in);
    CHECK(!p.portalOpen());
    CHECK(!p.apWanted());
    CHECK(p.staMayRetry());
    p.requestOpen(40 * S);               // can be opened again
    CHECK(p.portalOpen());
    p.tick(40 * S, in);
    CHECK(p.secondsLeft() == 600);
  }

  printf("\n%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
