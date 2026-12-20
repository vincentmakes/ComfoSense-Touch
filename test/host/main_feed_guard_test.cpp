// Host-side test for the remote client's main-screen feed guard (refresh of
// the retained values every 60 s, reconnect after three silent refreshes).
//
// Build and run from the repository root (no PlatformIO needed):
//   g++ -std=c++11 -Wall -Wextra -o /tmp/main_feed_guard_test test/host/main_feed_guard_test.cpp && /tmp/main_feed_guard_test

#include <cstdio>
#include "../../src/mqtt/main_feed_guard.h"

using namespace comfoair;

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; printf("  FAIL line %d: %s\n", __LINE__, #cond); } \
  } while (0)

#define TEST(name) printf("%s\n", name)

static const unsigned long I = MainFeedGuard::REFRESH_INTERVAL_MS;

// Ticks every 10 ms from `from` to `to` (exclusive), counts the actions
struct Counts { int refresh; int reconnect; unsigned long last_refresh; unsigned long last_reconnect; };
static Counts run(MainFeedGuard& g, unsigned long from, unsigned long to, bool connected = true, bool in_flight = false) {
  Counts c = { 0, 0, 0, 0 };
  for (unsigned long t = from; t != to; t += 10) {
    switch (g.tick(t, connected, in_flight)) {
      case MainFeedGuard::REFRESH:   c.refresh++;   c.last_refresh = t;   break;
      case MainFeedGuard::RECONNECT: c.reconnect++; c.last_reconnect = t; break;
      default: break;
    }
  }
  return c;
}

// One full interval from `start`, a fan_speed answer `answer_after` ms after
// the refresh (0 = none). Returns the action at the end of the interval.
static MainFeedGuard::Action interval(MainFeedGuard& g, unsigned long start, unsigned long answer_after) {
  if (answer_after) g.onFanSpeed(start + answer_after);
  return g.tick(start + I, true, false);
}

int main() {
  TEST("nothing before onConnected(), nothing while disconnected");
  {
    MainFeedGuard g;
    Counts c = run(g, 0, 3 * I + 10);
    CHECK(c.refresh == 0 && c.reconnect == 0);

    g.onConnected(1000);
    c = run(g, 1000, 1000 + 3 * I + 10, false);
    CHECK(c.refresh == 0 && c.reconnect == 0);
  }

  TEST("refresh every interval while connected, the first one interval after the connect");
  {
    MainFeedGuard g;
    g.onConnected(5000);
    CHECK(g.tick(5000, true, false) == MainFeedGuard::NONE);
    CHECK(g.tick(5000 + I - 1, true, false) == MainFeedGuard::NONE);
    CHECK(g.tick(5000 + I, true, false) == MainFeedGuard::REFRESH);
    CHECK(g.tick(5000 + I, true, false) == MainFeedGuard::NONE);
    CHECK(g.tick(5000 + 2 * I - 1, true, false) == MainFeedGuard::NONE);
    CHECK(g.tick(5000 + 2 * I, true, false) == MainFeedGuard::REFRESH);

    // ten minutes: ten refreshes (no fan_speed ever seen: never a reconnect)
    MainFeedGuard h;
    h.onConnected(0);
    Counts c = run(h, 0, 10 * I + 10);
    CHECK(c.refresh == 10);
    CHECK(c.reconnect == 0);
    CHECK(c.last_refresh == 10 * I);
  }

  TEST("a command in flight postpones the refresh, it is not skipped");
  {
    MainFeedGuard g;
    g.onConnected(0);
    Counts c = run(g, 0, I + 4000, true, true);
    CHECK(c.refresh == 0);
    CHECK(g.tick(I + 4000, true, false) == MainFeedGuard::REFRESH);   // at once when through
    // the next one counts from the postponed refresh
    CHECK(g.tick(2 * I, true, false) == MainFeedGuard::NONE);
    CHECK(g.tick(2 * I + 3999, true, false) == MainFeedGuard::NONE);
    CHECK(g.tick(2 * I + 4000, true, false) == MainFeedGuard::REFRESH);

    // in flight for several intervals: still one refresh, not a burst
    MainFeedGuard h;
    h.onConnected(0);
    c = run(h, 0, 3 * I, true, true);
    CHECK(c.refresh == 0);
    c = run(h, 3 * I, 4 * I);
    CHECK(c.refresh == 1);
    CHECK(c.last_refresh == 3 * I);
  }

  TEST("refresh answers: true within the window after a refresh, false otherwise");
  {
    MainFeedGuard g;
    g.onConnected(0);
    CHECK(!g.isRefreshAnswer(0));
    CHECK(!g.isRefreshAnswer(100));
    CHECK(g.tick(I, true, false) == MainFeedGuard::REFRESH);
    CHECK(g.isRefreshAnswer(I));
    CHECK(g.isRefreshAnswer(I + MainFeedGuard::REFRESH_ANSWER_WINDOW_MS - 1));
    CHECK(!g.isRefreshAnswer(I + MainFeedGuard::REFRESH_ANSWER_WINDOW_MS));
    CHECK(!g.isRefreshAnswer(I + 30000));

    // a new connection or a disconnect ends the window
    CHECK(g.tick(2 * I, true, false) == MainFeedGuard::REFRESH);
    g.onDisconnected();
    CHECK(!g.isRefreshAnswer(2 * I + 10));
    CHECK(g.tick(3 * I, true, false) == MainFeedGuard::NONE);  // after onDisconnected(): nothing
    g.onConnected(3 * I);
    CHECK(!g.isRefreshAnswer(3 * I + 10));
  }

  TEST("reconnect after three refreshes in a row without fan_speed");
  {
    MainFeedGuard g;
    g.onConnected(0);
    g.onFanSpeed(200);                                         // retained value on subscribe
    CHECK(interval(g, 0, 0) == MainFeedGuard::REFRESH);        // R1 (fan_speed since the connect)
    CHECK(g.silentRefreshes() == 0);
    CHECK(interval(g, I, 0) == MainFeedGuard::REFRESH);        // R1 silent -> R2
    CHECK(g.silentRefreshes() == 1);
    CHECK(interval(g, 2 * I, 0) == MainFeedGuard::REFRESH);    // R2 silent -> R3
    CHECK(g.silentRefreshes() == 2);
    CHECK(interval(g, 3 * I, 0) == MainFeedGuard::RECONNECT);  // R3 silent
    CHECK(g.silentRefreshes() == 0);
    // until the reconnect: no refresh, no second reconnect
    Counts c = run(g, 4 * I + 10, 9 * I);
    CHECK(c.reconnect == 0);
    CHECK(c.refresh == 4);  // the timer keeps running; they find no fan_speed seen
    // the reconnect starts afresh
    g.onConnected(9 * I);
    CHECK(g.tick(10 * I - 1, true, false) == MainFeedGuard::NONE);
    CHECK(g.tick(10 * I, true, false) == MainFeedGuard::REFRESH);
  }

  TEST("an answered refresh resets the count");
  {
    MainFeedGuard g;
    g.onConnected(0);
    g.onFanSpeed(100);
    CHECK(interval(g, 0, 0) == MainFeedGuard::REFRESH);
    CHECK(interval(g, I, 0) == MainFeedGuard::REFRESH);         // 1 silent
    CHECK(interval(g, 2 * I, 0) == MainFeedGuard::REFRESH);     // 2 silent
    CHECK(g.silentRefreshes() == 2);
    CHECK(interval(g, 3 * I, 150) == MainFeedGuard::REFRESH);   // answered
    CHECK(g.silentRefreshes() == 0);
    CHECK(interval(g, 4 * I, 0) == MainFeedGuard::REFRESH);
    CHECK(interval(g, 5 * I, 0) == MainFeedGuard::REFRESH);
    CHECK(g.silentRefreshes() == 2);
    // a live fan_speed in the middle of the interval counts as well
    g.onFanSpeed(6 * I + 30000);
    CHECK(g.tick(7 * I, true, false) == MainFeedGuard::REFRESH);
    CHECK(g.silentRefreshes() == 0);

    // a feed answered every time never reconnects (one hour)
    MainFeedGuard h;
    h.onConnected(0);
    h.onFanSpeed(50);
    int reconnects = 0, refreshes = 0;
    for (unsigned long k = 0; k < 60; k++) {
      MainFeedGuard::Action a = interval(h, k * I, k == 0 ? 0 : 120);
      if (a == MainFeedGuard::RECONNECT) reconnects++;
      if (a == MainFeedGuard::REFRESH) refreshes++;
    }
    CHECK(reconnects == 0);
    CHECK(refreshes == 60);
  }

  TEST("never a reconnect before the first fan_speed of the connection");
  {
    MainFeedGuard g;
    g.onConnected(0);
    Counts c = run(g, 0, 20 * I + 10);
    CHECK(c.reconnect == 0);
    CHECK(c.refresh == 20);

    // fan_speed on the previous connection does not count on the new one
    MainFeedGuard h;
    h.onConnected(0);
    h.onFanSpeed(100);
    h.onDisconnected();
    h.onConnected(1000);
    c = run(h, 1000, 1000 + 10 * I + 10);
    CHECK(c.reconnect == 0);
    CHECK(c.refresh == 10);

    // first fan_speed late on the connection: counting starts from there
    MainFeedGuard k;
    k.onConnected(0);
    c = run(k, 0, 5 * I + 10);
    CHECK(c.refresh == 5 && c.reconnect == 0);
    k.onFanSpeed(5 * I + 500);
    CHECK(k.tick(6 * I, true, false) == MainFeedGuard::REFRESH);
    CHECK(k.tick(7 * I, true, false) == MainFeedGuard::REFRESH);
    CHECK(k.tick(8 * I, true, false) == MainFeedGuard::REFRESH);
    CHECK(k.tick(9 * I, true, false) == MainFeedGuard::RECONNECT);
  }

  TEST("a command in flight also postpones the reconnect");
  {
    MainFeedGuard g;
    g.onConnected(0);
    g.onFanSpeed(100);
    CHECK(interval(g, 0, 0) == MainFeedGuard::REFRESH);
    CHECK(interval(g, I, 0) == MainFeedGuard::REFRESH);
    CHECK(interval(g, 2 * I, 0) == MainFeedGuard::REFRESH);
    CHECK(g.tick(4 * I, true, true) == MainFeedGuard::NONE);
    // the command's answer is a fan_speed message: no reconnect
    g.onFanSpeed(4 * I + 1000);
    CHECK(g.tick(4 * I + 5000, true, false) == MainFeedGuard::REFRESH);
    CHECK(g.silentRefreshes() == 0);
  }

  TEST("millis() wrap");
  {
    const unsigned long start = (unsigned long)0 - 30000;   // 30 s before the wrap
    MainFeedGuard g;
    g.onConnected(start);
    g.onFanSpeed(start + 100);
    CHECK(g.tick(start + 29999, true, false) == MainFeedGuard::NONE);
    CHECK(g.tick(10, true, false) == MainFeedGuard::NONE);          // 30010 ms after the connect
    CHECK(g.tick(start + I - 1, true, false) == MainFeedGuard::NONE);
    CHECK(g.tick(start + I, true, false) == MainFeedGuard::REFRESH); // = 30000 after the wrap
    CHECK(start + I == 30000);
    CHECK(g.isRefreshAnswer(30000 + 10));
    CHECK(!g.isRefreshAnswer(30000 + MainFeedGuard::REFRESH_ANSWER_WINDOW_MS));

    // refresh shortly before the wrap, answer window across it
    MainFeedGuard h;
    h.onConnected(start - I + 29000);
    CHECK(h.tick(start + 29000, true, false) == MainFeedGuard::REFRESH);  // 1000 ms before the wrap
    CHECK(h.isRefreshAnswer(1500));                                       // 2500 ms after
    CHECK(!h.isRefreshAnswer(2000));                                      // 3000 ms after

    // silent refreshes across the wrap still lead to the reconnect
    MainFeedGuard k;
    k.onConnected(start - 2 * I);
    k.onFanSpeed(start - 2 * I + 10);
    CHECK(k.tick(start - I, true, false) == MainFeedGuard::REFRESH);
    CHECK(k.tick(start, true, false) == MainFeedGuard::REFRESH);
    CHECK(k.tick(start + I, true, false) == MainFeedGuard::REFRESH);
    CHECK(k.tick(start + 2 * I, true, false) == MainFeedGuard::RECONNECT);
  }

  printf("\n%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
